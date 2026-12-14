# CMake Build Profiles & Trimming Quick Reference

English | [简体中文](../../zh-CN/api/embedded/cmake-profiles.md)

## Preset Pruning Profiles (`-DASTER_PROFILE`)

Select a pre-validated feature bundle via `-DASTER_PROFILE=<name>` (`runtime/profiles.cmake`). Explicit `-D<OPTION>=ON|OFF` command-line flags always take precedence over profile defaults:

| Profile | Target Tier | Graphics / Media / Services Summary |
| --- | --- | --- |
| `CUSTOM` *(default)* | Backward-compatible | Preserves canonical per-option defaults. |
| `MCU_MINIMAL` | Minimal MCU | Headless, ThorVG, `MCU_OPTIMIZE=ON`, `EMB_ENABLE=ON`; disables Cairo, GPU, SVG, XML, Net, SQLite, backdrop-filter, WOFF2, WebP, Media (`NONE`). |
| `EMBEDDED_LITE` | Lightweight Embedded UI | Same minimal base as `MCU_MINIMAL`, with `USE_AUDIO_SOLUTION=TINY` & `USE_VIDEO_SOLUTION=TINY` (`GPU=OFF`). |
| `EMBEDDED_UI` | Embedded Linux HMI | Headless, Cairo + GPU (`ASTER_BACKEND_GPU=ON`), SVG, XML, backdrop-filter, WOFF2, WebP, HTTP/WS/TLS, EMB, SQLite storage, `USE_{AUDIO,VIDEO}_SOLUTION=MID`. |
| `DESKTOP_FULL` | Full Desktop Dev Host | SDL2, Cairo + ThorVG + GPU (`ASTER_BACKEND_GPU=ON`), SVG/XML, Net/TLS, Storage + IndexedDB, `USE_{AUDIO,VIDEO}_SOLUTION=FULL`. |

## Core Feature Switches

| Option | Default | Effect |
| --- | :-: | --- |
| `ASTER_BUILD_ALPHA` | `ON` | Build runtime libraries & desktop hosts (`runtime/`). |
| `ASTER_BUILD_DOCUMENT` | `ON` | Build HTML/DOM/CSS/QuickJS (`aster_html`, `aster_css`, `aster_script`). |
| `ASTER_BUILD_GRAPHICS` | `ON` | Build text, image, graphics & view modules (`aster_graphics`, `aster_view`). |
| `ASTER_BUILD_PLAYGROUNDS` | `ON` | Build independent Cairo, ThorVG, and PBT experimental benches (`Playground/`). |
| `ASTER_HEADLESS_ONLY` | `OFF` | Omit SDL2 and desktop window linkage; keep software rendering & Meditation. |
| `ASTER_BACKEND_CAIRO` / `ASTER_BACKEND_THORVG` | `ON` / `ON` | Select one or both CPU graphics backends. |
| `ASTER_BACKEND_GPU` | Auto (`ON` on host/Linux, `OFF` on MCU) | Enable vendor-neutral `ASTER_GPU` backend (`ASTER_GPU_METAL`, `ASTER_GPU_GL`, `ASTER_GPU_GLES`, `ASTER_GPU_VULKAN`). At least one of Cairo/ThorVG/GPU must be `ON` when `ASTER_BUILD_GRAPHICS=ON`. |
| `ENABLE_SHARED_ASTER` | `OFF` | Build `libaster.so` and `libqjs.so` as shared libraries (PIC enabled). |
| `ENABLE_CMD_CONSOLE` | `OFF` | Build interactive `--console` JS REPL and `aster.capture()` in desktop host. |
| `MCU_OPTIMIZE` | `OFF` | Enable MCU performance profile (full FreeType text layout + low-memory font stream tier). |
| `ASTER_BUILTIN_DEBUG_INFO` | `LINES` | Built-in JS bytecode debug level (`LINES`, `FULL`, `NONE`). |
| `NET_ENABLE` | `OFF` | Master switch for network services (`HTTP_ENABLE=ON`, `WEBSOCKET_ENABLE=OFF`, `TLS_ENABLE=OFF`, `ASTER_DNS_PROFILE=SYSTEM\|GLOBAL\|APAC`). |
| `EMB_ENABLE` | `ON` | Master switch for the standardized Embedded Bridge (`aster.emb` + `AsterRing`; `EMB_MOCK_ENABLE=ON` builds desktop mock providers). |
| `USE_AUDIO_SOLUTION` / `USE_VIDEO_SOLUTION` | `TINY` / `TINY` | Media ABI solution tier (`NONE`, `TINY`, `MID`, `FULL`); `AsterAudioMixer` compiles in `MID`/`FULL`. |
| `ASTER_INSPECTOR_ENABLE` | `OFF` | Compile lightweight Remote Inspector protocol, built-in Web DevTools, and 64-frame structured profiler (`OFF` = zero compiled code/symbols). |
| `ASTER_MAX_FPS` / `ASTER_FIXED_JS_FRAMES` | `120` / `0` | DFPS compile-time max FPS (`1..1000`) and optional compile-time hard lock for JS `requestAnimationFrame` (`0` = follow dynamic FPS). |
| `ASTER_ENABLE_INSTALL` | Top-level `ON` | Generate standard CMake `install()` rules and relocatable `find_package(Aster)` (`Aster::*` targets). |
| `XML_ENABLE` / `SVG_ENABLE` | `ON` / `ON` | Toggle Expat XML DOM and SVG vector/image support independently. |
| `BACKDROP_FILTER_ENABLE` | `ON` | Toggle CSS `backdrop-filter` sampling & filtering. |
| `WOFF2_ENABLE` / `WEBP_ENABLE` | Auto | Toggle Brotli WOFF2 font decoding and static WebP decoding. |
| `ASTER_INDEXED_DB` / `ASTER_SYSTEM_INTL` | Auto | Toggle IndexedDB support and system ICU `Intl` integration. |
| `ASTER_USE_EXTERNAL_LIBS` | `OFF` | Link prebuilt/system shared libs (`ASTER_USE_EXTERNAL_{CAIRO,PIXMAN,FREETYPE,PNG,ZLIB,JPEG,EXPAT}`). |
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
  -DASTER_BACKEND_CAIRO=ON -DASTER_BACKEND_THORVG=OFF \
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
