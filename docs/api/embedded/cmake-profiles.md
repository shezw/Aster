# CMake Build Profiles & Trimming Quick Reference

English | [简体中文](../../zh-CN/api/embedded/cmake-profiles.md)

## Preset Pruning Profiles (`-DASTER_PROFILE`)

Select a pre-validated feature bundle via `-DASTER_PROFILE=<name>` (`runtime/profiles.cmake`). Explicit `-D<OPTION>=ON|OFF` command-line flags always take precedence over profile defaults:

| Profile | Target Tier | Graphics / Media / Services Summary |
| --- | --- | --- |
| `CUSTOM` *(default)* | Backward-compatible | Preserves canonical per-option defaults (`ASTER_BACKEND_ROMAN=ON`, `ASTER_BACKEND_CAIRO=OFF`, `ASTER_BACKEND_THORVG=OFF`, and `ASTER_DESKTOP_ENABLE=ON` on native macOS/Linux when `MCU_OPTIMIZE=OFF`). |
| `MCU_MINIMAL` | Minimal MCU | Headless, pure-C11 **Roman** + **XFont Lite** (`MCU_OPTIMIZE=ON`), `ASTER_DESKTOP_ENABLE=OFF`, `ASTER_PBT_JIT_ENABLE=OFF`, `EMB_ENABLE=ON`; disables Cairo, ThorVG, GPU, SVG, XML, Net, HTTP Brotli, WebRTC (`ASTER_RTC_ENABLE=OFF`), SQLite, POSIX storage, System Intl, backdrop-filter, WOFF2, WebP, Media (`NONE`). |
| `EMBEDDED_LITE` | Lightweight Embedded UI | Same minimal Roman + XFont Lite base as `MCU_MINIMAL` (`ASTER_DESKTOP_ENABLE=OFF`, `ASTER_PBT_JIT_ENABLE=OFF`, `ASTER_HTTP_BROTLI=OFF`, `ASTER_RTC_ENABLE=OFF`), with `USE_AUDIO_SOLUTION=TINY` & `USE_VIDEO_SOLUTION=TINY` (`GPU=OFF`). |
| `EMBEDDED_UI` | Embedded Linux HMI | Headless, `ASTER_DESKTOP_ENABLE=OFF`, Roman + GPU (`ASTER_BACKEND_GPU=ON`), XFont OpenType, `ASTER_PBT_JIT_ENABLE=ON`, SVG, XML, backdrop-filter, WOFF2, WebP, HTTP/WS/TLS + `ASTER_HTTP_BROTLI=ON`, `ASTER_RTC_ENABLE=ON`, EMB, SQLite storage, `USE_{AUDIO,VIDEO}_SOLUTION=MID`. |
| `DESKTOP_FULL` | Full Desktop Dev Host | SDL2, `ASTER_DESKTOP_ENABLE=ON`, Roman + GPU (`ASTER_BACKEND_GPU=ON`), XFont OpenType, `ASTER_PBT_JIT_ENABLE=ON`, SVG/XML, `ENABLE_IFRAME=ON`, Net/TLS + `ASTER_HTTP_BROTLI=ON`, `ASTER_RTC_ENABLE=ON`, Storage + IndexedDB, `USE_{AUDIO,VIDEO}_SOLUTION=FULL`. |

> **Mutual Exclusion Rule:** `ASTER_DESKTOP_ENABLE=ON` and `MCU_OPTIMIZE=ON` are mutually exclusive. Configuring both triggers a CMake `FATAL_ERROR`.

## Core Feature Switches

| Option | Default | Effect |
| --- | :-: | --- |
| `ASTER_DESKTOP_ENABLE` | Auto (`ON` on native macOS/Linux when `MCU_OPTIMIZE=OFF`) | Enables desktop-layer capabilities and sizing. Defaults `OFF` when `MCU_OPTIMIZE=ON` or cross-compiling (`CMAKE_CROSSCOMPILING`). Mutually exclusive with `MCU_OPTIMIZE=ON`. |
| `MCU_OPTIMIZE` | `OFF` | Explicit performance/size tradeoff mode for constrained targets: switches XFont text layout to `XFONT_LITE` nominal glyph mapping (pruning OpenType `GDEF`/`GSUB`/`GPOS` shaping tables) and reverse-prunes desktop/heavy defaults (`ASTER_DESKTOP_ENABLE`, `ASTER_BACKEND_GPU`, `WOFF2_ENABLE`, `ASTER_HTTP_BROTLI`, `WEBP_ENABLE`, `ASTER_PBT_JIT_ENABLE`, `ASTER_SYSTEM_INTL`, `ASTER_POSIX_STORAGE` all default `OFF`). |
| `ASTER_BUILD_ALPHA` | `ON` | Build runtime libraries & desktop hosts (`runtime/`). |
| `ASTER_BUILD_DOCUMENT` | `ON` | Build HTML/DOM/CSS/JS (`aster_html`, `aster_css`, `aster_script`). |
| `ASTER_JS_ENGINE` | `XJS` | Select the JavaScript engine backend: pure-C11 `XJS` (default, auto-discovered or fetched via `dependencies.json`) or `QUICKJS` (opt-in comparison baseline). |
| `ASTER_XJS_ROOT` | `""` *(auto-discovered / fetched)* | Optional local override path to a pure-C11 `xjs` checkout containing `include/xjs.h` and `src/xjs.c` (Aster's host adapter lives in `src/script/xjs_compat/`). |
| `ASTER_BUILD_GRAPHICS` | `ON` | Build text, image, graphics & view modules (`aster_graphics`, `aster_view`). |
| `ASTER_BUILD_PLAYGROUNDS` | `ON` | Build independent PBT (and opt-in Cairo/ThorVG) experimental benches (`Playground/`). |
| `ASTER_HEADLESS_ONLY` | `OFF` | Omit SDL2 and desktop window linkage; keep software rendering & Meditation. |
| `ASTER_BACKEND_ROMAN` | `ON` | Enable the default pure-C11 [Roman software backend](../graphics/scene-backends.md) (auto-fetched via `dependencies.json` or overridden with `ASTER_ROMAN_ROOT`). |
| `ASTER_XFONT_ROOT` | `""` *(auto-fetched)* | Optional local override path to a checkout containing `XFont.cmake` (otherwise auto-fetched via `dependencies.json`). |
| `ASTER_BACKEND_CAIRO` / `ASTER_BACKEND_THORVG` | `OFF` / `OFF` | Opt-in legacy CPU comparison backends (never downloaded or linked when `OFF`). |
| `ASTER_BACKEND_GPU` | Auto (`ON` on host/Linux, `OFF` under `MCU_OPTIMIZE`) | Enable vendor-neutral `ASTER_GPU` backend (`ASTER_GPU_METAL`, `ASTER_GPU_GL`, `ASTER_GPU_GLES`, `ASTER_GPU_VULKAN`). At least one of Roman/Cairo/ThorVG/GPU must be `ON` when `ASTER_BUILD_GRAPHICS=ON`. |
| `ASTER_PBT_JIT_ENABLE` | Auto (`OFF` on `XJS` / `MCU_OPTIMIZE`, `ON` on `QUICKJS`) | Compile on-device multi-arch QuickJS PBT native code emitters (`arm64`/`arm32`/`x86_64`/`riscv64`/`riscv32`). |
| `ENABLE_SHARED_ASTER` | `OFF` | Build `libaster.so` and `libqjs.so` as shared libraries (PIC enabled). |
| `ENABLE_CMD_CONSOLE` | `OFF` | Build interactive `--console` JS REPL and `aster.capture()` in desktop host. |
| `ASTER_BUILTIN_DEBUG_INFO` | `LINES` | Built-in JS bytecode debug level (`LINES`, `FULL`, `NONE`). |
| `NET_ENABLE` | `OFF` | Master switch for network services (`HTTP_ENABLE=ON`, `ASTER_HTTP_BROTLI` auto `ON` when `MCU_OPTIMIZE=OFF`, `WEBSOCKET_ENABLE=OFF`, `TLS_ENABLE=OFF`, `ASTER_DNS_PROFILE=SYSTEM\|GLOBAL\|APAC`). Non-MCU TLS builds scale PSA key slots to 256 for concurrent TLS connections. |
| `ASTER_HTTP_BROTLI` | Auto (`ON` when `NET_ENABLE=ON` & `HTTP_ENABLE=ON` & `MCU_OPTIMIZE=OFF`) | Compile HTTP `Content-Encoding: br` decompression via shared `aster_brotli` static library (shared with WOFF2 when both are enabled). |
| `EMB_ENABLE` | `ON` | Master switch for the standardized Embedded Bridge (`aster.emb` + `AsterRing`; `EMB_MOCK_ENABLE=ON` builds desktop mock providers). |
| `ASTER_RTC_ENABLE` | `OFF` (`ON` in `EMBEDDED_UI` / `DESKTOP_FULL`) | Compile the WebRTC 1.0 JS control plane (`RTCPeerConnection`, `RTCDataChannel`, `RTCRtp*`) and C11 `AsterRtcEngine` ABI (`include/aster/rtc.h`). When combined with `NET_ENABLE=ON` and `TLS_ENABLE=ON`, also compiles the portable built-in C11 WebRTC engine (`ASTER_RTC_BUILTIN_ENABLE=1`). |
| `ASTER_RTC_OPUS_ENABLE` | `ON` (when built-in WebRTC active) | Bundle portable BSD-3-Clause `libopus 1.5.2` for the built-in WebRTC engine (automatically switches to fixed-point / no-intrinsics / pseudostack under `MCU_OPTIMIZE`, `ESP_PLATFORM`, or cross-compiling). |
| `USE_AUDIO_SOLUTION` / `USE_VIDEO_SOLUTION` | `TINY` / `TINY` | Media ABI solution tier (`NONE`, `TINY`, `MID`, `FULL`); `AsterAudioMixer` compiles in `MID`/`FULL`. |
| `ASTER_INSPECTOR_ENABLE` | `OFF` | Compile lightweight Remote Inspector protocol, built-in Web DevTools, and 64-frame structured profiler (`OFF` = zero compiled code/symbols). |
| `ASTER_MAX_FPS` / `ASTER_FIXED_JS_FRAMES` | `120` / `0` | DFPS compile-time max FPS (`1..1000`) and optional compile-time hard lock for JS `requestAnimationFrame` (`0` = follow dynamic FPS). |
| `ASTER_ENABLE_INSTALL` | Top-level `ON` | Generate standard CMake `install()` rules and relocatable `find_package(Aster)` (`Aster::*` targets and `ASTER_PKG_*` metadata variables including `ASTER_PKG_DESKTOP_ENABLE`, `ASTER_PKG_GPU`, `ASTER_PKG_PBT_JIT`). |
| `XML_ENABLE` / `SVG_ENABLE` | `ON` / `ON` | Toggle Expat XML DOM and SVG vector/image support independently. |
| `ENABLE_IFRAME` | `OFF` | Compile optional HTML `<iframe>` L2 hybrid browsing context support (`ON` in `DESKTOP_FULL`, `OFF` in MCU/Embedded profiles; exposed via `ASTER_FEATURE_IFRAME`). |
| `BACKDROP_FILTER_ENABLE` | `ON` | Toggle CSS `backdrop-filter` sampling & filtering. |
| `WOFF2_ENABLE` / `WEBP_ENABLE` | Auto (`OFF` under `MCU_OPTIMIZE`) | Toggle Brotli WOFF2 font decoding and static WebP decoding. |
| `ASTER_INDEXED_DB` / `ASTER_SYSTEM_INTL` / `ASTER_POSIX_STORAGE` | Auto (`INTL`/`POSIX_STORAGE` `OFF` under `MCU_OPTIMIZE`) | Toggle IndexedDB support, system ICU `Intl` integration, and POSIX filesystem storage provider. |
| `ASTER_DESKTOP_JSC_EVAL` | `OFF` | Optional macOS-only `JavaScriptCore` desktop engine evaluation harness (`aster_desktop_jsc_eval`). Never compiled under `MCU_OPTIMIZE=ON` or cross-compiling; `XJS` remains the runtime's default JS engine. |
| `ASTER_USE_EXTERNAL_LIBS` | `OFF` | Link prebuilt/system shared libs (`ASTER_USE_EXTERNAL_{CAIRO,PIXMAN,PNG,ZLIB,JPEG,EXPAT}`). |
| `ASTER_SANITIZE` | `OFF` | Instrument runtime and adapted graphics vendors with ASan + UBSan. |

## Granular `aster.emb` Domain Trimming

Include `<aster/emb_config.h>` in board providers to guard SDK code against effective CMake domain toggles (generated from `tools/emb_catalog.py`):

- Master & mock toggles: `-DEMB_ENABLE=ON|OFF`, `-DEMB_MOCK_ENABLE=ON|OFF`.
- Per-domain toggles (all default `ON` when `EMB_ENABLE=ON`): `-DEMB_<DOMAIN>_ENABLE=ON|OFF` for `BLE`, `BT`, `WLAN`, `UART`, `I2C`, `SPI`, `GPIO`, `PWM`, `ADC`, `KV`, `STORAGE`, `DISPLAY`, `INPUT`, `POWER`, `IMU`, and `CUSTOM`.
- When `EMB_ENABLE=OFF`, neither the C core nor QuickJS bindings compile (`globalThis.aster?.emb === undefined`), completely independent of `NET_ENABLE`.

## Ready-to-Use Recipes

### 1. Embedded Subdirectory Integration (Headless Device + JS)
```cmake
add_subdirectory(vendor/Aster aster-build EXCLUDE_FROM_ALL)
add_library(board_uart STATIC uart_provider.c)
target_link_libraries(board_uart PRIVATE aster)

add_executable(board_app main.c)
target_link_libraries(board_app PRIVATE board_uart aster_script aster_posix)
```

### 2. Minimal Headless GUI (Single Backend, No Playgrounds, With Console)
```sh
cmake -S . -B build-hmi -DCMAKE_BUILD_TYPE=Release \
  -DASTER_BUILD_PLAYGROUNDS=OFF -DASTER_HEADLESS_ONLY=ON \
  -DASTER_BACKEND_ROMAN=ON -DASTER_BACKEND_GPU=OFF \
  -DENABLE_CMD_CONSOLE=ON -DEMB_MOCK_ENABLE=OFF
```

### 3. Full Networked Web Runtime (HTTPS + WSS)
```sh
cmake -S . -B build-net -DCMAKE_BUILD_TYPE=Release \
  -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DNET_ENABLE=ON -DHTTP_ENABLE=ON -DWEBSOCKET_ENABLE=ON -DTLS_ENABLE=ON
```

### 4. Standard `cmake --install` & `find_package(Aster)` Integration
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

Available exported targets (both in-tree and installed): `Aster::core`, `Aster::posix`, `Aster::html`, `Aster::css`, `Aster::script`, `Aster::graphics`, `Aster::text`, `Aster::view`, `Aster::posix_net`, `Aster::posix_storage`, `Aster::emb_mock`, and the umbrella `Aster::runtime`.
