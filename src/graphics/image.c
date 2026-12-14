/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "../image/bitmap_internal.h"
#include <string.h>
AsterImageSize aster_image_size(const AsterImage *i)
{ return i ? (AsterImageSize){i->width,i->height} : (AsterImageSize){0,0}; }
AsterStatus aster_image_create(AsterGraphics *g, uint32_t w, uint32_t h, AsterImage **out)
{
    if (!out) return ASTER_INVALID;
    *out = NULL;
    if (!g || !w || !h || w > INT32_MAX / 4 || h > INT32_MAX || (uint64_t)w*h > SIZE_MAX / 4) return ASTER_INVALID;
    AsterImage *i = aster_allocate(g->owner, sizeof(*i));
    if (!i) return ASTER_NOMEM;
    AsterAcc2DOwnedSurface *owned = NULL;
    uint32_t *pixels = NULL;
    if (aster_acc2d_alloc_image_surface(g, w, h, ASTER_2D_USAGE_IMAGE, &owned)) {
        pixels = (uint32_t *)owned->surface.vaddr;
    } else {
        pixels = aster_allocate(g->owner, (size_t)w * h * 4);
        if (!pixels) { aster_free(g->owner, i); return ASTER_NOMEM; }
    }
    memset(pixels, 0, (size_t)w * h * 4);
    *i = (AsterImage){.graphics = g, .width = w, .height = h, .pixels = pixels,
        .revision = 1, .next = g->images, .hw_surface = owned};
    g->images = i;
    *out = i;
    return ASTER_OK;
}
AsterStatus aster_image_create_cpu(AsterGraphics *g, uint32_t w, uint32_t h, AsterImage **out)
{
    if (!out) return ASTER_INVALID;
    *out = NULL;
    if (!g || !w || !h || w > INT32_MAX / 4 || h > INT32_MAX || (uint64_t)w*h > SIZE_MAX / 4) return ASTER_INVALID;
    AsterImage *i = aster_allocate(g->owner, sizeof(*i));
    if (!i) return ASTER_NOMEM;
    uint32_t *pixels = aster_allocate(g->owner, (size_t)w * h * 4);
    if (!pixels) { aster_free(g->owner, i); return ASTER_NOMEM; }
    memset(pixels, 0, (size_t)w * h * 4);
    *i = (AsterImage){.graphics = g, .width = w, .height = h, .pixels = pixels,
        .revision = 1, .next = g->images, .hw_import_failed = true};
    g->images = i;
    *out = i;
    return ASTER_OK;
}
AsterStatus aster_image_from_bitmap(AsterGraphics *g,AsterBitmap *bitmap,AsterImage **out)
{
    if(out)*out=NULL;
    if(!g || !bitmap || !out || bitmap->owner!=g->owner)return ASTER_INVALID;
    AsterImage *i=aster_allocate(g->owner,sizeof(*i));if(!i)return ASTER_NOMEM;
    AsterStatus status=aster_bitmap_retain(bitmap);
    if(status!=ASTER_OK){aster_free(g->owner,i);return status;}
    *i=(AsterImage){.graphics=g,.width=bitmap->width,.height=bitmap->height,.pixels=bitmap->pixels,
        .bitmap=bitmap,.revision=1,.next=g->images};g->images=i;*out=i;return ASTER_OK;
}
AsterStatus aster_image_set_bitmap(AsterImage *i,AsterBitmap *bitmap)
{
    if(!i || !bitmap || (!i->bitmap && !i->hw_surface) || bitmap->owner!=i->graphics->owner ||
       bitmap->width!=i->width || bitmap->height!=i->height)return ASTER_INVALID;
    /* Upload CPU-rendered canvas pixels via pure sequential write into a persistent
     * HW surface so compositing stays 100% hardware-accelerated while Cairo draws
     * at full L1/L2 cached RAM speed. Releasing i->bitmap drops CanvasSurface refcount
     * back to 1 immediately. */
    if(!bitmap->hw_surface && i->graphics && i->graphics->domain && i->graphics->domain->acc2d_active){
        if(!i->hw_surface && !i->hw_import_failed){
            AsterAcc2DOwnedSurface *owned=NULL;
            if(aster_acc2d_alloc_image_surface(i->graphics,i->width,i->height,
                                               ASTER_2D_USAGE_IMAGE|ASTER_2D_USAGE_STAGING,&owned)){
                i->hw_surface=owned;
            }else{
                i->hw_import_failed=true;
            }
        }
        if(i->hw_surface && !i->hw_surface->imported && i->hw_surface->surface.vaddr){
            uint32_t *dst=(uint32_t *)i->hw_surface->surface.vaddr;
            const uint32_t *src=bitmap->pixels;
            size_t npx=(size_t)i->width*(size_t)i->height;
            uint32_t alpha_and=UINT32_C(0xFF000000);
            for(size_t k=0;k<npx;++k){
                uint32_t px=src[k];
                dst[k]=px;
                alpha_and&=px;
            }
            i->opaque=(alpha_and==UINT32_C(0xFF000000));
            if(i->opaque)i->hw_surface->surface.flags|=ASTER_2D_SURFACE_OPAQUE;
            else i->hw_surface->surface.flags&=~ASTER_2D_SURFACE_OPAQUE;
            i->hw_surface->surface.domain=ASTER_2D_DOMAIN_CPU_DIRTY;
            if(i->bitmap){aster_bitmap_release(i->bitmap);i->bitmap=NULL;}
            i->pixels=dst;
            i->revision++;
            i->layer_hash_valid=false;
            return ASTER_OK;
        }
    }
    if(i->bitmap!=bitmap){
        AsterStatus status=aster_bitmap_retain(bitmap);
        if(status!=ASTER_OK)return status;
        aster_bitmap_release(i->bitmap);
        i->bitmap=bitmap;
        i->pixels=bitmap->pixels;
    }
    if(i->hw_surface){
        aster_acc2d_free_owned_surface(i->hw_surface);
        i->hw_surface=NULL;
        i->hw_import_failed=false;
    }
    i->revision++;
    i->layer_hash_valid=false;
    return ASTER_OK;
}
AsterStatus aster_image_update(AsterImage *i, const uint32_t *pixels, size_t stride)
{
    if (!i || !pixels || stride < i->width || stride > SIZE_MAX / 4 / i->height) return ASTER_INVALID;
    uint32_t *target=i->pixels;
    if(i->bitmap){target=aster_allocate(i->graphics->owner,(size_t)i->width*i->height*4);if(!target)return ASTER_NOMEM;}
    for (uint32_t y = 0; y < i->height; ++y)
        memmove(target + (size_t)y * i->width, pixels + y * stride, (size_t)i->width * 4);
    /* Release after copying: the caller's input may alias the shared bitmap. */
    if(i->bitmap){
        if(i->hw_surface){aster_acc2d_free_owned_surface(i->hw_surface);i->hw_surface=NULL;}
        i->hw_import_failed=false;
        aster_bitmap_release(i->bitmap);i->bitmap=NULL;i->pixels=target;
    } else if (i->hw_surface) {
        i->hw_surface->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
    }
    i->revision++;
    return ASTER_OK;
}
AsterStatus aster_image_destroy(AsterImage *i)
{
    if (!i) return ASTER_OK;
    if (i->users) return ASTER_BUSY;
    AsterImage **link = &i->graphics->images;
    while (*link != i) link = &(*link)->next;
    *link = i->next;
#if ASTER_BACKEND_GPU
    if (i->gpu_texture) aster_gpu_release_image(i->graphics, i);
#endif
    if (i->bitmap) {
        if (i->hw_surface) aster_acc2d_free_owned_surface(i->hw_surface);
        aster_bitmap_release(i->bitmap);
    } else if (i->hw_surface && !i->hw_surface->imported) {
        aster_acc2d_free_owned_surface(i->hw_surface);
    } else {
        if (i->hw_surface) aster_acc2d_free_owned_surface(i->hw_surface);
        aster_free(i->graphics->owner, i->pixels);
    }
    aster_free(i->graphics->owner, i);
    return ASTER_OK;
}
