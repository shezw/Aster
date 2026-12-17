# Layer Compositor & `--aster-*` Extensions

English | [简体中文](zh-CN/compositor-and-extensions.md)

Smooth 30–60 FPS interaction on low-power CPUs requires avoiding full-page rebuilds and repaints. Aster solves this with a two-tier rendering architecture built on one shared **Layer Compositor**:

1. **Standard Web Auto-Compositing (Zero Private Properties)** — Every standard HTML/CSS page automatically benefits from layered compositing, occlusion culling, persistent ViewTree incremental patching, and bounded VRAM budgets.
2. **`--aster-*` Policy-Enforced Alignment** — An optional, standards-safe set of CSS custom properties that lets HMI developers and AI tools declare explicit UI contracts (analogous to CSS Flexbox replacing `float` heuristics) in exchange for predictable, native-grade frame times.

## Core Layer Compositor

Between `AsterView` and the graphics/2D hardware backend sits an explicit `ViewLayerList` with four native layer types:

| Layer Type | VRAM Cost | Typical Use |
| --- | --- | --- |
| **`SolidColorLayer`** | **0 bytes** | Full-screen modal backdrops (`rgba(...)`) and solid panels—submitted directly as a hardware constant-color fill/blend with zero backing surface. |
| **`ContentLayer`** | Tight bbox | Base UI (`BaseLayer`), modals, toasts, active `transform`/`opacity` animations, and explicitly promoted elements; tracks per-layer `content_damage`. |
| **`DirectTextureLayer`** | Existing buffer | `<canvas>`, decoded `<img>`, and future decoded video frames—composited directly without an intermediate copy. |
| **`ScrollWindowLayer`** | 1× viewport | Root viewport and `overflow: auto`/`scroll`/`hidden` scroll containers—shifts existing pixels via `memmove` on scroll, applies scroll-safe incremental layer patches, and rasterizes only the 1–2 newly exposed narrow strips. |

**Persistent ViewTree + Dirty-Bit Updates**: Local text, button/touch press, style, and DOM edits patch only dirty subtrees and emit tight multi-region damage instead of rebuilding or repainting the whole page. All cached surfaces respect `AsterViewConfig.compositor_cache_bytes` and gracefully evict/fallback under OOM.

## Why `--aster-*` Exists (Policy-Enforced Alignment)

Traditional browser compositors rely on opaque internal heuristics—neither developers nor LLMs can reliably predict when a carousel will promote, drop a layer, or trigger `:hover` recalcs mid-drag.

`--aster-*` replaces guesswork with explicit, non-inheriting CSS contracts:
- **100% Standard CSS Syntax**: Written as CSS custom properties (`--aster-xscroll`, `--aster-element`, `--aster-isolation`, etc.), ignored safely by other browsers and readable via `getComputedStyle()`.
- **Strictly Non-Inheriting (`declared_only`)**: Hints apply only to the exact element where they are declared; children never accidentally inherit card caching or layer promotion.
- **Fail-Closed & Pixel-Safe**: Invalid values, budget limits, or incompatible effects (`filter`, `backdrop-filter`, non-translation transforms) seamlessly fall back to standard rendering with identical visual output.

### Key Capabilities at a Glance

- **High-FPS Card Strips (`--aster-xscroll` / `--aster-yscroll` + `--aster-element: card`)**: Deferred off-screen card layout, LRU card texture pool (`--aster-cache-budget`), frame-paced prefetch (`--aster-prefetch: 1..4`), and active-drag effect skipping (`--aster-scroll-policy: skip-effects | freeze-children`).
- **Update Isolation (`--aster-isolation: strict` / `--aster-container: boundary`)**: Truncates layout/paint invalidation inside headers, footers, badges, or counters.
- **Explicit Layer Control (`--aster-layer: force | none`)**: Force-promote small live indicators without `z-index`, or keep decorative positioned blocks merged in `BaseLayer` to conserve VRAM.
- **Static Surface Caching (`--aster-element: static`)**: Cache heavy static gradients/backgrounds across scene rebuilds.

## Vendor-Neutral GPU Backend (`gpu.h`) & 2D Hardware Offload (`acc2d.h`)

Aster provides two complementary hardware acceleration paths under the unified `AsterGraphics` scene graph:
- **GPU Backend (`ASTER_GPU`, `include/aster/gpu.h`)**: Runs across **Metal**, **OpenGL ES 3.0**, **OpenGL 3.3 Core**, **Vulkan 1.1+** (embedded 7-module SPIR-V 1.0), or custom RHI (`ASTER_GPU_CUSTOM`)—accelerating analytical rounded rects/shadows, separable Gaussian blurs/`backdrop-filter`, CSS `mix-blend-mode`, homogeneous 2.5D perspective, complex nested clips, a `2048×1024` R8 glyph atlas, native YUV420P/NV12 video surfaces, zero-Pixman Canvas 2D compositing, and zero-readback native presentation (`CAMetalLayer` / `EGLSurface`).
- **2D Hardware Offload (`include/aster/acc2d.h`)**: On CPU-rendered or 2D-blitter SoCs (RGA, G2D, DMA2D, PPA, NeoChrom), the Layer Compositor dispatches fills, opaque blits, premultiplied alpha blends, scaled blends, masks, blurs, and scanout presentation through `acc2d.h`, seamlessly syncing cache domains and falling back to Cairo or ThorVG on any unsupported edge case.

Run any app with `ASTER_ACC2D_PROF=1` to print live per-frame diagnostics (`[PROF:layer_comp]`, `[PROF:scroll_win]`, `[PROF:aster_cache]`, `[PROF:inc_patch]`, `[PROF:rebuild]`).

## Related API Reference

- [`--aster-*` Quick Reference & LLM Cheat Sheet](api/web/aster-extensions.md)
- [Vendor-Neutral GPU Backend ABI (`gpu.h`)](api/graphics/gpu-backend.md)
- [2D Hardware Acceleration ABI (`acc2d.h`)](api/graphics/acc2d-abi.md)
