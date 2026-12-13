/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_POSIX_NET_INTERNAL_H
#define ASTER_POSIX_NET_INTERNAL_H
#include "net.h"
#include <sys/socket.h>
#include <netinet/in.h>
typedef struct {
    int family;
    unsigned char bytes[16];
#ifdef __APPLE__
    uint32_t scope;
#endif
} PosixAddress;
#ifdef __APPLE__
typedef struct DarwinResolver DarwinResolver;
#endif
typedef struct PosixDnsEntry PosixDnsEntry;
typedef struct {
    Aster *owner;
    PosixDnsEntry *cache;
    char *proxy_host;uint16_t proxy_port;
    bool proxy_bypass_loopback;
    struct sqlite3 *file_cache;
    PosixAddress resolvers[8];
    size_t resolver_count;
    size_t preferred_resolver;
    uint16_t resolver_port;
    uint64_t timeout;
    unsigned attempts;
#ifdef __APPLE__
    bool system_dns;
    uint64_t system_dns_budget;
#endif
} PosixNetwork;
typedef struct DnsRequest DnsRequest;
typedef struct PosixTunnel PosixTunnel;
typedef struct {
    Aster *owner;PosixNetwork *network;int fd;unsigned phase;
    uint16_t port;PosixAddress addresses[8];size_t count,next_address;
    int connecting[8];size_t connecting_count;uint64_t last_attempt_ns;
    DnsRequest *dns;
    PosixTunnel *tunnel;
#ifdef __APPLE__
    DarwinResolver *darwin;
#endif
    char *dns_name;
    unsigned query_type;
} PosixConnection;
AsterStatus posix_proxy_configure(PosixNetwork *,const char *);
AsterStatus posix_tunnel_start(PosixConnection *,const char *,uint16_t);
AsterStatus posix_tunnel_poll(PosixConnection *);
AsterStatus posix_tunnel_read(PosixConnection *,void *,size_t,size_t *);
enum {POSIX_DNS,POSIX_CONNECT,POSIX_READY};
AsterStatus posix_socket_connect(PosixConnection *,const PosixAddress *,uint16_t,int type);
AsterStatus posix_socket_connected(PosixConnection *);
AsterStatus posix_socket_read(PosixConnection *,void *,size_t,size_t *);
AsterStatus posix_socket_write(PosixConnection *,const void *,size_t,size_t *);
void posix_socket_close(PosixConnection *);
AsterStatus posix_connect_next(PosixConnection *);
AsterStatus posix_connect_poll(PosixConnection *);
void posix_connect_cancel(PosixConnection *);
bool posix_dns_cached(PosixConnection *);
void posix_dns_remember(PosixConnection *,uint64_t expires);
size_t posix_dns_retained(const PosixNetwork *);
void posix_dns_cache_clear(PosixNetwork *);
AsterStatus posix_dns_start(PosixConnection *,const char *);
AsterStatus posix_dns_poll(PosixConnection *);
void posix_dns_close(PosixConnection *);
AsterStatus posix_dns_fallback(PosixConnection *);
#ifdef __APPLE__
AsterStatus posix_darwin_start(PosixConnection *,const char *);
AsterStatus posix_darwin_poll(PosixConnection *);
void posix_darwin_close(PosixConnection *);
#endif
#ifdef ASTER_POSIX_HTTP_CACHE
void posix_http_cache_install(PosixNetwork *);
void posix_http_cache_close(PosixNetwork *);
#endif
bool posix_address(const char *,PosixAddress *);
#endif
