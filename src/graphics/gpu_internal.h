/*
 * Aster | A S T E R
 * Internal GPU Renderer & Platform Driver Registry | 2026-12-13
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_GPU_INTERNAL_H
#define ASTER_GPU_INTERNAL_H

#include "gfx_internal.h"
#include "aster/gpu.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const AsterGraphicsBackend aster_gpu_backend;

/* Industry-standard GPU platform backends under src/graphics/platform/{metal,gl,vulkan}/ */
#if ASTER_GPU_ENABLE_METAL
AsterStatus aster_gpu_metal_create(const AsterGpuConfig *cfg, AsterGpuDevice *out_dev);
#endif
#if ASTER_GPU_ENABLE_GL
AsterStatus aster_gpu_gl_create(const AsterGpuConfig *cfg, AsterGpuDevice *out_dev);
#endif
#if ASTER_GPU_ENABLE_GLES
AsterStatus aster_gpu_gles_create(const AsterGpuConfig *cfg, AsterGpuDevice *out_dev);
#endif
#if ASTER_GPU_ENABLE_VULKAN
AsterStatus aster_gpu_vulkan_create(const AsterGpuConfig *cfg, AsterGpuDevice *out_dev);
#endif

/* 2D Path Tessellator & Analytical Shape Detector (src/graphics/gpu_tess.c) */
typedef struct {
    float x, y, w, h;
    float r[4]; /* tl, tr, br, bl */
    bool  is_rect;
    bool  is_round_rect;
} AsterGpuFastShape;

/* Detects axis-aligned rectangle or rounded rectangle from path commands. */
bool aster_gpu_detect_fast_shape(const AsterPath *path, AsterGpuFastShape *out);

typedef struct {
    AsterGpuVertex *verts;
    uint32_t        vert_count;
    uint32_t        vert_cap;
    uint16_t       *indices;
    uint32_t        index_count;
    uint32_t        index_cap;
} AsterGpuMeshBuilder;

void aster_gpu_mesh_reset(AsterGpuMeshBuilder *mb);
void aster_gpu_mesh_free(Aster *owner, AsterGpuMeshBuilder *mb);

/* Tessellate filled path (handles cubic Beziers, multiple subpaths, concave polygons, even-odd/non-zero). */
AsterStatus aster_gpu_tessellate_fill(Aster *owner, const AsterPath *path,
                                      AsterFillRule rule, AsterTransform xform,
                                      uint32_t premul_color, AsterGpuMeshBuilder *out);

/* Tessellate stroked path (butt/round/square caps, miter/round/bevel joins, dash pattern). */
AsterStatus aster_gpu_tessellate_stroke(Aster *owner, const AsterPath *path,
                                        const AsterPathStyle *style, AsterTransform xform,
                                        uint32_t premul_color, AsterGpuMeshBuilder *out);

/* Helper: premultiplied 0xAARRGGBB from straight AsterColor + extra alpha [0..1]. */
static inline uint32_t aster_gpu_pack_premul(AsterColor c, float extra_alpha)
{
    float a = ((float)c.a / 255.0f) * extra_alpha;
    if (a < 0.0f) a = 0.0f;
    if (a > 1.0f) a = 1.0f;
    uint32_t pa = (uint32_t)(a * 255.0f + 0.5f);
    uint32_t pr = (uint32_t)(((float)c.r * a) + 0.5f);
    uint32_t pg = (uint32_t)(((float)c.g * a) + 0.5f);
    uint32_t pb = (uint32_t)(((float)c.b * a) + 0.5f);
    if (pr > pa) pr = pa;
    if (pg > pa) pg = pa;
    if (pb > pa) pb = pa;
    return (pa << 24) | (pr << 16) | (pg << 8) | pb;
}

#ifdef __cplusplus
}
#endif

#endif /* ASTER_GPU_INTERNAL_H */
