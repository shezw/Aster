# Architecture & Memory Model

English | [简体中文](zh-CN/architecture.md)

Aster is an embeddable, single-application Web runtime written in C11. The host application owns the process or RTOS task, display surface, input hardware, network socket stack, and peripheral drivers; Aster owns document parsing, scripting, CSS cascade, layout, retained scene compositing, and the application event loop.

## Layered Architecture

```mermaid
flowchart TD
    App["HTML / CSS / JS / .astp / .astbc / .astb"] --> Doc["HTML5 + DOM + XML + CSS"]
    App --> JS["QuickJS + Aster Bindings + SLOT / PBT"]
    JS <--> Doc
    Doc --> View["View: Grid / Flex / Table / Controls / Hit / Damage"]
    View --> Comp["Layer Compositor + --aster-* Policy"]
    View --> Text["Text: FreeType / HarfBuzz / ICU BiDi / .astf"]
    Comp --> Gfx["Unified C11 Scene (AsterGraphics)"]
    Gfx --> Acc2D["Optional 2D HW Accelerator (acc2d.h)"]
    Gfx --> CPU["CPU Backends: Cairo/Pixman or ThorVG"]
    Acc2D --> Target["Host Pixel Surface / Scanout Target"]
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
| `src/core/`, `src/resource/` | `aster` | Instance lifecycle, budgeted allocator, monotonic timers, deferred queues, `aster_pump`, directory & `.astp` ZIP streaming, WHATWG URL/IDNA. |
| `src/net/`, `src/emb/` | `aster` *(optional)* | Bounded HTTP/1.1 (`llhttp`), WebSocket, Mbed TLS, HTTP disk cache; standardized `aster.emb` provider bridge & lock-free `AsterRing` SPSC buffers. |
| `src/html/`, `src/dom/`, `src/xml/` | `aster_html` | Incremental UTF-8 HTML5 tokenizer/tree builder, DOM/Shadow DOM/Range/Forms, optional Expat XML DOM. Independent of JS. |
| `src/css/` | `aster_css` | Tokenizer, parser, selector matching, cascade (`@layer`/`@container`/`@media`/`@supports`), variables, style reuse, invalidation, transitions/WAAPI. |
| `src/script/` | `aster_script` + `aster_pbt_natv` | Adapted QuickJS lifecycle, DOM/CSSOM/Web/`aster.emb` bindings, ES module graph + `importmap`, `.astbc` bytecode lookup, Kernel SLOT ABI v1, PBT native emitters. |
| `src/text/`, `src/image/` | `aster_text`, `aster_bitmap` | Font streaming (`FreeType`), complex shaping (`HarfBuzz`), Unicode BiDi (`ICU`), line break (`libunibreak`), `.astf` static bitmap fonts; PNG/JPEG/WebP streaming decoders. |
| `src/geometry/`, `src/canvas/`, `src/svg/`, `src/graphics/` | `aster_geometry`, `aster_canvas`, `aster_graphics` | Path geometry, Canvas 2D state & paint, inline/external SVG, unified retained scene, `acc2d.h` dispatch, Cairo/Pixman and ThorVG adapters. |
| `src/view/` | `aster_view` | Block/Inline/Flex/Grid/Table/Float layout, `position: sticky`, scrolling, native form controls, hit testing, Layer Compositor, `--aster-*` cache, multi-region damage. |

## Three Invariants That Shape the Engine

### 1. Single-Owner-Thread Execution
Every `aster_*` call runs on the instance's owner thread—no hidden worker threads, no lock contention, and predictable determinism on both RTOS tasks and Linux processes.

- Cross-thread or ISR producers (touch controllers, UART DMA, network sockets) push records into a host-owned bounded queue and call `AsterPlatform.wake()`.
- The owner thread drains `aster_pump()` / `aster_pump_for()`, runs JS microtasks and animation frames, and calls `aster_view_render_changes()` to paint only dirty regions.
- Optional synchronous fork-join parallelism (`AsterPlatform.parallel_for`) lets multi-core hosts accelerate stateless data-parallel steps (such as image decoding) while keeping the runtime state strictly single-threaded.

### 2. Explicit, Hard Memory Budgets
Every heap allocation—across Aster core, QuickJS, Cairo/Pixman, ThorVG, FreeType, HarfBuzz, ICU BiDi, Expat, libpng/jpeg/webp, and Mbed TLS—is routed through the instance allocator and tracked in `AsterMemoryStats`.

- `AsterConfig.memory_limit` (default `8 MiB`) enforces an explicit ceiling; `reserved_bytes` deducts measured static/stack footprint from the remaining heap budget.
- OOM paths are fault-injected and fail closed (`ASTER_NOMEM`) without leaking memory or crashing the host.
- Large assets do not bloat RAM: `.astp` keeps fonts as ZIP `STORE` for random-access streaming, and FreeType CFF streams subroutines on demand.

### 3. Clean Separation: Core vs. Satellite
Aster core never embeds board-specific SDKs, OS headers, or display drivers. Platform integration lives cleanly outside the core—either via the bundled reference adapters (`platform/posix`, `platform/sdl`, `platform/meditation`) or in your own host/satellite repository.

## Next Steps

- Understand Aster's binary optimization stack in [Binary Acceleration](binary-acceleration.md).
- Dive into C integration in [Core & Platform API](api/embedded/core-platform.md) and [CMake Build Profiles](api/embedded/cmake-profiles.md).
