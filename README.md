# Aster

![Aster](docs/album_covers/04-surreal-monolith-banner-16x4.jpg)

**A minimal, modern, embedded-first Web runtime engineered for severely resource-constrained devices.**

English | [简体中文](README.zh-CN.md)

**Upgrading to [v0.3.0](docs/releases/0.3.0.md)**

Adds the compile-prunable WebRTC 1.0 control plane (`include/aster/rtc.h`), optional portable built-in C11 WebRTC engine (ICE/STUN/DTLS-SRTP/SCTP/Opus), external live stream bridge (`AsterMediaLiveStream`), nonblocking UDP transport, WebSocket custom handshake headers, and native C realtime audio HAL helpers. Zero-initialize `AsterWebSocketConfig` and rebuild hosts alongside the runtime. Previous notes: [v0.2.0](docs/releases/0.2.0.md).

---

Aster runs modern HTML, CSS, JavaScript, Canvas 2D, and SVG inside a single, deterministic C11 runtime with explicit memory budgets (4–16 MiB), zero operating-system assumptions, pluggable 2D hardware acceleration, and a first-class binary acceleration pipeline.

Rather than shrinking a desktop browser, Aster is built from the ground up for embedded HMIs, industrial panels, kiosks, smart appliances, and low-footprint Edge/RTOS/Linux hosts—while staying faithful to modern Web standards.

## Why Aster

| Pillar | What Aster Provides |
| --- | --- |
| **Binary Acceleration** | Streaming `.astp` app packages, precompiled `.astbc` ROM bytecode (**7.6×** faster JS cold load), **Kernel SLOT ABI v1** (`.astb`) static DOM blueprints + batch opcodes, **`.astf`** static bitmap fonts, and **PBT** (`CSSB` / `JSB` / `PBTB` + multi-arch `NATV` emitters) for zero-parse cold start and native-grade updates. |
| **Embedded-First Core** | Pure C11 core with zero POSIX/SDL/RTOS assumptions (`AsterPlatform` + `AsterSyncOps`), single-owner-thread scheduling with opt-in cooperative turn budgets (`aster_pump_turn()`), **Dynamic FPS (DFPS)** unified pacer (`0..120/MAX`), hard per-instance memory tiers (`<= 8 MiB` constrained / `<= 16 MiB` standard / `> 16 MiB` desktop) with `aster_budget_tier()` & `aster_build_info()`, preset `ASTER_PROFILE` (`ASTER_DESKTOP_ENABLE` vs `MCU_OPTIMIZE` reverse pruning) + `find_package(Aster)`, **`aster.emb` + zero-RMW `AsterRing`**, **Modular 7-module Media ABI v1 + External Live Streams + zero-malloc `AsterAudioMixer`**, **prunable WebRTC 1.0 & portable built-in C11 engine (ICE/STUN/DTLS-SRTP/SCTP/Opus)**, spatial/rotary focus & host IME, headless **Meditation**, and compile-gated **Remote Inspector & native dual-window DevTools**. |
| **Predictable Rendering** | Core Layer Compositor (`SolidColorLayer`, `ContentLayer`, `DirectTextureLayer`, root & container `ScrollWindowLayer`), local partial repaints, **`--aster-*` Policy-Enforced Alignment**, opt-in classic scrollbars, **Porcelain & Celadon Native UI** (color/calendar/iOS 3D time wheel pickers, adaptive sheets, `<audio>`/`<video>` controls, custom `appearance: none` controls), pure-C11 **Roman** default 2D software backend (with opt-in **Cairo/Pixman** & **ThorVG** comparison baselines), a vendor-neutral **GPU Backend (`ASTER_GPU` — Metal / OpenGL ES 3.0 / OpenGL 3.3 / Vulkan 1.1+)**, and a **2D Hardware Acceleration ABI** (`acc2d.h`). |
| **Modern Web Coverage** | Self-written HTML5/CSS/Layout engines + default pure-C11 **XJS** (with opt-in **QuickJS** comparison baseline): ES2025 JSON modules, `blob:` URLs, `crypto.randomUUID()` & `crypto.subtle.digest()`, `requestIdleCallback`, CSS Grid, Flexbox, Table (`table-layout: fixed`), `position: sticky`, `@layer`, `@container`, Filters & `filter` animations, Shadows, WAAPI (`commitStyles`), Shadow DOM, Custom Elements, `contenteditable`, Observers, Canvas 2D, Inline/External SVG, Fetch/Streams/WebSocket/TLS/Brotli, Storage/IndexedDB, pure-C11 **XFont** (SFNT/CFF/WOFF1/WOFF2 + OpenType shaping) + ICU BiDi + `Intl`, PNG/JPEG/WebP. |

## Measured Footprint & Startup

Controlled cross-engine benchmark on an interactive card-list workload (`800×480` viewport, local `0 ms` delay):

| Engine / Runtime | Cold Start (20 rows, P50) | Warm Start (20 rows, P50) | Peak RSS (20 / 200 rows) |
| --- | ---: | ---: | ---: |
| **Aster (macOS, Cairo / ThorVG)** | **24.9–25.3 ms** | **16.9 ms** | **22.5 / 26.7 MiB** |
| **Aster (Linux, Cairo / ThorVG)** | 349–354 ms\* | **8.3–8.5 ms** | **21.8 / 25.1 MiB** |
| WebKit (`WKWebView`, macOS) | 310.1 ms | 310.3 ms | 118.3 MiB† |
| Blink (Chrome Headless, macOS) | 387.3 ms | 366.4 ms | 694.1 / 695.0 MiB |

*\* Linux container cold wall-clock includes first loopback setup (~45 ms CPU time).*  
*† WebKit host RSS excludes separate XPC WebContent / Networking / GPU subprocesses.*

- **12×–15× faster cold start** and **26×–37× lower peak RSS** than mainstream desktop engines on the same workload.
- **0 crashes / 0 hangs across 400 live runs** of 100 public websites (80 dev + 20 blind × 4 desktop configurations). See [Web Coverage](docs/web-coverage.md) for full details and honest boundaries.

## Quick Start

### Prerequisites

- CMake ≥ 3.20, C11 / C++14 toolchain
- Python ≥ 3.10 (with `venv` / `pip`), `curl`
- SDL2 development library (`brew install sdl2` on macOS, `libsdl2-dev` on Debian/Ubuntu) — *not required when building with `-DASTER_HEADLESS_ONLY=ON`*

First configure downloads pinned, SHA-256-verified third-party sources into `build/` without modifying system libraries.

### Build & Run the Runtime

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DASTER_BUILD_PLAYGROUNDS=OFF
cmake --build build -j 6
ctest --test-dir build --output-on-failure

# Run an interactive Web app on the default pure-C11 Roman backend or GPU (Metal / OpenGL / GLES / Vulkan)
./build/runtime/aster_view_demo --app build/runtime/range-fixtures/app --backend roman
./build/runtime/aster_view_demo --app build/runtime/range-fixtures/app.astp --backend roman
./build/runtime/aster_view_demo --app build/runtime/range-fixtures/app --backend gpu
```

### Headless Meditation & Interactive JS Console

Run Aster with zero window-system or SDL dependency, inspect the DOM interactively, and capture PNG frames:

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

### Minimal Core-Only Build (No Graphics / No SDL)

```sh
cmake -S . -B build-core -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DASTER_BUILD_GRAPHICS=OFF -DASTER_BUILD_DOCUMENT=OFF
cmake --build build-core -j 6
ctest --test-dir build-core --output-on-failure
```

### Playground Benchmarks (Cairo, ThorVG, PBT)

Aster keeps its experimental graphics and binary-acceleration workbenches directly in `Playground/`:

```sh
cmake -S . -B build-play -DCMAKE_BUILD_TYPE=Release
cmake --build build-play -j 6
./build-play/Playground/Cairo/cairo_play_native --scene curves_morph
./build-play/Playground/ThorVG/thorvg_play_native --scene curves_morph
```

See [Playground/PBT/README.md](Playground/PBT/README.md) for the `CSSB` / `JSB` / `PBTB` Prebuilt Binary Turbo workbench.

## Repository Layout

| Path | Purpose |
| --- | --- |
| `include/aster/` | Public C11 headers (`aster.h`, `document.h`, `script.h`, `view.h`, `input.h`, `graphics.h`, `gpu.h`, `acc2d.h`, `emb.h`, `ring.h`, `media.h`, `audio_mixer.h`, `inspector.h`, `net.h`, `slot_abi.h`, ...) |
| `src/` | Core C11 implementation (core, resource, html, dom, css, script, view, text, image, graphics, canvas, svg, xml, net, emb, inspector) |
| `runtime/` & `cmake/` | CMake module assembly, `ASTER_PROFILE` presets, `install()` / `find_package(Aster)` packaging, and pinned `dependencies.json` |
| `platform/` & `host/` | Reference POSIX / SDL2 / Meditation platform adapters and CLI hosts |
| `Playground/` | Independent Cairo, ThorVG, and PBT (Prebuilt Binary Turbo) experimental benches |
| `examples/` & `tests/` | Sample Web/Device apps, WPT/corpus tests, fault-injection & pixel suites |
| `tools/` | App packer (`.astp`), bytecode precompiler (`.astbc`), dependency & JS optimization tools |
| `docs/` | Design guides, capability matrices, roadmap, and `NxM` API reference (English + `docs/zh-CN/`) |
| `licenses/` | Full upstream licenses organized as `licenses/{lib}/LICENSE` |

## Documentation & API Reference

- **Design & Capabilities** ([docs/README.md](docs/README.md) · [中文](docs/zh-CN/README.md))
  - [Architecture & Memory Model](docs/architecture.md)
  - [Binary Acceleration (`.astp` / `.astbc` / SLOT / `.astf` / PBT)](docs/binary-acceleration.md)
  - [Embedded-First Design](docs/embedded-first.md)
  - [Compositor & `--aster-*` Policy-Enforced Extensions](docs/compositor-and-extensions.md)
  - [Modern Web Coverage & Benchmarks](docs/web-coverage.md)
  - [Dependencies & Trimming](docs/dependencies.md)
  - [Roadmap & Delivered Milestones](docs/roadmap.md)
- **API Quick Reference for Developers & AI** ([docs/api/README.md](docs/api/README.md) · [中文](docs/zh-CN/api/README.md))
  - **Web Developers**: DOM/CSS, Canvas 2D, SVG, Network/Storage, `aster.emb` JS & `AsterRing`, `--aster-*` & Native UI / `aster.fps`
  - **Embedded & Host Integration**: Core/Platform C API, Dynamic FPS (DFPS), Document/Script/View/Input/IME/Spatial Focus, `aster.emb` & `AsterRing` C Providers, Modular Media ABI v1 & Audio Mixer, Network/Storage Providers, Binary Acceleration Hooks, CMake Profiles & `find_package(Aster)`
  - **Graphics & Diagnostics**: Vendor-Neutral GPU Backend (`gpu.h`), `acc2d.h` 2D Hardware Acceleration ABI, Unified Scene & Backends, Meditation Capture, Remote Inspector & Built-in DevTools

## License

Unless otherwise noted, original source code in this repository is licensed under the **[BSD-3-Clause License](LICENSE)** (Copyright © shezw).

Third-party libraries, fonts, and Unicode data retain their respective upstream licenses. Complete third-party license texts are collected under `licenses/{lib}/LICENSE` and summarized in [docs/dependencies.md](docs/dependencies.md).
