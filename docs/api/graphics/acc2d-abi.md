# 2D Hardware Acceleration C11 ABI (`acc2d.h`)

English | [简体中文](../../zh-CN/api/graphics/acc2d-abi.md)

Header: `include/aster/acc2d.h` · ABI Version: `ASTER_ACC2D_ABI_VERSION` (`1`)

`acc2d.h` is Aster's vendor-neutral C11 contract for offloading 2D fills, blits, premultiplied alpha blending, scaling/rotation, A8 mask fills, blurs, and scanout presentation across both **Cairo** and **ThorVG** backends (plus Canvas 2D solid-rect fills when `MEM_IMPORT_VADDR` is available) to any 2D hardware engine (RGA, G2D, GE, MI_GFX, PPA, DMA2D, NeoChrom, VGLite, D/AVE 2D, or a lightweight GPU blitter).

## Five Core Contract Rules

1. **Inverted Surface Ownership (`alloc_surface`)**: Long-lived hot surfaces (render target, decoded `AsterImage`, compositor `layer_cache`) are allocated by the driver using platform-appropriate memory (CMA, `dma_heap`, DMA-BUF, MMA, SRAM/PSRAM) and exposed to Aster via opaque `hw_handle` + CPU-mapped `vaddr` + `stride_bytes` + `size_bytes`. Never fake acceleration with hidden `memcpy`—return `ASTER_UNSUPPORTED` instead.
2. **Explicit CPU ↔ HW Cache Domains**: Aster tracks `CLEAN`, `CPU_DIRTY`, and `HW_DIRTY` per `Aster2DSurface`, calling `sync_for_hw()` (Clean DCache) only before HW reads and `wait()` + `sync_for_cpu()` (Invalidate DCache) only before CPU reads.
3. **Strict Premultiplied vs. Straight Alpha**: Aster/Cairo internally render premultiplied ARGB8888 (`0xAARRGGBB`). Straight-alpha-only 2D engines must set `ASTER_2D_CAP_BLEND_PREMUL_SRCOVER = 0` so translucent edges never suffer $A^2$ darkening.
4. **Split-Engine Modeling**: Hardware with physically separate scaling/rotation and blending blocks reports compound support explicitly (`CAP_SCALE_WITH_BLEND`, `CAP_ROTATE_WITH_BLEND`, `CAP_SCALE_WITH_MIRROR`).
5. **Runtime Fail-Safe Fallback**: Every operation hook is optional (`NULL` = unsupported) and may return `ASTER_UNSUPPORTED` on any edge case (unaligned rect, oversized layer, unsupported transform); Aster immediately syncs to CPU and renders via Cairo/ThorVG.

## Execution Modes

| Mode | Required Hooks | Best Fit |
| --- | --- | --- |
| **1. Immediate Sync** | `begin_batch = NULL`, `submit_batch = NULL`, `wait = NULL` | Register-level DMA2D / simple sync ioctl drivers; rely on `min_*_area_px` to skip tiny rects. |
| **2. Hardware Queue + Fence** | `wait` implemented (`begin_batch`/`submit_batch` optional) | Queued 2D engines (`MI_GFX`, async RGA, G2D mixer tasks). |
| **3. Command-List / Display-List** | `begin_batch` + `submit_batch` + `wait` | Batch command engines (CMDQ, NeoChrom, D/AVE 2D, VGLite, GPU blitter). |

## Key Capability Fields (`Aster2DCaps`)

- **Memory**: `ASTER_2D_MEM_ALLOC_SURFACE`, `MEM_IMPORT_VADDR` *(IOMMU zero-copy only)*, `MEM_CACHE_COHERENT`, `MEM_EXTERNAL_TARGET`, `MEM_SYNC_RECT`.
- **Extended Visual Effects (v1 trailing hooks)**: `ASTER_2D_CAP_BLEND_MODES_EXT` (`PLUS_LIGHTER` / `SCREEN` / `MULTIPLY`), `ASTER_2D_CAP_COLOR_MATRIX` (`color_matrix()` 4×5 RGBA filter), `ASTER_2D_CAP_MASK_BLIT` (`mask_blit()` source modulated by A8 mask for rounded frosted glass), `ASTER_2D_CAP_PERSPECTIVE` (`persp_blit()` 2.5D projective quad blit); tracked via `Aster2DStats.{hw_mask_blits,hw_color_matrices,hw_persp_blits}`.
- **HW Image Decode, Cursor & Multi-Rect Present**: `ASTER_2D_CAP_DECODE_JPEG` / `ASTER_2D_CAP_DECODE_PNG` (`decode_image()` zero-copy decode into a driver-allocated `Aster2DSurface`, returning `ASTER_UNSUPPORTED` on unsupported sub-formats for seamless CPU fallback), `ASTER_2D_CAP_HW_CURSOR` (`set_cursor()` / `aster_graphics_set_cursor()` / `aster_view_set_cursor()` for dedicated cursor planes, with minimal two-rect pre-present save-under fallback on single-plane displays), and multi-rect presentation (`aster_graphics_present()` / `aster_view_present_acc2d()`); tracked via `Aster2DStats.{hw_image_decodes,hw_batches,hw_waits}`.
- **Alignment & Limits**: `addr_align_bytes`, `stride_align_bytes`, `size_align_bytes`, `rect_{x,y,w,h}_align`, `min_{width,height}`, `max_{src,dst}_{width,height}`, `min/max_scale_q16`.
- **Dispatch Thresholds**: `min_fill_area_px`, `min_blit_area_px`, `min_blend_area_px` (prevents syscall/cache overhead from beating CPU NEON on tiny rectangles).

## Attachment & Diagnostics Example

```c
#include <aster/acc2d.h>

Aster2DAccelerator acc = {
    .abi_version = ASTER_ACC2D_ABI_VERSION,
    .struct_size = sizeof(Aster2DAccelerator),
    .context = driver_ctx,
    .query_caps = drv_query_caps,
    .alloc_surface = drv_alloc_surface,
    .free_surface = drv_free_surface,
    .sync_for_hw = drv_sync_for_hw,
    .sync_for_cpu = drv_sync_for_cpu,
    .blit = drv_blit,
    .present = drv_present,
};

aster_view_set_accelerator(view, &acc);
aster_view_set_target_surface(view, &display_surface);

/* Before CPU readback or software scanout copy: */
aster_view_sync_target_cpu(view);

/* Inspect offload coverage vs CPU fallbacks: */
Aster2DStats st = aster_view_acc2d_stats(view);
```

Set `ASTER_ACC2D_PROF=1` at runtime for per-frame `[PROF:layer_comp]` / `[PROF:scroll_win]` / `[PROF:aster_cache]` timing logs.
