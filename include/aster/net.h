/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_NET_H
#define ASTER_NET_H
#include "aster.h"
#ifdef __cplusplus
extern "C" {
#endif
/* All hooks are nonblocking, owner-thread calls. start accepts a hostname;
 * poll covers asynchronous name resolution and TCP connection establishment.
 * BUSY means try again, EOF means orderly receive shutdown. Successful I/O
 * must report a positive byte count. No POSIX/RTOS type crosses this boundary. */
typedef struct {
    void *context;
    AsterStatus (*start)(void *,Aster *,const char *host,uint16_t port,void **connection);
    AsterStatus (*poll)(void *,void *connection);
    AsterStatus (*read)(void *,void *connection,void *,size_t,size_t *received);
    AsterStatus (*write)(void *,void *connection,const void *,size_t,size_t *sent);
    void (*close)(void *,void *connection);
    void (*destroy)(void *); /* Context transfers only on successful configure. */
} AsterNetTransport;
typedef struct {
    size_t requests,header_bytes,header_count,request_bytes,response_bytes;
    uint64_t timeout_ns,poll_interval_ns;
} AsterNetLimits;
typedef struct {const char *name,*value;} AsterHttpHeader;
typedef enum {ASTER_HTTP_GET,ASTER_HTTP_POST,ASTER_HTTP_HEAD} AsterHttpMethod;
typedef struct {
    const char *url;
    AsterHttpMethod method;
    const AsterHttpHeader *headers;size_t header_count;
    const void *body;size_t body_length;
    size_t response_limit; /* Zero uses the configured response limit. */
    uint64_t timeout_ns; /* Zero uses the configured timeout. */
} AsterHttpRequest;
typedef enum {ASTER_TLS_ERROR_NONE,ASTER_TLS_ERROR_CERTIFICATE,ASTER_TLS_ERROR_PROTOCOL,
    ASTER_TLS_ERROR_ENTROPY,ASTER_TLS_ERROR_CLOCK,ASTER_TLS_ERROR_TRANSPORT} AsterTlsError;
typedef struct {
    uint64_t request_id;
    AsterStatus status;
    AsterTlsError tls_error;
    unsigned http_status;
    const char *url,*status_text;
    const AsterHttpHeader *headers;size_t header_count;
    const void *body;size_t body_length;
} AsterHttpResult;
/* Result and payload are borrowed during the callback. All input is copied
 * before start returns. No callback runs synchronously from start/cancel. */
typedef void (*AsterHttpCompletion)(Aster *,const AsterHttpResult *,void *);
typedef enum {ASTER_TLS_CA_DER,ASTER_TLS_CA_PEM} AsterTlsCAFormat;
typedef struct {const void *ca_data;size_t ca_length;AsterTlsCAFormat format;} AsterTlsConfig;
/* Configure after the transport, before requests. CA bytes are parsed/copied;
 * caller may release input after return. Replacement is transactional. No OS
 * trust store is loaded. Random bytes and a valid wall clock are required. */
AsterStatus aster_tls_configure(Aster *,const AsterTlsConfig *);
typedef struct {
    size_t requests,connections;
    uint64_t received_bytes,sent_bytes;
    uint64_t file_cache_hits,file_cache_body_bytes; /* Completed hits, decoded bytes. */
} AsterNetStats;
void aster_net_limits_init(AsterNetLimits *);
AsterStatus aster_network_configure(Aster *,const AsterNetTransport *,const AsterNetLimits *);
/* BUSY means request slots are temporarily occupied; no request is accepted.
 * LIMIT denotes a hard ID/body/header/response-size limit. */
AsterStatus aster_http_start(Aster *,const AsterHttpRequest *,AsterHttpCompletion,void *,uint64_t *id);
bool aster_http_cancel(Aster *,uint64_t id);
/* Configure while the HTTP transport is idle. Zero (default) closes each
 * connection. A positive duration allows bounded same-origin GET/HEAD reuse. */
AsterStatus aster_http_set_idle_timeout(Aster *,uint64_t duration_ns);
AsterNetStats aster_network_stats(const Aster *);
/* Subset of file_cache_hits confirmed by a network 304. */
uint64_t aster_network_validated_cache_hits(const Aster *);
typedef struct {
    uint8_t  ip[16];     /* IPv4 in ip[0..3] when family==4; IPv6 in ip[0..15] when family==6. */
    uint8_t  family;     /* 4 = IPv4, 6 = IPv6 */
    uint8_t  reserved;
    uint16_t port;       /* Host byte order */
} AsterUdpAddr;

/* Portable non-blocking UDP socket abstraction (for built-in WebRTC ICE/DTLS/SRTP/SCTP).
 * No POSIX/lwIP type crosses this boundary. */
typedef struct {
    void *context;
    AsterStatus (*open)(void *ctx, Aster *owner, uint16_t local_port,
                        void **out_sock, AsterUdpAddr *out_local_addr);
    AsterStatus (*recvfrom)(void *ctx, void *sock, void *buf, size_t cap,
                            size_t *out_len, AsterUdpAddr *out_from);
    AsterStatus (*sendto)(void *ctx, void *sock, const void *buf, size_t len,
                          const AsterUdpAddr *to);
    AsterStatus (*resolve)(void *ctx, const char *host, uint16_t port, AsterUdpAddr *out_addr);
    void (*close)(void *ctx, void *sock);
    void (*destroy)(void *ctx);
} AsterUdpTransport;

AsterStatus aster_udp_configure(Aster *owner, const AsterUdpTransport *transport);
const AsterUdpTransport *aster_udp_get(const Aster *owner);

bool aster_http_compiled(void);
bool aster_websocket_compiled(void);
bool aster_tls_compiled(void);
#ifdef __cplusplus
}
#endif
#endif
