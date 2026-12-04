/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "filter.h"
#include "blur.h"
#include "native_pixels.h"
#include <limits.h>
#include <math.h>
#include <string.h>

typedef struct {
    Aster *owner;
    const AsterFilterOp *ops;
    AsterFilterRead read;
    AsterFilterEdge edge;
    void *context;
} Source;
typedef struct { double x,y;uint32_t w,h; } Region;

static AsterStatus expanded(Region r,unsigned halo,bool interpolate,Region *area)
{
    uint64_t pad=2*(uint64_t)halo+interpolate,w=r.w+pad,h=r.h+pad;
    if (w>INT_MAX/4 || h>INT_MAX || w>SIZE_MAX/h/4) return ASTER_LIMIT;
    *area=(Region){r.x-halo,r.y-halo,(uint32_t)w,(uint32_t)h};
    return ASTER_OK;
}

static AsterStatus evaluate(Source *,size_t,Region,uint32_t *,unsigned);

typedef struct { Source *source;size_t count;unsigned depth; } Prefix;

static AsterStatus previous(void *context,double x,double y,uint32_t w,uint32_t h,uint32_t *out)
{
    Prefix *p=context;
    return evaluate(p->source,p->count,(Region){x,y,w,h},out,p->depth);
}

static AsterStatus sample(Source *s,size_t count,Region r,uint32_t *out,unsigned depth,bool mirror)
{
    if (!s->edge) return evaluate(s,count,r,out,depth);
    Prefix prefix={s,count,depth};
    return s->edge(s->context,previous,&prefix,mirror,r.x,r.y,r.w,r.h,out);
}

static AsterStatus shadow(Source *s,size_t prefix,Region r,uint32_t *pixels,unsigned depth)
{
    const AsterFilterOp *op=s->ops+prefix;
    if (op->color[3]<=0) return ASTER_OK;
    AsterBlurPlan blur;
    AsterStatus status=aster_blur_plan(op->amount,&blur);
    if (status!=ASTER_OK) return status;
    double x=r.x-op->offset_x,y=r.y-op->offset_y;
    double fx=x-floor(x),fy=y-floor(y);
    Region area;
    status=expanded((Region){floor(x),floor(y),r.w,r.h},blur.support,true,&area);
    if (status!=ASTER_OK) return status;
    size_t count=(size_t)area.w*area.h;
    uint32_t *image=aster_allocate(s->owner,count*4);
    if (!image) return ASTER_NOMEM;
    status=sample(s,prefix,area,image,depth+1,false);
    AsterPixelScope scope;
    if(status!=ASTER_OK){aster_free(s->owner,image);return status;}
    status=aster_pixel_scope_open(&scope,s->owner);
    uint8_t *mask=(uint8_t *)image;
    if(status==ASTER_OK){
        aster_pixel_extract_alpha(image,mask,count);
        if(blur.passes)status=aster_backend_blur(s->owner,&blur,mask,mask+count,area.w,area.h,1);
    }
    if(status==ASTER_OK){
        size_t stride=((size_t)area.w+3)&~(size_t)3;
        /* area.w >= 2; the original ARGB allocation holds the padded A8 plane. */
        if(stride!=area.w)for(uint32_t row=area.h;row-- >0;)
            memmove(mask+(size_t)row*stride,mask+(size_t)row*area.w,area.w);
        uint8_t rgba[4];
        for(unsigned k=0;k<4;++k)rgba[k]=(uint8_t)lround(fmin(1,fmax(0,op->color[k]))*255);
        status=aster_pixel_shadow_tile(pixels,r.w,r.h,mask,area.w,area.h,(int)stride,blur.support,fx,fy,
                                       (AsterColor){rgba[0],rgba[1],rgba[2],rgba[3]});
    }
    status=aster_pixel_scope_close(&scope,status);
    aster_free(s->owner,image);
    return status;
}

static AsterStatus evaluate(Source *s,size_t count,Region r,uint32_t *out,unsigned depth)
{
    /* A shadow branches the preceding chain into original and shifted alpha.
     * Bound this work independently of input size or authored nesting. */
    if (depth>8) return ASTER_LIMIT;
    if (!count) return s->read(s->context,r.x,r.y,r.w,r.h,out);
    if (s->ops[count-1].kind==ASTER_FILTER_DROP_SHADOW) {
        AsterStatus status=evaluate(s,count-1,r,out,depth+1);
        return status==ASTER_OK?shadow(s,count-1,r,out,depth):status;
    }
    size_t split=count;
    while (split && s->ops[split-1].kind!=ASTER_FILTER_DROP_SHADOW) --split;
    unsigned halo;
    const AsterFilterOp *tail=count?s->ops+split:NULL;
    AsterStatus status=aster_filter_halo(tail,count-split,&halo);
    if (status!=ASTER_OK) return status;
    Region area;
    status=expanded(r,halo,false,&area);
    if (status!=ASTER_OK) return status;
    size_t size=(size_t)area.w*area.h;
    uint32_t *work=out,*scratch=NULL;
    if (halo) {
        if (size>SIZE_MAX/8) return ASTER_LIMIT;
        work=aster_allocate(s->owner,size*8);
        if (!work) return ASTER_NOMEM;
        scratch=work+size;
    }
    status=sample(s,split,area,work,depth,true);
    if (status==ASTER_OK) status=aster_filter_pixels(s->owner,tail,count-split,work,scratch,area.w,area.h);
    if (halo) {
        if (status==ASTER_OK) for (uint32_t row=0;row<r.h;++row)
            memcpy(out+(size_t)row*r.w,work+(size_t)(halo+row)*area.w+halo,(size_t)r.w*4);
        aster_free(s->owner,work);
    }
    return status;
}

AsterStatus aster_filter_tile(Aster *owner,const AsterFilterOp *ops,size_t count,AsterFilterRead read,AsterFilterEdge edge,void *context,
    double x,double y,uint32_t w,uint32_t h,uint32_t *out)
{
    if (!owner || (count && !ops) || !read || !out || !w || !h || !isfinite(x) || !isfinite(y)) return ASTER_INVALID;
    Source source={owner,ops,read,edge,context};
    return evaluate(&source,count,(Region){x,y,w,h},out,0);
}
