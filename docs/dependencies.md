# Dependencies & Licensing

English | [简体中文](zh-CN/dependencies.md)

Every runtime dependency in Aster is **pinned by exact release version or commit SHA-256** in [runtime/dependencies.json](../runtime/dependencies.json) and fetched into your local `build/` directory at CMake configure time. No third-party source trees are vendored into this repository, and every upstream license is preserved under `licenses/{lib}/LICENSE`.

## Trimming & Isolation Policy

All adapted dependencies follow three strict rules:
1. **Budgeted Memory**: All dynamic allocations route through the Aster instance allocator (no silent `malloc`/`new` bypass).
2. **Zero Implicit OS Access**: No hidden system file opens, ambient threads, locale globals, or OS certificate stores.
3. **Compile-Time Stripping**: Optional dependencies are never downloaded, compiled, or linked when their CMake switch is `OFF`.

## Runtime Dependencies & License Map

| Library | Pinned Version | Role & Trimming | CMake Gate | Upstream License |
| --- | --- | --- | --- | --- |
| **miniz** | `3.0.2` | `.astp` ZIP central directory, `STORE`/`DEFLATE` streaming, CRC; write/stdio/zlib-compat APIs disabled. | Always (`aster`) | [licenses/miniz/LICENSE](../licenses/miniz/LICENSE) (MIT) |
| **QuickJS** | `2026-06-04` (`shezw/quickjs@d80b4aa4`) | Core JS engine (ES2022+, RegExp, Modules, Promise, BigInt) aligned with upstream `bellard/quickjs@3d5e064`; `quickjs-libc`/OS/std/Atomics disabled; adapted OOM & module hooks; desktop builds (`ASTER_DESKTOP_ENABLE=ON && !MCU_OPTIMIZE`) enable `CONFIG_LAZY_COMPILE=1` gated at runtime via `JS_SetLazyCompile()` for Desktop-tier instances only (`CONFIG_LAZY_COMPILE=0` on MCU/non-desktop/ROM compiler). | `ASTER_BUILD_DOCUMENT` | [licenses/quickjs/LICENSE](../licenses/quickjs/LICENSE) (MIT) |
| **Cairo** | `1.18.6` (`018b3424`) | Image surface & CPU path rasterizer; X11/PDF/SVG/font backends & mutexes disabled. | `ASTER_BACKEND_CAIRO` | [licenses/cairo/LICENSE](../licenses/cairo/LICENSE) (LGPL-2.1 / MPL-1.1) |
| **Pixman** | `0.46.4` | Pixel compositing & sampling for Cairo; explicit ownership & TLS cleanup. | `ASTER_BACKEND_CAIRO` | [licenses/pixman/LICENSE](../licenses/pixman/LICENSE) (MIT) |
| **ThorVG** | `1.1.2` (`b004a778`) | CPU C API & raw image loader; threads, GPU, SVG/Lottie/font/animation loaders disabled; instance-scoped allocator. | `ASTER_BACKEND_THORVG` | [licenses/thorvg/LICENSE](../licenses/thorvg/LICENSE) (MIT) |
| **FreeType** | `2.15.0` | A8 glyph rasterization (TrueType/CFF/SFNT) over Aster random-access streams; CFF subroutine streaming. | `ASTER_BUILD_GRAPHICS` | [licenses/freetype/LICENSE](../licenses/freetype/LICENSE) (FTL / GPLv2) |
| **Brotli** | `1.2.1` | Decoder-only (`common` + `dec`, shared `aster_brotli` library) for WOFF2 web fonts & HTTP `br` decompression; encoder/CLI omitted. | `WOFF2_ENABLE` / `ASTER_HTTP_BROTLI` | [licenses/brotli/LICENSE](../licenses/brotli/LICENSE) (MIT) |
| **HarfBuzz** | `15.1.0` | Full OpenType complex script shaping (Latin, CJK, Arabic, Indic, Hebrew, SE Asian, variable fonts); non-shaping surfaces trimmed. | `ASTER_BUILD_GRAPHICS` | [licenses/harfbuzz/LICENSE](../licenses/harfbuzz/LICENSE) (MIT) |
| **ICU (BiDi slice)** | `79.1` | Six common source files + embedded Unicode properties for BiDi & mirroring; no full `icudt` bundle. | `ASTER_BUILD_GRAPHICS` | [licenses/icu/LICENSE](../licenses/icu/LICENSE) (Unicode-3.0) |
| **libunibreak** | `8.0` | Unicode 17 line, word, and grapheme cluster boundaries. | `ASTER_BUILD_GRAPHICS` | [licenses/libunibreak/LICENSE](../licenses/libunibreak/LICENSE) (Zlib) |
| **libpng** | `1.6.58` | Streaming PNG decode over Aster allocator. | `ASTER_BUILD_GRAPHICS` | [licenses/libpng/LICENSE](../licenses/libpng/LICENSE) (libpng-2.0) |
| **zlib** | `1.3.2` | Inflate support for libpng & HTTP content-coding. | `ASTER_BUILD_GRAPHICS` / `NET_ENABLE` | [licenses/zlib/LICENSE](../licenses/zlib/LICENSE) (Zlib) |
| **libjpeg-turbo** | `3.2.1` | Streaming JPEG scanline decode directly into Aster bitmaps (native SIMD or scalar). | `ASTER_BUILD_GRAPHICS` | [licenses/libjpeg-turbo/LICENSE](../licenses/libjpeg-turbo/LICENSE) (IJG / BSD-3 / Zlib) |
| **libwebp** | `1.6.0` | Static WebP image decoder only. | `WEBP_ENABLE` | [licenses/libwebp/LICENSE](../licenses/libwebp/LICENSE) (BSD-3-Clause) |
| **Expat** | `2.10.0` | UTF-8 XML parser with namespaces; external DTD/entity I/O disabled; platform entropy salt required. | `XML_ENABLE` | [licenses/expat/LICENSE](../licenses/expat/LICENSE) (MIT) |
| **llhttp** | `9.4.4` | Generated C HTTP/1.1 parser shared by HTTP and WebSocket upgrades; zero implicit heap allocation. | `NET_ENABLE` | [licenses/llhttp/LICENSE](../licenses/llhttp/LICENSE) (MIT) |
| **Mbed TLS** | `4.1.2` | Client TLS + optional DTLS 1.2 / SRTP (`ASTER_RTC_ENABLE`) + TF-PSA-Crypto (256 PSA key slots on non-MCU builds); instance-scoped PSA state, Aster allocator, explicit CA/clock/entropy, and automatic `aster_tls4_` symbol isolation on `ESP_PLATFORM` (`tools/namespace_tls.py`). | `TLS_ENABLE` | [licenses/mbedtls/LICENSE](../licenses/mbedtls/LICENSE) (Apache-2.0 / GPL-2.0-or-later) |
| **libopus** | `1.5.2` | Portable Opus audio codec for the optional built-in C11 WebRTC engine (in-band FEC & PLC); auto-switches to fixed-point / no-intrinsics / pseudostack under `MCU_OPTIMIZE`, `ESP_PLATFORM`, or cross-compiling. | `ASTER_RTC_ENABLE` & `NET_ENABLE` & `TLS_ENABLE` & `ASTER_RTC_OPUS_ENABLE` | [licenses/opus/LICENSE](../licenses/opus/LICENSE) (BSD-3-Clause) |
| **Unicode Data** | WHATWG / UCD | URL IDNA/property tables and HTML named character entities. | Built-in | [licenses/unicode/LICENSE](../licenses/unicode/LICENSE) (Unicode-3.0) |
| **Noto Sans (ASCII subset)** | Regular (106 glyphs, 8.9 KiB) | Built-in minimal fallback font (`src/text/builtin_font.c`, generated via `tools/subset_fallback_font.py`). | `ASTER_BUILD_GRAPHICS` | SIL Open Font License 1.1 |

## External Prebuilt Libraries & Host Tools

- **Desktop Dev Host**: SDL2 ≥ 2.0.22 is linked from the host system only when `ASTER_HEADLESS_ONLY=OFF`.
- **Prebuilt Shared Libraries**: Embedded Linux targets that already ship system libraries can opt into `-DASTER_USE_EXTERNAL_LIBS=ON` (or per-library flags such as `-DASTER_USE_EXTERNAL_CAIRO=ON`, `-DASTER_USE_EXTERNAL_FREETYPE=ON`, etc.). See [CMake Build Profiles](api/embedded/cmake-profiles.md).
- **Redistribution Note**: Aster's original code is BSD-3-Clause. When distributing compiled binaries or firmware, fulfill the notice and redistribution obligations of whichever optional libraries you compile in (notably Cairo's LGPL-2.1/MPL-1.1, FreeType's FTL, Mbed TLS's Apache-2.0, and ICU's Unicode license).
