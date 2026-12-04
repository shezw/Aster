# 现代 Web 覆盖与实测基准

[English](../web-coverage.md) | 简体中文

Aster 面向现代 HTML5、CSS、DOM 与 ES2022+ JavaScript 构建，不背负传统桌面浏览器的历史包袱。下表直接核对当前 `src/` 源码的**真实已实现能力**，并明确标出边界与缺口。

## 经源码核实的能力矩阵

| 领域 | 当前已实现能力 | 已知边界 / 待补齐项 |
| --- | --- | --- |
| **HTML 与 DOM** | 增量 UTF-8 HTML5 分词与建树、片段、`<template>`、`<dialog>`、`<details>`、Shadow DOM（`attachShadow`）、Custom Elements、手动 `<slot>`、Live `Range`、`TreeWalker`、`NodeIterator`、`Attr`/`NamedNodeMap`、`dataset`、`classList`、`MutationObserver`、`ResizeObserver`、`IntersectionObserver`、`PerformanceObserver`，可选 Expat XML（`DOMParser`/`XMLSerializer`）。 | 不做旧非 UTF-8 编码嗅探；完整无障碍语义树与系统剪贴板读写/撤销待补齐。 |
| **CSS 与选择器** | Selectors Level 4（`:not`/`:is`/`:where`/`:scope`/`nth-*`/`::part`/`::details-content`/`::marker`/`::before`/`::after`）、`@layer`、`@container`、`@media`、`@supports`、`@font-face`、`@keyframes`、Constructed Stylesheets（`adoptedStyleSheets`）、CSS 变量、`calc`/`min`/`max`/`clamp`、OKLab/OKLCH 色彩、`aspect-ratio`、`box-shadow`、`text-shadow`、前景与背景 `filter`、过渡与 **Web Animations API（WAAPI）**。 | CSS 3D 变换（`perspective`/`preserve-3d`）归入远期 3D 管线；竖直 `writing-mode` 及少数冷门简写仍为部分支持。 |
| **布局与滚动** | Block、Inline、Atomic Inline、**Flexbox**、**CSS Grid**（`grid-template-areas`、轨道与自动放置）、**CSS Table**、Float/Clear、`relative`/`absolute`/`fixed`/`sticky`、`overflow` 滚动、Scroll Anchoring、平滑滚动 Promise（`scrollend`）、多指拖滚与 RTL 滚动条。 | 双指缩放与定制惯性物理由宿主/视图策略扩展。 |
| **JS 与模块** | 适配版 **QuickJS**（ES2022+、Promise、BigInt、RegExp、Proxy、Symbol）、经典脚本、本地与 HTTP(S) ES Module 依赖图、动态 `import()`、`importmap`、SRI 完整性校验、微任务、定时器、`rAF`、`structuredClone`、`TextEncoder`/`TextDecoder`、`crypto.getRandomValues`、`PerformanceTiming`/`ServerTiming`。 | 不提供 Node.js/OS `std` 模块；`SubtleCrypto` 规划中；Web Workers 为未决事项；Wasm 暂未规划。 |
| **图形、Canvas 与 SVG** | 双 CPU 后端（**Cairo/Pixman** 与 **ThorVG**）+ 可选 `acc2d.h` 2D 硬件卸载；**Canvas 2D**（路径、`Path2D`、`roundRect`、裁剪、变换、线性/径向渐变、图案、虚线、合成、文字、`ImageData`、`drawImage`、**`toDataURL()`/`toBlob()`** PNG 导出）；**内联与外部静态 SVG**（基本形状、路径、`use`/`symbol`、渐变、裁剪、几何查询、指针命中）。 | 暂无 `OffscreenCanvas`、Canvas `conicGradient`、SVG `<text>`/`<foreignObject>`/SMIL 或 WebGL。 |
| **文字与图像** | 共享 **FreeType** + **HarfBuzz**（覆盖拉丁、CJK、阿拉伯、天城文、希伯来、东南亚等复杂脚本及可变字体）+ **ICU BiDi** + **libunibreak** + **`.astf`** 静态位图字体 + `Intl`（`Collator`、`ListFormat`、`Locale` 等）；**PNG**、**JPEG**（含 EXIF 方向）、**WebP**、响应式 `srcset`/`<picture>`、`Image.decode()`。 | 明确排除动态 GIF。 |
| **控件与内建 UI** | `button`、`text`/`search`/`tel`/`url`/`password`、`textarea`、`checkbox`/`radio`、`range`、`select`（单/多选）、`<progress>`、日期时间控件值、表单校验与提交、IME 组合输入事件；内置 `aster.ui` 对话框、Toast 与可取消进度条。 | 更丰富的原生组件与完整系统 IME 候选框集成在后续蓝图中持续补齐。 |
| **网络与存储** | 可选 `NET_ENABLE`：有界 HTTP/1.1（`llhttp`）、**Fetch API**、**WHATWG Streams**（`Readable`/`Writable`/`TransformStream`）、`XHR`、`AbortController`、**WebSocket**（`ws`/`wss`）、**Mbed TLS**、CORS、Cookie、HTTP 磁盘缓存（含 304 校验）、gzip/deflate/brotli 解压、WHATWG URL/IDNA、`History`/`Location`、`localStorage`/`sessionStorage`、**`IndexedDB`**。 | 需要宿主注入 `AsterNetTransport` 并显式配置 TLS CA（不读取系统根证书库）。 |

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
