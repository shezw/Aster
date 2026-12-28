# Unified Scene & Graphics Backends (`graphics.h`)

English | [简体中文](../../zh-CN/api/graphics/scene-backends.md)

Header: `include/aster/graphics.h` · CMake target: `aster_graphics`

Aster exposes one retained C11 2D scene graph backed by **Roman** (`ASTER_ROMAN`), **Cairo/Pixman** (`ASTER_CAIRO`), **ThorVG** (`ASTER_THORVG`), or the vendor-neutral **GPU Backend** (`ASTER_GPU` — Metal / OpenGL ES 3.0 / OpenGL 3.3 / Vulkan 1.1+). CPU backends render into caller-owned premultiplied `0xAARRGGBB` pixel targets (`AsterDrawTarget`), while `ASTER_GPU` supports both zero-readback native surface presentation and CPU readback.

## Choosing Between Cairo, ThorVG, and GPU

| Dimension | `ASTER_CAIRO` (Cairo + Pixman) | `ASTER_THORVG` (ThorVG CPU) | `ASTER_GPU` (Metal / GLES / GL / Vulkan) |
| --- | --- | --- | --- |
| **Strengths** | Mature Pixman SIMD pixel compositing, strong clip/mask fidelity, fast rect fills, wired to `acc2d.h`. | Compact C++ core, strong retained vector scene reuse across frames, wired to `acc2d.h`, MIT license. | Hardware-accelerated SDF rects/shadows, separable Gaussian blur/`backdrop-filter`, CSS `mix-blend-mode`, 2.5D perspective, `2048×1024` R8 glyph atlas, YUV/NV12 video, zero-Pixman Canvas 2D, zero-readback present. |
| **Build Toggle** | `-DASTER_BACKEND_CAIRO=ON` | `-DASTER_BACKEND_THORVG=ON` | `-DASTER_BACKEND_GPU=ON` (+ `ASTER_GPU_{METAL,GL,GLES,VULKAN}`) |
| **Runtime Check** | `aster_backend_compiled(ASTER_CAIRO)` | `aster_backend_compiled(ASTER_THORVG)` | `aster_backend_compiled(ASTER_GPU)` + `aster_gpu_backend_compiled(kind)` |
| **Switching** | Selected at `aster_graphics_create()` / `aster_view_create()` (no hot switching per scene). | Same. | Same (or `--backend gpu` in `aster_view_demo`). |

See [Vendor-Neutral GPU Backend ABI (`gpu.h`)](gpu-backend.md) for GPU-specific APIs, or use `Playground/Cairo/` and `Playground/ThorVG/` to benchmark CPU backends head-to-head.

## Roman software rendering

[Roman](https://github.com/shezw/roman) is an optional CX backend for strided premultiplied ARGB32 targets, rounded clips and tiled compositing. It is disabled by default.

| Task | Configuration or API |
| --- | --- |
| Build | Set `ASTER_BACKEND_ROMAN=ON` and point `ASTER_ROMAN_ROOT` to the directory containing `Roman.cmake`. Set `ROMAN_CXC` to the host compiler and `ROMAN_RUNTIME` to the directory containing `cx_runtime.h`. |
| Standalone | Disable `ASTER_BACKEND_CAIRO`, `ASTER_BACKEND_THORVG`, `ASTER_BACKEND_GPU` and `ASTER_BUILD_PLAYGROUNDS` to avoid linking Cairo or Pixman. Mixed builds may retain these dependencies. |
| Query and select | Check `aster_backend_compiled(ASTER_ROMAN)` or `aster_build_info().features & ASTER_FEATURE_ROMAN`. Select `ASTER_ROMAN` when creating a scene or view, or use `--backend roman` in the demo. |
| Memory | Ordinary isolated layers use 128 × 64 pixel tiles. Perspective needs a local source image and backdrop filters need a snapshot. Partial redraw with backdrop effects can require a full temporary frame. |
| Limits | Little-endian AArch64 supports NEON. Check return values for `ASTER_UNSUPPORTED` on complex nested clips and nonuniform strokes. |

## Retained Scene Primitives (`graphics.h`)

| API Group | Key Functions | Notes |
| --- | --- | --- |
| **Scenes & Targets** | `aster_graphics_create`, `aster_graphics_create_offscreen`, `aster_graphics_target`, `aster_graphics_render`, `aster_graphics_render_region`, `aster_graphics_render_over`, `aster_graphics_reset` | Offscreen scenes share the backend & budget; handles never cross scenes (share pixels via `AsterBitmap`). |
| **Paths & Brushes** | `aster_path_create`, `aster_path_set`, `aster_path_round_rect`, `AsterBrush` (`SOLID`/`LINEAR`/`RADIAL` with focal circle & spread), `AsterStrokeDash` | Maximum 4,096 dash entries; `AsterPathStyle` copies stops & dashes on call. |
| **Images & Shadows** | `aster_image_create/update`, `aster_image_from_bitmap`, `aster_image_load` (PNG/JPEG+EXIF), `aster_image_round_rect_shadow` | Rounded-box shadow mask supports blur `0..1024 px` + spread. |
| **Scene Graph** | `aster_draw_group`, `aster_draw_path`, `aster_draw_image`, `aster_draw_append`, `aster_draw_transform`, `aster_draw_opacity`, `aster_draw_style` | Max tree depth 256; affine order matches CSS (`x'=a*x+c*y+e; y'=b*x+d*y+f`). |
| **Region Clipping** | `aster_draw_clip`, `aster_clip_path`, `aster_clip_combine` (`UNION`/`INTERSECTION`), `aster_clip_transform`, `aster_draw_clip_region` | Immutable DAG up to 65,536 nodes / 64 levels. |

## Display Density (HiDPI / DPR)

- Set default density on `AsterPlatform.device_pixel_ratio` or per-view on `AsterViewConfig.device_pixel_ratio`.
- Update logical size and scale atomically on display changes with `aster_view_set_display(view, logical_w, logical_h, dpr)` (backing target dimensions are `round(logical * dpr)`).

## Minimal Direct Scene Example

```c
AsterGraphics *gfx = NULL;
aster_graphics_create(aster, ASTER_CAIRO, &gfx);
aster_graphics_target(gfx, (AsterDrawTarget){ pixels, 800, 480, 800 });

AsterPath *card = NULL;
aster_path_create(gfx, &card);
aster_path_round_rect(card, 40.f, 40.f, 240.f, 120.f, 16.f);

AsterPathStyle style = {
    .fill = { .kind = ASTER_BRUSH_SOLID, .color = { 14, 165, 233, 255 } },
    .rule = ASTER_FILL_NONZERO,
};
AsterDrawNode *node = NULL;
aster_draw_path(gfx, card, &style, &node);
aster_draw_append(aster_graphics_root(gfx), node);

aster_graphics_render(gfx, (AsterColor){ 15, 23, 42, 255 });
aster_graphics_destroy(gfx);
```
