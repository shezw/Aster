/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "bitmap_internal.h"
#include "../core/internal.h"
#include <string.h>
AsterStatus aster_bitmap_retain(AsterBitmap *b)
{
    if(!b)return ASTER_INVALID;
    if(b->references==SIZE_MAX)return ASTER_LIMIT;
    ++b->references;return ASTER_OK;
}
bool aster_bitmap_alloc_pixels(AsterBitmap *b, uint32_t width, uint32_t height, uint32_t usage, bool zero)
{
    if (!b || !b->owner || !width || !height || width > SIZE_MAX / 4 / height) return false;
    size_t bytes = (size_t)width * height * 4;
    if (b->owner->acc2d_alloc_bitmap) {
        uint32_t *pixels = NULL;
        void *surf = NULL, *free_ctx = NULL;
        void (*free_fn)(void *, void *) = NULL;
        void (*dirty_fn)(void *) = NULL;
        if (b->owner->acc2d_alloc_bitmap(b->owner->acc2d_state, width, height, usage,
                                         &pixels, &surf, &free_fn, &free_ctx, &dirty_fn)) {
            b->pixels = pixels;
            b->hw_surface = surf;
            b->hw_free = free_fn;
            b->hw_ctx = free_ctx;
            b->hw_mark_dirty = dirty_fn;
            if (zero) memset(pixels, 0, bytes);
            return true;
        }
    }
    b->pixels = aster_allocate(b->owner, bytes);
    if (!b->pixels) return false;
    if (zero) memset(b->pixels, 0, bytes);
    return true;
}
void aster_bitmap_mark_cpu_dirty(AsterBitmap *b)
{
    if (b && b->hw_surface && b->hw_mark_dirty) b->hw_mark_dirty(b->hw_surface);
}
void aster_bitmap_release(AsterBitmap *b)
{
    if(b && !--b->references){
        if(b->hw_surface && b->hw_free) b->hw_free(b->hw_ctx, b->hw_surface);
        else aster_free(b->owner,b->pixels);
        aster_free(b->owner,b);
    }
}
AsterImageSize aster_bitmap_size(const AsterBitmap *b)
{return b?(AsterImageSize){b->width,b->height}:(AsterImageSize){0,0};}
AsterImageSize aster_bitmap_natural_size(const AsterBitmap *b)
{
    if(!b)return (AsterImageSize){0,0};
    return (AsterImageSize){
        b->natural_width?b->natural_width:b->width,
        b->natural_height?b->natural_height:b->height
    };
}
AsterStatus aster_bitmap_from_raw_pixels(Aster *a, const uint32_t *pixels, uint32_t width, uint32_t height,
                                         uint32_t natural_width, uint32_t natural_height, bool downsampled,
                                         AsterBitmap **out)
{
    if(out)*out=NULL;
    if(!a || !pixels || !width || !height || !out)return ASTER_INVALID;
    AsterBitmap *b=aster_allocate(a,sizeof(*b));
    if(!b)return ASTER_NOMEM;
    *b=(AsterBitmap){
        .owner=a,.width=width,.height=height,
        .natural_width=natural_width?natural_width:width,
        .natural_height=natural_height?natural_height:height,
        .downsampled=downsampled,.references=1
    };
    if(!aster_bitmap_alloc_pixels(b,width,height,1u<<2,false)){
        aster_free(a,b);
        return ASTER_NOMEM;
    }
    memcpy(b->pixels,pixels,(size_t)width*(size_t)height*4u);
    *out=b;
    return ASTER_OK;
}
const uint32_t *aster_bitmap_pixels(const AsterBitmap *b){return b?b->pixels:NULL;}
