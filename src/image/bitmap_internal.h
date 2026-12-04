/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_BITMAP_INTERNAL_H
#define ASTER_BITMAP_INTERNAL_H
#include "aster/image.h"
struct AsterBitmap {
    Aster *owner;
    uint32_t *pixels;
    uint32_t width,height;
    uint32_t natural_width,natural_height;
    bool downsampled;
    size_t references;
    void *hw_surface;
    void (*hw_free)(void *ctx, void *surface);
    void *hw_ctx;
    void (*hw_mark_dirty)(void *surface);
};
bool aster_bitmap_alloc_pixels(AsterBitmap *b, uint32_t width, uint32_t height, uint32_t usage, bool zero);
void aster_bitmap_mark_cpu_dirty(AsterBitmap *b);
AsterImageSize aster_bitmap_natural_size(const AsterBitmap *b);
AsterStatus aster_bitmap_load_scaled(Aster *a, const char *path, uint32_t max_dim, AsterBitmap **out);
AsterStatus aster_bitmap_from_raw_pixels(Aster *a, const uint32_t *pixels, uint32_t width, uint32_t height,
                                         uint32_t natural_width, uint32_t natural_height, bool downsampled,
                                         AsterBitmap **out);
/* Thread-safe raw decoders (no Aster* or AsterVendorScope access; caller frees *out_pixels via aster_image_free_raw_pixels()). */
AsterStatus aster_image_decode_mem_raw(const unsigned char *bytes, size_t length, uint32_t max_dim,
                                       uint32_t **out_pixels, uint32_t *out_w, uint32_t *out_h,
                                       uint32_t *out_nat_w, uint32_t *out_nat_h, bool *out_downsampled);
void aster_image_free_raw_pixels(uint32_t *pixels);
void aster_rgba_to_native(uint32_t *,const uint8_t *,unsigned,bool);
void aster_native_to_rgba(uint8_t *,const uint32_t *,unsigned);
void aster_cmyk_to_native(uint8_t *,unsigned,bool);
#endif
