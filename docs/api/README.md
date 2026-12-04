# Aster API Reference (`N × M`)

English | [简体中文](../zh-CN/api/README.md)

Concise, self-contained reference cards organized by **role (`N = 3`) × topic (`M`)**. Each sheet focuses on patterns, signatures, flags, limits, and copy-paste examples so both human engineers and AI coding agents can look up exact behavior without sifting through architecture essays.

## Quick Lookup Matrix

| Domain | Sheet | Primary Audience | Key Headers / Surfaces |
| --- | --- | --- | --- |
| **Web** | [DOM, CSS & Layout](web/dom-css-layout.md) | Web / HMI Devs & AI | DOM, Shadow DOM, Grid/Flex/Table, Filters, Shadows, WAAPI, Observers |
| **Web** | [Canvas 2D](web/canvas-2d.md) | Web / HMI Devs & AI | `getContext('2d')`, `Path2D`, gradients, patterns, text, `toDataURL`/`toBlob` |
| **Web** | [SVG](web/svg.md) | Web / HMI Devs & AI | Inline SVG, `use`/`symbol`, external SVG `<img>`, `getBBox`/`getScreenCTM`, input |
| **Web** | [Network & Storage](web/network-storage.md) | Web / HMI Devs & AI | `fetch`, Streams, `WebSocket`, `URL`, `localStorage`, `IndexedDB`, UA |
| **Web** | [Device Access JS](web/device-js.md) | Embedded Web Apps & AI | `aster.device` v3, capability probing, async/Sync methods, 14 classes |
| **Web** | [`--aster-*` & Built-in UI](web/aster-extensions.md) | HMI Devs & AI Agents | `--aster-*` policy CSS, LLM templates & DO/DON'T, `aster.ui` dialogs/toasts |
| **Embedded** | [Core & Platform](embedded/core-platform.md) | Firmware / Host Engineers | `aster.h` (`AsterPlatform`, `AsterConfig`, `aster_pump`, `.astp` mount) |
| **Embedded** | [Document, Script, View & Input](embedded/document-script-view.md) | Firmware / Host Engineers | `document.h`, `script.h`, `view.h`, `input.h`, `present_regions`, evdev |
| **Embedded** | [Device Provider v3](embedded/device-provider.md) | Peripheral Driver Authors | `device.h`, `device_methods.h`, `aster_device_register_driver`, `publish` |
| **Embedded** | [Network & Storage Providers](embedded/network-storage-providers.md) | System / Network Engineers | `net.h`, `websocket.h`, `storage.h`, `indexed_db.h`, `aster_tls_configure` |
| **Embedded** | [Binary Acceleration Hooks](embedded/binary-acceleration.md) | Toolchain / Perf Engineers | `.astp`, `.astbc` (`lookup_classic`), `slot_abi.h` (`.astb`), `.astf`, `PBT` |
| **Embedded** | [CMake Build Profiles](embedded/cmake-profiles.md) | Build & Release Engineers | Feature switches, `DEVICE_*` per-method trimming, `MCU_OPTIMIZE`, external libs |
| **Graphics** | [2D Hardware Acceleration (`acc2d.h`)](graphics/acc2d-abi.md) | GPU / 2D Driver Authors | `Aster2DAccelerator`, `Aster2DSurface`, cache domains, caps, `ASTER_ACC2D_PROF` |
| **Graphics** | [Unified Scene & Backends](graphics/scene-backends.md) | Graphics Engineers | `graphics.h`, `AsterGraphics`, offscreen scenes, Cairo vs ThorVG, HiDPI |
| **Graphics** | [Meditation Capture & Console](graphics/meditation-capture.md) | QA / CI / Headless Hosts | `--console`, `aster.capture`, `--frame-trace`, `platform/meditation` C API |

Looking for architectural rationale, benchmarks, or roadmap? Head back to [Guides & Architecture](../README.md).
