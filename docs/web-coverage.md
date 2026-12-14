# Modern Web Coverage & Benchmarks

English | [简体中文](zh-CN/web-coverage.md)

Aster targets modern HTML5, CSS, DOM, and ES2022+ JavaScript without carrying legacy desktop-browser baggage. The capability matrix below reflects what is **implemented in `src/` today**, alongside clear boundaries on what is still in progress or outside scope.

## Source-Verified Capability Matrix

| Domain | Implemented Today | Known Gaps / Boundaries |
| --- | --- | --- |
| **HTML & DOM** | Incremental UTF-8 HTML5 tokenizer & tree builder, fragments, `<template>`, `<dialog>`, `<details>`, Shadow DOM (`attachShadow`), Custom Elements, manual `<slot>`, Live `Range`, `TreeWalker`, `NodeIterator`, `Attr`/`NamedNodeMap`, `dataset`, `classList`, `MutationObserver`, `ResizeObserver`, `IntersectionObserver`, `PerformanceObserver`, host clipboard read/write contract, optional Expat XML (`DOMParser`/`XMLSerializer`). | No legacy non-UTF-8 encoding sniffing; structured ARIA accessibility-tree export is planned. |
| **CSS & Selectors** | Selectors Level 4 (`:not`, `:is`, `:where`, `:scope`, `nth-*`, `::part`, `::details-content`, `::marker`, `::before`/`::after`), exact `RuleMap` indexing + ancestor Bloom filtering, `@layer`, `@container`, `@media` (including `(pointer)`/`(hover)`), `@supports`, `@font-face`, `@keyframes`, Constructed Stylesheets (`adoptedStyleSheets`), CSS Custom Properties, `calc`/`min`/`max`/`clamp`, OKLab/OKLCH colors, `aspect-ratio`, `box-shadow`, `text-shadow`, foreground & backdrop `filter`, 2D `transform` + CSS Transforms Level 2 `rotate`/`scale`, CSS transitions & **Web Animations API (WAAPI)**, first-paint FOUC suppression. | CSS 3D transforms (`perspective`/`preserve-3d`) are deferred to the 3D phase; vertical `writing-mode` and some exotic shorthand edge cases remain partial. |
| **Layout & Scrolling** | Block, Inline, Atomic Inline, **Flexbox**, **CSS Grid** (`grid-template-areas`, tracks, auto-placement), **CSS Table**, Float/Clear, `relative`/`absolute`/`fixed`/`sticky`, `overflow` scrolling, Scroll Anchoring, smooth scroll Promises (`scrollend`), multi-touch panning, RTL scrollbars. | Pinch-zoom and full momentum physics are left to host/view tuning. |
| **JavaScript & Modules** | Adapted **QuickJS** (ES2022+, Promises, BigInt, RegExp, Proxies, Symbols), classic scripts, local & HTTP(S) ES Module graphs, dynamic `import()`, `importmap`, Subresource Integrity (SRI), microtasks, timers, `rAF`, `structuredClone`, `TextEncoder`/`TextDecoder`, `crypto.getRandomValues`, `PerformanceTiming`/`ServerTiming`. | No Node.js/OS `std` modules; `SubtleCrypto` is planned; Web Workers remain undecided; WebAssembly is unplanned. |
| **Graphics, Canvas & SVG** | Dual CPU backends (**Cairo/Pixman** & **ThorVG**) + optional `acc2d.h` 2D offload + vendor-neutral **`ASTER_GPU` backend** (**Metal / OpenGL ES 3.0 / OpenGL 3.3 / Vulkan 1.1+**: analytical SDF shadows, Gaussian blur/`backdrop-filter`, CSS `mix-blend-mode`, `2048×1024` R8 glyph atlas, YUV420P/NV12 video surfaces, zero-readback present); **Canvas 2D** (paths, `Path2D`, `roundRect`, clip, transforms, linear/radial gradients, patterns, dashes, all 13 Porter-Duff/blend ops incl. zero-Pixman GPU composite, text, `ImageData`, `drawImage`, **`toDataURL()`/`toBlob()`** PNG export); **Inline & External Static SVG** (basic shapes, paths, `use`/`symbol`, gradients, clipping, geometry queries, pointer hit testing). | No `OffscreenCanvas`, `conicGradient` on Canvas, SVG `<text>`/`<foreignObject>`/SMIL, or WebGL yet. |
| **Typography & Images** | Shared **FreeType** + **HarfBuzz** (all OpenType complex scripts: Latin, CJK, Arabic, Indic, Hebrew, SE Asian; variable fonts) + **ICU BiDi** + **libunibreak** + embedded **8.9 KiB** Noto Sans ASCII fallback + OS-agnostic `AsterFontStream` + **`.astf`** static bitmap font + `Intl` (`Collator`, `ListFormat`, `Locale`, `Segmenter`, formatting parts); **PNG**, **JPEG** (with EXIF orientation), **WebP**, responsive `srcset`/`<picture>`, `Image.decode()`. | Animated GIF is explicitly excluded. |
| **Controls, Media & Native UI** | Full form controls (`button`, text/search/tel/url/password, `textarea`, `checkbox`/`radio`, `range`, `select`, `<progress>`, date/time/color), **Porcelain Light & Tenmoku Dark Native UI** (2D SV+Hue color picker, 7-column calendar, month grid, iOS 3D cylindrical time wheel, portrait Bottom Sheet / landscape Right Drawer), structured host `AsterImeState` (10 purposes), 2D spatial/D-Pad/rotary focus navigation, semantic `aster.ui` dialogs/toasts/progress, and **`<audio controls>` / `<video controls>`** (fullscreen top-layer, buffering spinner, backed by Modular 7-module Media ABI v1). | Hardware codecs/audio output are plugged in by platform/satellite providers via `media.h`. |
| **Networking & Storage** | Optional `NET_ENABLE`: bounded HTTP/1.1 (`llhttp`), **Fetch API**, **WHATWG Streams** (`Readable`/`Writable`/`TransformStream`), `XHR`, `AbortController`, **WebSocket** (`ws`/`wss`), **Mbed TLS**, CORS, Cookies, HTTP disk cache (with 304 revalidation), gzip/deflate/brotli content-coding, WHATWG URL/IDNA, `History`/`Location`, `localStorage`/`sessionStorage`, **`IndexedDB`**, built-in DNS profiles (`SYSTEM`/`GLOBAL`/`APAC`) with failover. | Core never calls OS sockets/trust stores directly; POSIX interactive desktop mode optionally auto-loads system CA bundle and `HTTPS_PROXY`/`HTTP_PROXY`. |

## Cross-Engine Startup & Memory Benchmark

Same controlled interactive workload (shared stylesheet, script, dynamic 20-row / 200-row card list, `800×480` viewport, local `0 ms` delay):

| Engine / Configuration | Cold 20 Rows (P50) | Warm 20 Rows (P50) | Warm 200 Rows (P50) | Peak RSS (20 / 200 Rows) | 20→200 Warm Scaling |
| --- | ---: | ---: | ---: | ---: | ---: |
| **Aster (macOS Cairo)** | **24.9 ms** | **16.9 ms** | **21.8 ms** | **22.5 / 26.7 MiB** | 1.29× |
| **Aster (macOS ThorVG)** | **25.3 ms** | **16.9 ms** | **21.0 ms** | **22.5 / 26.7 MiB** | 1.24× |
| **Aster (Linux Cairo)** | 354.0 ms\* | **8.5 ms** | **12.6 ms** | **21.8 / 25.0 MiB** | 1.48× |
| **Aster (Linux ThorVG)** | 349.6 ms\* | **8.3 ms** | **13.4 ms** | **21.8 / 25.1 MiB** | 1.60× |
| WebKit (`WKWebView`, macOS) | 310.1 ms | 310.3 ms | 313.4 ms | 118.3 / 118.2 MiB† | 1.01× |
| Blink (Chrome Headless, macOS) | 387.3 ms | 366.4 ms | 361.8 ms | 694.1 / 695.0 MiB | 0.99× |

*\* Linux container cold wall-clock includes first loopback setup (CPU P50 ~45 ms); warm runs make 0 network round-trips via HTTP disk cache.*  
*† WebKit host RSS excludes separate XPC WebContent / Networking / GPU subprocesses; Blink RSS aggregates the full process tree.*

## Real-World 100-Site Stability Validation

To test Aster against messy real-world Web content rather than toy demos, Aster runs a 100-site validation corpus (**80 dev + 20 strictly blind sites** across search, news, docs, blogs, catalogs, forms, communities, tools, media, maps, 3D, and Wasm categories) across 4 desktop configurations (`macOS/Linux × Cairo/ThorVG`, **400 total runs**):

- **Stability**: **0 crashes and 0 hangs across all 400 runs** (heavy scripts hit Aster's deterministic execution-time budget cleanly via `ASTER_LIMIT`).
- **Reachable Render Rate**: **98.6%** union across the 80 dev sites (`72/73` reachable) and **72.2%** (`13/18` reachable) on un-tuned blind sites.
- **Interactive Multi-Step Pass Rate** (entry → scroll/focus/action → return, passing content + visual + task gates): **84.5%** (`60/71`) non-blocked dev union (reaching **88.6%** on Linux Cairo with extended load wait) and **58.8%** (`10/17`) on blind sites.
- **Honest Remaining Gaps**: Heavy client-only SPAs that exceed single-turn JS execution budgets or rely on WebGL/Web Workers/Wasm or `<video>`/`<audio>` playback remain outside current pass criteria.

## Related API Reference

- [DOM, CSS & Layout API](api/web/dom-css-layout.md) · [Canvas 2D API](api/web/canvas-2d.md) · [SVG API](api/web/svg.md) · [Network & Storage API](api/web/network-storage.md)
