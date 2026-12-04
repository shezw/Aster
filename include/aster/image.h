/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_IMAGE_H
#define ASTER_IMAGE_H
#include "aster.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct AsterBitmap AsterBitmap;
typedef struct { uint32_t width,height; } AsterImageSize;
/* Immutable, budgeted pixels independent of a drawing context. Native-endian
 * premultiplied 0xAARRGGBB, tightly packed rows. No process/global image cache.
 * Release each owned reference before destroying the instance. */
/* Format is detected by contents: PNG, JPEG (EXIF orientation applied), or optional still WebP.
 * GIF is deliberately unsupported. PNG-specific entries accept only PNG. */
AsterStatus aster_bitmap_load(Aster *,const char *resource_path,AsterBitmap **);
AsterStatus aster_bitmap_decode(Aster *,const void *bytes,size_t length,AsterBitmap **);
AsterStatus aster_bitmap_load_png(Aster *,const char *resource_path,AsterBitmap **);
/* Borrow encoded bytes for this call; decoded pixels are owned and budgeted. */
AsterStatus aster_bitmap_decode_png(Aster *,const void *bytes,size_t length,AsterBitmap **);
AsterStatus aster_bitmap_retain(AsterBitmap *);
void aster_bitmap_release(AsterBitmap *);
AsterImageSize aster_bitmap_size(const AsterBitmap *);
AsterImageSize aster_bitmap_natural_size(const AsterBitmap *);
const uint32_t *aster_bitmap_pixels(const AsterBitmap *);
#ifdef __cplusplus
}
#endif
#endif
