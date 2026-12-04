# Network & Storage Quick Reference

English | [简体中文](../../zh-CN/api/web/network-storage.md)

Network APIs require `-DNET_ENABLE=ON` plus a host-installed `AsterNetTransport`. HTTPS/WSS require `-DTLS_ENABLE=ON` and an explicit CA bundle; WebSocket requires `-DWEBSOCKET_ENABLE=ON`.

## Supported Web APIs

| Domain | Supported Interfaces | Constraints & Behavior |
| --- | --- | --- |
| **Fetch & HTTP** | `fetch(input, init)`, `Request`, `Response`, `Headers`, `AbortController` / `AbortSignal`, `FormData`, `XMLHttpRequest` | Bounded by `AsterNetLimits` (request slots, header bytes, response body limit, timeout). Supports `gzip`/`deflate`/`br` decompression, CORS, cookies, and HTTP disk cache with `304` revalidation. |
| **Streams** | `ReadableStream`, `WritableStream`, `TransformStream`, readers/writers, queuing strategies, `new Response(readableStream)` | Works seamlessly with `fetch` streaming response bodies. |
| **WebSocket** | `new WebSocket(url, protocols)` (`ws://` and `wss://`), text & binary (`ArrayBuffer`/`Blob`) frames, `close()`, `bufferedAmount` | Shares TLS & transport stack; independently compilable even with `HTTP_ENABLE=OFF`. |
| **URL & Navigation** | `URL`, `URLSearchParams` (WHATWG + IDNA), `location`, `history.pushState`/`replaceState`/`go`, `navigator.userAgent` | `navigator.userAgent` and HTTP `User-Agent` share the host-configured `AsterPlatformIdentity`. |
| **Web Storage** | `localStorage`, `sessionStorage`, `StorageEvent` | Per-origin quota; host can plug in durable storage via `AsterStorageProvider` (otherwise private in-memory store). |
| **IndexedDB** | `indexedDB.open()`, object stores, indexes, transactions, cursors, key ranges, `structuredClone` | Enabled by `-DASTER_INDEXED_DB=ON` with host `open_indexed_db` provider. |
| **Local Resources** | Relative `fetch('./config.json')`, ES Module `import`, `<img>`, `@font-face` inside mounted dir / `.astp` | Controlled by `AsterPolicy.local_files` and `AsterPolicy.remote_to_local` (remote pages can be blocked from touching local assets via `--deny-remote-local`). |

## Examples

### Fetch with Timeout / Cancellation & Streaming Read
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

### WebSocket Telemetry Channel
```js
const ws = new WebSocket('wss://device.local/stream');
ws.binaryType = 'arraybuffer';
ws.addEventListener('open', () => ws.send(JSON.stringify({ subscribe: 'sensors' })));
ws.addEventListener('message', e => console.log('rx:', e.data));
ws.addEventListener('close', e => console.log('closed:', e.code, e.reason));
```

### Durable Settings (`localStorage` & `IndexedDB`)
```js
// Lightweight key/value
localStorage.setItem('theme', 'dark');

// Structured IndexedDB record
const req = indexedDB.open('device-log', 1);
req.onupgradeneeded = () => req.result.createObjectStore('events', { keyPath: 'id', autoIncrement: true });
req.onsuccess = () => {
  const tx = req.result.transaction('events', 'readwrite');
  tx.objectStore('events').add({ ts: Date.now(), level: 'info', msg: 'boot' });
};
```
