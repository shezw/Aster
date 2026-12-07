# CMake Build Profiles & Trimming Quick Reference

English | [简体中文](../../zh-CN/api/embedded/cmake-profiles.md)

## Core Feature Switches

| Option | Default | Effect |
| --- | :-: | --- |
| `ASTER_BUILD_ALPHA` | `ON` | Build runtime libraries & desktop hosts (`runtime/`). |
| `ASTER_BUILD_DOCUMENT` | `ON` | Build HTML/DOM/CSS/QuickJS (`aster_html`, `aster_css`, `aster_script`). |
| `ASTER_BUILD_GRAPHICS` | `ON` | Build text, image, graphics & view modules (`aster_graphics`, `aster_view`). |
| `ASTER_BUILD_PLAYGROUNDS` | `ON` | Build independent Cairo, ThorVG, and PBT experimental benches (`Playground/`). |
| `ASTER_HEADLESS_ONLY` | `OFF` | Omit SDL2 and desktop window linkage; keep software rendering & Meditation. |
| `ASTER_BACKEND_CAIRO` / `ASTER_BACKEND_THORVG` | `ON` / `ON` | Select one or both CPU graphics backends. |
| `ENABLE_SHARED_ASTER` | `OFF` | Build `libaster.so` and `libqjs.so` as shared libraries (PIC enabled). |
| `ENABLE_CMD_CONSOLE` | `OFF` | Build interactive `--console` JS REPL and `aster.capture()` in desktop host. |
| `MCU_OPTIMIZE` | `OFF` | Enable MCU performance profile (full FreeType text layout + low-memory font stream tier). |
| `ASTER_BUILTIN_DEBUG_INFO` | `LINES` | Built-in JS bytecode debug level (`LINES`, `FULL`, `NONE`). |
| `NET_ENABLE` | `OFF` | Master switch for network services (`HTTP_ENABLE=ON`, `WEBSOCKET_ENABLE=OFF`, `TLS_ENABLE=OFF`). |
| `EMB_ENABLE` | `ON` | Master switch for the standardized Embedded Bridge (`aster.emb` + `AsterRing`; `EMB_MOCK_ENABLE=ON` builds desktop mock providers). |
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
