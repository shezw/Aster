# Unified Scene & Graphics Backends (`graphics.h`)

English | [简体中文](../../zh-CN/api/graphics/scene-backends.md)

Header: `include/aster/graphics.h` · CMake target: `aster_graphics`

Aster exposes one retained C11 2D scene graph backed by **Roman** (`ASTER_ROMAN`), **Cairo/Pixman** (`ASTER_CAIRO`), **ThorVG** (`ASTER_THORVG`), or the vendor-neutral **GPU Backend** (`ASTER_GPU` — Metal / OpenGL ES 3.0 / OpenGL 3.3 / Vulkan 1.1+). CPU backends render into caller-owned premultiplied `0xAARRGGBB` pixel targets (`AsterDrawTarget`), while `ASTER_GPU` supports both zero-readback native surface presentation and CPU readback.

## Choosing Between Roman, GPU, and Legacy CPU Baselines

| Dimension | `ASTER_ROMAN` *(Default CPU)* | `ASTER_GPU` (Metal / GLES / GL / Vulkan) | `ASTER_CAIRO` / `ASTER_THORVG` *(Opt-in Legacy)* |
| --- | --- | --- | --- |
| **Strengths** | Pure C11, BSD-3-Clause, zero external dependencies, per-instance isolation (no global vendor lock), 128×64 tiled compositing, NEON/SSE2 row kernels, analytical/coverage rounded shadows. | Hardware-accelerated SDF rects/shadows, separable Gaussian blur/`backdrop-filter`, CSS `mix-blend-mode`, 2.5D perspective, `2048×1024` R8 glyph atlas, YUV/NV12 video, zero-Pixman Canvas 2D, zero-readback present. | Retained in-tree (`OFF` by default) for historical pixel and performance regression comparisons. |
| **Build Toggle** | `-DASTER_BACKEND_ROMAN=ON` *(default across all profiles)* | `-DASTER_BACKEND_GPU=ON` (+ `ASTER_GPU_{METAL,GL,GLES,VULKAN}`) | `-DASTER_BACKEND_CAIRO=ON` / `-DASTER_BACKEND_THORVG=ON` |
| **Runtime Check** | `aster_backend_compiled(ASTER_ROMAN)` | `aster_backend_compiled(ASTER_GPU)` + `aster_gpu_backend_compiled(kind)` | `aster_backend_compiled(ASTER_CAIRO)` / `aster_backend_compiled(ASTER_THORVG)` |
| **Switching** | Selected by default in `AsterViewConfig`, or explicitly at `aster_graphics_create()` / `--backend roman`. | Selected at `aster_graphics_create()` / `--backend gpu`. | Selected at `aster_graphics_create()` / `--backend cairo\|thorvg`. |

See [Vendor-Neutral GPU Backend ABI (`gpu.h`)](gpu-backend.md) for GPU-specific APIs, or enable `-DASTER_BACKEND_CAIRO=ON -DASTER_BACKEND_THORVG=ON` to run `Playground/Cairo/` and `Playground/ThorVG/` comparison benches.

## Roman Software Rendering (`ASTER_ROMAN`)

[Roman](https://github.com/shezw/roman) is Aster's default pure-C11 2D software rendering engine for strided premultiplied ARGB32 targets, analytical rounded boxes, path rasterization, gradients/patterns, and tiled compositing.

| Task | Configuration or API |
| --- | --- |
| Build | Enabled by default (`ASTER_BACKEND_ROMAN=ON`) across all 5 `ASTER_PROFILE` presets. Automatically fetched via `runtime/dependencies.json`, or overridden locally via `-DASTER_ROMAN_ROOT=/path/to/roman` (containing `Roman.cmake`). |
| Zero-Legacy Footprint | Default builds disable `ASTER_BACKEND_CAIRO` and `ASTER_BACKEND_THORVG`, linking zero Cairo, Pixman, ThorVG, FreeType, or HarfBuzz code. |
| Query and select | Check `aster_backend_compiled(ASTER_ROMAN)` or `aster_build_info().features & ASTER_FEATURE_ROMAN`. `aster_view_config_init()` selects `ASTER_ROMAN` by default when compiled; pass `ASTER_ROMAN` to `aster_graphics_create()` or `--backend roman` in CLI hosts. |
| Memory & Isolation | Zero process-global mutexes—independent `Aster *` instances render concurrently on separate threads. Isolated blend layers use `128 × 64` pixel tiles; perspective and backdrop filters allocate bounded snapshots inside the instance budget. |
| SIMD & Limits | Includes ARMv8 NEON and x86 SSE2 fast row kernels with portable scalar C11 fallback. Check return values for `ASTER_UNSUPPORTED` on unsupported non-uniform stroke/clip combinations. |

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
aster_graphics_create(aster, ASTER_ROMAN, &gfx);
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
