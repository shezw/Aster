# 现代 Web 覆盖与实测基准

[English](../web-coverage.md) | 简体中文

Aster 面向现代 HTML5、CSS、DOM 与 ES2022+ JavaScript 构建，不背负传统桌面浏览器的历史包袱。下表直接核对当前 `src/` 源码的**真实已实现能力**，并明确标出边界与缺口。

## 经源码核实的能力矩阵

| 领域 | 当前已实现能力 | 已知边界 / 待补齐项 |
| --- | --- | --- |
| **HTML 与 DOM** | 增量 UTF-8 HTML5 分词与建树、片段、`<template>`、`<dialog>`、`<details>`、popover / 全屏顶层（`Escape` 关闭）、Shadow DOM（`attachShadow`、`delegatesFocus`、表单提交）、Custom Elements、手动 `<slot>`、可选编译期 L2 混合 `<iframe>`（`ENABLE_IFRAME`）、`contenteditable` 与 IME 编辑、`insertAdjacentElement`/`Text`、全局反射属性、可枚举 DOM 原型属性、Live `Range`、`TreeWalker`、`NodeIterator`、`Attr`/`NamedNodeMap`、`dataset`、`classList`、`MutationObserver`、`ResizeObserver`、`IntersectionObserver`、`PerformanceObserver`、`dblclick`/`auxclick`/`contextmenu`、宿主剪贴板读写契约、有界无障碍语义树快照导出（`accessibility.h`），可选 Expat XML（`DOMParser`/`XMLSerializer`）。 | 不做旧非 UTF-8 编码嗅探；与操作系统无障碍服务（读屏等）的桥接由宿主侧按需接入。 |
| **CSS 与选择器** | Selectors Level 4（`:not`/`:is`/`:where`/`:scope`/`nth-*`/`:focus-visible`/`:user-invalid`/`::part`/`::details-content`/`::marker`/`::before`/`::after`）、精确 `RuleMap` 索引 + 祖先 Bloom 过滤、`@layer`、`@container`、`@media`（含 `(pointer)`/`(hover)`）、`@supports`、`@font-face`、`@keyframes`、Constructed Stylesheets（`adoptedStyleSheets`）、CSS 变量、`calc`/`min`/`max`/`clamp`、CSS Color 4 数学函数、OKLab/OKLCH 色彩、逻辑尺寸、`aspect-ratio`、`box-shadow`、`text-shadow`、前景与背景 `filter`（含关键帧与过渡插值）、`clip-path`/`clip`、2D `transform` + CSS Transforms Level 2 `rotate`/`scale`、过渡与 **Web Animations API（WAAPI）**（`startTime` 写属性、`commitStyles()`）、首屏 FOUC 抑制。 | CSS 3D 变换（`perspective`/`preserve-3d`）归入远期 3D 管线；竖直 `writing-mode` 及少数冷门简写仍为部分支持。 |
| **布局与滚动** | Block、Inline、Atomic Inline、**Flexbox**、**CSS Grid**（`grid-template-areas`、轨道与自动放置）、**CSS Table**（`table-layout: fixed`）、Float/Clear、`relative`/`absolute`/`fixed`/`sticky`、`overflow` 滚动（`overflow: overlay`、元素滚动容器可选经典滚动条）、Scroll Anchoring、平滑滚动 Promise（`scrollend`）、多指拖滚与 RTL 滚动条。 | 根视口保持覆盖式滚动；双指缩放与定制惯性物理由宿主/视图策略扩展。 |
| **JS 与模块** | 适配版 **QuickJS**（ES2022+、Promise、BigInt、RegExp、Proxy、Symbol）、经典脚本、本地与 HTTP(S) ES Module 依赖图（按预算档位缩放图规模上限）、ES2025 JSON 模块（`with { type: 'json' }`）、`blob:` URL（`URL.createObjectURL`/`revokeObjectURL`）、动态 `import()`、`importmap`、SRI 完整性校验、微任务、定时器、`rAF`、`requestIdleCallback`、无节流 `MessageChannel`/`MessagePort`/`BroadcastChannel`、`structuredClone`、`TextEncoder`/`TextDecoder`、`crypto.getRandomValues`、`crypto.randomUUID`（安全上下文）、受限 `crypto.subtle.digest`（`SHA-256`/`384`/`512`，需安全上下文且 `NET_ENABLE=ON && TLS_ENABLE=ON`）、`PerformanceTiming`/`ServerTiming`，以及可选单回合宿主预算（`aster_pump_turn()`）。 | 不提供 Node.js/OS `std` 模块；`SubtleCrypto` 仅支持 `digest()`（不支持 `SHA-1`、密钥、加解密与签名）；Web Workers 为未决事项；Wasm 暂未规划。 |
| **图形、Canvas 与 SVG** | 双 CPU 后端（**Cairo/Pixman** 与 **ThorVG**）+ 可选 `acc2d.h` 2D 硬件卸载 + 厂商无关 **`ASTER_GPU` 后端**（**Metal / OpenGL ES 3.0 / OpenGL 3.3 / Vulkan 1.1+**：解析圆角阴影、高斯模糊与遮罩层 `backdrop-filter`、CSS `mix-blend-mode`、`2048×1024` R8 字形图集、YUV420P/NV12 视频表面、零回读直呈）；根视口/容器 `ScrollWindowLayer`、局部微重绘与紧凑多脏区提交；**Canvas 2D**（路径、`Path2D`、`roundRect`、裁剪、变换、线性/径向渐变、图案、虚线、全部 13 种 Porter-Duff/混合模式含零 Pixman GPU 合成、文字、`ImageData`、`drawImage`、**`toDataURL()`/`toBlob()`** PNG 导出）；**内联与外部静态 SVG**（基本形状、路径、`use`/`symbol`、渐变、裁剪及动态 DAG 回收、几何查询、指针命中）。 | 暂无 `OffscreenCanvas`、Canvas `conicGradient`、SVG `<text>`/`<foreignObject>`/SMIL/SVG `<filter>` 或 WebGL。 |
| **文字与图像** | 共享 **FreeType** + **HarfBuzz**（覆盖拉丁、CJK、阿拉伯、天城文、希伯来、东南亚等复杂脚本及可变字体）+ **ICU BiDi** + **libunibreak** + 内嵌 **8.9 KiB** Noto Sans ASCII 回退字体 + OS 无关 `AsterFontStream` + **`.astf`** 静态位图字体 + `Intl`（`Collator`、`ListFormat`、`Locale`、`Segmenter` 等）；**PNG**、**JPEG**（含 EXIF 方向）、**WebP**、响应式 `srcset`/`<picture>`、`img crossorigin`、`data:` CSS/字体、`Image.decode()`。 | 明确排除动态 GIF。 |
| **控件、媒体与 Native UI** | 完整表单控件（`button`、文本/密码/搜索/含 `:user-invalid` 的 `number`、支持纵向移动的 `textarea`、支持 `appearance: none` 自绘的 `checkbox`/`radio`、自绘与高对比轨道 `range`、`select`、`<progress>`、日期时间/取色）、高对比焦点轮廓与 `currentColor` 自动光标、**Porcelain 釉白 / Tenmoku 天目原生 UI**（2D SV+Hue 取色器、7 列日历、月份网格、iOS 3D 滚轮时间选择器、竖屏 Bottom Sheet / 横屏 Right Drawer）、结构化宿主 `AsterImeState`（10 类意图）、2D 空间/十字键/旋钮焦点导航、语义化 `aster.ui` 弹窗/Toast/进度条，以及 **`<audio controls>` / `<video controls poster="...">`**（poster 回退绘制、全屏顶层、缓冲动画，对接 7 模块媒体 ABI v1）。 | 具体解码器与音频输出由平台/卫星仓按 `media.h` 契约注册接入。 |
| **网络与存储** | 可选 `NET_ENABLE`：带单主机连接上限的有界 HTTP/1.1（`llhttp`）、**Fetch API**、**WHATWG Streams**（`Readable`/`Writable`/`TransformStream`）、`XHR`、`AbortController`、**WebSocket**（`ws`/`wss`）、**Mbed TLS**、CORS、`Referer`/`referrerpolicy`、`<base href>`、Cookie、符合 RFC 9111 的 HTTP 磁盘缓存（`304` 校验、`Pragma`、`Vary`）、`gzip`/`deflate` 与可选 `br`（`ASTER_HTTP_BROTLI`）、WHATWG URL/IDNA、`History`/`Location`、`localStorage`/`sessionStorage`、**`IndexedDB`**，以及带故障切换与 macOS TTL 缓存的内建 DNS Profile（`SYSTEM`/`GLOBAL`/`APAC`）。 | 内核不直接访问系统 socket 或根证书库；POSIX 交互式桌面宿主模式下支持自动加载系统 CA 与继承 `HTTPS_PROXY`/`HTTP_PROXY`。 |

## 跨引擎冷 / 热启动与内存基准

同一受控交互卡片列表负载（共享样式表、脚本与动态构建的 20 行 / 200 行列表，`800×480` 视口，本地 `0 ms` 延迟）：

| 引擎 / 配置 | 冷启动 20 行 P50 | 热启动 20 行 P50 | 热启动 200 行 P50 | 峰值 RSS（20 / 200 行） | 20→200 热扩展比 |
| --- | ---: | ---: | ---: | ---: | ---: |
| **Aster（macOS Cairo）** | **24.9 ms** | **16.9 ms** | **21.8 ms** | **22.5 / 26.7 MiB** | 1.29× |
| **Aster（macOS ThorVG）** | **25.3 ms** | **16.9 ms** | **21.0 ms** | **22.5 / 26.7 MiB** | 1.24× |
| **Aster（Linux Cairo）** | 354.0 ms\* | **8.5 ms** | **12.6 ms** | **21.8 / 25.0 MiB** | 1.48× |
| **Aster（Linux ThorVG）** | 349.6 ms\* | **8.3 ms** | **13.4 ms** | **21.8 / 25.1 MiB** | 1.60× |
| WebKit（`WKWebView`，macOS） | 310.1 ms | 310.3 ms | 313.4 ms | 118.3 / 118.2 MiB† | 1.01× |
| Blink（Chrome Headless，macOS） | 387.3 ms | 366.4 ms | 361.8 ms | 694.1 / 695.0 MiB | 0.99× |

*\* Linux 容器冷启动墙钟包含容器首次回环建链等待（实际 CPU P50 约 45 ms）；热启动经 HTTP 磁盘缓存实现 0 次回源。*  
*† WebKit 宿主 RSS 未计入独立 XPC WebContent / Networking / GPU 子进程；Blink RSS 为完整进程树汇总。*

## 100 个真实公网站点稳定性验证

为避免只停留在玩具 Demo，Aster 建立了 **100 站真实公网验证语料**（80 个开发样本 + 20 个零定向调优的严格盲测样本，覆盖搜索、资讯、文档、博客、商品、表单、社区、工具、音视频、地图、3D 与 Wasm），在 4 套桌面配置（`macOS/Linux × Cairo/ThorVG`）累计执行 **400 站次**：

- **稳定性**：**400 站次实现 0 崩溃、0 挂死**（极端重脚本会触发确定的脚本时限保护 `ASTER_LIMIT` 安全中断）。
- **可达站点渲染率**：80 Dev 样本四配置并集达 **98.6%**（`72/73` 可达站）；20 盲测样本首次未调优并集达 **72.2%**（`13/18` 可达站）。
- **多步骤交互三门槛通过率**（首帧内容 + 视觉校验 + 滚屏/聚焦交互往返）：非外部网络/验证页受阻站点下，Dev 并集达 **84.5%**（`60/71`，Linux Cairo 放宽慢站等待后达 **88.6%**），盲测并集达 **58.8%**（`10/17`）。
- **诚实边界**：强依赖 WebGL / Wasm / 音视频播放或单轮脚本超出时间预算的重型纯客户端 SPA 仍未覆盖。

## 相关 API 速查

- [DOM / CSS / 布局 API](api/web/dom-css-layout.md) · [Canvas 2D API](api/web/canvas-2d.md) · [SVG API](api/web/svg.md) · [网络与存储 API](api/web/network-storage.md)
