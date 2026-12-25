# Network, TLS & Storage Providers C11 API

English | [简体中文](../../zh-CN/api/embedded/network-storage-providers.md)

Headers: `include/aster/net.h`, `websocket.h`, `storage.h`, `indexed_db.h`

Aster never calls `socket()`, `getaddrinfo()`, or OS certificate stores directly. The host plugs in a nonblocking TCP/DNS transport, an explicit CA bundle for TLS, and optional durable storage backends.

## 1. Nonblocking Network Transport (`net.h`)

All hooks run nonblocking on Aster's owner thread. Return `ASTER_BUSY` when an operation would block, and `ASTER_EOF` on orderly peer shutdown.

| Hook | Responsibility |
| --- | --- |
| `start(ctx, aster, host, port, &conn)` | Initiate asynchronous DNS lookup + TCP connect. |
| `poll(ctx, conn)` | Advance pending DNS/connect; return `ASTER_OK` once connected, `ASTER_BUSY` while connecting. |
| `read(ctx, conn, buf, cap, &received)` | Nonblocking read; report `*received > 0` on `ASTER_OK`, `ASTER_BUSY` on `EAGAIN`, `ASTER_EOF` on close. |
| `write(ctx, conn, buf, len, &sent)` | Nonblocking write; report `*sent > 0` on `ASTER_OK`, `ASTER_BUSY` on `EAGAIN`. |
| `close(ctx, conn)` / `destroy(ctx)` | Close socket handle / free transport context (context transfers only if `aster_network_configure` returns `ASTER_OK`). |

### Installing Transport & TLS Trust Roots
```c
#include <aster/net.h>

AsterNetLimits limits;
aster_net_limits_init(&limits);
limits.response_bytes = 2u * 1024u * 1024u;

aster_network_configure(aster, &my_tcp_transport, &limits);
aster_http_set_idle_timeout(aster, 15000000000ull); /* Optional keep-alive reuse (15 s) */

/* Required for HTTPS/WSS: explicit CA bundle + platform.random_bytes + platform.wall_time_ms */
AsterTlsConfig tls = {
    .ca_data = trusted_ca_pem,
    .ca_length = trusted_ca_pem_len,
    .format = ASTER_TLS_CA_PEM,
};
aster_tls_configure(aster, &tls);
```

- **HTTP disk caching**: Set `AsterConfig.network_cache_directory` before `aster_create()`. Inspect hit rates via `aster_network_stats()` and `aster_network_validated_cache_hits()`.
- **POSIX Reference Transport (`platform/posix/net.h`)**: Supports built-in wire DNS profiles with failover via `AsterPosixDnsProfile` (`ASTER_POSIX_DNS_DEFAULT`, `SYSTEM`, `GLOBAL`, `APAC`; compile default `-DASTER_DNS_PROFILE=SYSTEM|GLOBAL|APAC`), HTTP CONNECT proxy (`connect_proxy` + `proxy_bypass_loopback`), and automatic system CA bundle + `HTTPS_PROXY`/`HTTP_PROXY` loading in interactive desktop host mode.
- **Feature checks**: `aster_network_compiled()`, `aster_http_compiled()`, `aster_websocket_compiled()`, `aster_tls_compiled()`, `aster_rtc_compiled()`.
- **Nonblocking UDP & Custom WebSocket Headers (`net.h`, `websocket.h`)**: Register an `AsterUdpTransport` via `aster_udp_configure()` (reference POSIX implementation in `platform/posix/udp.c`) for built-in WebRTC ICE/DTLS/SRTP/SCTP traffic. `AsterWebSocketConfig` supports optional custom handshake headers (`headers`, `header_count`, e.g. `Authorization`), and the WebSocket pump drains up to 16 buffered chunks per tick for low-latency realtime audio.
- **Modular WebRTC Provider (`rtc.h`)**: When `ASTER_RTC_ENABLE=ON`, hosts can either rely on the optional built-in portable C11 WebRTC engine (compiled automatically when `NET_ENABLE=ON && TLS_ENABLE=ON`, with `libopus 1.5.2` when `ASTER_RTC_OPUS_ENABLE=ON`) or register an external `AsterRtcEngine` via `aster_rtc_register_engine()`.

## 2. Durable Web Storage (`storage.h`)

Pass `AsterScriptConfig.local_storage` to persist `localStorage` across reboots (otherwise Aster keeps a private in-memory store):

- Implement a single callback `perform(ctx, req, emit, result, &count)` handling `LENGTH`, `KEY`, `GET`, `SET`, `REMOVE`, `CLEAR`, and `KEYS`.
- Strings are length-delimited and may contain embedded NULs or lone surrogates; writes must enforce `req->quota_bytes` atomically.
- Share storage across auxiliary top-level contexts with `aster_script_share_local_storage(child, parent)` and `aster_script_copy_session_storage(child, parent)`.

## 3. IndexedDB Provider (`indexed_db.h`)

When built with `-DASTER_INDEXED_DB=ON`, supply `AsterScriptConfig.open_indexed_db` (lazily opened and shared across related windows). Reference POSIX implementations live under `platform/posix/`.
