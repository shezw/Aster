/* Aster | Private to Pixman's fast path table | 2026-12-14 */
#pragma once
#include "rows.h"

/* Pixman resolves transforms, clips, source type and mask flags before
 * dispatch. In particular a solid can also be a repeated 1x1 image. */
static void xtensa_solid_over(pixman_implementation_t *imp, pixman_composite_info_t *info)
{
    PIXMAN_COMPOSITE_ARGS(info);
    uint32_t color = _pixman_image_get_solid(imp, src_image, dest_image->bits.format);
    if (!color) return;
    uint32_t *dst;
    int stride;
    PIXMAN_IMAGE_GET_LINE(dest_image, dest_x, dest_y, uint32_t, stride, dst, 1);
    if (mask_image) {
        uint8_t *mask;
        int ms;
        PIXMAN_IMAGE_GET_LINE(mask_image, mask_x, mask_y, uint8_t, ms, mask, 1);
        for (int y = 0; y < height; ++y)
            aster_xtensa_a8_over(dst + y * stride, color, width, mask + y * ms);
    } else {
        for (int y = 0; y < height; ++y)
            aster_xtensa_solid_over(dst + y * stride, color, width);
    }
}
