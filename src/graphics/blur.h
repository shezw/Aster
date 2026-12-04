/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_GRAPHICS_BLUR_H
#define ASTER_GRAPHICS_BLUR_H
#include "aster/aster.h"
typedef struct {
    unsigned support,passes,radii[3],kernel_radius;
    uint32_t weights[23]; /* Small sigma: normalized symmetric Q16 Gaussian. */
} AsterBlurPlan;
/* Zero outside the image; positive normalized weights preserve premultiplied
 * RGBA. Large sigma uses three sliding box passes; small sigma stays smooth.
 * Caller owns tightly packed pixels and equally sized non-overlapping scratch.
 * Native adapters may allocate bounded staging buffers. Channels must be 1 or4. Tiled callers
 * supply support pixels of halo and discard that halo after filtering. */
AsterStatus aster_blur_plan(double sigma,AsterBlurPlan *);
AsterStatus aster_backend_blur(Aster *,const AsterBlurPlan *,uint8_t *,uint8_t *,uint32_t,uint32_t,unsigned);
#endif
