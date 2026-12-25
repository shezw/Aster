/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_POSIX_NET_H
#define ASTER_POSIX_NET_H
#include "aster/net.h"
typedef enum {
    ASTER_POSIX_DNS_DEFAULT = 0, /* Follows compile-time ASTER_DNS_PROFILE (SYSTEM / GLOBAL / APAC). */
    ASTER_POSIX_DNS_SYSTEM,      /* OS resolver (macOS mDNSResponder / Linux /etc/resolv.conf). */
    ASTER_POSIX_DNS_GLOBAL,      /* Built-in wire DNS: 1.1.1.1, 8.8.8.8, 9.9.9.9, 1.0.0.1, 8.8.4.4. */
    ASTER_POSIX_DNS_APAC         /* Built-in wire DNS: 1.1.1.1, 114.114.114.114, 223.5.5.5, 119.29.29.29, 8.8.8.8, 223.6.6.6. */
} AsterPosixDnsProfile;
/* A numeric dns_server selects the bounded wire resolver on all hosts.
 * By default macOS uses asynchronous system DNS and Linux uses resolv.conf,
 * unless ASTER_DNS_PROFILE or dns_profile selects GLOBAL or APAC built-in DNS. */
typedef struct {const char *dns_server;uint16_t dns_port;uint64_t dns_timeout_ns;unsigned dns_attempts;
    const char *connect_proxy; /* Optional HTTP CONNECT endpoint for this instance. */
    bool proxy_bypass_loopback; /* Skip connect_proxy for localhost / 127.0.0.1 / ::1. */
    AsterPosixDnsProfile dns_profile;
} AsterPosixNetOptions;
AsterStatus aster_posix_network_install(Aster *,const AsterNetLimits *,const AsterPosixNetOptions *);
AsterStatus aster_posix_udp_install(Aster *);
/* Bytes currently charged to the instance for reusable positive DNS answers,
 * including allocation headers. Excludes the macOS system resolver cache. */
size_t aster_posix_dns_cache_bytes(const Aster *);
#endif
