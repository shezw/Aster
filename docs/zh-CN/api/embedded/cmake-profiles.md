# CMake 裁剪与构建配置速查

[English](../../../api/embedded/cmake-profiles.md) | 简体中文

## 预置裁剪 Profile（`-DASTER_PROFILE`）

可通过 `-DASTER_PROFILE=<name>` 一键选择经过验证的能力裁剪组合（`runtime/profiles.cmake`），命令行显式传入的 `-D<OPTION>=ON|OFF` 始终优先覆盖 Profile 默认值：

| Profile | 适用层级 | 图形 / 媒体 / 服务组合摘要 |
| --- | --- | --- |
| `CUSTOM` *（默认）* | 向后兼容 | 保持各独立选项的默认配置（默认 `ASTER_BACKEND_ROMAN=ON`、`ASTER_BACKEND_CAIRO=OFF`、`ASTER_BACKEND_THORVG=OFF`，本机 macOS/Linux 且 `MCU_OPTIMIZE=OFF` 时默认 `ASTER_DESKTOP_ENABLE=ON`）。 |
| `MCU_MINIMAL` | 极简 MCU | 无窗口、纯 C11 **Roman** + **XFont Lite**（`MCU_OPTIMIZE=ON`）、`ASTER_DESKTOP_ENABLE=OFF`、`ASTER_PBT_JIT_ENABLE=OFF`、`EMB_ENABLE=ON`；关闭 Cairo、ThorVG、GPU、SVG、XML、网络、HTTP Brotli、WebRTC（`ASTER_RTC_ENABLE=OFF`）、SQLite、POSIX 存储、系统 Intl、`backdrop-filter`、WOFF2、WebP 与媒体（`NONE`）。 |
| `EMBEDDED_LITE` | 轻量嵌入式 UI | 与 `MCU_MINIMAL` 同 Roman + XFont Lite 基线（`ASTER_DESKTOP_ENABLE=OFF`、`ASTER_PBT_JIT_ENABLE=OFF`、`ASTER_HTTP_BROTLI=OFF`、`ASTER_RTC_ENABLE=OFF`），开启 `USE_AUDIO_SOLUTION=TINY` 与 `USE_VIDEO_SOLUTION=TINY`（`GPU=OFF`）。 |
| `EMBEDDED_UI` | 嵌入式 Linux HMI | 无窗口、`ASTER_DESKTOP_ENABLE=OFF`、Roman + GPU（`ASTER_BACKEND_GPU=ON`）、XFont OpenType、`ASTER_PBT_JIT_ENABLE=ON`、SVG、XML、`backdrop-filter`、WOFF2、WebP、HTTP/WS/TLS + `ASTER_HTTP_BROTLI=ON`、`ASTER_RTC_ENABLE=ON`、EMB、SQLite 存储、`USE_{AUDIO,VIDEO}_SOLUTION=MID`。 |
| `DESKTOP_FULL` | 全功能桌面宿主 | SDL2、`ASTER_DESKTOP_ENABLE=ON`、Roman + GPU（`ASTER_BACKEND_GPU=ON`）、XFont OpenType、`ASTER_PBT_JIT_ENABLE=ON`、SVG/XML、`ENABLE_IFRAME=ON`、网络/TLS + `ASTER_HTTP_BROTLI=ON`、`ASTER_RTC_ENABLE=ON`、Storage + IndexedDB、`USE_{AUDIO,VIDEO}_SOLUTION=FULL`。 |

> **互斥约束：** `ASTER_DESKTOP_ENABLE=ON` 与 `MCU_OPTIMIZE=ON` 互斥；同时开启时 CMake 会直接报 `FATAL_ERROR` 终止配置。

## 核心能力开关总表

| CMake 选项 | 默认值 | 作用 |
| --- | :-: | --- |
| `ASTER_DESKTOP_ENABLE` | 自动（本机 macOS/Linux 且 `MCU_OPTIMIZE=OFF` 时为 `ON`） | 开启桌面层能力与容量档位。在 `MCU_OPTIMIZE=ON` 或交叉编译（`CMAKE_CROSSCOMPILING`）时默认 `OFF`，与 `MCU_OPTIMIZE=ON` 互斥。 |
| `MCU_OPTIMIZE` | `OFF` | 面向受限设备的性能与体积反向裁剪模式：文字排版切至 `XFONT_LITE` 名义字形映射（裁剪 OpenType `GDEF`/`GSUB`/`GPOS` 整形表），并将重型默认项反向关闭（`ASTER_DESKTOP_ENABLE`、`ASTER_BACKEND_GPU`、`WOFF2_ENABLE`、`ASTER_HTTP_BROTLI`、`WEBP_ENABLE`、`ASTER_PBT_JIT_ENABLE`、`ASTER_SYSTEM_INTL`、`ASTER_POSIX_STORAGE` 均默认 `OFF`）。 |
| `ASTER_BUILD_ALPHA` | `ON` | 构建正式运行时静态/共享库与桌面宿主（`runtime/`）。 |
| `ASTER_BUILD_DOCUMENT` | `ON` | 构建 HTML/DOM/CSS/JS（`aster_html`、`aster_css`、`aster_script`）。 |
| `ASTER_JS_ENGINE` | `XJS` | 选择 JavaScript 脚本引擎后端：默认纯 C11 `XJS`（自动发现本地源码或按 `dependencies.json` 拉取），或可选对照基线 `QUICKJS`。 |
| `ASTER_XJS_ROOT` | `""` *（自动发现/拉取）* | 可选本地纯 C11 `xjs` 源码根目录覆盖（含 `include/xjs.h` 与 `src/xjs.c`；Aster 侧宿主适配层位于 `src/script/xjs_compat/`）。 |
| `ASTER_BUILD_GRAPHICS` | `ON` | 构建文字、图像、图形与视图模块（`aster_graphics`、`aster_view`）。 |
| `ASTER_BUILD_PLAYGROUNDS` | `ON` | 构建独立的 PBT（及显式开启时的 Cairo / ThorVG）实验台（`Playground/`）。 |
| `ASTER_HEADLESS_ONLY` | `OFF` | 剥离 SDL2 与桌面窗口链接，保留纯软件绘制与 Meditation。 |
| `ASTER_BACKEND_ROMAN` | `ON` | 启用默认纯 C11 [Roman 软件后端](../graphics/scene-backends.md)（按 `dependencies.json` 自动拉取，也可通过 `ASTER_ROMAN_ROOT` 指向本地目录）。 |
| `ASTER_XFONT_ROOT` | `""` *（自动拉取）* | 可选本地 XFont 源码根目录覆盖（含 `XFont.cmake`，未指定时按 `dependencies.json` 自动获取）。 |
| `ASTER_BACKEND_CAIRO` / `ASTER_BACKEND_THORVG` | `OFF` / `OFF` | 可选开启的历史对照 CPU 图形后端（`OFF` 态不下载、不编译、不链接）。 |
| `ASTER_BACKEND_GPU` | 自动（宿主/Linux `ON`，`MCU_OPTIMIZE` 下 `OFF`） | 开启厂商无关 `ASTER_GPU` 后端（`ASTER_GPU_METAL`/`GL`/`GLES`/`VULKAN`）；开启 `ASTER_BUILD_GRAPHICS=ON` 时 Roman/Cairo/ThorVG/GPU 须至少启用其一。 |
| `ASTER_PBT_JIT_ENABLE` | 自动（`XJS` 与 `MCU_OPTIMIZE` 下为 `OFF`，`QUICKJS` 下为 `ON`） | 编译片上多架构 QuickJS PBT 原生代码生成器（`arm64`/`arm32`/`x86_64`/`riscv64`/`riscv32`）。 |
| `ENABLE_SHARED_ASTER` | `OFF` | 以共享库形式构建 `libaster.so` 与 `libqjs.so`（启用 PIC）。 |
| `ENABLE_CMD_CONSOLE` | `OFF` | 在桌面宿主中启用交互式 `--console` 终端与 `aster.capture()`。 |
| `ASTER_BUILTIN_DEBUG_INFO` | `LINES` | 内置脚本字节码调试信息档位（`LINES`、`FULL`、`NONE`）。 |
| `NET_ENABLE` | `OFF` | 网络服务总开关（子项：`HTTP_ENABLE=ON`、`ASTER_HTTP_BROTLI` 在非 `MCU_OPTIMIZE` 下自动 `ON`、`WEBSOCKET_ENABLE=OFF`、`TLS_ENABLE=OFF`、`ASTER_DNS_PROFILE=SYSTEM\|GLOBAL\|APAC`）。非 MCU 的 TLS 构建将 PSA 密钥槽扩至 256，以支撑更高并发 TLS 连接。 |
| `ASTER_HTTP_BROTLI` | 自动（`NET_ENABLE=ON` 且 `HTTP_ENABLE=ON` 且 `MCU_OPTIMIZE=OFF` 时为 `ON`） | 通过共享的 `aster_brotli` 静态库启用 HTTP `Content-Encoding: br` 解压（与 WOFF2 共用，无重复编译）。 |
| `EMB_ENABLE` | `ON` | 标准化嵌入式能力桥接（`aster.emb` + `AsterRing`）总开关（`EMB_MOCK_ENABLE=ON` 构建桌面模拟 Provider 库）。 |
| `ASTER_RTC_ENABLE` | `OFF`（`EMBEDDED_UI` / `DESKTOP_FULL` 默认 `ON`） | 编译 WebRTC 1.0 JS 控制平面（`RTCPeerConnection`、`RTCDataChannel`、`RTCRtp*`）及 C11 `AsterRtcEngine` 契约（`include/aster/rtc.h`）。与 `NET_ENABLE=ON` 且 `TLS_ENABLE=ON` 同时开启时自动编译内置可移植 C11 WebRTC 引擎（`ASTER_RTC_BUILTIN_ENABLE=1`）。 |
| `ASTER_RTC_OPUS_ENABLE` | `ON`（内置 WebRTC 启用时） | 拉取并编译 BSD-3-Clause `libopus 1.5.2` 供内置 WebRTC 引擎使用（在 `MCU_OPTIMIZE`、`ESP_PLATFORM` 或交叉编译下自动切换定点/无 SIMD/伪栈模式）。 |
| `USE_AUDIO_SOLUTION` / `USE_VIDEO_SOLUTION` | `TINY` / `TINY` | 媒体 ABI 编译档位（`NONE`、`TINY`、`MID`、`FULL`）；`AsterAudioMixer` 在 `MID`/`FULL` 编入。 |
| `ASTER_INSPECTOR_ENABLE` | `OFF` | 编译轻量 Remote Inspector 协议、内置 Web DevTools 与 64 帧结构化剖析器（`OFF` 态零编译零符号）。 |
| `ASTER_MAX_FPS` / `ASTER_FIXED_JS_FRAMES` | `120` / `0` | DFPS 编译上限（`1..1000`）与可选 JS `requestAnimationFrame` 编译期硬锁定（`0` = 跟随动态帧率）。 |
| `ASTER_ENABLE_INSTALL` | 顶层 `ON` | 生成标准 CMake `install()` 规则与可重定位 `find_package(Aster)`（导出 `Aster::*` 目标与 `ASTER_PKG_*` 元数据变量，含 `ASTER_PKG_DESKTOP_ENABLE`、`ASTER_PKG_GPU`、`ASTER_PKG_PBT_JIT`）。 |
| `XML_ENABLE` / `SVG_ENABLE` | `ON` / `ON` | 独立控制 Expat XML DOM 与 SVG 矢量/图片能力。 |
| `ENABLE_IFRAME` | `OFF` | 编译可选 HTML `<iframe>` L2 混合浏览上下文支持（`DESKTOP_FULL` 默认 `ON`，MCU/嵌入式 Profile 默认 `OFF`，运行期可通过 `ASTER_FEATURE_IFRAME` 查询）。 |
| `BACKDROP_FILTER_ENABLE` | `ON` | 控制 CSS `backdrop-filter` 背景采样与滤镜。 |
| `WOFF2_ENABLE` / `WEBP_ENABLE` | 自动（`MCU_OPTIMIZE` 下 `OFF`） | 控制 Brotli WOFF2 字体与静态 WebP 解码。 |
| `ASTER_INDEXED_DB` / `ASTER_SYSTEM_INTL` / `ASTER_POSIX_STORAGE` | 自动（`INTL`/`POSIX_STORAGE` 在 `MCU_OPTIMIZE` 下 `OFF`） | 控制 IndexedDB、系统 ICU `Intl` 集成与 POSIX 文件系统存储 Provider。 |
| `ASTER_DESKTOP_JSC_EVAL` | `OFF` | 可选 macOS 专用 `JavaScriptCore` 桌面引擎评估入口（`aster_desktop_jsc_eval`）。在 `MCU_OPTIMIZE=ON` 或交叉编译时永不编入；`XJS` 仍是运行时默认脚本引擎。 |
| `ASTER_USE_EXTERNAL_LIBS` | `OFF` | 链接系统/预编共享库（支持按库覆盖 `ASTER_USE_EXTERNAL_{CAIRO,PIXMAN,PNG,ZLIB,JPEG,EXPAT}`）。 |
| `ASTER_SANITIZE` | `OFF` | 为运行时及私有图形库开启 ASan + UBSan 检测。 |

## `aster.emb` 按域编译裁剪

板级驱动代码可 `#include <aster/emb_config.h>` 按生效宏条件编译（由单一 Schema `tools/emb_catalog.py` 生成）：

- 总开关与模拟库：`-DEMB_ENABLE=ON|OFF`、`-DEMB_MOCK_ENABLE=ON|OFF`。
- 按域开关（`EMB_ENABLE=ON` 时默认全开）：`-DEMB_<DOMAIN>_ENABLE=ON|OFF`，覆盖 `BLE`、`BT`、`WLAN`、`UART`、`I2C`、`SPI`、`GPIO`、`PWM`、`ADC`、`KV`、`STORAGE`、`DISPLAY`、`INPUT`、`POWER`、`IMU` 与 `CUSTOM`。
- 关闭 `EMB_ENABLE=OFF` 时不编译任何 C 核与 QuickJS 绑定符号（`globalThis.aster?.emb === undefined`），与 `NET_ENABLE` 相互独立。

## 常用构建配方

### 1. 外部工程子目录接入（无屏设备 + JS）
```cmake
add_subdirectory(vendor/Aster aster-build EXCLUDE_FROM_ALL)
add_library(board_uart STATIC uart_provider.c)
target_link_libraries(board_uart PRIVATE aster)

add_executable(board_app main.c)
target_link_libraries(board_app PRIVATE board_uart aster_script aster_posix)
```

### 2. 极简无窗口 GUI（单后端、去 Playground、带控制台）
```sh
cmake -S . -B build-hmi -DCMAKE_BUILD_TYPE=Release \
  -DASTER_BUILD_PLAYGROUNDS=OFF -DASTER_HEADLESS_ONLY=ON \
  -DASTER_BACKEND_ROMAN=ON -DASTER_BACKEND_GPU=OFF \
  -DENABLE_CMD_CONSOLE=ON -DEMB_MOCK_ENABLE=OFF
```

### 3. 完整联网 Web 运行时（HTTPS + WSS）
```sh
cmake -S . -B build-net -DCMAKE_BUILD_TYPE=Release \
  -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DNET_ENABLE=ON -DHTTP_ENABLE=ON -DWEBSOCKET_ENABLE=ON -DTLS_ENABLE=ON
```

### 4. 标准 `cmake --install` 与 `find_package(Aster)` 集成
```sh
cmake -S . -B build-ui -DCMAKE_BUILD_TYPE=Release \
  -DASTER_PROFILE=EMBEDDED_UI -DCMAKE_INSTALL_PREFIX=/opt/aster-sdk
cmake --build build-ui -j 6
cmake --install build-ui
```

```cmake
find_package(Aster REQUIRED COMPONENTS core posix view script net)
add_executable(panel_app main.c)
target_link_libraries(panel_app PRIVATE Aster::runtime)
```

导出及树内一致的命名目标包括：`Aster::core`、`Aster::posix`、`Aster::html`、`Aster::css`、`Aster::script`、`Aster::graphics`、`Aster::text`、`Aster::view`、`Aster::posix_net`、`Aster::posix_storage`、`Aster::emb_mock` 与聚合目标 `Aster::runtime`。
