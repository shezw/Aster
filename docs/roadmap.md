# Roadmap & Delivered Milestones

English | [简体中文](zh-CN/roadmap.md)

> **Scope:** This document tracks the **Aster core runtime**—both **delivered milestones** (with implemented specifications and measured verification results) and the **forward roadmap**. Board/SoC drivers and OS ports live in downstream host/satellite repositories, while Aster provides the vendor-neutral C11 contracts and acceleration primitives they plug into.

---

## Delivered Milestones (History, Specifications & Verification)

### Overview Matrix

| Milestone | Scope & Key Headers / Artifacts | Core Verification Result |
| --- | --- | --- |
| **M1 · Core Runtime, Hard Memory Budgeting & Modern Web** | Pure C11 zero-OS core (`aster.h`), HTML5/DOM/Shadow DOM/XML, CSS Grid/Flex/Table/WAAPI, adapted QuickJS ES2022+, Cairo & ThorVG dual CPU backends, FreeType/HarfBuzz/ICU BiDi, Canvas 2D, SVG, `NET_ENABLE` (HTTP/1.1, WS, Mbed TLS, SQLite cache, IndexedDB), `Meditation` | **12×–15×** faster cold start (`24.9–25.3 ms` vs WebKit `310.1 ms` / Blink `387.3 ms`), **26×–37×** lower peak RSS (`21.8–26.7 MiB` vs Blink `694 MiB`), CSS Mask WPT **168/168 (100%)**, WAAPI WPT **193/198**, Shadow Parts **146/180** + **7/7** pixel refs, **48/48** controlled apps, **0 crashes / 0 hangs** across **400** live 100-site runs |
| **M2 · Layer Compositor, `--aster-*` Policy & `acc2d.h` v1** | 4 native layer types (`SolidColorLayer` 0 B VRAM, `ContentLayer`, `DirectTextureLayer`, `ScrollWindowLayer`), Layout.1/2/3 incremental patching, `--aster-*` non-inheriting CSS contracts, `acc2d.h` v1 (extended blend/color-matrix/A8 mask/2.5D perspective/HW JPEG & PNG decode/HW cursor/async batches/multi-rect present) | Dual-backend Cairo & ThorVG pixel parity, ThorVG & Canvas2D integer `fillRect` acc2d fast paths, 8-stage `ASTER_ACC2D_PROF` instrumentation, RK3506 frosted-glass / 2.5D perspective / Hero FLIP verified |
| **M3 · Embedded Bridge (`aster.emb`), Zero-RMW `AsterRing` & `AsterSyncOps`** | `emb.h`, `ring.h`, `aster.h` (`AsterSyncOps`), 15 typed peripheral domains + `custom(ns)`, per-domain CMake trimming (`<aster/emb_config.h>`), `aster-emb.d.ts`, 32-bit zero-RMW SPSC ring (`Overwrite`/`DropNew`/`Backpressure`, `I24Le`), opaque platform locks (`MUTEX`/`FAST`/`RW`) | Host Release + Debug ASan/UBSan (`aster_sync`, `aster_emb_core`, `aster_emb_ring`, `aster_emb_script`), zero symbols at `EMB_ENABLE=OFF`; real-hardware MCU verification on dual-core **ESP32-S3** (zero `s32c1i` PSRAM RMW) & **BK7258** (zero `ldrex/strex/ldaex/stlex` PSRAM RMW, internal-SRAM spinlock + Core0/Core1 AEC/NS ring pipeline) |
| **M4 · Binary Acceleration Convergence (`.astp` / `.astbc` / SLOT / `.astf` / PBT)** | Unified headers & SHA-256 fail-closed verification across `.astp`, `.astbc` (`ASBC`), Kernel SLOT ABI v1 (`.astb`), `.astf` (`ASTF_FLAG_HAS_SHA256`), and PBT (`CSSB`/`JSB`/`PBTB` + **5-arch PIC `NATV`**: `arm64`, `arm32`, `x86_64`, `riscv64`, `riscv32`), unified `tools/aster_accel.py` | `.astbc` (`191 KiB` React app on embedded Linux): JS cold load **`328.4 ms → 43.1 ms` (7.6× faster)**, total load **`-76.8%`**, heap peak **`-352 KiB`**; `aster_pbt_wire`, `aster_pbt_natv`, and `aster_accel_toolchain` passing; external npm Web toolchain published in `shezw/aster-tools` |
| **M5 · Porcelain & Celadon Native UI & Modular 7-Module Media ABI v1** | Porcelain Light & Tenmoku Dark themes, native SV+Hue Color/Calendar/Month/DateTime/iOS 3D Time Wheel pickers, portrait Bottom Sheet / landscape Right Drawer, semantic `aster.ui.toast`, partial overlay paint fast-path; `media.h` 7 modules (`AudioOut`/`AudioIn`/`VideoOut`/`Decoder`/`Camera`/`TTS`/`ASR`), `USE_{AUDIO,VIDEO}_SOLUTION` (`NONE`/`TINY`/`MID`/`FULL`), zero-malloc `AsterAudioMixer` (`audio_mixer.h`) | `aster_media_e2e` (all 7 modules, Native UI `<audio/video controls>` click/drag/seek/reverse-sync, AA rounded hole-punching, fullscreen top-layer, ended rewind) & `aster_audio_mixer` (4 suites: PCM, saturation, IMA-ADPCM, Ring+SRC) passing under `-Wall -Wextra -Wpedantic -Werror` |
| **M6 · Standard CMake Packaging, Host IME/Clipboard & Spatial Focus** | Relocatable `install()` / `find_package(Aster)` exporting `Aster::*` targets (`cmake/AsterConfig.cmake.in`, `runtime/install.cmake`), 5 preset profiles (`-DASTER_PROFILE=CUSTOM\|MCU_MINIMAL\|EMBEDDED_LITE\|EMBEDDED_UI\|DESKTOP_FULL`), `AsterImeState` (10 purposes) + `clipboard_read_text` (64 KiB cap), 2D Spatial / D-Pad / Rotary navigation (`ASTER_NAV_SPATIAL`, `ASTER_INPUT_CAP_ROTARY`) | Dual-backend `aster_ime_clipboard_{cairo,thorvg}` and `aster_spatial_focus_{cairo,thorvg}` passing; clean out-of-tree CMake configure/build/test verified |
| **M7 · Remote Inspector, Dual-Window Native DevTools & Web Engine Polish** | Compile-gated `ASTER_INSPECTOR_ENABLE` (default `OFF`), 12-domain JSON-RPC 2.0 core (`inspector.h` + `Inspector.aiSnapshot`), unified 64-frame `ASTER_ACC2D_PROF` ring, host-heap budget isolation, built-in Web DevTools SPA (`GET /`, WS/NDJSON/UDS/stdio), **native Aster-hosted local DevTools SDL window** (`--devtools`/`F12`, zero screencast PNG), `tools/aster_inspect.py`; CSS `RuleMap` + ancestor Bloom cache, CSS Transforms L2 (`rotate`/`scale`), FOUC suppression, `Intl.Segmenter`, **8.9 KiB** built-in Noto Sans ASCII fallback font, `AsterFontStream`, DNS profiles (`SYSTEM`/`GLOBAL`/`APAC`) + system CA auto-load + proxy inheritance | `aster_inspector_disabled` audit (zero inspector/prof symbols & files compiled when `OFF`), `aster_inspector_unit_test`, and `tests/remote_inspector.py` E2E across TCP/WS/UDS/stdio and Cairo/ThorVG; interactive DevTools stays live on `ASTER_NOMEM` for live OOM debugging; eliminates multi-second style flush stalls on complex sites |
| **M8 · Dynamic FPS Tiers (`DFPS`) & Unified Frame Pacer** | 9 discrete tiers (`0, 1, 5, 10, 30, 60, 90, 120, MAX`, default `60`, `ASTER_MAX_FPS` default `120`), phase-locked pacing across CSS motion, smooth scroll, UI overlays, `ResizeObserver`, and JS `rAF`, `ASTER_FIXED_JS_FRAMES` lock, `AsterFpsObserver`, `AsterFrameMetrics`, `globalThis.aster.fps`, env (`ASTER_FPS`) & CLI (`--fps`, `--fixed-js-fps`, `--deny-script-fps`) | Dual-backend `aster_dfps_{cairo,thorvg}` passing across tier clamping, observer callbacks, rAF follow/fixed lock, `0 FPS` periodic wake pause (keeping input & timers active), view motion gating, telemetry metrics, and env parsing |
| **M9 · Vendor-Neutral `ASTER_GPU` Backend (Wave 1+2) & Detached Surface Reclamation** | Pure C11 `include/aster/gpu.h` RHI (`ASTER_GPU_METAL`, `ASTER_GPU_GLES`, `ASTER_GPU_GL`, `ASTER_GPU_VULKAN`, `ASTER_GPU_CUSTOM`), 6 unified shaders (`SOLID_SDF`, `PATH`, `TEXTURE` + `2048×1024` R8 glyph atlas, `BLUR`, `BLEND`, `YUV_VIDEO`), 7-module Vulkan 1.1+ SPIR-V 1.0 generator, analytical rounded box-shadow, complex clips, 2.5D perspective, zero-Pixman Canvas 2D composite, zero-readback `CAMetalLayer`/surface present; immediate detached DOM/compositor surface eviction & QuickJS `orphan_pressure`/private-field event reclamation | `aster_gpu_backend` passing across Mock RHI contract, live hardware Tests A–M (SDF, textures, backdrop blur, `DEST_OUT` hole-punch, CSS `mix-blend-mode`, 2.5D perspective, complex clips, analytic shadows, CSS filter, 12-frame ring-buffer stress, R8 glyph atlas, YUV420P/NV12 video, Canvas 2D composite) and Vulkan 7-module SPIR-V validator (verified on Metal, OpenGL 3.3 Core, and ARMHF) |

---

### Detailed Specifications & Evidence by Milestone

#### M1 · Core Runtime, Hard Memory Budgeting & Modern Web Foundation
- **Implemented Specifications**:
  - Zero-OS C11 platform contract (`AsterPlatform`), single-owner-thread event loop (`aster_pump` / `aster_pump_for`), hard per-instance heap cap (`AsterConfig.memory_limit`, default `8 MiB`, with `reserved_bytes` static/stack deduction) routing every linked third-party allocator through Aster.
  - Self-written HTML5 tokenizer/tree builder, DOM, Shadow DOM (`attachShadow`, `<template shadowrootmode>`, `ElementInternals`, `CustomStateSet`, Popover API), Custom Elements, optional Expat XML DOM, CSS cascade (`@layer`, `@container`, `@media`, `@supports`, CSS Nesting, Selectors L4, OKLab/OKLCH, `filter`/`backdrop-filter`, `box-shadow`, `conic-gradient`, CSS Text Decoration L3/4, Transitions & WAAPI), Block/Inline/Flex/Grid/Table/Float/`position: sticky` layout, Canvas 2D (including `Path2D`, `toDataURL`/`toBlob`), Inline/External SVG, adapted QuickJS (ES2022+, ESM + `importmap`, WHATWG Streams), shared FreeType/HarfBuzz/ICU BiDi/libunibreak, PNG/JPEG (EXIF)/WebP, optional `NET_ENABLE` (HTTP/1.1 `llhttp`, WebSocket, Mbed TLS, SQLite HTTP disk cache, `localStorage`/`IndexedDB`), and headless `Meditation` + `--console`.
- **Verification Results**:
  - **Startup & Memory Benchmark** (`800×480`, 20 / 200-row interactive list, `0 ms` local delay): Aster macOS cold start **`24.9–25.3 ms`** (**12×** faster than WebKit `310.1 ms`, **15×** faster than Blink `387.3 ms`); warm start **`16.9 ms`** (macOS) / **`8.3–8.5 ms`** (Linux) with **`0`** HTTP round-trips; peak RSS **`21.8–26.7 MiB`** (**26×–37×** lower than Blink `694.1–695.0 MiB`); 10× content scaling **`1.24×–1.60×`**.
  - **Standards & Controlled Apps**: CSS Masking WPT **`168/168` (100%)** across all 4 desktop configs (`macOS/Linux × Cairo/ThorVG`); Web Animations WPT **`193/198`** (matching Blink, ahead of WebKit `192/198`); Shadow Parts WPT **`146/180`** + **`7/7`** pixel references (`0` diff); 6 controlled apps **`48/48`** (`88` dir vs `.astp` pairs pixel-identical, `2,400` action samples with P95 first feedback `≤ 100 ms`).
  - **100-Site Real-World Stability** (`80` dev + `20` strictly blind × `4` configs = **`400` runs**): **`0` crashes / `0` hangs**, **`98.6%`** (`72/73`) reachable dev render rate, **`84.5%`** (`60/71`, up to **`88.6%`** on Linux Cairo) non-blocked interactive multi-step pass rate, and **`58.8%`** (`10/17`) un-tuned blind pass rate.

#### M2 · Layer Compositor, `--aster-*` Policy Alignment & 2D Hardware Acceleration (`acc2d.h`)
- **Implemented Specifications**:
  - Core `ViewLayerList` with 4 native layer types (`SolidColorLayer` at 0 B VRAM, `ContentLayer`, `DirectTextureLayer`, `ScrollWindowLayer`) and persistent ViewTree incremental patching (Layout.1 relayout boundaries, Layout.2 constraint-keyed subtree cache, Layout.3 in-place DrawTree patching & scoped effect damage).
  - Non-inheriting (`declared_only`) `--aster-*` policy CSS (`--aster-xscroll/yscroll`, `--aster-container`, `--aster-element`, `--aster-layer`, `--aster-isolation`, `--aster-cache-budget`, `--aster-overscan`, `--aster-prefetch`, `--aster-scroll-policy`, `--aster-surface`).
  - `include/aster/acc2d.h` v1: inverted driver surface ownership (`alloc_surface`), explicit `CLEAN`/`CPU_DIRTY`/`HW_DIRTY` cache domains, Immediate / Queue+Fence / Command-List batching, extended blend modes (`PLUS_LIGHTER`/`SCREEN`/`MULTIPLY`), `color_matrix()`, `mask_blit()` (A8 mask for rounded frosted glass), `persp_blit()` (2.5D projective quad + Hero FLIP), `decode_image()` (JPEG/PNG HW offload), `set_cursor()` (HW cursor plane + save-under fallback), multi-rect present (up to 8 dirty regions), and ThorVG + Canvas 2D solid-rect acc2d wiring.
- **Verification Results**:
  - Dual Cairo & ThorVG pixel-parity regression suites (`aster_view_aster_hints_*`), RK3506 frosted-glass / 2.5D perspective / Hero FLIP tuning, and live `ASTER_ACC2D_PROF` 8-stage counters (`layer_comp`, `scroll_win`, `aster_cache`, `inc_patch`, `rebuild`, etc.).

#### M3 · Standardized Embedded Bridge (`aster.emb`), Zero-RMW `AsterRing` & Platform Sync (`AsterSyncOps`)
- **Implemented Specifications**:
  - `include/aster/emb.h` & `ring.h`: 4 L0 primitives (async Promise + zero-promise `callSync` fast path, coalesced `snapshot()`, typed `on()` events, lock-free SPSC `AsterRing`), 15 typed domains (`ble`, `bt`, `wlan`, `uart`, `i2c`, `spi`, `gpio`, `pwm`, `adc`, `kv`, `storage`, `display`, `input`, `power`, `imu`) + first-class `custom(ns)`, per-domain CMake toggles (`<aster/emb_config.h>`), and single-schema TypeScript declarations ([`docs/api/aster-emb.d.ts`](api/aster-emb.d.ts)).
  - Zero-RMW 32-bit `AsterRing` (single-writer load/store `_Atomic uint32_t` counters, power-of-two capacity, tear-free `Overwrite`/`DropNew`/`Backpressure`, compact 3-byte `I24Le` packing saving 25% RAM, zero-GC `drainInto`).
  - Platform-delegated `AsterSyncOps` (`MUTEX`/`FAST`/`RW` opaque platform-owned lock handles with automatic `FAST`/`RW → MUTEX` degradation and fail-closed `parallel_workers=1` clamping; zero lock state embedded inside `struct Aster` / PSRAM).
- **Verification Results**:
  - Host Release & Debug ASan/UBSan (`aster_sync`, `aster_emb_core`, `aster_emb_ring`, `aster_emb_script`), zero-symbol verification when `EMB_ENABLE=OFF`.
  - Real-hardware dual-core MCU verification: **ESP32-S3** (Xtensa LX7, confirmed `0` `s32c1i` PSRAM RMW instructions) and **BK7258** (Cortex-M33, confirmed `0` `ldrex/strex/ldaex/stlex` PSRAM RMW instructions, internal-SRAM spinlock section, dual-core audio AEC/NS + `AsterRing` + `emb-workbench` dBFS telemetry).

#### M4 · Binary Acceleration Convergence (`.astp` / `.astbc` / SLOT / `.astf` / PBT)
- **Implemented Specifications**:
  - Converged wire headers and fail-closed SHA-256 source validation (`src/core/pbt_wire.c`) across `.astp` (ZIP `STORE` fonts/accel + `DEFLATE` text), `.astbc` (`ASBC` QuickJS ROM bytecode), Kernel **SLOT ABI v1** (`.astb` static DOM blueprint + 16-byte packed batch opcodes + zero-wrapper action masks), `.astf` (`ASTF` static bitmap fonts with `ASTF_FLAG_HAS_SHA256`), and **PBT** (`CSSB` pre-expanded cascade tables + `JSB` bytecode + 4 KB-aligned zero-relocation PIC `NATV` emitters across all **5 target ISAs**: `arm64`, `arm32`, `x86_64`, `riscv64`, `riscv32` with bidirectional LP64/ILP32 cross-compilation), unified under `tools/aster_accel.py`, `aster-compile-css`, `aster-compile-pbt`, and `aster-compile-font`.
  - Companion public frontend toolchain and project scaffolds published independently on npm (`shezw/aster-tools`: `@asteros/kernel-abi`, `@asteros/compiler-core`, `@asteros/optimizer`, `@asteros/plugin-vue`, `@asteros/plugin-react`, `create-aster-app`).
- **Verification Results**:
  - Embedded Linux `.astbc` benchmark (`191 KiB` React app, `LINES` profile): JS cold load **`328.4 ms → 43.1 ms` (7.6× faster)**, total document load **`363.0 ms → 84.1 ms` (-76.8%)**, first-frame heap peak **`-352 KiB`**.
  - Core CTest suites `aster_pbt_wire`, `aster_pbt_natv`, and `aster_accel_toolchain` passing across wire validation, 5-arch native codegen, and offline bundling.

#### M5 · Porcelain & Celadon Native UI & Modular 7-Module Media ABI v1
- **Implemented Specifications**:
  - **Native UI (`src/view/ui_theme.h`)**: Porcelain Light & Tenmoku Dark palettes, `(pointer: coarse|fine)` / `(hover: none|hover)` media queries driven by `AsterFormFactor` (`--form-factor`), whole-box clickable native pickers (2D SV+Hue Color Picker, 7-column Calendar, 4×3 Month Grid, DateTime Calendar+Stepper, iOS-style 3D cylindrical Time Wheel with 1:1 drag/momentum fling/magnetic snap), adaptive portrait Bottom Sheet / landscape Right Drawer docking, semantic `aster.ui.toast` (`info`/`success`/`warning`/`error`, optional close button), native `<audio controls>` / `<video controls>` UI with fullscreen top-layer & buffering spinner, and opaque overlay partial-paint fast path.
  - **Modular Media ABI v1 (`include/aster/media.h`, `audio_mixer.h`)**: 7 independently registrable C11 provider modules (`AudioOut`, `AudioIn`, `VideoOut` with AA rounded `DEST_OUT` hole-punching, multi-instance priority-routed `Decoder`, `Camera`, `TTS`, `ASR`), zero-copy `AsterMediaByteSource` streaming opener (`XIP` / `AsterRing` / HTTP Range), compile-time footprint tiers (`USE_AUDIO_SOLUTION` / `USE_VIDEO_SOLUTION` = `NONE`/`TINY`/`MID`/`FULL`, capping audio tracks `0/1/4/16` & video surfaces `0/1/4/8`), and zero-malloc / zero-float integer `AsterAudioMixer` (PCM S16LE + 4-bit IMA-ADPCM + `AsterRing` linear SRC, ~2.5 KiB SRAM MCU footprint).
- **Verification Results**:
  - `aster_media_e2e` passing across all 7 modules, Native UI `<audio/video controls>` click/drag/seek/reverse-sync, AA hole-punching, and ended rewind.
  - `aster_audio_mixer` passing across 4 suites (PCM mixing, int16 saturation, IMA-ADPCM decode fidelity, lock-free Ring + SRC).

#### M6 · Standard CMake Packaging, Host IME/Clipboard & Spatial Focus Navigation
- **Implemented Specifications**:
  - Standard CMake `install()` & relocatable `find_package(Aster)` (`cmake/AsterConfig.cmake.in`, `runtime/install.cmake`) exporting clean `Aster::*` targets (`Aster::core`, `Aster::posix`, `Aster::html`, `Aster::css`, `Aster::script`, `Aster::graphics`, `Aster::text`, `Aster::view`, `Aster::posix_net`, `Aster::posix_storage`, `Aster::runtime`) with `ASTER_ENABLE_INSTALL`.
  - Five pre-validated CMake pruning profiles (`-DASTER_PROFILE=CUSTOM|MCU_MINIMAL|EMBEDDED_LITE|EMBEDDED_UI|DESKTOP_FULL`, `runtime/profiles.cmake`) where explicit `-D<OPT>=ON|OFF` flags always override defaults.
  - Structured Host IME & Clipboard contract: `AsterImeState` (10 `AsterImePurpose` hints, active/composing state, caret & control geometry), deduplicated `AsterImeCallback` (`aster_view_ime_state` / `aster_view_set_ime_callback`), and `AsterPlatform.clipboard_read_text` (core-capped at 64 KiB) paired with `clipboard_write_text`.
  - Hardware-friendly Spatial / D-Pad / Rotary Focus Navigation: `ASTER_NAV_SPATIAL`, `aster_view_focus_move()` (`UP`/`DOWN`/`LEFT`/`RIGHT`/`NEXT`/`PREV`), `ASTER_INPUT_CAP_ROTARY` Linux evdev support, automatic `:focus-visible` and scroll-into-view.
- **Verification Results**:
  - Dual-backend CTest suites `aster_ime_clipboard_{cairo,thorvg}` and `aster_spatial_focus_{cairo,thorvg}` passing under `-Wall -Wextra -Wpedantic -Werror`.

#### M7 · Compile-Gated Remote Inspector, Native Local DevTools & Web Engine Polish
- **Implemented Specifications**:
  - **Remote Inspector & Built-in DevTools (`include/aster/inspector.h`, `ASTER_INSPECTOR_ENABLE` default `OFF`)**: Transport-agnostic C11 JSON-RPC 2.0 core across 12 domains (`Inspector` including `Inspector.aiSnapshot`, `DOM`, `CSS` live cascade & stylesheet editing, `Layers`, `Network` with live in-flight waterfall, `Resources`/Sources page tree, `Application`, `Memory` with host-heap isolation so debugging never perturbs the 8/16 MiB instance budget, `Profiler` 64-frame unified `ASTER_ACC2D_PROF` ring, `Page` with screencast/reload/navigate, `Runtime`, `Input`, `Overlay`); built-in zero-dependency Chrome-style Web DevTools SPA (`GET /`, `GET /json`, RFC 6455 WS, NDJSON over TCP/UDS/stdio); **native Aster-hosted dual-window local DevTools SDL window** (`--devtools` / `F12` / `Cmd+Opt+I`, zero screencast PNG overhead, direct QuickJS bridge & live in-window box-model/layer/damage overlay); zero-dependency CLI (`tools/aster_inspect.py`); live DevTools retention on `ASTER_NOMEM` for interactive OOM diagnosis.
  - **Engine, Typography & Networking Upgrades**: Exact CSS `RuleMap` indexing + ancestor Bloom caching + fine-grained invalidation, CSS Transforms Level 2 `rotate`/`scale`, inline-size container query height-change reuse fix, first-paint FOUC suppression (`aster_view_render_blocked`), `Intl.Segmenter`, embedded **8.9 KiB** (9,136 B, 106 glyphs) Noto Sans Regular ASCII fallback font (`aster_text_add_builtin_font`), OS-agnostic `AsterFontStream` + `AsterViewConfig.register_host_fonts` hook (with optional POSIX system font registration), native top page loading progress bar + `aster_resource_load_stats`, auto system CA bundle loading & interactive POSIX proxy inheritance (with loopback bypass), and built-in DNS profiles (`ASTER_DNS_PROFILE=SYSTEM|GLOBAL|APAC`) with failover.
- **Verification Results**:
  - `aster_inspector_disabled` audit confirms `src/inspector/*` is excluded and zero `aster_inspector_*` / `aster_prof_*` symbols exist when `ASTER_INSPECTOR_ENABLE=OFF` (`--inspector` exits cleanly with code `2`).
  - `aster_inspector_unit_test` and `tests/remote_inspector.py` E2E pass across TCP, RFC 6455 WebSocket, Unix Domain Socket, and stdio on both Cairo and ThorVG backends.

#### M8 · Dynamic FPS Tiers (`DFPS`) & Unified Frame Pacer
- **Implemented Specifications**:
  - 9 discrete host/OS/app-controlled FPS tiers (`ASTER_FPS_0`, `1`, `5`, `10`, `30`, `60`, `90`, `120`, `ASTER_FPS_MAX`; default `60`, compile-time ceiling `ASTER_MAX_FPS` default `120`), phase-locked across CSS animations/transitions, smooth scroll, UI overlay animations, `ResizeObserver`, and JS `requestAnimationFrame`.
  - Optional fixed JS rAF override (`ASTER_FIXED_JS_FRAMES` compile-time hard lock or `AsterConfig.fixed_js_frames` runtime lock), `AsterConfig.allow_script_fps_control` OS policy switch, `AsterFpsObserver` callback, `AsterFrameMetrics` activity & frame-stage telemetry, C-backed `globalThis.aster.fps` JS API, POSIX env (`ASTER_FPS`, `ASTER_FIXED_JS_FRAMES`, `ASTER_ALLOW_SCRIPT_FPS`), and host CLI (`--fps`, `--fixed-js-fps`, `--deny-script-fps`). `0 FPS` pauses periodic animation wakes while keeping input and timers live.
- **Verification Results**:
  - Dual-backend `aster_dfps_{cairo,thorvg}` passing across tier resolution/clamping, observer hooks, rAF follow vs fixed lock, `0 FPS` idle pause, view motion gating, telemetry metrics, and environment parsing.

#### M9 · Vendor-Neutral `ASTER_GPU` Backend (Wave 1 + Wave 2) & Detached Surface Reclamation
- **Implemented Specifications**:
  - **Pure C11 GPU RHI (`include/aster/gpu.h`, `ASTER_GPU_ABI_VERSION = 1`)**: Zero Metal/OpenGL/EGL/Vulkan headers leak across the public boundary; platform backends under `src/graphics/platform/{metal,gl,vulkan}/` implement **Apple Metal** (triple-buffered 2 MiB ring buffer, process-wide `MTLDevice`/`MTLLibrary`/PSO cache, async `end_frame()`, zero-readback `CAMetalLayer` presentation in SDL host), **OpenGL ES 3.0 + EGL**, **Desktop OpenGL 3.3 Core** (state cache + dummy texture binding), **Vulkan 1.1+** (dynamic loader + embedded 7-module SPIR-V 1.0 shaders: Vertex + 6 Fragment stages), plus custom RHI (`ASTER_GPU_CUSTOM`) and `--backend gpu` host support.
  - **Wave 1 + Wave 2 GPU Acceleration**: 6 unified shaders sharing one 20-byte `AsterGpuVertex` & 16-byte aligned `AsterGpuUniforms` block (`SOLID_SDF`, `PATH` via `gpu_tess.c`, `TEXTURE`, `BLUR`, `BLEND`, `YUV_VIDEO`), covering analytical rounded-rect `box-shadow` (Evan Wallace `erf`, `ASTER_NODE_SHADOW`), separable Gaussian `backdrop-filter` & element CSS `filter`, full CSS `mix-blend-mode` (`MULTIPLY`/`SCREEN`/`OVERLAY`/`DARKEN`/`LIGHTEN`), homogeneous 2.5D perspective projection, universal complex/nested/union/intersection `AsterClip` masking, domain-wide `2048×1024` R8 GPU glyph atlas (`ASTER_NODE_GLYPHS`) with multi-color per-vertex tint batching, native GPU video surfaces (`AsterGpuVideoSurface` / `ASTER_NODE_VIDEO` for `YUV420P`/`NV12`/external `IOSurface`/`DMA-BUF`/`EGLImage` with analytical rounded corners), and zero-Pixman native GPU Canvas 2D composite (all 13 Porter-Duff/blend ops, masks, fractional clips).
  - **Detached DOM/Compositor Surface & JS GC Reclamation**: Immediate eviction of compositor/HW/CMA surfaces owned by detached DOM subtrees on `view_detach` and scene clear; fixed QuickJS `orphan_pressure` GC trigger & checkpoint sweep ratchet, capped initial GC threshold to `memory_limit/32` (max 2 MiB), and replaced `WeakMap` backing in `MessageEvent`/`CloseEvent` with private class fields for immediate refcount reclamation.
- **Verification Results**:
  - `aster_gpu_backend` passing across Mock RHI batching contract, live hardware Tests A–M (SDF/gradients, textures, 2-pass backdrop blur + `DEST_OUT` video hole-punch, `mix-blend-mode`, 2.5D perspective, complex nested clips, analytic shadows, element CSS filter, 12-frame ring-buffer stress, R8 glyph atlas, YUV420P/NV12 video, native Canvas 2D composite), and Vulkan 1.0 7-module SPIR-V structural & uniqueness validation—verified on Metal, OpenGL 3.3 Core, and ARMHF.

---

## Active Forward Roadmap

### Short-Term

- **Real-Board Satellite Ecosystem & Hardware-in-the-Loop Validation**: Expand production board providers atop `aster.emb` + `AsterRing`, **Media ABI v1** (ALSA/TinyALSA/I2S, hardware VPU/MPP/FFmpeg decoders, V4L2/DVP camera), `acc2d.h` SoC drivers, **embedded Linux `ASTER_GPU` DRM/GBM/Wayland zero-copy `DMA-BUF` presentation** (Mali/Adreno/Vivante/Vulkan), and real-device DFPS power/latency profiling across RTOS and embedded Linux satellites.
- **Modern Web Compatibility & Release Gate Closure**: Close remaining real-world 100-site visual/control edge cases and heavy-SPA scheduling budgets; add `SubtleCrypto` / `crypto.randomUUID()` and structured accessibility-tree export.

### Mid-Term

- **GPU Advanced Vector & Offscreen Pipeline**: Extend `ASTER_GPU` with GPU-native curve rasterization, `OffscreenCanvas`, and multi-pass SVG/CSS filter graphs.
- **Signed Binary Delivery & Delta Hot-Reload**: Complete `Ed25519` cryptographic verification (reserved in the PBT format) and transactional delta updates / rollback-safe hot-reload for `.astp` and `.pbt` packages.
- **Remote Inspector Embedded Transports & Telemetry**: Add MCU serial/UART/USB-CDC/RTT transport adapters over `include/aster/inspector.h`, plus live DFPS, GPU, and Media ABI telemetry panels in DevTools.

### Long-Term

- **3D Transforms & 3D Compositor Pipeline**: Activate CSS 3D (`perspective`, `preserve-3d`) and 3D layer sorting atop the GPU backend and the 4×4 transform property-tree boundaries already reserved in the compositor architecture.
- **Constrained WebGL Subset**: Explore a memory-budgeted WebGL subset for advanced dashboards, automotive clusters, and spatial HMIs.
- **Open Cross-Framework Staticization Ecosystem**: Evolve SLOT ABI, `--aster-*`, PBT, and companion build tools (`shezw/aster-tools`) into an open intermediate contract consumable by mainstream Web frameworks and AI code generators.

---

## Undecided / Open Items

- **Web Workers**: Currently undecided—no commitment either way. Multi-core Linux workloads could benefit from an optional compile-time `WORKER_ENABLE` switch, whereas single-core/low-RAM MCUs are better served by C-side async providers and `AsterRing`.

## Explicitly Unplanned / Non-Goals

- **Not Planned (Not Ruled Out Permanently)**: **WebAssembly (Wasm)** has no active schedule at this time.
- **Explicit Non-Goals**:
  - A full multi-tab desktop/mobile browser shell (browser chrome, extensions, multi-process tab isolation).
  - Legacy quirks-mode baggage and pre-UTF-8 encoding sniffers.
  - Hard-coding OS APIs or vendor-specific chip SDKs into Aster core.
