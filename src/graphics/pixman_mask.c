/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "native_pixels.h"
#ifdef ASTER_EXTERNAL_PIXMAN
#include <pixman.h>
#include <string.h>
#include <math.h>

static uint32_t premultiplied(AsterColor c)
{
    return ((uint32_t)c.a<<24) | (((c.r*c.a+127u)/255)<<16) | (((c.g*c.a+127u)/255)<<8) | ((c.b*c.a+127u)/255);
}
static pixman_image_t *ext_solid(uint32_t *pixel)
{
    pixman_image_t *img=pixman_image_create_bits_no_clear(PIXMAN_a8r8g8b8,1,1,pixel,4);
    if(img)pixman_image_set_repeat(img,PIXMAN_REPEAT_NORMAL);
    return img;
}
void aster_pixel_ink_mask(const AsterInkTarget *out,const AsterInkMask *in,int sx,int sy,int dx,int dy,int w,int h,AsterColor color)
{
    uint32_t pixel=premultiplied(color);
    pixman_image_t *dst=pixman_image_create_bits_no_clear(out->pixels?PIXMAN_a8r8g8b8:PIXMAN_a8,out->width,out->height,
         out->pixels?(uint32_t *)out->pixels:(uint32_t *)out->alpha,out->pixels?out->width*4:out->width);
    pixman_image_t *mask=pixman_image_create_bits_no_clear(PIXMAN_a8,in->width,in->height,(uint32_t *)in->data,in->stride);
    pixman_image_t *solid=ext_solid(&pixel);
    if(dst && mask && solid)
        pixman_image_composite32(PIXMAN_OP_OVER,solid,mask,dst,0,0,sx,sy,dx,dy,w,h);
    if(solid)pixman_image_unref(solid);
    if(mask)pixman_image_unref(mask);
    if(dst)pixman_image_unref(dst);
}
enum { SPAN=128 };
void aster_pixel_ink_row(const uint8_t *coverage,int length,uint32_t *pixels,uint8_t *alpha,AsterColor color)
{
    uint32_t value=premultiplied(color);
    pixman_image_t *solid=ext_solid(&value);
    if(!solid)return;
    while(length>0){
        int n=length<SPAN?length:SPAN;
        uint32_t mask_copy[SPAN/4],dest_copy[SPAN/4];
        uint32_t *dest=pixels?pixels:dest_copy;
        memcpy(mask_copy,coverage,n);
        if(alpha)memcpy(dest_copy,alpha,n);
        pixman_image_t *mask=pixman_image_create_bits_no_clear(PIXMAN_a8,n,1,mask_copy,SPAN);
        pixman_image_t *target=pixman_image_create_bits_no_clear(pixels?PIXMAN_a8r8g8b8:PIXMAN_a8,n,1,dest,pixels?4*n:SPAN);
        if(mask && target)
            pixman_image_composite32(PIXMAN_OP_OVER,solid,mask,target,0,0,0,0,0,0,n,1);
        if(target)pixman_image_unref(target);
        if(mask)pixman_image_unref(mask);
        if(alpha){memcpy(alpha,dest_copy,n);alpha+=n;}else pixels+=n;
        coverage+=n;length-=n;
    }
    pixman_image_unref(solid);
}
void aster_pixel_extract_alpha(uint32_t *image,uint8_t *alpha,size_t length)
{
    while(length){
        int n=(int)(length<SPAN?length:SPAN);
        uint32_t copy[SPAN/4];
        pixman_image_t *src=pixman_image_create_bits_no_clear(PIXMAN_a8r8g8b8,n,1,image,n*4);
        pixman_image_t *dst=pixman_image_create_bits_no_clear(PIXMAN_a8,n,1,copy,SPAN);
        if(src && dst)
            pixman_image_composite32(PIXMAN_OP_SRC,src,NULL,dst,0,0,0,0,0,0,n,1);
        if(dst)pixman_image_unref(dst);
        if(src)pixman_image_unref(src);
        memcpy(alpha,copy,n);alpha+=n;image+=n;length-=n;
    }
}
AsterStatus aster_pixel_shadow_tile(uint32_t *pixels,int w,int h,uint8_t *mask,int mw,int mh,int stride,
                                    int offset,double fx,double fy,AsterColor c)
{
    uint32_t color=premultiplied(c);
    pixman_image_t *target=pixman_image_create_bits_no_clear(PIXMAN_a8r8g8b8,w,h,pixels,w*4);
    pixman_image_t *coverage=pixman_image_create_bits_no_clear(PIXMAN_a8,mw,mh,(uint32_t *)mask,stride);
    pixman_image_t *solid=ext_solid(&color);
    AsterStatus status=ASTER_NOMEM;
    if(target && coverage && solid){
        pixman_transform_t translation;
        pixman_transform_init_translate(&translation,pixman_double_to_fixed(fx),pixman_double_to_fixed(fy));
        if(pixman_image_set_transform(coverage,&translation) && pixman_image_set_filter(coverage,PIXMAN_FILTER_BILINEAR,NULL,0)){
            pixman_image_composite32(PIXMAN_OP_OVER_REVERSE,solid,coverage,target,0,0,offset,offset,0,0,w,h);
            status=ASTER_OK;
        }
    }
    if(solid)pixman_image_unref(solid);
    if(coverage)pixman_image_unref(coverage);
    if(target)pixman_image_unref(target);
    return status;
}
void aster_pixel_tint_row(uint32_t *dst,int width,uint8_t *samples,int stride,
                         double fx,double fy,bool inverse,AsterColor c)
{
    uint32_t color=premultiplied(c);
    pixman_image_t *target=pixman_image_create_bits_no_clear(PIXMAN_a8r8g8b8,width,1,dst,width*4);
    pixman_image_t *coverage=pixman_image_create_bits_no_clear(PIXMAN_a8,width+1,2,(uint32_t *)samples,stride);
    pixman_image_t *solid=ext_solid(&color);
    if(target && coverage && solid){
        if(fx || fy){
            pixman_transform_t t;
            pixman_transform_init_translate(&t,pixman_double_to_fixed(fx),pixman_double_to_fixed(fy));
            pixman_image_set_transform(coverage,&t);
            pixman_image_set_filter(coverage,PIXMAN_FILTER_BILINEAR,NULL,0);
        }
        pixman_image_composite32(PIXMAN_OP_SRC,coverage,NULL,target,0,0,0,0,0,0,width,1);
        pixman_image_composite32(inverse?PIXMAN_OP_OUT:PIXMAN_OP_IN,solid,NULL,target,0,0,0,0,0,0,width,1);
    }
    if(solid)pixman_image_unref(solid);
    if(coverage)pixman_image_unref(coverage);
    if(target)pixman_image_unref(target);
}
uint32_t aster_pixel_bilinear(const uint32_t samples[4],float dx,float dy)
{
    float wx0=1.0f-dx,wy0=1.0f-dy;
    float w[4]={wx0*wy0,dx*wy0,wx0*dy,dx*dy};
    float ch[4]={0,0,0,0};
    for(unsigned i=0;i<4;++i){
        uint32_t v=samples[i];
        ch[0]+=w[i]*(float)(v>>24);
        ch[1]+=w[i]*(float)((v>>16)&255u);
        ch[2]+=w[i]*(float)((v>>8)&255u);
        ch[3]+=w[i]*(float)(v&255u);
    }
    return ((uint32_t)lroundf(ch[0])<<24)|((uint32_t)lroundf(ch[1])<<16)|
           ((uint32_t)lroundf(ch[2])<<8)|(uint32_t)lroundf(ch[3]);
}
#else
#include <pixman-config.h>
#include <pixman-private.h>
#include <pixman-inlines.h>
#include <string.h>
#include <math.h>

/* Borrow the native descriptors as well as the pixel data. All calls are
 * synchronous. _pixman_image_fini releases their owned fields only. */
static void bits(pixman_image_t *out,pixman_format_code_t format,int w,int h,void *data,int stride)
{
    _pixman_bits_image_init(out,format,w,h,data,stride/4,FALSE);
}
static uint32_t premultiplied(AsterColor c)
{
    return ((uint32_t)c.a<<24) | (((c.r*c.a+127u)/255)<<16) | (((c.g*c.a+127u)/255)<<8) | ((c.b*c.a+127u)/255);
}
static void ink(pixman_image_t *out,uint32_t *pixel)
{
    bits(out,PIXMAN_a8r8g8b8,1,1,pixel,4);
    pixman_image_set_repeat(out,PIXMAN_REPEAT_NORMAL);
}
void aster_pixel_ink_mask(const AsterInkTarget *out,const AsterInkMask *in,int sx,int sy,int dx,int dy,int w,int h,AsterColor color)
{
    pixman_image_t dst,mask,solid;
    uint32_t pixel=premultiplied(color);
    bits(&dst,out->pixels?PIXMAN_a8r8g8b8:PIXMAN_a8,out->width,out->height,
         out->pixels?(void *)out->pixels:(void *)out->alpha,out->pixels?out->width*4:out->width);
    bits(&mask,PIXMAN_a8,in->width,in->height,(void *)in->data,in->stride);
    ink(&solid,&pixel);
    pixman_image_composite32(PIXMAN_OP_OVER,&solid,&mask,&dst,0,0,sx,sy,dx,dy,w,h);
    _pixman_image_fini(&solid);_pixman_image_fini(&mask);_pixman_image_fini(&dst);
}
enum { SPAN=128 };
void aster_pixel_ink_row(const uint8_t *coverage,int length,uint32_t *pixels,uint8_t *alpha,AsterColor color)
{
    uint32_t value=premultiplied(color);
    pixman_image_t solid;
    ink(&solid,&value);
    while(length>0){
        int n=length<SPAN?length:SPAN;
        uint32_t mask_copy[SPAN/4],dest_copy[SPAN/4];
        void *dest=pixels?(void *)pixels:(void *)dest_copy;
        memcpy(mask_copy,coverage,n);
        if(alpha)memcpy(dest_copy,alpha,n);
        pixman_image_t mask,target;
        bits(&mask,PIXMAN_a8,n,1,mask_copy,SPAN);
        bits(&target,pixels?PIXMAN_a8r8g8b8:PIXMAN_a8,n,1,dest,pixels?4*n:SPAN);
        pixman_image_composite32(PIXMAN_OP_OVER,&solid,&mask,&target,0,0,0,0,0,0,n,1);
        _pixman_image_fini(&target);_pixman_image_fini(&mask);
        if(alpha){memcpy(alpha,dest_copy,n);alpha+=n;}else pixels+=n;
        coverage+=n;length-=n;
    }
    _pixman_image_fini(&solid);
}

/* Packed A8 may share the original allocation with ARGB; stage each span
 * before writing it, in increasing address order. */
void aster_pixel_extract_alpha(uint32_t *image,uint8_t *alpha,size_t length)
{
    while(length){
        int n=(int)(length<SPAN?length:SPAN);
        uint32_t copy[SPAN/4];
        pixman_image_t src,dst;
        bits(&src,PIXMAN_a8r8g8b8,n,1,image,n*4);
        bits(&dst,PIXMAN_a8,n,1,copy,SPAN);
        pixman_image_composite32(PIXMAN_OP_SRC,&src,NULL,&dst,0,0,0,0,0,0,n,1);
        _pixman_image_fini(&dst);_pixman_image_fini(&src);
        memcpy(alpha,copy,n);alpha+=n;image+=n;length-=n;
    }
}

/* Source includes the one extra row/column needed for fractional offset.
 * Pixman handles interpolation, coverage and Porter-Duff compositing. */
AsterStatus aster_pixel_shadow_tile(uint32_t *pixels,int w,int h,uint8_t *mask,int mw,int mh,int stride,
                                    int offset,double fx,double fy,AsterColor c)
{
    pixman_image_t target,coverage,solid;
    bits(&target,PIXMAN_a8r8g8b8,w,h,pixels,w*4);bits(&coverage,PIXMAN_a8,mw,mh,mask,stride);
    uint32_t color=premultiplied(c);ink(&solid,&color);
    pixman_transform_t translation;
    pixman_transform_init_translate(&translation,pixman_double_to_fixed(fx),pixman_double_to_fixed(fy));
    AsterStatus status=ASTER_OK;
    if(!pixman_image_set_transform(&coverage,&translation) || !pixman_image_set_filter(&coverage,PIXMAN_FILTER_BILINEAR,NULL,0))
        status=ASTER_NOMEM;
    else pixman_image_composite32(PIXMAN_OP_OVER_REVERSE,&solid,&coverage,&target,0,0,offset,offset,0,0,w,h);
    _pixman_image_fini(&solid);_pixman_image_fini(&coverage);_pixman_image_fini(&target);
    return status;
}

/* Reuse the prepared transform for the duration of a single borrowed
 * descriptor; there are no heap allocations in a warm shadow recolor. */
void aster_pixel_tint_row(uint32_t *dst,int width,uint8_t *samples,int stride,
                         double fx,double fy,bool inverse,AsterColor c)
{
    pixman_image_t target,coverage,solid;
    bits(&target,PIXMAN_a8r8g8b8,width,1,dst,width*4);
    bits(&coverage,PIXMAN_a8,width+1,2,samples,stride);
    uint32_t color=premultiplied(c);ink(&solid,&color);
    pixman_transform_t t;
    if(fx || fy){
        pixman_transform_init_translate(&t,pixman_double_to_fixed(fx),pixman_double_to_fixed(fy));
        coverage.common.transform=&t;
        pixman_image_set_filter(&coverage,PIXMAN_FILTER_BILINEAR,NULL,0);
    }
    pixman_image_composite32(PIXMAN_OP_SRC,&coverage,NULL,&target,0,0,0,0,0,0,width,1);
    pixman_image_composite32(inverse?PIXMAN_OP_OUT:PIXMAN_OP_IN,&solid,NULL,&target,0,0,0,0,0,0,width,1);
    coverage.common.transform=NULL;
    _pixman_image_fini(&solid);_pixman_image_fini(&coverage);_pixman_image_fini(&target);
}

uint32_t aster_pixel_bilinear(const uint32_t samples[4],float dx,float dy)
{
    argb_t p[4];
    for(unsigned i=0;i<4;++i){
        uint32_t v=samples[i];
        p[i]=(argb_t){.a=v>>24,.r=(v>>16)&255,.g=(v>>8)&255,.b=v&255};
    }
    argb_t c=bilinear_interpolation_float(p[0],p[1],p[2],p[3],dx,dy);
    return ((uint32_t)lroundf(c.a)<<24)|((uint32_t)lroundf(c.r)<<16)|
           ((uint32_t)lroundf(c.g)<<8)|(uint32_t)lroundf(c.b);
}
#endif
