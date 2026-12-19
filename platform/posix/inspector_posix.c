/* Aster | A S T E R | POSIX Remote Inspector transport | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "inspector_posix.h"
#include "base64.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

extern const unsigned char aster_inspector_ui_html[];
extern const size_t aster_inspector_ui_html_len;

enum {
    POSIX_MAX_CLIENTS = 8,
    POSIX_MAX_RX = 4 * 1024 * 1024,
    POSIX_MAX_TX = 8 * 1024 * 1024
};

typedef enum {
    MODE_TCP = 0,
    MODE_UNIX,
    MODE_STDIO
} TransportMode;

typedef enum {
    PROTO_DETECT = 0,
    PROTO_NDJSON,
    PROTO_HTTP_WS_HANDSHAKE,
    PROTO_WS
} ClientProto;

typedef struct {
    bool active;
    uint32_t id;
    int rfd;
    int wfd;
    bool is_socket;
    ClientProto proto;
    bool close_after_tx;
    uint8_t *rx;
    size_t rx_len, rx_cap;
    uint8_t *tx;
    size_t tx_off, tx_len, tx_cap;
} PosixClient;

struct AsterInspectorPosix {
    TransportMode mode;
    int listen_fd;
    char unix_path[256];
    char bound_addr[300];
    uint32_t next_client_id;
    bool stdio_eof;
    AsterInspector *core;
    AsterStatus (*host_resize)(void *, uint32_t, uint32_t, double);
    void *host_resize_ctx;
    PosixClient clients[POSIX_MAX_CLIENTS];
};

/* ---- Self-contained RFC 3174 SHA-1 for RFC 6455 WebSocket handshake ---- */

static uint32_t sha1_rol(uint32_t v, unsigned bits)
{
    return (v << bits) | (v >> (32u - bits));
}

static void sha1_transform(uint32_t state[5], const uint8_t block[64])
{
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 80; ++i) {
        w[i] = sha1_rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1u);
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];
    for (int i = 0; i < 80; ++i) {
        uint32_t f, k;
        if (i < 20)      { f = (b & c) | ((~b) & d);           k = 0x5A827999u; }
        else if (i < 40) { f = b ^ c ^ d;                      k = 0x6ED9EBA1u; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d);    k = 0x8F1BBCDCu; }
        else             { f = b ^ c ^ d;                      k = 0xCA62C1D6u; }
        uint32_t t = sha1_rol(a, 5u) + f + e + k + w[i];
        e = d; d = c; c = sha1_rol(b, 30u); b = a; a = t;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d; state[4] += e;
}

static void sha1_digest(const uint8_t *data, size_t len, uint8_t out[20])
{
    uint32_t state[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    uint8_t block[64];
    size_t i = 0;
    while (i + 64u <= len) {
        sha1_transform(state, data + i);
        i += 64u;
    }
    size_t rem = len - i;
    memset(block, 0, sizeof(block));
    if (rem) memcpy(block, data + i, rem);
    block[rem] = 0x80u;
    if (rem >= 56u) {
        sha1_transform(state, block);
        memset(block, 0, sizeof(block));
    }
    uint64_t bit_len = (uint64_t)len * 8u;
    for (int j = 0; j < 8; ++j) block[63 - j] = (uint8_t)(bit_len >> (j * 8));
    sha1_transform(state, block);
    for (int j = 0; j < 5; ++j) {
        out[j * 4 + 0] = (uint8_t)(state[j] >> 24);
        out[j * 4 + 1] = (uint8_t)(state[j] >> 16);
        out[j * 4 + 2] = (uint8_t)(state[j] >> 8);
        out[j * 4 + 3] = (uint8_t)(state[j]);
    }
}

/* ---- Helpers ---- */

static void set_nonblock(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static void set_cloexec(int fd)
{
    int flags = fcntl(fd, F_GETFD, 0);
    if (flags >= 0) (void)fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
}

static void close_client(AsterInspectorPosix *h, PosixClient *cl)
{
    if (!cl || !cl->active) return;
    if (h->core) aster_inspector_client_disconnected(h->core, cl->id);
    if (cl->is_socket && cl->rfd >= 0) close(cl->rfd);
    free(cl->rx);
    free(cl->tx);
    memset(cl, 0, sizeof(*cl));
    cl->rfd = -1;
    cl->wfd = -1;
}

static bool tx_append(PosixClient *cl, const void *data, size_t len)
{
    if (!len) return true;
    size_t pending = cl->tx_len - cl->tx_off;
    if (pending + len > POSIX_MAX_TX) return false;
    if (cl->tx_off > 0 && cl->tx_len + len > cl->tx_cap) {
        if (pending > 0) memmove(cl->tx, cl->tx + cl->tx_off, pending);
        cl->tx_off = 0;
        cl->tx_len = pending;
    }
    if (cl->tx_len + len > cl->tx_cap) {
        size_t ncap = cl->tx_cap ? cl->tx_cap * 2u : 4096u;
        while (ncap < cl->tx_len + len) ncap *= 2u;
        if (ncap > POSIX_MAX_TX) ncap = cl->tx_len + len;
        uint8_t *p = realloc(cl->tx, ncap);
        if (!p) return false;
        cl->tx = p;
        cl->tx_cap = ncap;
    }
    memcpy(cl->tx + cl->tx_len, data, len);
    cl->tx_len += len;
    return true;
}

static bool flush_tx(PosixClient *cl)
{
    while (cl->tx_off < cl->tx_len) {
        size_t rem = cl->tx_len - cl->tx_off;
        ssize_t n;
#ifdef MSG_NOSIGNAL
        if (cl->is_socket) n = send(cl->wfd, cl->tx + cl->tx_off, rem, MSG_NOSIGNAL);
        else n = write(cl->wfd, cl->tx + cl->tx_off, rem);
#else
        n = write(cl->wfd, cl->tx + cl->tx_off, rem);
#endif
        if (n > 0) {
            cl->tx_off += (size_t)n;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            break;
        } else {
            return false;
        }
    }
    if (cl->tx_off == cl->tx_len) {
        cl->tx_off = 0;
        cl->tx_len = 0;
    }
    return true;
}

static bool queue_ws_frame(PosixClient *cl, uint8_t opcode, const void *payload, size_t len)
{
    uint8_t hdr[10];
    size_t hlen = 0;
    hdr[0] = (uint8_t)(0x80u | (opcode & 0x0Fu));
    if (len < 126u) {
        hdr[1] = (uint8_t)len;
        hlen = 2u;
    } else if (len <= 0xFFFFu) {
        hdr[1] = 126u;
        hdr[2] = (uint8_t)(len >> 8);
        hdr[3] = (uint8_t)(len & 0xFFu);
        hlen = 4u;
    } else {
        hdr[1] = 127u;
        uint64_t l64 = (uint64_t)len;
        for (int i = 0; i < 8; ++i) hdr[2 + i] = (uint8_t)(l64 >> ((7 - i) * 8));
        hlen = 10u;
    }
    if (!tx_append(cl, hdr, hlen) || !tx_append(cl, payload, len)) return false;
    return flush_tx(cl);
}

static AsterStatus transport_send(void *ctx, uint32_t client_id, const char *json, size_t length)
{
    AsterInspectorPosix *h = ctx;
    if (!h) return ASTER_INVALID;
    PosixClient *cl = NULL;
    for (size_t i = 0; i < POSIX_MAX_CLIENTS; ++i) {
        if (h->clients[i].active && h->clients[i].id == client_id) { cl = &h->clients[i]; break; }
    }
    if (!cl) return ASTER_CLOSED;
    if (cl->proto == PROTO_WS) {
        if (!queue_ws_frame(cl, 0x1u, json, length)) {
            close_client(h, cl);
            return ASTER_IO;
        }
        return ASTER_OK;
    }
    if (!tx_append(cl, json, length) || !tx_append(cl, "\n", 1u)) {
        return ASTER_LIMIT;
    }
    if (!flush_tx(cl)) {
        close_client(h, cl);
        return ASTER_IO;
    }
    return ASTER_OK;
}

static AsterStatus transport_resize(void *ctx, uint32_t w, uint32_t h_px, double dpr)
{
    AsterInspectorPosix *h = ctx;
    if (h && h->host_resize) return h->host_resize(h->host_resize_ctx, w, h_px, dpr);
    return ASTER_UNSUPPORTED;
}

static bool ascii_ieq(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    }
    return true;
}

static void handle_http_or_ws(AsterInspectorPosix *h, PosixClient *cl)
{
    (void)h;
    /* Look for end of HTTP headers "\r\n\r\n" */
    const uint8_t *end = NULL;
    for (size_t i = 0; i + 4u <= cl->rx_len; ++i) {
        if (cl->rx[i] == '\r' && cl->rx[i + 1] == '\n' &&
            cl->rx[i + 2] == '\r' && cl->rx[i + 3] == '\n') {
            end = cl->rx + i + 4u;
            break;
        }
    }
    if (!end) return;

    const char *req = (const char *)cl->rx;
    size_t req_len = (size_t)(end - cl->rx);
    char req_path[128] = "/";
    {
        const char *eol0 = memchr(req, '\n', req_len);
        size_t l0 = eol0 ? (size_t)(eol0 - req) : req_len;
        const char *sp1 = memchr(req, ' ', l0);
        if (sp1 && (size_t)(sp1 - req) + 1u < l0) {
            const char *pstart = sp1 + 1;
            const char *sp2 = memchr(pstart, ' ', l0 - (size_t)(pstart - req));
            size_t plen = sp2 ? (size_t)(sp2 - pstart) : (l0 - (size_t)(pstart - req));
            const char *q = memchr(pstart, '?', plen);
            if (q) plen = (size_t)(q - pstart);
            if (plen > 0 && plen < sizeof(req_path)) {
                memcpy(req_path, pstart, plen);
                req_path[plen] = '\0';
            }
        }
    }
    char ws_key[128] = {0};
    bool has_upgrade = false;

    const char *line = req;
    const char *limit = req + req_len;
    while (line < limit) {
        const char *eol = memchr(line, '\n', (size_t)(limit - line));
        if (!eol) break;
        size_t llen = (size_t)(eol - line);
        if (llen > 0 && line[llen - 1] == '\r') --llen;
        const char *colon = memchr(line, ':', llen);
        if (colon) {
            size_t klen = (size_t)(colon - line);
            const char *v = colon + 1;
            const char *vend = line + llen;
            while (v < vend && (*v == ' ' || *v == '\t')) ++v;
            while (vend > v && (vend[-1] == ' ' || vend[-1] == '\t')) --vend;
            size_t vlen = (size_t)(vend - v);
            if (klen == 17 && ascii_ieq(line, "Sec-WebSocket-Key", 17) && vlen > 0 && vlen < sizeof(ws_key)) {
                memcpy(ws_key, v, vlen);
                ws_key[vlen] = '\0';
            } else if (klen == 7 && ascii_ieq(line, "Upgrade", 7) && vlen == 9 && ascii_ieq(v, "websocket", 9)) {
                has_upgrade = true;
            }
        }
        line = eol + 1;
    }

    size_t consumed = req_len;
    size_t rem = cl->rx_len - consumed;
    if (rem > 0) memmove(cl->rx, cl->rx + consumed, rem);
    cl->rx_len = rem;

    if (has_upgrade && ws_key[0]) {
        static const char guid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
        char combined[192];
        int clen = snprintf(combined, sizeof(combined), "%s%s", ws_key, guid);
        uint8_t digest[20];
        sha1_digest((const uint8_t *)combined, (size_t)clen, digest);
        uint8_t accept[32];
        aster_base64_encode(digest, 20u, accept);
        accept[28] = '\0';
        char resp[256];
        int rlen = snprintf(resp, sizeof(resp),
                            "HTTP/1.1 101 Switching Protocols\r\n"
                            "Upgrade: websocket\r\n"
                            "Connection: Upgrade\r\n"
                            "Sec-WebSocket-Accept: %s\r\n\r\n",
                            (const char *)accept);
        cl->proto = PROTO_WS;
        (void)tx_append(cl, resp, (size_t)rlen);
        (void)flush_tx(cl);
    } else if (strcmp(req_path, "/json") == 0 || strcmp(req_path, "/json/version") == 0 ||
               strcmp(req_path, "/json/list") == 0) {
        /* JSON discovery endpoint */
        const char body[] =
            "{\"inspector\":\"aster\",\"protocolVersion\":\"1.0\","
            "\"transports\":[\"ndjson\",\"websocket\"],\"uiUrl\":\"/\"}";
        char resp[320];
        int rlen = snprintf(resp, sizeof(resp),
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: application/json; charset=utf-8\r\n"
                            "Cache-Control: no-store\r\n"
                            "Content-Length: %zu\r\n"
                            "Connection: close\r\n\r\n%s",
                            sizeof(body) - 1u, body);
        (void)tx_append(cl, resp, (size_t)rlen);
        (void)flush_tx(cl);
        cl->close_after_tx = true;
    } else if (strcmp(req_path, "/") == 0 || strcmp(req_path, "/index.html") == 0) {
        /* Embedded Chrome-DevTools-style Aster Web DevTools UI */
        char hdr[256];
        int hlen = snprintf(hdr, sizeof(hdr),
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: text/html; charset=utf-8\r\n"
                            "Cache-Control: no-store\r\n"
                            "Content-Length: %zu\r\n"
                            "Connection: close\r\n\r\n",
                            aster_inspector_ui_html_len);
        (void)tx_append(cl, hdr, (size_t)hlen);
        (void)tx_append(cl, aster_inspector_ui_html, aster_inspector_ui_html_len);
        (void)flush_tx(cl);
        cl->close_after_tx = true;
    } else {
        const char resp[] = "HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\nConnection: close\r\n\r\nNot Found";
        (void)tx_append(cl, resp, sizeof(resp) - 1u);
        (void)flush_tx(cl);
        cl->close_after_tx = true;
    }
}

static void drain_ndjson(AsterInspectorPosix *h, PosixClient *cl, unsigned *budget)
{
    while (*budget > 0 && cl->active) {
        uint8_t *nl = memchr(cl->rx, '\n', cl->rx_len);
        if (!nl) break;
        size_t line_len = (size_t)(nl - cl->rx);
        size_t next_off = line_len + 1u;
        size_t msg_len = line_len;
        if (msg_len > 0 && cl->rx[msg_len - 1u] == '\r') --msg_len;
        /* Copy message out before shifting rx buffer (handler may re-enter send). */
        char *copy = NULL;
        if (msg_len > 0) {
            copy = malloc(msg_len + 1u);
            if (copy) {
                memcpy(copy, cl->rx, msg_len);
                copy[msg_len] = '\0';
            }
        }
        size_t rem = cl->rx_len - next_off;
        if (rem > 0) memmove(cl->rx, cl->rx + next_off, rem);
        cl->rx_len = rem;
        if (copy) {
            (void)aster_inspector_on_message(h->core, cl->id, copy, msg_len);
            free(copy);
            --(*budget);
        }
    }
}

static void drain_ws(AsterInspectorPosix *h, PosixClient *cl, unsigned *budget)
{
    while (*budget > 0 && cl->active && cl->rx_len >= 2u) {
        uint8_t b0 = cl->rx[0];
        uint8_t b1 = cl->rx[1];
        uint8_t opcode = b0 & 0x0Fu;
        bool masked = (b1 & 0x80u) != 0;
        uint64_t plen = b1 & 0x7Fu;
        size_t off = 2u;
        if (plen == 126u) {
            if (cl->rx_len < off + 2u) break;
            plen = ((uint64_t)cl->rx[off] << 8) | cl->rx[off + 1u];
            off += 2u;
        } else if (plen == 127u) {
            if (cl->rx_len < off + 8u) break;
            plen = 0;
            for (int i = 0; i < 8; ++i) plen = (plen << 8) | cl->rx[off + (size_t)i];
            off += 8u;
        }
        if (plen > POSIX_MAX_RX) { close_client(h, cl); return; }
        uint8_t mask[4] = {0};
        if (masked) {
            if (cl->rx_len < off + 4u) break;
            memcpy(mask, cl->rx + off, 4u);
            off += 4u;
        }
        if (cl->rx_len < off + (size_t)plen) break;

        size_t total = off + (size_t)plen;
        uint8_t *payload = malloc((size_t)plen + 1u);
        if (!payload) { close_client(h, cl); return; }
        if (plen > 0) {
            memcpy(payload, cl->rx + off, (size_t)plen);
            if (masked) {
                for (size_t i = 0; i < (size_t)plen; ++i) payload[i] ^= mask[i & 3u];
            }
        }
        payload[plen] = '\0';

        size_t rem = cl->rx_len - total;
        if (rem > 0) memmove(cl->rx, cl->rx + total, rem);
        cl->rx_len = rem;

        if (opcode == 0x8u) {
            (void)queue_ws_frame(cl, 0x8u, NULL, 0u);
            free(payload);
            close_client(h, cl);
            return;
        } else if (opcode == 0x9u) {
            (void)queue_ws_frame(cl, 0xAu, payload, (size_t)plen);
        } else if (opcode == 0x1u || opcode == 0x2u) {
            (void)aster_inspector_on_message(h->core, cl->id, (const char *)payload, (size_t)plen);
            --(*budget);
        }
        free(payload);
    }
}

static void process_client_rx(AsterInspectorPosix *h, PosixClient *cl, unsigned *budget)
{
    if (!cl->active || cl->rx_len == 0) return;
    if (cl->proto == PROTO_DETECT) {
        if (cl->rx_len >= 4u && memcmp(cl->rx, "GET ", 4) == 0) {
            cl->proto = PROTO_HTTP_WS_HANDSHAKE;
        } else if (cl->rx_len < 4u && memcmp(cl->rx, "GET ", cl->rx_len) == 0) {
            return; /* Wait for more bytes to decide */
        } else {
            cl->proto = PROTO_NDJSON;
        }
    }
    if (cl->proto == PROTO_HTTP_WS_HANDSHAKE) {
        handle_http_or_ws(h, cl);
        if (!cl->active || cl->close_after_tx) return;
    }
    if (cl->proto == PROTO_WS) drain_ws(h, cl, budget);
    else if (cl->proto == PROTO_NDJSON) drain_ndjson(h, cl, budget);
}

static void accept_client(AsterInspectorPosix *h)
{
    int fd = accept(h->listen_fd, NULL, NULL);
    if (fd < 0) return;
    set_nonblock(fd);
    set_cloexec(fd);
#ifdef SO_NOSIGPIPE
    int one = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    if (h->mode == MODE_TCP) {
        int nd = 1;
        (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &nd, sizeof(nd));
    }
    PosixClient *slot = NULL;
    for (size_t i = 0; i < POSIX_MAX_CLIENTS; ++i) {
        if (!h->clients[i].active) { slot = &h->clients[i]; break; }
    }
    if (!slot) { close(fd); return; }
    *slot = (PosixClient){
        .active = true,
        .id = ++h->next_client_id,
        .rfd = fd,
        .wfd = fd,
        .is_socket = true,
        .proto = PROTO_DETECT
    };
    aster_inspector_client_connected(h->core, slot->id);
}

static bool is_digits(const char *s)
{
    if (!s || !*s) return false;
    for (const char *p = s; *p; ++p) if (!isdigit((unsigned char)*p)) return false;
    return true;
}

static AsterStatus open_tcp(AsterInspectorPosix *h, const char *host, uint16_t port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return ASTER_IO;
    int reuse = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    set_nonblock(fd);
    set_cloexec(fd);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (!host || !host[0] || strcmp(host, "127.0.0.1") == 0 || strcmp(host, "localhost") == 0) {
        (void)inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    } else if (strcmp(host, "0.0.0.0") == 0 || strcmp(host, "*") == 0) {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (inet_pton(AF_INET, host, &addr.sin_addr) != 1) {
        close(fd);
        return ASTER_INVALID;
    }

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(fd, 8) != 0) {
        close(fd);
        return ASTER_IO;
    }
    struct sockaddr_in bound;
    socklen_t blen = sizeof(bound);
    if (getsockname(fd, (struct sockaddr *)&bound, &blen) == 0) {
        char ip[INET_ADDRSTRLEN] = "127.0.0.1";
        (void)inet_ntop(AF_INET, &bound.sin_addr, ip, sizeof(ip));
        snprintf(h->bound_addr, sizeof(h->bound_addr), "tcp://%s:%u", ip, (unsigned)ntohs(bound.sin_port));
    } else {
        snprintf(h->bound_addr, sizeof(h->bound_addr), "tcp://%s:%u", host ? host : "127.0.0.1", (unsigned)port);
    }
    h->listen_fd = fd;
    h->mode = MODE_TCP;
    return ASTER_OK;
}

static AsterStatus open_unix(AsterInspectorPosix *h, const char *path)
{
    if (!path || !path[0] || strlen(path) >= sizeof(((struct sockaddr_un *)0)->sun_path))
        return ASTER_INVALID;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return ASTER_IO;
    set_nonblock(fd);
    set_cloexec(fd);
    (void)unlink(path);
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1u);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(fd, 8) != 0) {
        close(fd);
        return ASTER_IO;
    }
    strncpy(h->unix_path, path, sizeof(h->unix_path) - 1u);
    snprintf(h->bound_addr, sizeof(h->bound_addr), "unix://%s", path);
    h->listen_fd = fd;
    h->mode = MODE_UNIX;
    return ASTER_OK;
}

static void list_dir_rec(const char *root, const char *rel, unsigned depth, uint32_t *emitted,
                         AsterInspectorFileVisitor visitor, void *vctx)
{
    if (depth > 6u || *emitted >= 512u) return;
    char dir_path[1024];
    int n = (rel && rel[0]) ? snprintf(dir_path, sizeof(dir_path), "%s/%s", root, rel)
                            : snprintf(dir_path, sizeof(dir_path), "%s", root);
    if (n <= 0 || (size_t)n >= sizeof(dir_path)) return;
    DIR *dp = opendir(dir_path);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL && *emitted < 512u) {
        const char *name = de->d_name;
        if (!name || (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0')))) continue;
        if (strcmp(name, ".git") == 0 || strcmp(name, "node_modules") == 0) continue;
        char child_rel[512];
        char child_full[1024];
        int rn = (rel && rel[0]) ? snprintf(child_rel, sizeof(child_rel), "%s/%s", rel, name)
                                 : snprintf(child_rel, sizeof(child_rel), "%s", name);
        int fn = snprintf(child_full, sizeof(child_full), "%s/%s", dir_path, name);
        if (rn <= 0 || (size_t)rn >= sizeof(child_rel) || fn <= 0 || (size_t)fn >= sizeof(child_full)) continue;
        struct stat st;
        if (stat(child_full, &st) != 0) continue;
        bool is_dir = S_ISDIR(st.st_mode);
        visitor(vctx, child_rel, is_dir ? 0u : (uint64_t)st.st_size, is_dir);
        ++(*emitted);
        if (is_dir) list_dir_rec(root, child_rel, depth + 1u, emitted, visitor, vctx);
    }
    closedir(dp);
}

AsterStatus aster_inspector_posix_list_files(void *ctx, const char *root_dir,
                                             AsterInspectorFileVisitor visitor, void *vctx)
{
    (void)ctx;
    if (!root_dir || !root_dir[0] || !visitor) return ASTER_INVALID;
    uint32_t emitted = 0;
    list_dir_rec(root_dir, "", 0u, &emitted, visitor, vctx);
    return ASTER_OK;
}

static bool posix_rel_path_safe(const char *rel_path)
{
    if (!rel_path || !rel_path[0] || rel_path[0] == '/') return false;
    if (strchr(rel_path, '\\')) return false;
    const char *p = rel_path;
    while (*p) {
        while (*p == '/') ++p;
        if (!*p) break;
        const char *seg = p;
        while (*p && *p != '/') ++p;
        size_t n = (size_t)(p - seg);
        if (n == 2u && seg[0] == '.' && seg[1] == '.') return false;
    }
    return true;
}

static AsterStatus posix_ensure_parent_dirs(const char *full_path)
{
    size_t len = strlen(full_path);
    char *buf = (char *)malloc(len + 1u);
    if (!buf) return ASTER_NOMEM;
    memcpy(buf, full_path, len + 1u);
    for (size_t i = 1u; i < len; ++i) {
        if (buf[i] == '/') {
            buf[i] = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST) {
                free(buf);
                return ASTER_IO;
            }
            buf[i] = '/';
        }
    }
    free(buf);
    return ASTER_OK;
}

AsterStatus aster_inspector_posix_write_file(void *ctx, const char *root_dir,
                                             const char *rel_path, const void *data, size_t size)
{
    (void)ctx;
    if (!root_dir || !root_dir[0] || !posix_rel_path_safe(rel_path) || (size && !data)) {
        return ASTER_INVALID;
    }
    size_t rlen = strlen(root_dir), plen = strlen(rel_path);
    char *full = (char *)malloc(rlen + plen + 2u);
    char *tmp = (char *)malloc(rlen + plen + 48u);
    if (!full || !tmp) {
        free(full);
        free(tmp);
        return ASTER_NOMEM;
    }
    snprintf(full, rlen + plen + 2u, "%s/%s", root_dir, rel_path);
    snprintf(tmp, rlen + plen + 48u, "%s.aster_hot_%lu.tmp", full, (unsigned long)getpid());

    AsterStatus st = posix_ensure_parent_dirs(full);
    if (st != ASTER_OK) {
        free(full);
        free(tmp);
        return st;
    }
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        free(full);
        free(tmp);
        return ASTER_IO;
    }
    const uint8_t *p = (const uint8_t *)data;
    size_t left = size;
    while (left > 0u) {
        ssize_t n = write(fd, p, left);
        if (n < 0) {
            if (errno == EINTR) continue;
            close(fd);
            (void)unlink(tmp);
            free(full);
            free(tmp);
            return ASTER_IO;
        }
        p += (size_t)n;
        left -= (size_t)n;
    }
    if (close(fd) != 0 || rename(tmp, full) != 0) {
        (void)unlink(tmp);
        free(full);
        free(tmp);
        return ASTER_IO;
    }
    free(full);
    free(tmp);
    return ASTER_OK;
}

AsterStatus aster_inspector_posix_delete_file(void *ctx, const char *root_dir,
                                              const char *rel_path)
{
    (void)ctx;
    if (!root_dir || !root_dir[0] || !posix_rel_path_safe(rel_path)) return ASTER_INVALID;
    size_t rlen = strlen(root_dir), plen = strlen(rel_path);
    char *full = (char *)malloc(rlen + plen + 2u);
    if (!full) return ASTER_NOMEM;
    snprintf(full, rlen + plen + 2u, "%s/%s", root_dir, rel_path);
    int rc = unlink(full);
    int err = errno;
    free(full);
    if (rc == 0) return ASTER_OK;
    return err == ENOENT ? ASTER_NOT_FOUND : ASTER_IO;
}

AsterStatus aster_inspector_posix_open(const char *endpoint,
                                       const AsterInspectorConfig *base_config,
                                       AsterInspectorPosix **out)
{
    if (!endpoint || !endpoint[0] || !base_config || !out) return ASTER_INVALID;
    *out = NULL;
    (void)signal(SIGPIPE, SIG_IGN);
    AsterInspectorPosix *h = calloc(1, sizeof(*h));
    if (!h) return ASTER_NOMEM;
    h->listen_fd = -1;
    for (size_t i = 0; i < POSIX_MAX_CLIENTS; ++i) {
        h->clients[i].rfd = -1;
        h->clients[i].wfd = -1;
    }
    h->host_resize = base_config->transport.resize_target;
    h->host_resize_ctx = base_config->transport.context;

    AsterStatus st = ASTER_INVALID;
    if (strcmp(endpoint, "stdio") == 0 || strcmp(endpoint, "stdio://") == 0) {
        h->mode = MODE_STDIO;
        snprintf(h->bound_addr, sizeof(h->bound_addr), "stdio");
        st = ASTER_OK;
    } else if (strncmp(endpoint, "unix://", 7) == 0) {
        st = open_unix(h, endpoint + 7);
    } else if (strncmp(endpoint, "tcp://", 6) == 0) {
        const char *hp = endpoint + 6;
        const char *colon = strrchr(hp, ':');
        if (!colon || !is_digits(colon + 1)) {
            st = ASTER_INVALID;
        } else {
            char host[128] = {0};
            size_t hlen = (size_t)(colon - hp);
            if (hlen >= sizeof(host)) { st = ASTER_INVALID; }
            else {
                memcpy(host, hp, hlen);
                unsigned long port = strtoul(colon + 1, NULL, 10);
                if (port > 65535ul) st = ASTER_INVALID;
                else st = open_tcp(h, host, (uint16_t)port);
            }
        }
    } else if (is_digits(endpoint)) {
        unsigned long port = strtoul(endpoint, NULL, 10);
        if (port <= 65535ul) st = open_tcp(h, "127.0.0.1", (uint16_t)port);
    }

    if (st != ASTER_OK) {
        free(h);
        return st;
    }

    AsterInspectorConfig cfg = *base_config;
    cfg.transport.context = h;
    cfg.transport.send_message = transport_send;
    cfg.transport.resize_target = transport_resize;
    cfg.transport.list_files = aster_inspector_posix_list_files;
    cfg.transport.write_file = aster_inspector_posix_write_file;
    cfg.transport.delete_file = aster_inspector_posix_delete_file;

    st = aster_inspector_create(&cfg, &h->core);
    if (st != ASTER_OK) {
        aster_inspector_posix_close(h);
        return st;
    }

    if (h->mode == MODE_STDIO) {
        set_nonblock(STDIN_FILENO);
        h->clients[0] = (PosixClient){
            .active = true,
            .id = ++h->next_client_id,
            .rfd = STDIN_FILENO,
            .wfd = STDOUT_FILENO,
            .is_socket = false,
            .proto = PROTO_NDJSON
        };
        aster_inspector_client_connected(h->core, h->clients[0].id);
    }

    *out = h;
    return ASTER_OK;
}

void aster_inspector_posix_close(AsterInspectorPosix *h)
{
    if (!h) return;
    for (size_t i = 0; i < POSIX_MAX_CLIENTS; ++i) {
        if (h->clients[i].active) {
            (void)flush_tx(&h->clients[i]);
            close_client(h, &h->clients[i]);
        }
    }
    if (h->listen_fd >= 0) close(h->listen_fd);
    if (h->unix_path[0]) (void)unlink(h->unix_path);
    aster_inspector_destroy(h->core);
    free(h);
}

AsterInspector *aster_inspector_posix_core(AsterInspectorPosix *h)
{
    return h ? h->core : NULL;
}

const char *aster_inspector_posix_address(const AsterInspectorPosix *h)
{
    return h ? h->bound_addr : "";
}

bool aster_inspector_posix_is_stdio(const AsterInspectorPosix *h)
{
    return h && h->mode == MODE_STDIO;
}

AsterStatus aster_inspector_posix_poll(AsterInspectorPosix *h, int timeout_ms, bool *quit)
{
    if (!h) return ASTER_INVALID;
    struct pollfd fds[1 + POSIX_MAX_CLIENTS];
    int map[1 + POSIX_MAX_CLIENTS];
    nfds_t nfds = 0;

    if (h->listen_fd >= 0) {
        fds[nfds] = (struct pollfd){ .fd = h->listen_fd, .events = POLLIN };
        map[nfds] = -1;
        ++nfds;
    }
    for (int i = 0; i < POSIX_MAX_CLIENTS; ++i) {
        PosixClient *cl = &h->clients[i];
        if (!cl->active) continue;
        short ev = POLLIN;
        if (cl->tx_off < cl->tx_len && cl->is_socket) ev |= POLLOUT;
        fds[nfds] = (struct pollfd){ .fd = cl->rfd, .events = ev };
        map[nfds] = i;
        ++nfds;
    }

    int ready = nfds ? poll(fds, nfds, timeout_ms) : 0;
    if (ready < 0 && errno != EINTR) return ASTER_IO;

    unsigned budget = 16u;
    if (ready > 0) {
        for (nfds_t k = 0; k < nfds; ++k) {
            short rev = fds[k].revents;
            if (!rev) continue;
            if (map[k] < 0) {
                if (rev & POLLIN) accept_client(h);
                continue;
            }
            PosixClient *cl = &h->clients[map[k]];
            if (!cl->active) continue;
            if (rev & POLLOUT) {
                if (!flush_tx(cl)) { close_client(h, cl); continue; }
                if (cl->close_after_tx && cl->tx_off == cl->tx_len) {
                    close_client(h, cl);
                    continue;
                }
            }
            if (rev & (POLLIN | POLLHUP | POLLERR)) {
                uint8_t tmp[4096];
                for (unsigned r = 0; r < 16u && cl->active; ++r) {
                    ssize_t n = read(cl->rfd, tmp, sizeof(tmp));
                    if (n > 0) {
                        if (cl->rx_len + (size_t)n > POSIX_MAX_RX) {
                            close_client(h, cl);
                            break;
                        }
                        if (cl->rx_len + (size_t)n > cl->rx_cap) {
                            size_t ncap = cl->rx_cap ? cl->rx_cap * 2u : 4096u;
                            while (ncap < cl->rx_len + (size_t)n) ncap *= 2u;
                            uint8_t *p = realloc(cl->rx, ncap);
                            if (!p) { close_client(h, cl); break; }
                            cl->rx = p;
                            cl->rx_cap = ncap;
                        }
                        memcpy(cl->rx + cl->rx_len, tmp, (size_t)n);
                        cl->rx_len += (size_t)n;
                    } else if (n == 0) {
                        /* Drain any buffered line before closing */
                        process_client_rx(h, cl, &budget);
                        if (h->mode == MODE_STDIO) h->stdio_eof = true;
                        close_client(h, cl);
                        break;
                    } else {
                        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) break;
                        close_client(h, cl);
                        break;
                    }
                }
                if (cl->active) {
                    process_client_rx(h, cl, &budget);
                    if (cl->active && cl->close_after_tx && cl->tx_off == cl->tx_len) {
                        close_client(h, cl);
                    }
                }
            }
        }
    }

    /* Drain any buffered messages left over from a previous turn */
    for (int i = 0; i < POSIX_MAX_CLIENTS && budget > 0; ++i) {
        if (h->clients[i].active && h->clients[i].rx_len > 0) {
            process_client_rx(h, &h->clients[i], &budget);
        }
    }

    if (quit && (h->stdio_eof || aster_inspector_quit_requested(h->core))) {
        *quit = true;
    }
    return ASTER_OK;
}
