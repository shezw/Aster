# Aster API Reference (`N × M`)

English | [简体中文](../zh-CN/api/README.md)

Concise, self-contained reference cards organized by **role (`N = 3`) × topic (`M`)**. Each sheet focuses on patterns, signatures, flags, limits, and copy-paste examples so both human engineers and AI coding agents can look up exact behavior without sifting through architecture essays.

## Quick Lookup Matrix

| Domain | Sheet | Primary Audience | Key Headers / Surfaces |
| --- | --- | --- | --- |
| **Web** | [DOM, CSS & Layout](web/dom-css-layout.md) | Web / HMI Devs & AI | DOM, Shadow DOM, Grid/Flex/Table, Filters, Shadows, WAAPI, Observers |
| **Web** | [Canvas 2D](web/canvas-2d.md) | Web / HMI Devs & AI | `getContext('2d')`, `Path2D`, gradients, patterns, text, `toDataURL`/`toBlob` |
| **Web** | [SVG](web/svg.md) | Web / HMI Devs & AI | Inline SVG, `use`/`symbol`, external SVG `<img>`, `getBBox`/`getScreenCTM`, input |
| **Web** | [Network & Storage](web/network-storage.md) | Web / HMI Devs & AI | `fetch`, Streams, `WebSocket`, `URL`/`blob:`, JSON modules, `crypto.subtle.digest`, `localStorage`, `IndexedDB`, UA |
| **Web** | [Embedded Bridge JS (`aster.emb`)](web/emb-js.md) | Embedded Web Apps & AI | `aster.emb`, `AsterRing`, typed TS/runtime enums, 15 domains + `custom(ns)`, [`aster-emb.d.ts`](aster-emb.d.ts) |
| **Web** | [`--aster-*` & Built-in UI](web/aster-extensions.md) | HMI Devs & AI Agents | `--aster-*` policy CSS, LLM templates & DO/DON'T, `aster.ui` dialogs/toasts |
| **Embedded** | [Core & Platform](embedded/core-platform.md) | Firmware / Host Engineers | `aster.h` (`AsterPlatform`, `AsterSyncOps`, `AsterConfig`, budget tiers, `aster_pump_turn`, classic scrollbars, `.astp` mount) |
| **Embedded** | [Dynamic FPS (DFPS) & Unified Pacer](embedded/dynamic-fps.md) | System / Power Engineers | `AsterFpsTier` (`0..120/MAX`), `ASTER_FIXED_JS_FRAMES`, `AsterFrameMetrics`, `aster.fps` |
| **Embedded** | [Document, Script, View & Input](embedded/document-script-view.md) | Firmware / Host Engineers | `document.h`, `script.h`, `view.h`, `text.h`, `input.h`, IME, Spatial Focus, `AsterFontStream` |
| **Embedded** | [Embedded Bridge & `AsterRing` C API](embedded/emb-provider.md) | Peripheral Driver Authors | `emb.h`, `ring.h`, `emb_mock.h`, `aster_emb_register`, sync fast path, zero-RMW SPSC ring |
| **Embedded** | [Modular Media ABI v1 & Audio Mixer](embedded/media-abi.md) | Audio / Video / Voice Engineers | `media.h` (7 modules, `USE_{AUDIO,VIDEO}_SOLUTION`), `audio_mixer.h` (0-malloc integer mixer) |
| **Embedded** | [Network & Storage Providers](embedded/network-storage-providers.md) | System / Network Engineers | `net.h`, `websocket.h`, `storage.h`, `indexed_db.h`, `aster_tls_configure`, DNS profiles |
| **Embedded** | [Binary Acceleration Hooks](embedded/binary-acceleration.md) | Toolchain / Perf Engineers | `.astp`, `.astbc` (`lookup_classic`), `slot_abi.h` (`.astb`), `.astf`, `PBT` (5-arch `NATV`) |
| **Embedded** | [CMake Build Profiles & `find_package`](embedded/cmake-profiles.md) | Build & Release Engineers | `ASTER_PROFILE` presets, `install()` / `Aster::*` targets, `EMB_*` trimming, `MCU_OPTIMIZE` |
| **Graphics** | [Vendor-Neutral GPU Backend (`gpu.h`)](graphics/gpu-backend.md) | GPU / HMI Engineers | `ASTER_GPU` (`Metal`/`GLES`/`GL`/`Vulkan`), 6 unified shaders, R8 glyph atlas, YUV/NV12 video, zero-readback present |
| **Graphics** | [2D Hardware Acceleration (`acc2d.h`)](graphics/acc2d-abi.md) | GPU / 2D Driver Authors | `Aster2DAccelerator`, `Aster2DSurface`, cache domains, caps, `ASTER_ACC2D_PROF` |
| **Graphics** | [Unified Scene & Backends](graphics/scene-backends.md) | Graphics Engineers | `graphics.h`, `AsterGraphics`, offscreen scenes, Cairo vs ThorVG vs GPU, HiDPI |
| **Graphics** | [Meditation Capture & Console](graphics/meditation-capture.md) | QA / CI / Headless Hosts | `--console`, `aster.capture`, `--frame-trace`, `platform/meditation` C API |
| **Graphics** | [Remote Inspector & Built-in DevTools](graphics/remote-inspector.md) | Developers & AI Tuning | `inspector.h` (`ASTER_INSPECTOR_ENABLE`), dual-window local SDL DevTools, Web DevTools, `aster_inspect.py` |

Looking for architectural rationale, benchmarks, or roadmap? Head back to [Guides & Architecture](../README.md).
