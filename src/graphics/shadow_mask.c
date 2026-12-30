/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "shadow_mask.h"
#include "blur.h"
#include <math.h>
#include <string.h>
void aster_shadow_shape_normalize(AsterShadowShape *s)
{
    double sums[]={s->radius[0][0]+s->radius[1][0],s->radius[3][0]+s->radius[2][0],s->radius[0][1]+s->radius[3][1],s->radius[1][1]+s->radius[2][1]},scale=1;
    for(unsigned i=0;i<4;++i)if(sums[i]>0)scale=fmin(scale,(i<2?s->width:s->height)/sums[i]);
    for(unsigned i=0;i<4;++i)for(unsigned axis=0;axis<2;++axis)s->radius[i][axis]*=scale;
}
AsterStatus aster_roman_shadow_coverage(Aster *,uint8_t *,uint32_t,uint32_t,unsigned,const AsterShadowShape *);
AsterStatus aster_shadow_mask_create(Aster *a,const AsterShadowShape *shape,double sigma,bool compact,AsterShadowMask *out)
{
    if(!out)return ASTER_INVALID;*out=(AsterShadowMask){0};
    if(!a||!shape||!isfinite(shape->width)||!isfinite(shape->height)||shape->width<0||shape->height<0)return ASTER_INVALID;
    for(unsigned i=0;i<4;++i)for(unsigned k=0;k<2;++k)if(!isfinite(shape->radius[i][k])||shape->radius[i][k]<0)return ASTER_INVALID;
    AsterBlurPlan blur;AsterStatus status=aster_blur_plan(sigma,&blur);if(status!=ASTER_OK)return status;
    if(!shape->width||!shape->height){out->owner=a;return ASTER_OK;}
    if(shape->width>INT32_MAX/4||shape->height>INT32_MAX/4)return ASTER_LIMIT;
    unsigned pad=blur.support+1;AsterShadowShape s=*shape;aster_shadow_shape_normalize(&s);
    uint32_t fw=(uint32_t)ceil(s.width)+2*pad,fh=(uint32_t)ceil(s.height)+2*pad,w=fw,h=fh;
    uint32_t left=(uint32_t)ceil(fmax(s.radius[0][0],s.radius[3][0]))+2*pad;
    uint32_t right=(uint32_t)ceil(fmax(s.radius[1][0],s.radius[2][0]))+2*pad;
    uint32_t top=(uint32_t)ceil(fmax(s.radius[0][1],s.radius[1][1]))+2*pad;
    uint32_t bottom=(uint32_t)ceil(fmax(s.radius[3][1],s.radius[2][1]))+2*pad;
    if(compact){if((uint64_t)left+right+1<w)w=left+right+1;if((uint64_t)top+bottom+1<h)h=top+bottom+1;}
    if((size_t)w>SIZE_MAX/h)return ASTER_LIMIT;size_t size=(size_t)w*h;
    uint8_t *pixels=aster_allocate(a,size);if(!pixels)return ASTER_NOMEM;memset(pixels,0,size);
    s.width-=fw-w;s.height-=fh-h;status=aster_roman_shadow_coverage(a,pixels,w,h,pad,&s);
    if(status!=ASTER_OK){aster_free(a,pixels);return status;}
    uint8_t *scratch=blur.passes?aster_allocate(a,size):NULL;
    if(blur.passes){if(!scratch)status=ASTER_NOMEM;else status=aster_backend_blur(a,&blur,pixels,scratch,w,h,1);}
    aster_free(a,scratch);if(status!=ASTER_OK){aster_free(a,pixels);return status;}
    *out=(AsterShadowMask){a,pixels,w,h,fw,fh,left,top,pad};return ASTER_OK;
}
void aster_shadow_mask_clear(AsterShadowMask *m)
{if(m){if(m->owner)aster_free(m->owner,m->pixels);*m=(AsterShadowMask){0};}}
AsterStatus aster_shadow_mask_from_coverage(Aster *a,const uint8_t *pixels,uint32_t width,uint32_t height,double sigma,AsterShadowMask *out)
{
    if(!out)return ASTER_INVALID;*out=(AsterShadowMask){0};if(!a||!pixels||!width||!height)return ASTER_INVALID;
    AsterBlurPlan blur;AsterStatus status=aster_blur_plan(sigma,&blur);if(status!=ASTER_OK)return status;
    unsigned pad=blur.support;uint64_t wide=(uint64_t)width+2*pad,tall=(uint64_t)height+2*pad;
    if(wide>INT32_MAX/4||tall>INT32_MAX||wide>SIZE_MAX/tall)return ASTER_LIMIT;
    uint32_t w=(uint32_t)wide,h=(uint32_t)tall;size_t size=(size_t)w*h;
    uint8_t *data=aster_allocate(a,size);if(!data)return ASTER_NOMEM;memset(data,0,size);
    for(uint32_t y=0;y<height;++y)memcpy(data+(size_t)(y+pad)*w+pad,pixels+(size_t)y*width,width);
    uint8_t *scratch=blur.passes?aster_allocate(a,size):NULL;
    if(blur.passes){if(!scratch)status=ASTER_NOMEM;else status=aster_backend_blur(a,&blur,data,scratch,w,h,1);}
    aster_free(a,scratch);if(status!=ASTER_OK){aster_free(a,data);return status;}
    *out=(AsterShadowMask){.owner=a,.pixels=data,.width=w,.height=h,.full_width=w,.full_height=h,.padding=pad};return ASTER_OK;
}
