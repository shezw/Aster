/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SHADOW_MASK_H
#define ASTER_SHADOW_MASK_H
#include "aster/graphics.h"
typedef struct {
    double width,height,radius[4][2]; /* TL, TR, BR, BL; already normalized. */
} AsterShadowShape;
typedef struct {
    Aster *owner;
    uint8_t *pixels;
    uint32_t width,height,full_width,full_height,left,top,padding;
} AsterShadowMask;
/* Compact only the translation-invariant center bands. The original pixel
 * phase and the complete finite blur halo are preserved at all four corners.
 * 'compact=false' is the uncompressed witness used by the regression test. */
AsterStatus aster_shadow_mask_create(Aster *,const AsterShadowShape *,double sigma,bool compact,AsterShadowMask *);
/* Copy glyph/other A8 coverage and surround it with complete blur support.
 * The caller retains the input; output is an ordinary, uncompressed mask. */
AsterStatus aster_shadow_mask_from_coverage(Aster *,const uint8_t *,uint32_t width,uint32_t height,double sigma,AsterShadowMask *);
void aster_shadow_mask_clear(AsterShadowMask *);
void aster_shadow_shape_normalize(AsterShadowShape *);
/* Expand only the selected visible region into one ordinary image. One image
 * preserves continuous filtering across fractional/affine transforms; no
 * separately antialiased patch edges are introduced. These RGBA bytes remain
 * budgeted separately from the compact temporary A8 mask. */
AsterStatus aster_shadow_image(AsterGraphics *,const AsterShadowMask *,double mask_x,double mask_y,AsterRect region,bool inverse,AsterColor,AsterImage **,double *x,double *y);
AsterStatus aster_shadow_image_recolor(AsterImage *,const AsterShadowMask *,double relative_x,double relative_y,bool inverse,AsterColor);
#endif
