# Architecture & Memory Model

English | [简体中文](zh-CN/architecture.md)

Aster is an embeddable, single-application Web runtime written in C11. The host application owns the process or RTOS task, display surface, input hardware, network socket stack, and peripheral drivers; Aster owns document parsing, scripting, CSS cascade, layout, retained scene compositing, and the application event loop.

## Layered Architecture

```mermaid
flowchart TD
    App["HTML / CSS / JS / .astp / .astbc / .astb"] --> Doc["HTML5 + DOM + XML + CSS"]
    App --> JS["Default Pure-C11 XJS (Opt-in: QuickJS) + Aster Bindings + SLOT / PBT"]
    JS <--> Doc
    Doc --> View["View: Grid / Flex / Table / Controls / Hit / Damage"]
    View --> Comp["Layer Compositor + --aster-* Policy"]
    View --> Text["Text: Pure-C11 XFont + ICU BiDi + .astf"]
    Comp --> Gfx["Unified C11 Scene (AsterGraphics)"]
    Gfx --> GPU["Vendor-Neutral GPU (Metal / GLES / GL / Vulkan)"]
    Gfx --> Acc2D["Optional 2D HW Offload (acc2d.h)"]
    Gfx --> CPU["Default Pure-C11 CPU: Roman (Opt-in: Cairo / ThorVG)"]
    GPU --> Target["Host Pixel Surface / Zero-Readback Present"]
    Acc2D --> Target
    CPU --> Target
    JS --> Emb["aster.emb + AsterRing Bridge"] --> Providers["Host Peripheral Providers"]
    JS --> Net["HTTP/1.1 + WebSocket + TLS"] --> Transport["Host AsterNetTransport"]
    Host["Host / Satellite"] --> Core["Aster Core: Budget Allocator, Timers, Event Loop, Resources"]
    Core --> Platform["AsterPlatform Callbacks (zero OS dependency)"]
```

## Module Breakdown

Every subsystem under `src/` builds as a clean, composable CMake target so constrained products only link what they use:

| Directory | CMake Target | Responsibility |
| --- | --- | --- |
| `src/core/`, `src/resource/` | `aster` | Instance lifecycle, budgeted allocator, monotonic timers, unified DFPS frame pacer, modular 7-module Media ABI v1 (`media.c`, optional integer `audio_mixer.c`), deferred queues, `aster_pump`, directory & `.astp` ZIP streaming, WHATWG URL/IDNA. |
| `src/net/`, `src/emb/` | `aster` *(optional)* | Bounded HTTP/1.1 (`llhttp`), WebSocket, Mbed TLS, HTTP disk cache; standardized `aster.emb` provider bridge & lock-free `AsterRing` SPSC buffers. |
| `src/html/`, `src/dom/`, `src/xml/` | `aster_html` | Incremental UTF-8 HTML5 tokenizer/tree builder, DOM/Shadow DOM/Range/Forms, optional Expat XML DOM. Independent of JS. |
| `src/css/` | `aster_css` | Tokenizer, parser, exact `RuleMap` + ancestor Bloom selector matching, cascade (`@layer`/`@container`/`@media`/`@supports`), variables, style reuse, fine-grained invalidation, Transforms L2 (`rotate`/`scale`), transitions/WAAPI. |
| `src/script/` | `aster_script` + `aster_pbt_natv` | Pure-C11 XJS (or opt-in QuickJS) lifecycle (`src/script/xjs_compat/` host adapter), native-C11-first DOM/CSSOM/Geometry/Canvas/Control/`aster.emb` bindings, first-access lazy loading for non-core JS builtins (only `web.js` + `window.js` run on cold realm creation), ES module graph + `importmap`, `.astbc` ROM bytecode lookup, Kernel SLOT ABI v1, PBT native emitters. |
| `src/text/`, `src/image/` | `aster_text`, `aster_bitmap` | Pure-C11 font streaming & OpenType `GDEF`/`GSUB`/`GPOS` shaping (`XFont`, `XFONT_LITE` under `MCU_OPTIMIZE=ON`, OS-agnostic `AsterFontStream`, embedded 8.9 KiB Noto Sans ASCII fallback), Roman glyph/COLRv0/CBDT rasterization, Unicode BiDi (`ICU`), line break (`libunibreak`), `.astf` static bitmap fonts; PNG/JPEG/WebP streaming decoders. |
| `src/geometry/`, `src/canvas/`, `src/svg/`, `src/graphics/` | `aster_geometry`, `aster_canvas`, `aster_graphics` | Path geometry, Canvas 2D state & paint (including zero-Pixman GPU composite and Roman fast rect fills), inline/external SVG, unified retained scene, pure-C11 default **Roman** backend (`backend_roman.c`, `roman_shadow.c`), vendor-neutral `ASTER_GPU` backend (`Metal`/`GL`/`GLES`/`Vulkan` + `gpu_tess`), `acc2d.h` dispatch, and opt-in Cairo/ThorVG legacy adapters. |
| `src/view/` | `aster_view` | Block/Inline/Flex/Grid/Table/Float layout, `position: sticky`, scrolling, Porcelain & Celadon native controls/pickers, `<audio>`/`<video>` controls, Host IME & 2D spatial focus, hit testing, Layer Compositor, `--aster-*` cache, multi-region damage. |
| `src/inspector/` | `aster_inspector` *(optional)* | Compile-gated (`ASTER_INSPECTOR_ENABLE=OFF` by default) zero-dependency Remote Inspector protocol, 64-frame structured `ASTER_ACC2D_PROF` ring, embedded Web DevTools SPA, and dual-window local DevTools bridge. |

## Three Invariants That Shape the Engine

### 1. Single-Owner-Thread Execution
Every `aster_*` call runs on the instance's owner thread—no hidden worker threads, no lock contention, and predictable determinism on both RTOS tasks and Linux processes.

- Cross-thread or ISR producers (touch controllers, UART DMA, network sockets) push records into a host-owned bounded queue and call `AsterPlatform.wake()`.
- The owner thread drains `aster_pump()` / `aster_pump_for()`, or opts into bounded cooperative turns via `aster_pump_turn()`, runs JS microtasks and animation frames, and calls `aster_view_render_changes()` to paint only dirty regions.
- Optional synchronous fork-join parallelism (`AsterPlatform.parallel_for`) lets multi-core hosts accelerate stateless data-parallel steps (such as image decoding) while keeping the runtime state strictly single-threaded.

### 2. Explicit, Hard Memory Budgets & Tiered Layering
Every heap allocation—across Aster core, XJS (or opt-in QuickJS), Roman, XFont, ICU BiDi, Expat, libpng/jpeg/webp, Mbed TLS, and any opt-in comparison backend—is routed through the instance allocator and tracked in `AsterMemoryStats`.

- `AsterConfig.memory_limit` (default `8 MiB`, `ASTER_STANDARD_MEMORY_LIMIT` = `16 MiB`, or `SIZE_MAX`) enforces an explicit ceiling; `reserved_bytes` deducts measured static/stack footprint from the remaining heap budget.
- `aster_budget_tier()` classifies instances into `CONSTRAINED` (`<= 8 MiB`), `STANDARD` (`<= 16 MiB`), or `DESKTOP` (`> 16 MiB`), while `aster_build_info()` reports the compiled profile and feature flags (`ASTER_DESKTOP_ENABLE` vs `MCU_OPTIMIZE` are mutually exclusive).
- OOM paths are fault-injected and fail closed (`ASTER_NOMEM`) without leaking memory or crashing the host.
- Large assets do not bloat RAM: `.astp` keeps fonts as ZIP `STORE` for random-access streaming, and XFont streams SFNT tables and CFF/CFF2 subroutines on demand without loading whole font files into memory.
- Native-C11-first bindings & zero-tax lazy JS builtins: stateless WebIDL/DOM/CSSOM/Geometry/Observer/Control/Canvas/`aster.emb` bindings live directly in pure C11 `.text`/`.rodata` rather than wrapper JS; only `web.js` + `window.js` execute during `aster_script_create()`, while all 13 remaining stream/Promise/`Proxy` JS builtins materialize strictly on first access.

### 3. Clean Separation: Core vs. Satellite
Aster core never embeds board-specific SDKs, OS headers, or display drivers. Platform integration lives cleanly outside the core—either via the bundled reference adapters (`platform/posix`, `platform/sdl`, `platform/meditation`) or in your own host/satellite repository.

## Next Steps

- Understand Aster's binary optimization stack in [Binary Acceleration](binary-acceleration.md).
- Dive into C integration in [Core & Platform API](api/embedded/core-platform.md) and [CMake Build Profiles](api/embedded/cmake-profiles.md).
