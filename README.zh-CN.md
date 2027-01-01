# Aster

![Aster](docs/album_covers/04-surreal-monolith-banner-16x4.jpg)

**极简、现代、嵌入式优先的标准 Web 运行时，面向资源极致受限的设备与边缘终端。**

[English](README.md) | 简体中文

**[v0.3.0 发布与升级说明](docs/zh-CN/releases/0.3.0.md)**

新增可裁剪 WebRTC 1.0 控制平面（`include/aster/rtc.h`）、可选内置可移植 C11 WebRTC 引擎（ICE/STUN/DTLS-SRTP/SCTP/Opus）、外部实时流桥接（`AsterMediaLiveStream`）、非阻塞 UDP 传输、WebSocket 自定义握手头以及原生 C 实时音频 HAL 加速接口。使用 `AsterWebSocketConfig` 前请先清零并与运行时一同重编。历史版本：[v0.2.0](docs/zh-CN/releases/0.2.0.md)。

---

Aster 在单一、确定性的 C11 运行时中提供现代 HTML、CSS、JavaScript、Canvas 2D 与 SVG 能力，具备显式内存预算（4–16 MiB）、零操作系统假设、可插拔 2D 硬件加速以及全链路二进制加速体系。

Aster 不是把桌面浏览器做减法，而是从零面向嵌入式 HMI、工业面板、Kiosk、智能家电与低资源 Edge/RTOS/Linux 宿主设计——同时坚持现代 Web 标准兼容性。

## 核心特性

| 维度 | Aster 提供的能力 |
| --- | --- |
| **二进制加速体系** | `.astp` 流式免解压应用包、`.astbc` 预编译 ROM 字节码（JS 冷加载提速 **7.6×**）、**Kernel SLOT ABI v1**（`.astb`）静态 DOM 蓝图与批量提交指令、**`.astf`** 静态位图字体，以及 **PBT**（`CSSB` / `JSB` / `PBTB` + 多架构 `NATV` 生成器），实现零解析冷启动与原生级交互刷新。 |
| **嵌入式优先内核** | 纯 C11 核心、零 POSIX/SDL/RTOS 硬依赖（`AsterPlatform` + `AsterSyncOps`）、单所属线程调度与可选协作式回合预算（`aster_pump_turn()`）、**动态帧率 DFPS** 统一节拍（`0..120/MAX`）、分级实例内存预算（`<= 8 MiB` 受限 / `<= 16 MiB` 标准 / `> 16 MiB` 桌面）与 `aster_budget_tier()` / `aster_build_info()`、预置 `ASTER_PROFILE`（`ASTER_DESKTOP_ENABLE` 与 `MCU_OPTIMIZE` 反向裁剪）与 `find_package(Aster)`、**`aster.emb` + 零 RMW `AsterRing`**、**模块化 7 模块媒体 ABI v1 + 外部实时流 + 零分配 `AsterAudioMixer`**、**可裁剪 WebRTC 1.0 与内置可移植 C11 引擎（ICE/STUN/DTLS-SRTP/SCTP/Opus）**、空间/旋钮焦点与宿主 IME、无屏 **Meditation**，以及可裁剪 **Remote Inspector 与双窗口自托管本地 DevTools**。 |
| **确定性渲染管线** | 内核级 Layer Compositor（`SolidColorLayer` / `ContentLayer` / `DirectTextureLayer` / 根视口与容器 `ScrollWindowLayer`）、局部微重绘、**`--aster-*` 策略强制对齐体系**、可选经典滚动条、**Porcelain 釉白 / Tenmoku 天目 Native UI**（取色器/日历/iOS 3D 滚轮时间选择器、自适应抽屉、`<audio>`/`<video>` 控件、`appearance: none` 自绘控件）、纯 C11 自研 **Roman** 默认 2D 软件渲染引擎（**Cairo/Pixman** 与 **ThorVG** 退为可选对照基线）、厂商无关 **GPU 后端（`ASTER_GPU` — Metal / OpenGL ES 3.0 / OpenGL 3.3 / Vulkan 1.1+）**，以及 **2D 硬件加速 C ABI**（`acc2d.h`）。 |
| **现代 Web 覆盖** | 自研 HTML5/CSS/布局引擎 + 纯 C11 自研 **XJS** 默认脚本引擎（**QuickJS** 保留为可选对照基线）：ES2025 JSON 模块、`blob:` URL、`crypto.randomUUID()` 与受限 `crypto.subtle.digest()`、`requestIdleCallback`、CSS Grid、Flexbox、Table（`table-layout: fixed`）、`position: sticky`、`@layer`、`@container`、滤镜与 `filter` 动画、阴影、WAAPI（`commitStyles`）、Shadow DOM、Custom Elements、`contenteditable`、各类 Observer、Canvas 2D、内联/外部 SVG、Fetch/Streams/WebSocket/TLS/Brotli、Storage/IndexedDB、纯 C11 自研 **XFont**（SFNT/CFF/WOFF1/WOFF2 + OpenType 整形）+ ICU BiDi + `Intl`、PNG/JPEG/WebP。 |

## 实测体积与启动表现

同一交互卡片列表负载（`800×480` 视口，本地 `0 ms` 延迟）下的跨引擎实测对照：

| 引擎 / 运行时 | 冷启动（20 行 P50） | 热启动（20 行 P50） | 峰值 RSS（20 / 200 行） |
| --- | ---: | ---: | ---: |
| **Aster（macOS，Cairo / ThorVG）** | **24.9–25.3 ms** | **16.9 ms** | **22.5 / 26.7 MiB** |
| **Aster（Linux，Cairo / ThorVG）** | 349–354 ms\* | **8.3–8.5 ms** | **21.8 / 25.1 MiB** |
| WebKit（`WKWebView`，macOS） | 310.1 ms | 310.3 ms | 118.3 MiB† |
| Blink（Chrome Headless，macOS） | 387.3 ms | 366.4 ms | 694.1 / 695.0 MiB |

*\* Linux 容器冷启动墙钟含首次回环建链等待（实际 CPU 约 45 ms）。*  
*† WebKit 宿主 RSS 未计入独立的 XPC WebContent / Networking / GPU 子进程。*

- 同平台冷启动快 **12×–15×**，峰值内存占用低 **26×–37×**。
- 100 个真实公网站点 × 4 套桌面配置共计 **400 站次验证实现 0 崩溃 / 0 挂死**。完整能力矩阵与边界见 [现代 Web 覆盖与基准](docs/zh-CN/web-coverage.md)。

## 快速开始

### 环境依赖

- CMake ≥ 3.20，C11 / C++14 工具链
- Python ≥ 3.10（含 `venv` / `pip`），`curl`
- SDL2 开发库（macOS 使用 `brew install sdl2`，Debian/Ubuntu 使用 `libsdl2-dev`）——*启用 `-DASTER_HEADLESS_ONLY=ON` 时不需要 SDL2*

首次 CMake 配置会在 `build/` 内下载并校验 SHA-256 锁定的第三方源码，不修改系统库。

### 编译并运行交互式示例

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DASTER_BUILD_PLAYGROUNDS=OFF
cmake --build build -j 6
ctest --test-dir build --output-on-failure

# 以默认纯 C11 Roman 软件后端或 GPU（Metal / OpenGL / GLES / Vulkan）后端运行应用
./build/runtime/aster_view_demo --app build/runtime/range-fixtures/app --backend roman
./build/runtime/aster_view_demo --app build/runtime/range-fixtures/app.astp --backend roman
./build/runtime/aster_view_demo --app build/runtime/range-fixtures/app --backend gpu
```

### Meditation 无屏模式与 JS 控制台

不依赖 SDL 或桌面环境运行页面，实时交互调试并导出 PNG 截图：

```sh
cmake -S . -B build-meditation -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DASTER_HEADLESS_ONLY=ON -DENABLE_CMD_CONSOLE=ON
cmake --build build-meditation --target aster_view_demo
./build-meditation/runtime/aster --console --viewport 800x480
```

```js
document.body.innerHTML = '<h1>Hello Aster</h1>'
aster.capture({ path: 'frame.png' })
```

### 极简核心构建（无图形 / 无 SDL）

```sh
cmake -S . -B build-core -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DASTER_BUILD_GRAPHICS=OFF -DASTER_BUILD_DOCUMENT=OFF
cmake --build build-core -j 6
ctest --test-dir build-core --output-on-failure
```

### Playground 实验基准（Cairo / ThorVG / PBT）

Aster 在 `Playground/` 中保留了独立的图形后端与二进制加速实验台：

```sh
cmake -S . -B build-play -DCMAKE_BUILD_TYPE=Release
cmake --build build-play -j 6
./build-play/Playground/Cairo/cairo_play_native --scene curves_morph
./build-play/Playground/ThorVG/thorvg_play_native --scene curves_morph
```

`CSSB` / `JSB` / `PBTB` 预构建二进制加速实验见 [Playground/PBT/README.md](Playground/PBT/README.md)。

## 仓库目录结构

| 目录 | 说明 |
| --- | --- |
| `include/aster/` | 公开 C11 头文件（`aster.h`、`document.h`、`script.h`、`view.h`、`input.h`、`graphics.h`、`gpu.h`、`acc2d.h`、`emb.h`、`ring.h`、`media.h`、`audio_mixer.h`、`inspector.h`、`net.h`、`slot_abi.h` 等） |
| `src/` | 正式 C11 实现（core、resource、html、dom、css、script、view、text、image、graphics、canvas、svg、xml、net、emb、inspector） |
| `runtime/` 与 `cmake/` | CMake 模块装配、`ASTER_PROFILE` 预置裁剪、`install()` / `find_package(Aster)` 分发与锁定版 `dependencies.json` |
| `platform/` 与 `host/` | POSIX / SDL2 / Meditation 参考平台适配与桌面 CLI 宿主 |
| `Playground/` | 独立的 Cairo、ThorVG 与 PBT（Prebuilt Binary Turbo）实验基准 |
| `examples/` 与 `tests/` | 示例 Web/Device 应用、WPT/语料测试、故障注入与像素回归 |
| `tools/` | 应用打包（`.astp`）、字节码预编译（`.astbc`）、依赖准备与 JS 优化工具 |
| `docs/` | 英文主文档（`docs/zh-CN/` 为完整中文覆盖），含设计指南、能力矩阵、蓝图与 `NxM` API 速查 |
| `licenses/` | 按 `licenses/{lib}/LICENSE` 整理的第三方上游许可原文 |

## 文档与 API 导航

- **设计、能力与蓝图**（[中文总览](docs/zh-CN/README.md) · [English](docs/README.md)）
  - [核心架构与内存预算模型](docs/zh-CN/architecture.md)
  - [二进制加速体系（`.astp` / `.astbc` / SLOT / `.astf` / PBT）](docs/zh-CN/binary-acceleration.md)
  - [嵌入式优先设计](docs/zh-CN/embedded-first.md)
  - [合成器与 `--aster-*` 策略强制对齐](docs/zh-CN/compositor-and-extensions.md)
  - [现代 Web 覆盖与实测基准](docs/zh-CN/web-coverage.md)
  - [锁定依赖与裁剪策略](docs/zh-CN/dependencies.md)
  - [开发蓝图与已交付里程碑](docs/zh-CN/roadmap.md)
- **面向开发者与 AI 的 API 速查**（[中文索引](docs/zh-CN/api/README.md) · [English](docs/api/README.md)）
  - **Web 开发者**：DOM/CSS、Canvas 2D、SVG、网络与存储、`aster.emb` JS 与 `AsterRing`、`--aster-*` 与 Native UI / `aster.fps`
  - **嵌入式与宿主集成**：Core/Platform C API、动态帧率 DFPS、Document/Script/View/Input/IME/空间焦点、`aster.emb` 与 `AsterRing` Provider、模块化媒体 ABI v1 与混音器、网络/存储 Provider、二进制加速钩子、CMake 裁剪配置与 `find_package(Aster)`
  - **图形与调试剖析**：厂商无关 GPU 后端（`gpu.h`）、`acc2d.h` 2D 硬件加速 ABI、统一场景与图形后端、Meditation 无屏截图、Remote Inspector 与内置 DevTools

## 许可证

除另有说明外，本仓库原创源码采用 **[BSD-3-Clause](LICENSE)** 许可证（Copyright © shezw）。

第三方库、字体与 Unicode 数据保留各自的上游许可证，完整许可原文位于 `licenses/{lib}/LICENSE`，依赖清单见 [docs/zh-CN/dependencies.md](docs/zh-CN/dependencies.md)。
