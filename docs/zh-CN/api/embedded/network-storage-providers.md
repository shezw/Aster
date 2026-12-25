# 网络、TLS 与存储 Provider C11 API

[English](../../../api/embedded/network-storage-providers.md) | 简体中文

头文件：`include/aster/net.h`、`websocket.h`、`storage.h`、`indexed_db.h`

Aster 核心不直接调用 `socket()`、`getaddrinfo()` 或系统根证书库，而是由宿主注入非阻塞 TCP/DNS 传输、显式 TLS 受信根证书以及可选的持久化存储后端。

## 1. 非阻塞网络传输（`net.h`）

全部钩子在 Aster 所属线程非阻塞调用。会阻塞时返回 `ASTER_BUSY`，对端正常关闭返回 `ASTER_EOF`。

| 钩子 | 职责 |
| --- | --- |
| `start(ctx, aster, host, port, &conn)` | 启动异步 DNS 解析与 TCP 建连。 |
| `poll(ctx, conn)` | 推进解析/建连；连通返回 `ASTER_OK`，进行中返回 `ASTER_BUSY`。 |
| `read(ctx, conn, buf, cap, &received)` | 非阻塞读；`ASTER_OK` 时 `*received > 0`，`EAGAIN` 返回 `ASTER_BUSY`，关闭返回 `ASTER_EOF`。 |
| `write(ctx, conn, buf, len, &sent)` | 非阻塞写；`ASTER_OK` 时 `*sent > 0`，`EAGAIN` 返回 `ASTER_BUSY`。 |
| `close(ctx, conn)` / `destroy(ctx)` | 关闭连接 / 释放传输上下文（仅 `aster_network_configure` 成功时转移所有权）。 |

### 安装传输层与 TLS 受信根
```c
#include <aster/net.h>

AsterNetLimits limits;
aster_net_limits_init(&limits);
limits.response_bytes = 2u * 1024u * 1024u;

aster_network_configure(aster, &my_tcp_transport, &limits);
aster_http_set_idle_timeout(aster, 15000000000ull); /* 可选长连接复用（15 秒） */

/* HTTPS/WSS 必需：显式 CA + platform.random_bytes + platform.wall_time_ms */
AsterTlsConfig tls = {
    .ca_data = trusted_ca_pem,
    .ca_length = trusted_ca_pem_len,
    .format = ASTER_TLS_CA_PEM,
};
aster_tls_configure(aster, &tls);
```

- **HTTP 磁盘缓存**：在 `aster_create()` 前设置 `AsterConfig.network_cache_directory`，通过 `aster_network_stats()` 与 `aster_network_validated_cache_hits()` 查看命中情况。
- **POSIX 参考传输层（`platform/posix/net.h`）**：支持带故障切换的内建 DNS Profile（`AsterPosixDnsProfile`：`ASTER_POSIX_DNS_DEFAULT`/`SYSTEM`/`GLOBAL`/`APAC`，编译默认值 `-DASTER_DNS_PROFILE=SYSTEM|GLOBAL|APAC`）、HTTP CONNECT 代理（`connect_proxy` 与 `proxy_bypass_loopback`），并在交互式桌面宿主模式下自动加载系统 CA 根证书并继承 `HTTPS_PROXY`/`HTTP_PROXY`（默认绕过回环）。
- **编译期检测**：`aster_network_compiled()`、`aster_http_compiled()`、`aster_websocket_compiled()`、`aster_tls_compiled()`、`aster_rtc_compiled()`。
- **非阻塞 UDP 与 WebSocket 自定义握手头（`net.h`、`websocket.h`）**：通过 `aster_udp_configure()` 注册 `AsterUdpTransport`（POSIX 参考实现位于 `platform/posix/udp.c`）支撑内置 WebRTC 的 ICE/DTLS/SRTP/SCTP 传输。`AsterWebSocketConfig` 支持可选自定义握手请求头（`headers`、`header_count`，例如 `Authorization`），且接收泵每 tick 最多排空 16 块缓冲帧以适配低延迟实时语音。
- **模块化 WebRTC Provider（`rtc.h`）**：开启 `ASTER_RTC_ENABLE=ON` 时，宿主既可使用随 `NET_ENABLE=ON && TLS_ENABLE=ON` 自动编入的内置可移植 C11 WebRTC 引擎（配合 `ASTER_RTC_OPUS_ENABLE=ON` 的 `libopus 1.5.2`），也可通过 `aster_rtc_register_engine()` 注册外部 `AsterRtcEngine`。

## 2. 持久化 Web Storage（`storage.h`）

通过 `AsterScriptConfig.local_storage` 接入持久化存储（留空则使用实例私有内存存储）：

- 实现单一回调 `perform(ctx, req, emit, result, &count)` 处理 `LENGTH`、`KEY`、`GET`、`SET`、`REMOVE`、`CLEAR` 与 `KEYS`。
- 键值按长度界定，需原样往返内嵌 NUL 与孤立代理项；写入须原子执行并遵守 `req->quota_bytes`。
- 多顶层上下文可通过 `aster_script_share_local_storage(child, parent)` 与 `aster_script_copy_session_storage(child, parent)` 共享/复制存储区。

## 3. IndexedDB Provider（`indexed_db.h`）

开启 `-DASTER_INDEXED_DB=ON` 后，通过 `AsterScriptConfig.open_indexed_db` 提供按需打开的持久化数据库句柄。桌面参考实现位于 `platform/posix/`。
