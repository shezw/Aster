/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "internal.h"
#include "native_pixels.h"
#include "../canvas/renderer.h"
#include <pixman.h>
#include <math.h>
#include <limits.h>
#include <string.h>

void *aster_pixman_create_dispatch(void);
void *aster_pixman_use_dispatch(void *);
void aster_pixman_free_dispatch(void *);

/* A ThorVG scene may discard all vendor objects after an OOM. The shared
 * pixel dispatch table belongs to the enclosing domain, under a separate tag. */
static AsterStatus enter_pixels(AsterGraphicsDomain *domain,void **previous)
{
    if(!domain->pixel_dispatch){
        AsterVendorScope scope={.owner=domain->owner,.tag=&domain->pixel_dispatch};
        AsterVendorScope *saved=aster_vendor_enter(&scope);
        domain->pixel_dispatch=aster_pixman_create_dispatch();
        aster_vendor_leave(saved);
        if(!domain->pixel_dispatch)return ASTER_NOMEM;
    }
    *previous=aster_pixman_use_dispatch(domain->pixel_dispatch);
    return ASTER_OK;
}
void aster_pixels_close(AsterGraphicsDomain *domain)
{
    aster_vendor_free(domain->pattern_weights);
    if(domain->pixel_dispatch)aster_pixman_free_dispatch(domain->pixel_dispatch);
}

static pixman_image_t *image(AsterDrawTarget t)
{
    return pixman_image_create_bits_no_clear(PIXMAN_a8r8g8b8,t.width,t.height,t.pixels,(int)t.stride_pixels*4);
}
static pixman_image_t *coverage(const CanvasCompositeTile *tile)
{
    if(tile->mask){
        AsterDrawTarget t=tile->src;
        t.pixels=(uint32_t *)tile->mask;
        return image(t);
    }
    int w=tile->dst.width,h=tile->dst.height;
    pixman_image_t *a=pixman_image_create_bits(PIXMAN_a8,w,h,NULL,0);
    if(a){
        AsterRect r=tile->clip;
        pixman_fixed_t left=pixman_double_to_fixed(fmax(0,r.x)),top=pixman_double_to_fixed(fmax(0,r.y));
        pixman_fixed_t right=pixman_double_to_fixed(fmin(w,r.x+r.width)),bottom=pixman_double_to_fixed(fmin(h,r.y+r.height));
        pixman_trapezoid_t rect={top,bottom,{{left,top},{left,bottom}},{{right,top},{right,bottom}}};
        pixman_rasterize_trapezoid(a,&rect,0,0);
    }
    return a;
}
static void run(pixman_op_t op,pixman_image_t *src,pixman_image_t *mask,pixman_image_t *dst,int w,int h)
{
    pixman_image_composite32(op,src,mask,dst,0,0,0,0,0,0,w,h);
}
AsterStatus aster_pixels_composite(AsterGraphics *g,const CanvasCompositeTile *tile)
{
    static const pixman_op_t operators[]={
        [CANVAS_SOURCE_OVER]=PIXMAN_OP_OVER,[CANVAS_SOURCE_IN]=PIXMAN_OP_IN,[CANVAS_SOURCE_OUT]=PIXMAN_OP_OUT,
        [CANVAS_SOURCE_ATOP]=PIXMAN_OP_ATOP,[CANVAS_DESTINATION_OVER]=PIXMAN_OP_OVER_REVERSE,
        [CANVAS_DESTINATION_IN]=PIXMAN_OP_IN_REVERSE,[CANVAS_DESTINATION_OUT]=PIXMAN_OP_OUT_REVERSE,
        [CANVAS_DESTINATION_ATOP]=PIXMAN_OP_ATOP_REVERSE,[CANVAS_LIGHTER]=PIXMAN_OP_ADD,[CANVAS_COPY]=PIXMAN_OP_SRC,
        [CANVAS_XOR]=PIXMAN_OP_XOR,[CANVAS_MULTIPLY]=PIXMAN_OP_MULTIPLY,[CANVAS_SCREEN]=PIXMAN_OP_SCREEN
    };
    int w=tile->dst.width,h=tile->dst.height;
    void *previous;
    AsterStatus status=enter_pixels(g->domain,&previous);
    if(status!=ASTER_OK)return status;
    pixman_image_t *src=image(tile->src),*dst=image(tile->dst);
    AsterRect c=tile->clip;
    bool masked=tile->mask || c.x>0 || c.y>0 || c.x+c.width<w || c.y+c.height<h;
    pixman_image_t *mask=masked?coverage(tile):NULL;
    pixman_image_t *result=masked?pixman_image_create_bits_no_clear(PIXMAN_a8r8g8b8,w,h,NULL,0):NULL;
    pixman_color_t black={0,0,0,65535};
    pixman_image_t *alpha=tile->opaque?pixman_image_create_solid_fill(&black):NULL;
    if(!src || !dst || (masked && (!mask || !result)) || (tile->opaque && !alpha))status=ASTER_NOMEM;
    else{
        if(masked){
            /* The clip interpolates the completed operation, including COPY
             * and operators unbounded by source. Applying it to src is wrong. */
            run(PIXMAN_OP_SRC,dst,NULL,result,w,h);
            run(operators[tile->op],src,NULL,result,w,h);
            run(PIXMAN_OP_OUT_REVERSE,mask,NULL,dst,w,h);
            run(PIXMAN_OP_ADD,result,mask,dst,w,h);
        }else run(operators[tile->op],src,NULL,dst,w,h);
        if(alpha)run(PIXMAN_OP_ADD,alpha,NULL,dst,w,h);
    }
    if(alpha)pixman_image_unref(alpha);
    if(result)pixman_image_unref(result);
    if(mask)pixman_image_unref(mask);
    if(dst)pixman_image_unref(dst);
    if(src)pixman_image_unref(src);
    aster_pixman_use_dispatch(previous);
    return status;
}

/* Pixman performs the two convolutions on premultiplied pixels with a
 * transparent exterior. The weights come from the CSS sigma/halo plan. */
static AsterStatus convolve(Aster *owner,const AsterBlurPlan *plan,uint8_t *pixels,uint8_t *scratch,
                             uint32_t width,uint32_t height,unsigned channels)
{
    size_t row=(size_t)width*channels,stride=(row+3)&~(size_t)3;
    if(stride>INT_MAX || stride>SIZE_MAX/height/2)return ASTER_LIMIT;
    uint8_t *padded=NULL,*source=pixels,*work=scratch;
    if(stride!=row || ((uintptr_t)pixels&3) || ((uintptr_t)scratch&3)){
        size_t bytes=stride*height;
        padded=aster_allocate(owner,2*bytes);
        if(!padded)return ASTER_NOMEM;
        source=padded;work=padded+bytes;
        for(uint32_t y=0;y<height;y++)memcpy(source+y*stride,pixels+y*row,row);
    }
    pixman_format_code_t format=channels==1?PIXMAN_a8:PIXMAN_a8r8g8b8;
    pixman_image_t *in=pixman_image_create_bits(format,width,height,(uint32_t *)source,(int)stride);
    pixman_image_t *temp=pixman_image_create_bits(format,width,height,(uint32_t *)work,(int)stride);
    AsterStatus result=ASTER_NOMEM;
    if(in && temp){
        unsigned taps=2*plan->kernel_radius+1;
        pixman_fixed_t kernel[2+23]={pixman_int_to_fixed(taps),pixman_fixed_1};
        for(unsigned k=0;k<taps;k++)kernel[k+2]=(pixman_fixed_t)plan->weights[k];
        if(pixman_image_set_filter(in,PIXMAN_FILTER_CONVOLUTION,kernel,taps+2)){
            pixman_image_composite32(PIXMAN_OP_SRC,in,NULL,temp,0,0,0,0,0,0,width,height);
            kernel[0]=pixman_fixed_1;kernel[1]=pixman_int_to_fixed(taps);
            if(pixman_image_set_filter(temp,PIXMAN_FILTER_CONVOLUTION,kernel,taps+2)){
                pixman_image_composite32(PIXMAN_OP_SRC,temp,NULL,in,0,0,0,0,0,0,width,height);
                result=ASTER_OK;
            }
        }
    }
    if(temp)pixman_image_unref(temp);
    if(in)pixman_image_unref(in);
    if(result==ASTER_OK && padded)for(uint32_t y=0;y<height;y++)memcpy(pixels+y*row,source+y*stride,row);
    aster_free(owner,padded);
    return result;
}

/* Pixman's convolution coordinates are signed 16.16. Larger images are
 * evaluated as independent haloed tiles, reading the unmodified source. */
static AsterStatus convolve_tiles(Aster *owner,const AsterBlurPlan *plan,uint8_t *pixels,
                                  uint8_t *scratch,uint32_t w,uint32_t h,unsigned channels)
{
    enum { TILE=128 };
    unsigned r=plan->kernel_radius;
    size_t cap=(size_t)(TILE+2*r)*(TILE+2*r)*channels;
    uint8_t *buf=aster_allocate(owner,2*cap);
    if(!buf)return ASTER_NOMEM;
    AsterStatus status=ASTER_OK;
    for(uint64_t y=0;y<h && status==ASTER_OK;y+=TILE)for(uint64_t x=0;x<w && status==ASTER_OK;x+=TILE){
        uint32_t tw=(uint32_t)fmin(TILE,w-x),th=(uint32_t)fmin(TILE,h-y);
        uint32_t sx=(uint32_t)(x>r?x-r:0),sy=(uint32_t)(y>r?y-r:0);
        uint32_t bw=(uint32_t)fmin(w,x+tw+r)-sx,bh=(uint32_t)fmin(h,y+th+r)-sy;
        size_t row=(size_t)bw*channels;
        for(unsigned j=0;j<bh;++j)memcpy(buf+j*row,pixels+((size_t)(sy+j)*w+sx)*channels,row);
        status=convolve(owner,plan,buf,buf+cap,bw,bh,channels);
        if(status==ASTER_OK)for(unsigned j=0;j<th;++j)
            memcpy(scratch+((size_t)(y+j)*w+x)*channels,buf+((y-sy+j)*bw+x-sx)*channels,(size_t)tw*channels);
    }
    if(status==ASTER_OK)memcpy(pixels,scratch,(size_t)w*h*channels);
    aster_free(owner,buf);
    return status;
}

AsterStatus aster_pillow_boxes(Aster *,const AsterBlurPlan *,uint8_t *,uint8_t *,uint32_t,uint32_t,unsigned);

AsterStatus aster_backend_blur(Aster *owner,const AsterBlurPlan *plan,uint8_t *pixels,uint8_t *scratch,
                               uint32_t w,uint32_t h,unsigned channels)
{
    if(!owner || !plan || !pixels || !scratch || pixels==scratch || !w || !h ||
       (channels!=1 && channels!=4) || plan->passes>3 || plan->kernel_radius>11)return ASTER_INVALID;
    if((size_t)w>SIZE_MAX/h/channels)return ASTER_LIMIT;
    if(!plan->passes)return ASTER_OK;
    for(unsigned p=0;p<plan->passes;++p)if(plan->radii[p]>1024)return ASTER_LIMIT;
    if(!plan->kernel_radius)return aster_pillow_boxes(owner,plan,pixels,scratch,w,h,channels);
    AsterPixelScope scope;
    AsterStatus status=aster_pixel_scope_open(&scope,owner);
    if(status==ASTER_OK)
        status=w<=32767 && h<=32767?convolve(owner,plan,pixels,scratch,w,h,channels):
            convolve_tiles(owner,plan,pixels,scratch,w,h,channels);
    return aster_pixel_scope_close(&scope,status);
}

static AsterStatus open_scope(AsterPixelScope *ctx,Aster *owner,bool retain)
{
    *ctx=(AsterPixelScope){.scope={.owner=owner,.tag=ctx}};
    ctx->saved=aster_vendor_enter(&ctx->scope);
    AsterGraphicsDomain *domain=owner->graphics;
    if(domain && domain->initialized && domain->backend==ASTER_CAIRO){
        ctx->previous=aster_pixman_use_dispatch(NULL);
    }else if(domain && (retain || domain->pixel_dispatch)){
        AsterStatus status=enter_pixels(domain,&ctx->previous);
        if(status!=ASTER_OK)return status;
    }else{
        ctx->temporary=aster_pixman_create_dispatch();
        if(!ctx->temporary)return ASTER_NOMEM;
        ctx->previous=aster_pixman_use_dispatch(ctx->temporary);
    }
    ctx->switched=true;
    return ASTER_OK;
}
AsterStatus aster_pixel_scope_open(AsterPixelScope *ctx,Aster *owner)
{return open_scope(ctx,owner,true);}
AsterStatus aster_pixel_scope_borrow(AsterPixelScope *ctx,Aster *owner)
{return open_scope(ctx,owner,false);}
AsterStatus aster_pixel_scope_close(AsterPixelScope *ctx,AsterStatus status)
{
    if(ctx->switched)aster_pixman_use_dispatch(ctx->previous);
    aster_pixman_free_dispatch(ctx->temporary);
    aster_vendor_leave(ctx->saved);
    return ctx->scope.failed?ASTER_NOMEM:status;
}
