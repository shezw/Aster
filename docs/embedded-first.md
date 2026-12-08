# Embedded-First Design

English | [简体中文](zh-CN/embedded-first.md)

Aster is designed for products where every megabyte of RAM, every millisecond of boot latency, and every hardware peripheral interface is explicitly budgeted. Instead of hiding platform dependencies behind POSIX or desktop toolkits, Aster exposes narrow, deterministic C11 contracts that work equally well on bare-metal/RTOS firmware and embedded Linux.

## 1. Zero-OS Platform Contract (`AsterPlatform`)

No POSIX, Win32, SDL, or RTOS headers cross `include/aster/aster.h`. A host integrates Aster by filling a small callback table:

- **Required primitives**: `allocate` / `deallocate`, monotonic clock `now_ns`, and random-access file callbacks (`file_open`, `file_read_at`, `file_close`).
- **Optional capabilities**: `wake` (cross-thread/ISR wakeup), `file_map` (zero-copy XIP/Flash read-only view), `file_mmap_ro` / `file_munmap` (demand-paged PBT bundle mapping), `wall_time_ms` + `timezone_offset_minutes`, `random_bytes` (for TLS, XML hash salt, and `crypto.getRandomValues`), `clipboard_write_text`, `screen` / `device_pixel_ratio`, and `parallel_for` + `sync` (`AsterSyncOps` platform-owned locks with `MUTEX`/`FAST`/`RW` capability fallback and fail-closed single-thread clamping).
- **Explicit security policy (`AsterPolicy`)**: Independently toggle `local_files`, `network`, `remote_resources`, `remote_to_local`, and `emb` per instance.

## 2. Granular Compile-Time Stripping

Every major capability—and every `aster.emb` peripheral domain—can be excluded at CMake configure time so unused code never enters your binary:

- **Core vs. Document vs. View**: Build `aster` standalone (resource + `aster.emb` + network), add `aster_html` + `aster_script` (headless DOM/JS), or add `aster_view` + `aster_graphics` (full GUI).
- **Network stack (`NET_ENABLE=OFF` by default)**: Independently enable `HTTP_ENABLE`, `WEBSOCKET_ENABLE`, and `TLS_ENABLE` (Mbed TLS with instance-scoped memory, entropy, and CA trust—never touches OS trust stores).
- **Document & media codecs**: Toggle `XML_ENABLE`, `SVG_ENABLE`, `BACKDROP_FILTER_ENABLE`, `WOFF2_ENABLE`, `WEBP_ENABLE`, `ASTER_INDEXED_DB`, `ASTER_SYSTEM_INTL`.
- **Single or dual graphics backend**: Compile Cairo/Pixman, ThorVG, or both (`ASTER_BACKEND_CAIRO`, `ASTER_BACKEND_THORVG`), and drop SDL completely with `ASTER_HEADLESS_ONLY=ON`.

See [CMake Build Profiles API](api/embedded/cmake-profiles.md) for the complete option matrix.

## 3. Standardized Embedded Bridge (`aster.emb` & `AsterRing`)

Embedded Web apps need safe, low-overhead hardware access without ad-hoc JSON bridges. **`aster.emb`** (`include/aster/emb.h`) and **`AsterRing`** (`include/aster/ring.h`) provide a single-schema, budgeted C11 provider bridge projected into JavaScript/TypeScript:

- **Four L0 primitives**: **Invoke** (async `Promise` w/ `AbortSignal` plus zero-promise sync-only fast path `callSync` / `*Sync`), **State** (coalesced `snapshot()`), **Event** (typed enum subscriptions via `on()`), and **Ring** (`openRing()`).
- **15 standard domains + first-class `custom(ns)`**: `ble` (GAP + dynamic GATT), `bt`, `wlan`, `uart`, `i2c`, `spi`, `gpio`, `pwm`, `adc`, `kv`, `storage`, `display`, `input`, `power`, `imu`, plus open-namespace `custom(ns)` services with zero core edits. Audio/video/camera pipelines remain cleanly separated in the Media layer.
- **Single-schema TypeScript & runtime frozen enums**: Generated from `tools/emb_catalog.py` into [`docs/api/aster-emb.d.ts`](api/aster-emb.d.ts) and `<aster/emb_config.h>`, with per-domain CMake toggles (`-DEMB_<DOMAIN>_ENABLE=ON|OFF`) and zero symbols when `-DEMB_ENABLE=OFF`.
- **Lock-free 32-bit `AsterRing` SPSC channels**: Built on zero-RMW load/store `_Atomic uint32_t` counters (safe even on external PSRAM without cross-core exclusive monitors), power-of-two capacity, tear-free `Overwrite` / `DropNew` / `Backpressure` policies, compact 3-byte `I24Le` packing (25% RAM savings), and zero-GC `drainInto(TypedArray)` consumption.

## 4. `MCU_OPTIMIZE` Mode

For tightly constrained MCUs, enabling `-DMCU_OPTIMIZE=ON` opts into explicit performance-first tradeoffs that allow minor typographic differences in exchange for smaller footprint and faster frame times (starting with full FreeType text layout across paragraphs, controls, and Canvas, plus low-memory shared font stream caching).

## 5. Headless `Meditation` & Interactive JS Console

Debugging an embedded UI shouldn't require a desktop window manager:
- **`Meditation`** (`platform/meditation`) simulates a display in an in-memory pixel buffer while running the exact same layout, compositor, input replay, timer, and damage pipeline as a physical display host.
- **Interactive console (`-DENABLE_CMD_CONSOLE=ON` + `--console`)**: Evaluate JavaScript against the live page from a terminal or pipe, inspect DOM/layout state, and export PNG snapshots via `aster.capture({ path: 'frame.png' })`.
- **Deterministic input & frame tracing**: Record/replay portable `AIN1` input streams (`--record` / `--replay`) and capture bounded dirty-region pixel traces (`--frame-trace`, `--frame-trace-region`) for automated CI regression.

## Related API Reference

- [Core & Platform C API](api/embedded/core-platform.md)
- [`aster.emb` & `AsterRing` C API](api/embedded/emb-provider.md) · [`aster.emb` JS / TS API](api/web/emb-js.md)
- [Meditation Capture & Console API](api/graphics/meditation-capture.md)
