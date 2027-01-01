# 锁定依赖与许可合规

[English](../dependencies.md) | 简体中文

Aster 的全部运行时第三方依赖均在 [runtime/dependencies.json](../../runtime/dependencies.json) 中按精确版本或提交的 **SHA-256** 锁定，并在 CMake 配置阶段自动下载到 `build/` 目录。本仓库不直接复制第三方源码树，所有上游许可证原文统一归档在 `licenses/{lib}/LICENSE`。

## 裁剪与隔离原则

所有经 Aster 适配的第三方依赖遵循三条统一约束：
1. **预算化内存分配**：全部动态分配路由至 Aster 实例分配器，禁止绕过预算直接调用全局 `malloc`/`new`。
2. **零隐式 OS 访问**：禁用隐式系统文件打开、后台线程、全局 locale 与系统根证书库。
3. **编译期彻底裁剪**：对应 CMake 开关为 `OFF` 时，不下载、不编译也不链接该依赖。

## 运行时依赖与许可证映射

| 依赖库 | 锁定版本 | 用途与裁剪 | 控制开关 | 上游许可证 |
| --- | --- | --- | --- | --- |
| **miniz** | `3.0.2` | `.astp` ZIP 中央目录、`STORE`/`DEFLATE` 流式读取与 CRC；关闭写归档/stdio/zlib 兼容接口。 | 必选（`aster`） | [licenses/miniz/LICENSE](../../licenses/miniz/LICENSE) (MIT) |
| **XJS** | `1d1b4945`（`shezw/xjs`） | 默认纯 C11 脚本引擎（ES2022+、内联缓存 VM、`.xjb` ROM 字节码、ES Modules、Promise、BigInt、结构化克隆；Aster 宿主适配层位于 `src/script/xjs_compat/`），全量路由至 Aster 预算分配器与平台时钟/时区钩子（`XJS_ASTER_EMBED=1`、`XJS_NO_JIT=1`）。 | `ASTER_BUILD_DOCUMENT`（默认 `ASTER_JS_ENGINE=XJS`） | [licenses/xjs/LICENSE](../../licenses/xjs/LICENSE) (BSD-3-Clause) |
| **QuickJS** *（可选对照）* | `2026-06-04`（`shezw/quickjs@d80b4aa4`） | 可选对照 JS 引擎（`-DASTER_JS_ENGINE=QUICKJS`），同时提供共享的独立 `dtoa`/`libregexp`/`libunicode` 基础例程（`aster_dtoa`、`aster_unicode`）；关闭 `quickjs-libc`/OS/std/Atomics。 | `ASTER_BUILD_DOCUMENT` | [licenses/quickjs/LICENSE](../../licenses/quickjs/LICENSE) (MIT) |
| **Roman** | `3855e99f`（`shezw/roman`） | 默认纯 C11 2D 软件矢量光栅化、像素合成、渐变/图案采样与圆角阴影覆盖率（`roman_shadow.c`）；零外部依赖，支持 ARM NEON / x86 SSE2 行核。 | `ASTER_BACKEND_ROMAN`（默认 `ON`）/ `ASTER_BUILD_GRAPHICS` | [licenses/roman/LICENSE](../../licenses/roman/LICENSE) (BSD-3-Clause) |
| **XFont** | `f6872165`（`shezw/XFont`） | 默认纯 C11 流式 SFNT/TTC/CFF/WOFF1/WOFF2 解析、Unicode 18.0.0 属性与 NFC、OpenType `GDEF`/`GSUB`/`GPOS` 整形（`MCU_OPTIMIZE=ON` 下启用 `XFONT_LITE` 名义字形裁剪），以及基于 Roman 的字形/COLRv0/CBDT 光栅化（走 Aster 预算分配器 `XFONT_NO_STDLIB_ALLOC=1`）；彻底替代 FreeType 与 HarfBuzz。 | `ASTER_BUILD_GRAPHICS` | [licenses/xfont/LICENSE](../../licenses/xfont/LICENSE) (BSD-3-Clause) |
| **Cairo** *（可选对照）* | `1.18.6` (`018b3424`) | 历史对照用 Image surface 与 CPU 路径绘制；关闭 X11/PDF/SVG/字体后端与 mutex。 | `ASTER_BACKEND_CAIRO`（默认 `OFF`） | [licenses/cairo/LICENSE](../../licenses/cairo/LICENSE) (LGPL-2.1 / MPL-1.1) |
| **Pixman** *（可选对照）* | `0.46.4` | Cairo/ThorVG 对照后端的像素合成与采样；显式所有权与 TLS 清理。 | `ASTER_BACKEND_CAIRO` / `ASTER_BACKEND_THORVG`（默认 `OFF`） | [licenses/pixman/LICENSE](../../licenses/pixman/LICENSE) (MIT) |
| **ThorVG** *（可选对照）* | `1.1.2` (`b004a778`) | 历史对照用 CPU C API 与 raw image loader；关闭线程、GPU、SVG/Lottie/字体/动画解析；实例域分配器。 | `ASTER_BACKEND_THORVG`（默认 `OFF`） | [licenses/thorvg/LICENSE](../../licenses/thorvg/LICENSE) (MIT) |
| **Brotli** | `1.2.1` | 仅解码器（`common` + `dec`，共享 `aster_brotli` 库），用于 XFont WOFF2 字体与 HTTP `br` 解压；不含编码器与 CLI。 | `WOFF2_ENABLE` / `ASTER_HTTP_BROTLI` | [licenses/brotli/LICENSE](../../licenses/brotli/LICENSE) (MIT) |
| **ICU（BiDi 切片）** | `79.1` | 仅 6 个 common 源文件与内置 Unicode 属性表实现 BiDi 与镜像，不链接完整 `icudt`。 | `ASTER_BUILD_GRAPHICS` | [licenses/icu/LICENSE](../../licenses/icu/LICENSE) (Unicode-3.0) |
| **libunibreak** | `8.0` | Unicode 17 断行、分词与字素边界。 | `ASTER_BUILD_GRAPHICS` | [licenses/libunibreak/LICENSE](../../licenses/libunibreak/LICENSE) (Zlib) |
| **libpng** | `1.6.58` | 走实例分配器的流式 PNG 解码。 | `ASTER_BUILD_GRAPHICS` | [licenses/libpng/LICENSE](../../licenses/libpng/LICENSE) (libpng-2.0) |
| **zlib** | `1.3.2` | 供 libpng 与 HTTP 解压使用。 | `ASTER_BUILD_GRAPHICS` / `NET_ENABLE` | [licenses/zlib/LICENSE](../../licenses/zlib/LICENSE) (Zlib) |
| **libjpeg-turbo** | `3.2.1` | 流式扫描行直接解码进 Aster 位图（保留原生 SIMD 或标量）。 | `ASTER_BUILD_GRAPHICS` | [licenses/libjpeg-turbo/LICENSE](../../licenses/libjpeg-turbo/LICENSE) (IJG / BSD-3 / Zlib) |
| **libwebp** | `1.6.0` | 静态 WebP 图像解码器。 | `WEBP_ENABLE` | [licenses/libwebp/LICENSE](../../licenses/libwebp/LICENSE) (BSD-3-Clause) |
| **Expat** | `2.10.0` | UTF-8 XML 解析（含命名空间）；禁用外部 DTD/实体 I/O，强制平台随机数加盐。 | `XML_ENABLE` | [licenses/expat/LICENSE](../../licenses/expat/LICENSE) (MIT) |
| **llhttp** | `9.4.4` | 生成的 C HTTP/1.1 解析器，HTTP 与 WebSocket 握手共用，零隐式堆分配。 | `NET_ENABLE` | [licenses/llhttp/LICENSE](../../licenses/llhttp/LICENSE) (MIT) |
| **Mbed TLS** | `4.1.2` | TLS 客户端、可选 DTLS 1.2 / SRTP（`ASTER_RTC_ENABLE`）与 TF-PSA-Crypto（非 MCU 构建扩至 256 个 PSA 密钥槽）；PSA 状态实例隔离、Aster 分配器、显式 CA/时钟/熵，以及 `ESP_PLATFORM` 下自动 `aster_tls4_` 符号隔离（`tools/namespace_tls.py`）。 | `TLS_ENABLE` | [licenses/mbedtls/LICENSE](../../licenses/mbedtls/LICENSE) (Apache-2.0 / GPL-2.0-or-later) |
| **libopus** | `1.5.2` | 可选内置 C11 WebRTC 引擎的可移植 Opus 音频编解码器（支持带内 FEC 与 PLC）；在 `MCU_OPTIMIZE`、`ESP_PLATFORM` 或交叉编译下自动切换定点/无 SIMD/伪栈模式。 | `ASTER_RTC_ENABLE` & `NET_ENABLE` & `TLS_ENABLE` & `ASTER_RTC_OPUS_ENABLE` | [licenses/opus/LICENSE](../../licenses/opus/LICENSE) (BSD-3-Clause) |
| **Unicode 数据** | WHATWG / UCD | URL IDNA/属性表与 HTML 命名实体数据。 | 内置 | [licenses/unicode/LICENSE](../../licenses/unicode/LICENSE) (Unicode-3.0) |
| **Noto Sans（ASCII 子集）** | Regular（106 字形，8.9 KiB） | 内嵌最小回退字体（`src/text/builtin_font.c`，由 `tools/subset_fallback_font.py` 生成）。 | `ASTER_BUILD_GRAPHICS` | SIL Open Font License 1.1 |

## 系统外部库与再分发说明

- **桌面开发宿主**：仅在 `ASTER_HEADLESS_ONLY=OFF` 时链接系统 SDL2 ≥ 2.0.22。
- **复用系统共享库**：嵌入式 Linux 平台可通过 `-DASTER_USE_EXTERNAL_LIBS=ON`（或按库开关如 `-DASTER_USE_EXTERNAL_PNG=ON`、`-DASTER_USE_EXTERNAL_JPEG=ON`、`-DASTER_USE_EXTERNAL_CAIRO=ON`）链接预装共享库，详见 [CMake 裁剪配置](api/embedded/cmake-profiles.md)。
- **二进制再分发提示**：Aster 原创源码、XJS、Roman 与 XFont 均采用 BSD-3-Clause；分发编译产物或固件时，须按实际启用的依赖履行对应上游许可义务（例如 Mbed TLS 的 Apache-2.0、ICU 的 Unicode 许可，以及显式开启对照后端时 Cairo 的 LGPL-2.1/MPL-1.1）。
