/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "native_pixels.h"
#include "../canvas/pattern.h"
#ifdef ASTER_EXTERNAL_PIXMAN
#include <pixman.h>
#else
#include <pixman-config.h>
#include <pixman-private.h>
#endif
#include "gfx_internal.h"
#include "internal.h"
#include <math.h>
#include <string.h>

#include "../geometry/coverage.h"
typedef AsterCoveragePoint Point;

static pixman_point_fixed_t fixed_point(Point p)
{
    return (pixman_point_fixed_t){(pixman_fixed_t)lround(p.x*65536),(pixman_fixed_t)lround(p.y*65536)};
}
void aster_pixel_reduce8(const uint8_t *,unsigned,uint8_t *,unsigned,unsigned);
static AsterStatus extent(pixman_image_t *mask,unsigned w,unsigned h,const CanvasPattern *p,CanvasMatrix original)
{
    enum { BLOCK_W=16,BLOCK_H=4,SCALE=8,PITCH=BLOCK_W*SCALE };
    uint32_t storage[PITCH*BLOCK_H*SCALE/4];
    pixman_image_t *tile=pixman_image_create_bits_no_clear(PIXMAN_a8,PITCH,BLOCK_H*SCALE,storage,PITCH);
    if(!tile)return ASTER_NOMEM;
    uint8_t *dest=(uint8_t *)pixman_image_get_data(mask);
    int stride=pixman_image_get_stride(mask);
    for(unsigned y=0;y<h;y+=BLOCK_H)for(unsigned x=0;x<w;x+=BLOCK_W){
        unsigned tw=w-x<BLOCK_W?w-x:BLOCK_W,th=h-y<BLOCK_H?h-y:BLOCK_H;
        CanvasMatrix m=original;
        m.e+=x*m.a+y*m.c;m.f+=x*m.b+y*m.d;
        Point shape[12]={{0,0},{tw,0},{tw,th},{0,th}},half[12];
        unsigned n=4;
        if(!(p->repeat&CANVAS_REPEAT_X)){
            n=aster_clip_plane(shape,n,half,m.a,m.c,-m.e);
            n=aster_clip_plane(half,n,shape,-m.a,-m.c,m.e-p->width);
        }
        if(!(p->repeat&CANVAS_REPEAT_Y)){
            n=aster_clip_plane(shape,n,half,m.b,m.d,-m.f);
            n=aster_clip_plane(half,n,shape,-m.b,-m.d,m.f-p->height);
        }
        if(n<3)continue;
        for(unsigned i=0;i<n;++i){shape[i].x*=SCALE;shape[i].y*=SCALE;}
        pixman_triangle_t triangles[10];
        for(unsigned i=2;i<n;++i)
            triangles[i-2]=(pixman_triangle_t){fixed_point(shape[0]),fixed_point(shape[i-1]),fixed_point(shape[i])};
        memset(storage,0,PITCH*th*SCALE);
        pixman_add_triangles(tile,0,0,n-2,triangles);
        for(unsigned j=0;j<th;++j)
            aster_pixel_reduce8((uint8_t *)storage+j*SCALE*PITCH,PITCH,dest+(y+j)*stride+x,tw,SCALE);
    }
    pixman_image_unref(tile);
    return ASTER_OK;
}
/* Integer device pixel steps are periodic. Reduce the step and center
 * independently to keep far translated or strongly minified repeats local. */
static bool periodic_row(pixman_fixed_t row[3],double a,double b,double offset,double logical,double size)
{
    double sx=remainder(a,logical)/logical*size,sy=remainder(b,logical)/logical*size;
    double center=fmod(offset,logical)+.5*fmod(a,2*logical)+.5*fmod(b,2*logical);
    double translate=remainder(center,logical)/logical*size-.5*(sx+sy);
    double values[]={sx,sy,translate};
    for(int i=0;i<3;++i){
        if(!isfinite(values[i]) || fabs(values[i])>=32767)return false;
        row[i]=(pixman_fixed_t)lround(values[i]*65536);
    }
    return true;
}
AsterStatus aster_pixman_pattern(Aster *owner,const CanvasPattern *p,CanvasMatrix m,uint8_t alpha,bool smooth,
                                 AsterDrawTarget target,uint32_t x,uint32_t y)
{
    AsterPixelScope scope;
    AsterStatus status=aster_pixel_scope_open(&scope,owner);
    if(status!=ASTER_OK)return aster_pixel_scope_close(&scope,status);
    AsterImageSize size=aster_bitmap_size(p->bitmap);
    pixman_image_t *src=pixman_image_create_bits_no_clear(PIXMAN_a8r8g8b8,size.width,size.height,
        (uint32_t *)aster_bitmap_pixels(p->bitmap),(int)size.width*4);
    pixman_image_t *dst=pixman_image_create_bits_no_clear(PIXMAN_a8r8g8b8,target.width,target.height,
        target.pixels,(int)target.stride_pixels*4);
    pixman_fixed_t *temporary_weights=NULL;
    bool finite=p->repeat!=(CANVAS_REPEAT_X|CANVAS_REPEAT_Y);
    pixman_color_t white={65535,65535,65535,(uint16_t)(alpha*257)};
    pixman_image_t *opacity=alpha<255?pixman_image_create_solid_fill(&white):NULL;
    pixman_image_t *mask=finite?pixman_image_create_bits(PIXMAN_a8,target.width,target.height,NULL,0):NULL;
    if(!src || !dst || (finite && !mask) || (alpha<255 && !opacity)){status=ASTER_NOMEM;goto done;}
    m.e+=x*m.a+y*m.c;m.f+=x*m.b+y*m.d;
    pixman_transform_t transform;
    pixman_transform_init_identity(&transform);
    if(!periodic_row(transform.matrix[0],m.a,m.c,m.e,p->width,size.width) ||
       !periodic_row(transform.matrix[1],m.b,m.d,m.f,p->height,size.height)){status=ASTER_LIMIT;goto done;}
    if(!smooth){
        /* Pixman chooses the lower neighbor at an exact integer. Canvas
         * coordinates address texels by their inclusive left/top edges. */
        transform.matrix[0][2]+=1;transform.matrix[1][2]+=1;
    }
    if(!pixman_image_set_transform(src,&transform)){status=ASTER_NOMEM;goto done;}
    pixman_image_set_repeat(src,PIXMAN_REPEAT_NORMAL);
    if(smooth){
        AsterGraphicsDomain *domain=owner->graphics;
        int count=0;
        pixman_fixed_t *weights=domain?domain->pattern_weights:NULL;
        if(weights)count=domain->pattern_weight_count;
        else{
            AsterVendorScope cache_scope={.owner=owner,.tag=domain?(void *)&domain->pixel_dispatch:NULL};
            AsterVendorScope *previous=aster_vendor_enter(&cache_scope);
            weights=pixman_filter_create_separable_convolution(&count,pixman_fixed_1,pixman_fixed_1,
                PIXMAN_KERNEL_LINEAR,PIXMAN_KERNEL_LINEAR,PIXMAN_KERNEL_IMPULSE,PIXMAN_KERNEL_IMPULSE,8,8);
            aster_vendor_leave(previous);
            if(!weights){status=ASTER_NOMEM;goto done;}
            if(domain){domain->pattern_weights=weights;domain->pattern_weight_count=count;}
            else temporary_weights=weights;
        }
#ifdef ASTER_EXTERNAL_PIXMAN
        if(!pixman_image_set_filter(src,PIXMAN_FILTER_SEPARABLE_CONVOLUTION,weights,count)){status=ASTER_NOMEM;goto done;}
#else
        /* All tiles share the immutable phase table. A fresh descriptor is
         * still dirty until the first composite; detach the borrowed table
         * before unref, just as we detach a borrowed transform. */
        src->common.filter=PIXMAN_FILTER_SEPARABLE_CONVOLUTION;
        src->common.n_filter_params=count;
        src->common.filter_params=weights;
#endif
    }else pixman_image_set_filter(src,PIXMAN_FILTER_NEAREST,NULL,0);
    if(finite){status=extent(mask,target.width,target.height,p,m);if(status!=ASTER_OK)goto done;}
    if(opacity && mask)pixman_image_composite32(PIXMAN_OP_IN,opacity,NULL,mask,0,0,0,0,0,0,target.width,target.height);
    pixman_image_composite32(PIXMAN_OP_IN,src,mask?mask:opacity,dst,0,0,0,0,0,0,target.width,target.height);
done:
    if(mask)pixman_image_unref(mask);
    if(opacity)pixman_image_unref(opacity);
    if(dst)pixman_image_unref(dst);
#ifdef ASTER_EXTERNAL_PIXMAN
    if(src)pixman_image_unref(src);
#else
    if(src){src->common.filter_params=NULL;pixman_image_unref(src);}
#endif
    aster_vendor_free(temporary_weights);
    return aster_pixel_scope_close(&scope,status);
}
