/* Aster | A S T E R | 2026-12-01
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_ACC2D_INTERNAL_H
#define ASTER_ACC2D_INTERNAL_H

#include "aster/acc2d.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AsterGraphics AsterGraphics;
typedef struct AsterGraphicsDomain AsterGraphicsDomain;
typedef struct AsterImage AsterImage;

typedef struct AsterAcc2DOwnedSurface {
    struct AsterAcc2DOwnedSurface *prev, *next;
    Aster *owner;
    AsterGraphicsDomain *domain;
    void (*free_surface)(void *context, Aster2DSurface *surface);
    void (*release_import)(void *context, Aster2DSurface *surface);
    void *driver_context;
    Aster2DSurface surface;
    bool imported;
    bool recyclable;
} AsterAcc2DOwnedSurface;

Aster2DSurface *aster_acc2d_active_target(AsterGraphics *g);
Aster2DSurface *aster_acc2d_resolve_image(AsterGraphics *g, AsterImage *image);
void aster_acc2d_free_owned_surface(AsterAcc2DOwnedSurface *owned);
void aster_acc2d_trim_pools(AsterGraphicsDomain *domain);
void aster_acc2d_detach_domain(AsterGraphicsDomain *domain);

AsterStatus aster_acc2d_ensure_cpu(AsterGraphics *g, Aster2DSurface *surf, const AsterPixelRect *rect);
AsterStatus aster_acc2d_submit_batch(AsterGraphicsDomain *domain);
AsterStatus aster_acc2d_finish_batch(AsterGraphicsDomain *domain);
void aster_acc2d_begin_frame(AsterGraphics *g);
AsterStatus aster_acc2d_end_frame(AsterGraphics *g);

bool aster_acc2d_try_fill(AsterGraphics *g,
                          Aster2DSurface *dst,
                          AsterPixelRect rect,
                          const AsterPixelRect *clip,
                          AsterColor color,
                          bool replace_src);

bool aster_acc2d_try_fill_blend(AsterGraphics *g,
                                Aster2DSurface *dst,
                                AsterPixelRect rect,
                                const AsterPixelRect *clip,
                                AsterColor color,
                                Aster2DBlendMode blend);

bool aster_acc2d_try_blit(AsterGraphics *g,
                          Aster2DSurface *src,
                          AsterPixelRect src_rect,
                          Aster2DSurface *dst,
                          AsterPixelRect dst_rect,
                          const AsterPixelRect *clip,
                          bool src_opaque,
                          uint8_t global_alpha,
                          AsterImageSampling sampling,
                          uint32_t transform_flags);

bool aster_acc2d_try_blit_blend(AsterGraphics *g,
                                Aster2DSurface *src,
                                AsterPixelRect src_rect,
                                Aster2DSurface *dst,
                                AsterPixelRect dst_rect,
                                const AsterPixelRect *clip,
                                bool src_opaque,
                                uint8_t global_alpha,
                                AsterImageSampling sampling,
                                uint32_t transform_flags,
                                Aster2DBlendMode blend);

bool aster_acc2d_try_blur(AsterGraphics *g,
                          Aster2DSurface *src,
                          AsterPixelRect src_rect,
                          Aster2DSurface *dst,
                          AsterPixelRect dst_rect,
                          float radius_x,
                          float radius_y);

bool aster_acc2d_try_mask_fill(AsterGraphics *g,
                               Aster2DSurface *mask,
                               AsterPixelRect mask_rect,
                               Aster2DSurface *dst,
                               AsterPixelRect dst_rect,
                               const AsterPixelRect *clip,
                               AsterColor color,
                               Aster2DBlendMode blend);

bool aster_acc2d_try_mask_blit(AsterGraphics *g,
                               Aster2DSurface *src,
                               AsterPixelRect src_rect,
                               Aster2DSurface *mask,
                               AsterPixelRect mask_rect,
                               Aster2DSurface *dst,
                               AsterPixelRect dst_rect,
                               const AsterPixelRect *clip,
                               Aster2DBlendMode blend,
                               uint8_t global_alpha,
                               AsterImageSampling sampling);

bool aster_acc2d_try_color_matrix(AsterGraphics *g,
                                  Aster2DSurface *src,
                                  AsterPixelRect src_rect,
                                  Aster2DSurface *dst,
                                  AsterPixelRect dst_rect,
                                  const float matrix[20]);

bool aster_acc2d_try_persp_blit(AsterGraphics *g,
                                Aster2DSurface *src,
                                AsterPixelRect src_rect,
                                Aster2DSurface *dst,
                                const float dst_xy[8],
                                const float dst_w[4],
                                const AsterPixelRect *clip,
                                Aster2DBlendMode blend,
                                uint8_t global_alpha,
                                AsterImageSampling sampling);

bool aster_acc2d_alloc_a8_surface(AsterGraphics *g,
                                  uint32_t width,
                                  uint32_t height,
                                  AsterAcc2DOwnedSurface **out_owned);

Aster2DSurface *aster_acc2d_acquire_a8_staging(AsterGraphics *g, uint32_t width, uint32_t height);

bool aster_acc2d_alloc_image_surface(AsterGraphics *g,
                                     uint32_t width,
                                     uint32_t height,
                                     uint32_t usage,
                                     AsterAcc2DOwnedSurface **out_owned);

bool aster_acc2d_supports_opacity_group(AsterGraphics *g);
Aster2DSurface *aster_acc2d_acquire_group_surface(AsterGraphics *g, uint32_t width, uint32_t height);
void aster_acc2d_release_group_surface(AsterGraphics *g, Aster2DSurface *surface);
bool aster_acc2d_clear_staging(AsterGraphics *g, Aster2DSurface *dst, AsterPixelRect rect);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_ACC2D_INTERNAL_H */
