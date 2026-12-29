/* Aster | Adapt borrowed Canvas, glyph and filter buffers to Roman. */
#include "gfx_internal.h"
#include "native_pixels.h"
#include "../canvas/pattern.h"
#include "roman.h"
#include <limits.h>
#include <math.h>
#include <string.h>

static uint32_t straight(AsterColor c)
{
    return (uint32_t)c.a<<24 | (uint32_t)c.r<<16 | (uint32_t)c.g<<8 | c.b;
}

void aster_pixels_close(AsterGraphicsDomain *domain) { (void)domain; }

AsterStatus aster_pixel_scope_open(AsterPixelScope *ctx,Aster *owner)
{
    *ctx=(AsterPixelScope){.scope={.owner=owner,.tag=ctx}};
    ctx->saved=aster_vendor_enter(&ctx->scope);
    return ASTER_OK;
}
AsterStatus aster_pixel_scope_borrow(AsterPixelScope *ctx,Aster *owner)
{
    return aster_pixel_scope_open(ctx,owner);
}
AsterStatus aster_pixel_scope_close(AsterPixelScope *ctx,AsterStatus status)
{
    aster_vendor_leave(ctx->saved);
    return ctx->scope.failed?ASTER_NOMEM:status;
}

static void copy_pixels(uint32_t *dst,const uint32_t *src,size_t count)
{
    if(dst==src || !count)return;
    if(dst+count<=src || src+count<=dst)memcpy(dst,src,count*4);
    else memmove(dst,src,count*4);
}

AsterStatus aster_pixels_composite(AsterGraphics *g,const CanvasCompositeTile *tile)
{
    (void)g;
    const uint32_t ops[]={
        [CANVAS_SOURCE_OVER]=ROMAN_OVER,[CANVAS_SOURCE_IN]=ROMAN_IN,[CANVAS_SOURCE_OUT]=ROMAN_OUT,
        [CANVAS_SOURCE_ATOP]=ROMAN_ATOP,[CANVAS_DESTINATION_OVER]=ROMAN_DST_OVER,
        [CANVAS_DESTINATION_IN]=ROMAN_DST_IN,[CANVAS_DESTINATION_OUT]=ROMAN_DST_OUT,
        [CANVAS_DESTINATION_ATOP]=ROMAN_DST_ATOP,[CANVAS_LIGHTER]=ROMAN_ADD,[CANVAS_COPY]=ROMAN_SRC,
        [CANVAS_XOR]=ROMAN_XOR,[CANVAS_MULTIPLY]=ROMAN_MULTIPLY,[CANVAS_SCREEN]=ROMAN_SCREEN
    };
    if((unsigned)tile->op>=sizeof(ops)/sizeof(*ops))return ASTER_INVALID;
    AsterRect r=tile->clip;
    uint32_t op=ops[tile->op];
    uint32_t w=tile->dst.width, h=tile->dst.height;
    if(!tile->mask && !tile->opaque &&
       r.x<=0 && r.y<=0 && r.x+r.width>=w && r.y+r.height>=h){
        if(tile->dst.stride_pixels==w && tile->src.stride_pixels==w &&
           w>0 && h<=(uint32_t)(INT32_MAX/w)){
            int32_t total=(int32_t)(w*h);
            if(op==ROMAN_SRC)copy_pixels(tile->dst.pixels,tile->src.pixels,(size_t)total);
            else if(op!=ROMAN_DST)roman_layer_row(tile->dst.pixels,tile->src.pixels,NULL,total,255,op);
            return ASTER_OK;
        }
        for(uint32_t y=0;y<h;++y){
            uint32_t *dp=tile->dst.pixels+(size_t)y*tile->dst.stride_pixels;
            uint32_t *sp=tile->src.pixels+(size_t)y*tile->src.stride_pixels;
            if(op==ROMAN_SRC)copy_pixels(dp,sp,w);
            else if(op!=ROMAN_DST)roman_layer_row(dp,sp,NULL,(int32_t)w,255,op);
        }
        return ASTER_OK;
    }
    for(uint32_t y=0;y<h;++y){
        size_t i=(size_t)y*tile->src.stride_pixels;
        roman_composite_row(tile->dst.pixels+(size_t)y*tile->dst.stride_pixels,tile->src.pixels+i,
            tile->mask?(uint32_t *)tile->mask+i:NULL,w,op,
            r.x,r.x+r.width,r.y-y,r.y+r.height-y,tile->opaque);
    }
    return ASTER_OK;
}

AsterStatus aster_pixels_pattern(Aster *owner,const CanvasPattern *p,CanvasMatrix m,uint8_t alpha,
                                 bool smooth,AsterDrawTarget dst,uint32_t x,uint32_t y)
{
    (void)owner;
    AsterImageSize size=aster_bitmap_size(p->bitmap);
    uint32_t *src=(uint32_t *)aster_bitmap_pixels(p->bitmap);
    if(!src || !size.width || !size.height || p->width<=0 || p->height<=0)return ASTER_INVALID;
    double t[]={m.a/p->width,m.b/p->height,m.c/p->width,m.d/p->height,m.e/p->width,m.f/p->height};
    for(int i=0;i<6;++i){
        if(!isfinite(t[i]))return ASTER_LIMIT;
        /* Pixel centers are half integers. Removing even periods from a
         * repeated step keeps the phase local for extreme minification. */
        if(p->repeat & (1u<<(i%2)))t[i]=remainder(t[i],i<4?2:1);
        else if(fabs(t[i])>1e290)return ASTER_LIMIT;
    }
    for(uint32_t j=0;j<dst.height;++j)
        roman_pattern_row(dst.pixels+(size_t)j*dst.stride_pixels,dst.width,src,size.width,size.height,
                          size.width,t,x,(double)y+j,p->repeat,smooth,alpha);
    return ASTER_OK;
}

AsterStatus aster_backend_blur(Aster *owner,const AsterBlurPlan *plan,uint8_t *pixels,uint8_t *scratch,
                               uint32_t w,uint32_t h,unsigned channels)
{
    if(!owner || !plan || !pixels || !scratch || pixels==scratch || !w || !h ||
       (channels!=1 && channels!=4) || plan->passes>3 || plan->kernel_radius>11)return ASTER_INVALID;
    if((size_t)w>SIZE_MAX/h/channels)return ASTER_LIMIT;
    for(unsigned i=0;i<plan->passes;++i)if(plan->radii[i]>1024)return ASTER_LIMIT;
    for(unsigned i=0;i<plan->passes;++i){
        unsigned r=plan->kernel_radius?plan->kernel_radius:plan->radii[i];
        if(!roman_filter(pixels,scratch,w,h,channels,r,plan->kernel_radius?(uint32_t *)plan->weights:NULL))
            return ASTER_INVALID;
    }
    return ASTER_OK;
}

void aster_pixel_ink_mask(const AsterInkTarget *out,const AsterInkMask *in,int sx,int sy,int dx,int dy,
                          int w,int h,AsterColor color)
{
    for(int j=0;j<h;++j){
        size_t i=(size_t)(dy+j)*out->width+dx;
        roman_ink_row(out->pixels?out->pixels+i:NULL,out->alpha?out->alpha+i:NULL,
            (uint8_t *)in->data+(ptrdiff_t)(sy+j)*in->stride+sx,w,straight(color));
    }
}
void aster_pixel_ink_row(const uint8_t *coverage,int n,uint32_t *pixels,uint8_t *alpha,AsterColor c)
{
    roman_ink_row(pixels,alpha,(uint8_t *)coverage,n,straight(c));
}
void aster_pixel_extract_alpha(uint32_t *src,uint8_t *dst,size_t n)
{
    roman_extract_alpha(src,dst,n);
}
AsterStatus aster_pixel_shadow_tile(uint32_t *pixels,int w,int h,uint8_t *mask,int mw,int mh,int stride,
                                    int offset,double fx,double fy,AsterColor color)
{
    if(offset<0 || stride<mw || w>mw-offset-(fx>0) || h>mh-offset-(fy>0))return ASTER_INVALID;
    for(int j=0;j<h;++j)
        roman_tint_row(pixels+(size_t)j*w,w,mask+(size_t)(j+offset)*stride+offset,stride,
                       (unsigned)(fx*128),(unsigned)(fy*128),false,true,straight(color));
    return ASTER_OK;
}
void aster_pixel_tint_row(uint32_t *dst,int w,uint8_t *samples,int stride,double fx,double fy,
                          bool inverse,AsterColor color)
{
    roman_tint_row(dst,w,samples,stride,(unsigned)(fx*128),(unsigned)(fy*128),inverse,false,straight(color));
}
uint32_t aster_pixel_bilinear(const uint32_t samples[4],float dx,float dy)
{
    return roman_sample4(samples[0],samples[1],samples[2],samples[3],dx,dy);
}
