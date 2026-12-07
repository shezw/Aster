# Unified Scene & Dual CPU Backends (`graphics.h`)

English | [简体中文](../../zh-CN/api/graphics/scene-backends.md)

Header: `include/aster/graphics.h` · CMake target: `aster_graphics`

Aster exposes one retained C11 2D scene graph backed by either **Cairo/Pixman** (`ASTER_CAIRO`) or **ThorVG** (`ASTER_THORVG`). Both backends render into caller-owned native-endian premultiplied `0xAARRGGBB` pixel targets (`AsterDrawTarget`) and share Aster's memory allocator.

## Choosing Between Cairo and ThorVG

| Dimension | `ASTER_CAIRO` (Cairo + Pixman) | `ASTER_THORVG` (ThorVG CPU) |
| --- | --- | --- |
| **Strengths** | Mature Pixman SIMD pixel compositing, strong clip/mask fidelity, fast opaque/blended rectangle fills, wired to `acc2d.h`. | Compact C++ core, strong retained vector scene reuse across frames, wired to `acc2d.h` rect/image offload, MIT license. |
| **Build Toggle** | `-DASTER_BACKEND_CAIRO=ON` | `-DASTER_BACKEND_THORVG=ON` |
| **Runtime Check** | `aster_backend_compiled(ASTER_CAIRO)` | `aster_backend_compiled(ASTER_THORVG)` |
| **Switching** | Selected at `aster_graphics_create()` / `aster_view_create()` (no hot switching per scene). | Same. |

Use the standalone workbenches in `Playground/Cairo/` and `Playground/ThorVG/` to benchmark both backends head-to-head on your target CPU.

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
