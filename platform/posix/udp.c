/*
 * Aster | A S T E R
 * POSIX Non-Blocking UDP Transport (for Built-in Portable WebRTC Engine) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#define _POSIX_C_SOURCE 200809L
#include "net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct {
    int fd;
} PosixUdpSock;

static void detect_local_ipv4(uint8_t out_ip[4])
{
    out_ip[0] = 127; out_ip[1] = 0; out_ip[2] = 0; out_ip[3] = 1;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return;
    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    inet_pton(AF_INET, "223.5.5.5", &dst.sin_addr);
    if (connect(s, (struct sockaddr *)&dst, sizeof(dst)) == 0) {
        struct sockaddr_in local;
        socklen_t len = sizeof(local);
        if (getsockname(s, (struct sockaddr *)&local, &len) == 0 && local.sin_addr.s_addr != 0) {
            memcpy(out_ip, &local.sin_addr.s_addr, 4u);
        }
    }
    close(s);
}

static AsterStatus posix_udp_open(void *ctx, Aster *owner, uint16_t local_port,
                                  void **out_sock, AsterUdpAddr *out_local_addr)
{
    (void)ctx; (void)owner;
    if (!out_sock) return ASTER_INVALID;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return ASTER_IO;

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        close(fd);
        return ASTER_IO;
    }

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    sa.sin_port = htons(local_port);
    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        close(fd);
        return ASTER_IO;
    }

    socklen_t slen = sizeof(sa);
    if (getsockname(fd, (struct sockaddr *)&sa, &slen) < 0) {
        close(fd);
        return ASTER_IO;
    }

    PosixUdpSock *u = (PosixUdpSock *)malloc(sizeof(*u));
    if (!u) {
        close(fd);
        return ASTER_NOMEM;
    }
    u->fd = fd;
    *out_sock = u;
    if (out_local_addr) {
        memset(out_local_addr, 0, sizeof(*out_local_addr));
        out_local_addr->family = 4u;
        out_local_addr->port = ntohs(sa.sin_port);
        detect_local_ipv4(out_local_addr->ip);
    }
    return ASTER_OK;
}

static AsterStatus posix_udp_recvfrom(void *ctx, void *sock, void *buf, size_t cap,
                                      size_t *out_len, AsterUdpAddr *out_from)
{
    (void)ctx;
    PosixUdpSock *u = (PosixUdpSock *)sock;
    if (!u || u->fd < 0 || !buf || !cap) return ASTER_INVALID;
    struct sockaddr_in from;
    socklen_t flen = sizeof(from);
    ssize_t n = recvfrom(u->fd, buf, cap, 0, (struct sockaddr *)&from, &flen);
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return ASTER_BUSY;
        return ASTER_IO;
    }
    if (out_len) *out_len = (size_t)n;
    if (out_from) {
        memset(out_from, 0, sizeof(*out_from));
        out_from->family = 4u;
        memcpy(out_from->ip, &from.sin_addr.s_addr, 4u);
        out_from->port = ntohs(from.sin_port);
    }
    return ASTER_OK;
}

static AsterStatus posix_udp_sendto(void *ctx, void *sock, const void *buf, size_t len,
                                    const AsterUdpAddr *to)
{
    (void)ctx;
    PosixUdpSock *u = (PosixUdpSock *)sock;
    if (!u || u->fd < 0 || !buf || !to || to->family != 4u) return ASTER_INVALID;
    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    memcpy(&dst.sin_addr.s_addr, to->ip, 4u);
    dst.sin_port = htons(to->port);
    ssize_t n = sendto(u->fd, buf, len, 0, (const struct sockaddr *)&dst, sizeof(dst));
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return ASTER_BUSY;
        return ASTER_IO;
    }
    return ASTER_OK;
}

static AsterStatus posix_udp_resolve(void *ctx, const char *host, uint16_t port,
                                     AsterUdpAddr *out_addr)
{
    (void)ctx;
    if (!host || !*host || !out_addr) return ASTER_INVALID;
    struct in_addr ip4;
    if (inet_pton(AF_INET, host, &ip4) == 1) {
        memset(out_addr, 0, sizeof(*out_addr));
        out_addr->family = 4u;
        memcpy(out_addr->ip, &ip4.s_addr, 4u);
        out_addr->port = port;
        return ASTER_OK;
    }
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) return ASTER_IO;
    struct sockaddr_in *sin = (struct sockaddr_in *)(void *)res->ai_addr;
    memset(out_addr, 0, sizeof(*out_addr));
    out_addr->family = 4u;
    memcpy(out_addr->ip, &sin->sin_addr.s_addr, 4u);
    out_addr->port = port;
    freeaddrinfo(res);
    return ASTER_OK;
}

static void posix_udp_close(void *ctx, void *sock)
{
    (void)ctx;
    PosixUdpSock *u = (PosixUdpSock *)sock;
    if (!u) return;
    if (u->fd >= 0) close(u->fd);
    free(u);
}

AsterStatus aster_posix_udp_install(Aster *owner)
{
    AsterUdpTransport t = {
        .context = NULL,
        .open = posix_udp_open,
        .recvfrom = posix_udp_recvfrom,
        .sendto = posix_udp_sendto,
        .resolve = posix_udp_resolve,
        .close = posix_udp_close,
        .destroy = NULL
    };
    return aster_udp_configure(owner, &t);
}
