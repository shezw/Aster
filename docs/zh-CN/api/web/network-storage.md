# 网络与存储速查

[English](../../../api/web/network-storage.md) | 简体中文

网络接口需要开启 `-DNET_ENABLE=ON` 并由宿主安装 `AsterNetTransport`。HTTPS/WSS 需开启 `-DTLS_ENABLE=ON` 并配置显式 CA 证书；WebSocket 需开启 `-DWEBSOCKET_ENABLE=ON`。

## 已支持 Web 接口

| 分类 | 已支持接口 | 约束与行为 |
| --- | --- | --- |
| **Fetch 与 HTTP** | `fetch(input, init)`、`Request`、`Response`、`Headers`、`AbortController` / `AbortSignal`、`FormData`、`XMLHttpRequest`、`Referer` / `referrerpolicy`、`img crossorigin` | 受 `AsterNetLimits` 严格约束（并发槽位、单主机 HTTP/1.1 连接上限、头大小、响应体上限、超时）。支持 `gzip`/`deflate` 及可选 `br`（`ASTER_HTTP_BROTLI=ON`）、CORS、Cookie 与符合 RFC 9111 的 HTTP 磁盘缓存（`304` 校验、`Pragma`、`Vary`）。 |
| **Streams** | `ReadableStream`、`WritableStream`、`TransformStream`、Reader/Writer、队列策略、`new Response(readableStream)` | 与 `fetch` 流式响应体无缝衔接。 |
| **WebSocket** | `new WebSocket(url, protocols)`（`ws://` 与 `wss://`）、文本与二进制帧（`ArrayBuffer`/`Blob`）、`close()`、`bufferedAmount` | 复用 TLS 与传输层；即使关闭 `HTTP_ENABLE=OFF` 也可独立编译。 |
| **URL、Blob 与模块** | `URL`、`URLSearchParams`（WHATWG + IDNA）、`URL.createObjectURL()` / `URL.revokeObjectURL()`（`blob:` URL）、`<base href>`、`data:` CSS/字体、ES2025 JSON 模块（`with { type: 'json' }`）、`location`、`history.pushState`/`replaceState`/`go`、`navigator.userAgent` | `blob:` URL 可用于脚本、ES 模块与 `fetch`；`navigator.userAgent` 与 HTTP 请求头共享宿主配置的 `AsterPlatformIdentity` 或 `user_agent_override`。 |
| **Web Crypto（受限子集）** | `crypto.getRandomValues()`、`crypto.randomUUID()`、`crypto.subtle.digest()`（`SHA-256`、`SHA-384`、`SHA-512`） | `crypto.randomUUID()` 需安全上下文（`isSecureContext`）与 `platform.random_bytes`。`crypto.subtle.digest()` 还需 `-DNET_ENABLE=ON -DTLS_ENABLE=ON`。**不支持** `SHA-1`、密钥生成/导入/导出、加解密与签名。 |
| **Web Storage** | `localStorage`、`sessionStorage`、`StorageEvent` | 按源配额隔离；宿主可通过 `AsterStorageProvider` 接入持久化存储（否则使用实例私有内存存储）。 |
| **IndexedDB** | `indexedDB.open()`、ObjectStore、索引、事务、游标、键范围、`structuredClone` | 由 `-DASTER_INDEXED_DB=ON` 与宿主 `open_indexed_db` Provider 提供持久化支持。 |
| **本地资源** | 挂载目录或 `.astp` 内的相对 `fetch('./config.json')`、ES Module `import`、`<img>`、`@font-face` | 受 `AsterPolicy.local_files` 与 `AsterPolicy.remote_to_local` 控制（可用 `--deny-remote-local` 禁止远端页面读取本地资源）。 |

## 代码示例

### 带超时取消的 `fetch` 请求
```js
const ac = new AbortController();
const timer = setTimeout(() => ac.abort(), 3000);

try {
  const res = await fetch('https://api.example.com/telemetry', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ temp: 24.5 }),
    signal: ac.signal,
  });
  if (!res.ok) throw new Error(`HTTP ${res.status}`);
  const data = await res.json();
  console.log(data);
} finally {
  clearTimeout(timer);
}
```

### WebSocket 实时通道
```js
const ws = new WebSocket('wss://device.local/stream');
ws.binaryType = 'arraybuffer';
ws.addEventListener('open', () => ws.send(JSON.stringify({ subscribe: 'sensors' })));
ws.addEventListener('message', e => console.log('rx:', e.data));
ws.addEventListener('close', e => console.log('closed:', e.code, e.reason));
```

### 持久化配置（`localStorage` 与 `IndexedDB`）
```js
// 轻量键值存储
localStorage.setItem('theme', 'dark');

// 结构化 IndexedDB 记录
const req = indexedDB.open('device-log', 1);
req.onupgradeneeded = () => req.result.createObjectStore('events', { keyPath: 'id', autoIncrement: true });
req.onsuccess = () => {
  const tx = req.result.transaction('events', 'readwrite');
  tx.objectStore('events').add({ ts: Date.now(), level: 'info', msg: 'boot' });
};
```
