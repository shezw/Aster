# 核心架构与内存预算模型

[English](../architecture.md) | 简体中文

Aster 是一个采用 C11 编写、可嵌入的单应用 Web 运行时。外部宿主（或卫星层）拥有进程/RTOS 任务、显示表面、输入硬件、网络协议栈与板级驱动；Aster 拥有文档解析、脚本执行、CSS 层叠、布局排版、分层合成与应用事件循环。

## 分层架构

```mermaid
flowchart TD
    App["HTML / CSS / JS / .astp / .astbc / .astb"] --> Doc["HTML5 + DOM + XML + CSS"]
    App --> JS["默认纯 C11 XJS（可选对照: QuickJS）+ Aster 绑定 + SLOT / PBT"]
    JS <--> Doc
    Doc --> View["View: Grid / Flex / Table / 控件 / 命中 / 脏区"]
    View --> Comp["Layer Compositor + --aster-* 策略层"]
    View --> Text["文字链路: 纯 C11 XFont + ICU BiDi + .astf"]
    Comp --> Gfx["统一 C11 保留场景 (AsterGraphics)"]
    Gfx --> GPU["厂商无关 GPU 后端 (Metal / GLES / GL / Vulkan)"]
    Gfx --> Acc2D["可选 2D 硬件卸载 (acc2d.h)"]
    Gfx --> CPU["默认纯 C11 软件后端: Roman（可选对照: Cairo / ThorVG）"]
    GPU --> Target["宿主像素表面 / 零回读直呈"]
    Acc2D --> Target
    CPU --> Target
    JS --> Emb["aster.emb + AsterRing 桥接层"] --> Providers["宿主外设 Provider"]
    JS --> Net["HTTP/1.1 + WebSocket + TLS"] --> Transport["宿主 AsterNetTransport"]
    Host["外部宿主 / 卫星层"] --> Core["Aster Core: 预算分配器、定时器、事件循环、资源层"]
    Core --> Platform["AsterPlatform 回调（零 OS 依赖）"]
```

## 模块与构建目标划分

`src/` 下的各个子系统按清晰的 CMake 目标组织，资源受限产品可以只链接需要的部分：

| 目录 | CMake 目标 | 职责 |
| --- | --- | --- |
| `src/core/`、`src/resource/` | `aster` | 实例生命周期、预算分配器、单调时钟定时器、统一 DFPS 帧节拍器、7 模块媒体 ABI v1（`media.c` 及可选整数 `audio_mixer.c`）、延后队列、`aster_pump`、目录与 `.astp` ZIP 流式读取、WHATWG URL/IDNA。 |
| `src/net/`、`src/emb/` | `aster` *（可选）* | 有界 HTTP/1.1（`llhttp`）、WebSocket、Mbed TLS、HTTP 磁盘缓存；标准化 `aster.emb` 嵌入式能力桥接与无锁 `AsterRing` SPSC 环形缓冲。 |
| `src/html/`、`src/dom/`、`src/xml/` | `aster_html` | 增量 UTF-8 HTML5 分词与建树、DOM/Shadow DOM/Range/表单控件、可选 Expat XML DOM；不依赖 JS 引擎。 |
| `src/css/` | `aster_css` | 分词解析、精确 `RuleMap` + 祖先 Bloom 选择器匹配、层叠（`@layer`/`@container`/`@media`/`@supports`）、CSS 变量、样式复用、细粒度失效、Transforms L2（`rotate`/`scale`）、过渡与 WAAPI。 |
| `src/script/` | `aster_script` + `aster_pbt_natv` | 纯 C11 XJS（或可选 QuickJS）生命周期（`src/script/xjs_compat/` 宿主适配层）、原生 C11 优先的 DOM/CSSOM/几何矩阵/Canvas/表单控件/`aster.emb` 绑定、非核心内置 JS 首次访问按需懒加载（冷启动 Realm 仅执行 `web.js` + `window.js`）、ES Module 图与 `importmap`、`.astbc` ROM 字节码钩子、Kernel SLOT ABI v1、PBT 原生发射器。 |
| `src/text/`、`src/image/` | `aster_text`、`aster_bitmap` | 纯 C11 字体流式读取与 OpenType `GDEF`/`GSUB`/`GPOS` 整形（`XFont`，`MCU_OPTIMIZE=ON` 下切换 `XFONT_LITE`、OS 无关 `AsterFontStream`、内嵌 8.9 KiB Noto Sans ASCII 回退字体）、基于 Roman 的字形/COLRv0/CBDT 光栅化、Unicode BiDi（`ICU`）、断行（`libunibreak`）、`.astf` 静态字体；PNG/JPEG/WebP 流式解码。 |
| `src/geometry/`、`src/canvas/`、`src/svg/`、`src/graphics/` | `aster_geometry`、`aster_canvas`、`aster_graphics` | 路径几何、Canvas 2D 状态与绘制（含零 Pixman GPU 合成与 Roman 矩形快路径）、内联/外部 SVG、统一保留场景、纯 C11 默认 **Roman** 后端（`backend_roman.c`、`roman_shadow.c`）、厂商无关 `ASTER_GPU` 后端（`Metal`/`GL`/`GLES`/`Vulkan` + 路径细分）、`acc2d.h` 分发，以及可选开启的 Cairo/ThorVG 历史对照适配层。 |
| `src/view/` | `aster_view` | 块/行内/Flex/Grid/Table/Float 布局、`position: sticky`、滚动、釉白/天目原生表单与选择器、`<audio>`/`<video>` 原生控件、宿主 IME 与 2D 空间焦点、命中测试、Layer Compositor、`--aster-*` 缓存与多区域脏区追踪。 |
| `src/inspector/` | `aster_inspector` *（可选）* | 编译期可裁剪（默认 `ASTER_INSPECTOR_ENABLE=OFF`）的零依赖 Remote Inspector 协议、64 帧结构化 `ASTER_ACC2D_PROF` 环、内置 Web DevTools 与双窗口本地 DevTools 桥接。 |

## 决定引擎形态的三条硬不变量

### 1. 单所属线程执行模型
所有 `aster_*` 接口都在实例所属线程上运行——没有隐式后台线程，没有锁竞争，无论在 RTOS 任务还是 Linux 进程上都保持完全确定性的行为。

- 跨线程或中断上下文（触摸屏、UART DMA、网络套接字）只需把事件写入宿主自有队列并调用 `AsterPlatform.wake()`。
- 所属线程调用 `aster_pump()` / `aster_pump_for()`，或按需切至有界协作式回合调度 `aster_pump_turn()` 推进事件、微任务与动画帧，再调用 `aster_view_render_changes()` 仅绘制变化区域。
- 若多核宿主希望加速无状态数据并行任务（如图像解码），可通过可选的同步分叉合并钩子 `AsterPlatform.parallel_for` 注入线程池，运行时状态本身依然严格单线程。

### 2. 显式、硬性的内存预算与分级体系
所有动态分配——覆盖 Aster 核心、XJS（或可选 QuickJS）、Roman、XFont、ICU BiDi、Expat、libpng/jpeg/webp、Mbed TLS 及任何显式开启的对照后端——全部经过实例分配器并实时记入 `AsterMemoryStats`。

- `AsterConfig.memory_limit`（默认 `8 MiB`，`ASTER_STANDARD_MEMORY_LIMIT` = `16 MiB`，或 `SIZE_MAX`）设定堆上限；`reserved_bytes` 用于扣除已测量的静态区与调用栈占用。
- `aster_budget_tier()` 按实例上限划分 `CONSTRAINED`（`<= 8 MiB`）、`STANDARD`（`<= 16 MiB`）与 `DESKTOP`（`> 16 MiB`）三档；`aster_build_info()` 返回编译期 Profile 与能力位掩码（`ASTER_DESKTOP_ENABLE` 与 `MCU_OPTIMIZE` 互斥）。
- OOM 路径经过故障注入测试，统一 fail-closed 返回 `ASTER_NOMEM`，不泄漏内存也不崩溃宿主。
- 大资源绝不整体拷入 RAM：`.astp` 将字体存为 ZIP `STORE` 按需随机读，XFont 对 SFNT 表与 CFF/CFF2 子程序全程按需流式读取，无需整块载入字体文件。
- 原生 C11 绑定优先与内置 JS 零冷启动税懒加载：无状态 WebIDL/DOM/CSSOM/几何矩阵/观察器/表单控件/Canvas/`aster.emb` 绑定全部下沉至纯 C11 `.text`/`.rodata`，避免内置 JS 薄包装开销；`aster_script_create()` 冷启动仅执行 `web.js` + `window.js`，其余 13 份流/Promise/`Proxy` 状态机类内置脚本严格按首次访问懒加载。

### 3. 核心与卫星层解耦
Aster 核心不内嵌任何操作系统头文件、窗口库或具体芯片厂商 SDK。平台接入通过清晰契约放在核心之外——桌面开发可直接使用内置参考适配（`platform/posix`、`platform/sdl`、`platform/meditation`），产品硬件则在各自的宿主/卫星仓对接。

## 下一步阅读

- 深入了解 Aster 特色加速栈：[二进制加速体系](binary-acceleration.md)。
- 查看 C 嵌入接口：[核心与平台 API](api/embedded/core-platform.md) 与 [CMake 裁剪配置](api/embedded/cmake-profiles.md)。
