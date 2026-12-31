# Embedded-First Design

English | [简体中文](zh-CN/embedded-first.md)

Aster is designed for products where every megabyte of RAM, every millisecond of boot latency, and every hardware peripheral interface is explicitly budgeted. Instead of hiding platform dependencies behind POSIX or desktop toolkits, Aster exposes narrow, deterministic C11 contracts that work equally well on bare-metal/RTOS firmware and embedded Linux.

## 1. Zero-OS Platform Contract (`AsterPlatform`)

No POSIX, Win32, SDL, or RTOS headers cross `include/aster/aster.h`. A host integrates Aster by filling a small callback table:

- **Required primitives**: `allocate` / `deallocate`, monotonic clock `now_ns`, and random-access file callbacks (`file_open`, `file_read_at`, `file_close`).
- **Optional capabilities**: `wake` (cross-thread/ISR wakeup), `file_map` (zero-copy XIP/Flash read-only view), `file_mmap_ro` / `file_munmap` (demand-paged PBT bundle mapping), `wall_time_ms` + `timezone_offset_minutes`, `random_bytes` (for TLS, XML hash salt, and `crypto.getRandomValues`), `clipboard_write_text` / `clipboard_read_text`, `screen` / `device_pixel_ratio`, and `parallel_for` + `sync` (`AsterSyncOps` platform-owned locks with `MUTEX`/`FAST`/`RW` capability fallback and fail-closed single-thread clamping).
- **Explicit security policy (`AsterPolicy`)**: Independently toggle `local_files`, `network`, `remote_resources`, `remote_to_local`, and `emb` per instance.

## 2. Granular Compile-Time Stripping

Every major capability—and every `aster.emb` peripheral domain—can be excluded at CMake configure time so unused code never enters your binary:

- **Core vs. Document vs. View**: Build `aster` standalone (resource + `aster.emb` + network), add `aster_html` + `aster_script` (headless DOM/JS), or add `aster_view` + `aster_graphics` (full GUI).
- **Network stack (`NET_ENABLE=OFF` by default)**: Independently enable `HTTP_ENABLE`, `WEBSOCKET_ENABLE`, and `TLS_ENABLE` (Mbed TLS with instance-scoped memory, entropy, and CA trust—never touches OS trust stores).
- **Document & media codecs**: Toggle `XML_ENABLE`, `SVG_ENABLE`, `BACKDROP_FILTER_ENABLE`, `WOFF2_ENABLE`, `ASTER_HTTP_BROTLI`, `WEBP_ENABLE`, `ASTER_PBT_JIT_ENABLE`, `ASTER_INDEXED_DB`, `ASTER_SYSTEM_INTL`, `ASTER_POSIX_STORAGE`.
- **Preset pruning profiles & `find_package(Aster)`**: Choose `-DASTER_PROFILE=MCU_MINIMAL|EMBEDDED_LITE|EMBEDDED_UI|DESKTOP_FULL` (with per-option overrides), tune `USE_AUDIO_SOLUTION` / `USE_VIDEO_SOLUTION` (`NONE`/`TINY`/`MID`/`FULL`), toggle `ASTER_INSPECTOR_ENABLE=OFF|ON`, and integrate via standard `cmake --install` + `find_package(Aster)`. Inspect active build flags and runtime memory tiers at runtime via `aster_build_info()` and `aster_budget_tier()`.
- **Single or dual graphics backend**: Compile Cairo/Pixman, ThorVG, or both (`ASTER_BACKEND_CAIRO`, `ASTER_BACKEND_THORVG`), and drop SDL completely with `ASTER_HEADLESS_ONLY=ON`.
- **Native-C11-first Web bindings & first-access lazy JS builtins**: Built-in JS is avoided unless complex async stream/Promise state machines or JS `Proxy` semantics genuinely require it (`15` built-in scripts total). DOM, XML, SVG, Geometry/Matrix, Observers, `URLSearchParams`, Controls, Canvas 2D, and `aster.emb` schema projection execute directly in C11, and `aster_script_create()` evaluates only `web.js` + `window.js` eagerly—deferring all 13 optional feature builtins (`fetch`, `ReadableStream`, `AbortController`, `CSSStyleSheet`, `WAAPI`, `FontFaceSet`, `IndexedDB`, `WebRTC`, `Intl`) to first property access (~500+ KiB live heap saved per cold-boot instance).

See [CMake Build Profiles API](api/embedded/cmake-profiles.md) for the complete option matrix.

## 3. Standardized Embedded Bridge (`aster.emb` & `AsterRing`)

Embedded Web apps need safe, low-overhead hardware access without ad-hoc JSON bridges. **`aster.emb`** (`include/aster/emb.h`) and **`AsterRing`** (`include/aster/ring.h`) provide a single-schema, budgeted C11 provider bridge projected into JavaScript/TypeScript:

- **Four L0 primitives**: **Invoke** (async `Promise` w/ `AbortSignal` plus zero-promise sync-only fast path `callSync` / `*Sync`), **State** (coalesced `snapshot()`), **Event** (typed enum subscriptions via `on()`), and **Ring** (`openRing()`).
- **15 standard domains + first-class `custom(ns)`**: `ble` (GAP + dynamic GATT), `bt`, `wlan`, `uart`, `i2c`, `spi`, `gpio`, `pwm`, `adc`, `kv`, `storage`, `display`, `input`, `power`, `imu`, plus open-namespace `custom(ns)` services with zero core edits. Audio/video/camera pipelines remain cleanly separated in the Media layer.
- **Single-schema TypeScript & runtime frozen enums**: Generated from `tools/emb_catalog.py` into [`docs/api/aster-emb.d.ts`](api/aster-emb.d.ts) and `<aster/emb_config.h>`, with per-domain CMake toggles (`-DEMB_<DOMAIN>_ENABLE=ON|OFF`) and zero symbols when `-DEMB_ENABLE=OFF`.
- **Lock-free 32-bit `AsterRing` SPSC channels**: Built on zero-RMW load/store `_Atomic uint32_t` counters (safe even on external PSRAM without cross-core exclusive monitors), power-of-two capacity, tear-free `Overwrite` / `DropNew` / `Backpressure` policies, compact 3-byte `I24Le` packing (25% RAM savings), and zero-GC `drainInto(TypedArray)` consumption.

## 4. Modular Media ABI v1, DFPS & Embedded Interaction

- **Modular Media ABI v1 (`media.h`, `audio_mixer.h`)**: Seven independent C11 provider modules (`AudioOut`, `AudioIn`, `VideoOut` with anti-aliased rounded hole-punching, priority-routed `Decoder`, `Camera`, `TTS`, `ASR`) plus a zero-malloc/zero-float fixed-rate integer `AsterAudioMixer` (~2.5 KiB SRAM in `MID`/`FULL` tiers).
- **Dynamic FPS (`DFPS`)**: 9 discrete host/OS/app-controlled tiers (`0, 1, 5, 10, 30, 60, 90, 120, MAX`) phase-locking CSS motion, smooth scroll, UI overlays, `ResizeObserver`, and JS `rAF` (with optional fixed JS rAF lock and `AsterFrameMetrics` activity telemetry).
- **Spatial Focus, Host IME & External Font Streams**: Hardware-friendly D-Pad/rotary 2D spatial focus (`ASTER_NAV_SPATIAL`, `ASTER_INPUT_CAP_ROTARY`), structured `AsterImeState` (10 soft-keyboard purposes), OS-agnostic `AsterFontStream` + `register_host_fonts`, and an embedded 8.9 KiB Noto Sans ASCII fallback font.
- **`MCU_OPTIMIZE` Reverse-Pruning Mode**: Enabling `-DMCU_OPTIMIZE=ON` (mutually exclusive with `ASTER_DESKTOP_ENABLE=ON`) opts into explicit performance/size tradeoffs: full FreeType text layout across paragraphs, controls, and Canvas, low-memory shared font stream caching, and reverse-pruning heavy defaults (`ASTER_DESKTOP_ENABLE`, `ASTER_BACKEND_GPU`, `WOFF2_ENABLE`, `ASTER_HTTP_BROTLI`, `WEBP_ENABLE`, `ASTER_PBT_JIT_ENABLE`, `ASTER_SYSTEM_INTL`, and `ASTER_POSIX_STORAGE` all default `OFF`).

## 5. Headless `Meditation`, Console & Remote Inspector

Debugging an embedded UI shouldn't require a desktop window manager:
- **`Meditation`** (`platform/meditation`) simulates a display in an in-memory pixel buffer while running the exact same layout, compositor, input replay, timer, and damage pipeline as a physical display host.
- **Compile-gated Remote Inspector & Built-in DevTools (`-DASTER_INSPECTOR_ENABLE=ON`)**: Inspect DOM/CSS/Layers/Network/Sources/Application/Memory/Performance over TCP/WS/UDS/stdio (with built-in Web DevTools at `GET /` and `tools/aster_inspect.py`), or launch a native Aster-hosted dual-window local DevTools SDL window (`--devtools` / `F12`) with zero screencast overhead and strict host-heap budget isolation.
- **Interactive console (`-DENABLE_CMD_CONSOLE=ON` + `--console`)**: Evaluate JavaScript against the live page from a terminal or pipe, inspect DOM/layout state, and export PNG snapshots via `aster.capture({ path: 'frame.png' })`.
- **Deterministic input & frame tracing**: Record/replay portable `AIN1` input streams (`--record` / `--replay`) and capture bounded dirty-region pixel traces (`--frame-trace`, `--frame-trace-region`) for automated CI regression.

## Related API Reference

- [Core & Platform C API](api/embedded/core-platform.md) · [Dynamic FPS (DFPS) API](api/embedded/dynamic-fps.md) · [CMake Build Profiles](api/embedded/cmake-profiles.md)
- [`aster.emb` & `AsterRing` C API](api/embedded/emb-provider.md) · [Modular Media ABI v1](api/embedded/media-abi.md) · [`aster.emb` JS / TS API](api/web/emb-js.md)
- [Meditation Capture & Console API](api/graphics/meditation-capture.md) · [Remote Inspector & DevTools](api/graphics/remote-inspector.md)
