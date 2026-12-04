# Embedded-First Design

English | [简体中文](zh-CN/embedded-first.md)

Aster is designed for products where every megabyte of RAM, every millisecond of boot latency, and every hardware peripheral interface is explicitly budgeted. Instead of hiding platform dependencies behind POSIX or desktop toolkits, Aster exposes narrow, deterministic C11 contracts that work equally well on bare-metal/RTOS firmware and embedded Linux.

## 1. Zero-OS Platform Contract (`AsterPlatform`)

No POSIX, Win32, SDL, or RTOS headers cross `include/aster/aster.h`. A host integrates Aster by filling a small callback table:

- **Required primitives**: `allocate` / `deallocate`, monotonic clock `now_ns`, and random-access file callbacks (`file_open`, `file_read_at`, `file_close`).
- **Optional capabilities**: `wake` (cross-thread/ISR wakeup), `file_map` (zero-copy XIP/Flash read-only view), `wall_time_ms` + `timezone_offset_minutes`, `random_bytes` (for TLS, XML hash salt, and `crypto.getRandomValues`), `clipboard_write_text`, `screen` / `device_pixel_ratio`, and `parallel_for` (synchronous multi-core dispatch).
- **Explicit security policy (`AsterPolicy`)**: Independently toggle `local_files`, `network`, `remote_resources`, `remote_to_local`, and `devices` per instance.

## 2. Granular Compile-Time Stripping

Every major capability—and even individual peripheral classes, methods, and events—can be excluded at CMake configure time so unused code never enters your binary:

- **Core vs. Document vs. View**: Build `aster` standalone (resource + device + network), add `aster_html` + `aster_script` (headless DOM/JS), or add `aster_view` + `aster_graphics` (full GUI).
- **Network stack (`NET_ENABLE=OFF` by default)**: Independently enable `HTTP_ENABLE`, `WEBSOCKET_ENABLE`, and `TLS_ENABLE` (Mbed TLS with instance-scoped memory, entropy, and CA trust—never touches OS trust stores).
- **Document & media codecs**: Toggle `XML_ENABLE`, `SVG_ENABLE`, `BACKDROP_FILTER_ENABLE`, `WOFF2_ENABLE`, `WEBP_ENABLE`, `ASTER_INDEXED_DB`, `ASTER_SYSTEM_INTL`.
- **Single or dual graphics backend**: Compile Cairo/Pixman, ThorVG, or both (`ASTER_BACKEND_CAIRO`, `ASTER_BACKEND_THORVG`), and drop SDL completely with `ASTER_HEADLESS_ONLY=ON`.

See [CMake Build Profiles API](api/embedded/cmake-profiles.md) for the complete option matrix.

## 3. Device Access v3 (14 Typed Peripheral Classes)

Embedded Web apps need safe, low-overhead hardware access without ad-hoc JSON bridges. **Device Access v3** (`include/aster/device.h`, `device_methods.h`) provides a typed C provider registry that automatically projects into `aster.device` in JavaScript:

- **14 built-in classes + `CUSTOM`**: `gpio`, `uart`, `ble`, `wlan`, `i2c`, `spi`, `pwm`, `adc`, `dac`, `can`, `block`, `kv`, `sensor`, `power`, and `custom`.
- **Per-class, per-method, per-event CMake stripping**: Turn on only the exact hardware surface your product ships (e.g., `-DDEVICE_I2C_ENABLE=ON -DDEVICE_I2C_SCAN_ENABLE=OFF`).
- **Dual sync/async model**: Drivers independently supply async (`Promise` with `.cancel()`) and/or `Sync` callbacks. Missing callbacks simply do not appear on the JS object, so apps probe capabilities cleanly via `typeof dev.write === 'function'`.
- **Allocation-free atomic state snapshots**: `aster_device_publish()` swaps bounded double-buffered arenas with zero heap allocation and coalesces `statechange` notifications.
- **Portable event recording & replay**: Encode and replay hardware events using the binary `ADE1` format (`aster_device_event_encode/decode/replay`).

> *Note:* Device Access v3 already powers real embedded prototypes and continues to be standardized—see [Roadmap](roadmap.md).

## 4. `MCU_OPTIMIZE` Mode

For tightly constrained MCUs, enabling `-DMCU_OPTIMIZE=ON` opts into explicit performance-first tradeoffs that allow minor typographic differences in exchange for smaller footprint and faster frame times (starting with full FreeType text layout across paragraphs, controls, and Canvas, plus low-memory shared font stream caching).

## 5. Headless `Meditation` & Interactive JS Console

Debugging an embedded UI shouldn't require a desktop window manager:
- **`Meditation`** (`platform/meditation`) simulates a display in an in-memory pixel buffer while running the exact same layout, compositor, input replay, timer, and damage pipeline as a physical display host.
- **Interactive console (`-DENABLE_CMD_CONSOLE=ON` + `--console`)**: Evaluate JavaScript against the live page from a terminal or pipe, inspect DOM/layout state, and export PNG snapshots via `aster.capture({ path: 'frame.png' })`.
- **Deterministic input & frame tracing**: Record/replay portable `AIN1` input streams (`--record` / `--replay`) and capture bounded dirty-region pixel traces (`--frame-trace`, `--frame-trace-region`) for automated CI regression.

## Related API Reference

- [Core & Platform C API](api/embedded/core-platform.md)
- [Device Provider v3 C API](api/embedded/device-provider.md) · [Device JS API](api/web/device-js.md)
- [Meditation Capture & Console API](api/graphics/meditation-capture.md)
