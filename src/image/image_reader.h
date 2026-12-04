/* Aster | Private streaming image decoders | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_IMAGE_READER_H
#define ASTER_IMAGE_READER_H
#include "bitmap_internal.h"
typedef struct {
    void *context;
    size_t (*read)(void *context, unsigned char *out, size_t length);
} AsterImageReader;
AsterStatus aster_png_decode(AsterImageReader *, AsterBitmap *);
AsterStatus aster_jpeg_decode(AsterImageReader *,AsterBitmap *,const unsigned char *orientation,unsigned char *applied);
AsterStatus aster_jpeg_decode_scaled(AsterImageReader *,AsterBitmap *,const unsigned char *orientation,unsigned char *applied,uint32_t max_dim);
AsterStatus aster_jpeg_decode_mem_raw(const unsigned char *bytes,size_t length,unsigned char orientation,uint32_t max_dim,
                                      uint32_t **out_pixels,uint32_t *out_w,uint32_t *out_h,
                                      uint32_t *out_nat_w,uint32_t *out_nat_h,bool *out_downsampled);
AsterStatus aster_png_decode_mem_raw(const unsigned char *bytes,size_t length,
                                     uint32_t **out_pixels,uint32_t *out_w,uint32_t *out_h);
static inline bool aster_image_little_endian(void)
{
    const uint16_t one=1;
    return *(const unsigned char *)&one!=0;
}
#endif
