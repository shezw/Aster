/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_POSIX_NET_H
#define ASTER_POSIX_NET_H
#include "aster/net.h"
/* A numeric dns_server selects the bounded wire resolver on all hosts.
 * By default macOS uses asynchronous system DNS and Linux uses resolv.conf.
 * Explicit timeout/attempt limits also bound the macOS system lookup. */
typedef struct {const char *dns_server;uint16_t dns_port;uint64_t dns_timeout_ns;unsigned dns_attempts;
    const char *connect_proxy; /* Optional HTTP CONNECT endpoint for this instance. */
    bool proxy_bypass_loopback; /* Skip connect_proxy for localhost / 127.0.0.1 / ::1. */
} AsterPosixNetOptions;
AsterStatus aster_posix_network_install(Aster *,const AsterNetLimits *,const AsterPosixNetOptions *);
/* Bytes currently charged to the instance for reusable positive DNS answers,
 * including allocation headers. Excludes the macOS system resolver cache. */
size_t aster_posix_dns_cache_bytes(const Aster *);
#endif
