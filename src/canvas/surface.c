/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "surface.h"
#include "surface_internal.h"
#include "../image/bitmap_internal.h"
#include "internal.h"
#include <limits.h>

static AsterStatus state(const CanvasSurface *s)
{
    if(!s || !s->owner)return ASTER_INVALID;
    return s->owner->closed?ASTER_CLOSED:ASTER_OK;
}
static bool dimensions(uint32_t w,uint32_t h)
{
    return w<=INT32_MAX/4 && h<=INT32_MAX && (uint64_t)w*h<=SIZE_MAX/4;
}
AsterStatus canvas_surface_init(CanvasSurface *s,Aster *a,uint32_t w,uint32_t h)
{
    if(!s)return ASTER_INVALID;
    *s=(CanvasSurface){0};
    if(!a)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    if(!dimensions(w,h))return ASTER_LIMIT;
    *s=(CanvasSurface){.owner=a,.width=w,.height=h,.revision=1};return ASTER_OK;
}
AsterStatus canvas_surface_reset(CanvasSurface *s,uint32_t w,uint32_t h)
{
    AsterStatus status=state(s);if(status!=ASTER_OK)return status;
    if(!dimensions(w,h))return ASTER_LIMIT;
    aster_bitmap_release(s->bitmap);s->bitmap=NULL;s->width=w;s->height=h;++s->revision;
    return ASTER_OK;
}
void canvas_surface_dispose(CanvasSurface *s)
{
    if(s){aster_bitmap_release(s->bitmap);*s=(CanvasSurface){0};}
}
static AsterStatus writable(CanvasSurface *,bool);
AsterStatus canvas_surface_snapshot(CanvasSurface *s,AsterBitmap **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    AsterStatus status=state(s);if(status!=ASTER_OK)return status;
    if(s->opaque && !s->bitmap && s->width && s->height){status=writable(s,true);if(status!=ASTER_OK)return status;}
    if(s->bitmap){status=aster_bitmap_retain(s->bitmap);if(status!=ASTER_OK)return status;}
    *out=s->bitmap;return ASTER_OK;
}
/* Allocate before replacing any old storage. A failed copy leaves old pixels,
 * snapshots and revision unchanged and can be retried without reset. */
static AsterStatus writable(CanvasSurface *s,bool preserve)
{
    if(s->bitmap && s->bitmap->references==1)return ASTER_OK;
    AsterBitmap *b=aster_allocate(s->owner,sizeof(*b));if(!b)return ASTER_NOMEM;
    size_t bytes=(size_t)s->width*s->height*4;
    uint32_t *pixels=aster_allocate(s->owner,bytes);
    if(!pixels){aster_free(s->owner,b);return ASTER_NOMEM;}
    if(preserve){
        if(s->bitmap)memcpy(pixels,s->bitmap->pixels,bytes);
        else if(s->opaque)for(size_t i=0;i<bytes/4;++i)pixels[i]=UINT32_C(0xff000000);
        else memset(pixels,0,bytes);
    }
    *b=(AsterBitmap){.owner=s->owner,.pixels=pixels,.width=s->width,.height=s->height,.references=1};
    aster_bitmap_release(s->bitmap);s->bitmap=b;return ASTER_OK;
}
AsterStatus canvas_surface_draw_pixels(CanvasSurface *s,uint32_t **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    AsterStatus status=state(s);if(status!=ASTER_OK)return status;
    if(!s->width || !s->height)return ASTER_OK;
    status=writable(s,true);if(status==ASTER_OK)*out=s->bitmap->pixels;
    return status;
}
void canvas_surface_did_draw(CanvasSurface *s){++s->revision;}
typedef struct {uint32_t source,destination,count;} Span;
static Span clip(uint32_t source,uint32_t destination,int64_t offset)
{
    Span span={0};
    if(offset>=0){
        if((uint64_t)offset>=destination)return span;
        span.destination=(uint32_t)offset;
    }else{
        /* Compare before negation: INT64_MIN is a legal off-canvas origin. */
        if(offset<=-(int64_t)source)return span;
        span.source=(uint32_t)-offset;
    }
    span.count=source-span.source;
    if(span.count>destination-span.destination)span.count=destination-span.destination;
    return span;
}
static AsterStatus buffer(uint32_t w,uint32_t h,const void *p,size_t stride,size_t length)
{
    if(!w || !h)return ASTER_OK;
    if((uint64_t)w*4>SIZE_MAX)return ASTER_LIMIT;
    size_t row=(size_t)w*4;
    if(!p || stride<row)return ASTER_INVALID;
    if(h-1>(SIZE_MAX-row)/stride)return ASTER_LIMIT;
    return (size_t)(h-1)*stride+row<=length?ASTER_OK:ASTER_INVALID;
}
AsterStatus canvas_surface_read_rgba(const CanvasSurface *s,int64_t x,int64_t y,
    uint32_t w,uint32_t h,uint8_t *out,size_t stride,size_t length)
{
    AsterStatus status=state(s);if(status!=ASTER_OK)return status;
    status=buffer(w,h,out,stride,length);if(status!=ASTER_OK || !w || !h)return status;
    for(uint32_t row=0;row<h;++row)memset(out+(size_t)row*stride,0,(size_t)w*4);
    Span a=clip(w,s->width,x),b=clip(h,s->height,y);
    if(!a.count || !b.count)return ASTER_OK;
    if(!s->bitmap){
        if(s->opaque)for(uint32_t row=0;row<b.count;++row){
            uint8_t *q=out+(size_t)(row+b.source)*stride+(size_t)a.source*4;
            for(uint32_t col=0;col<a.count;++col,q+=4)q[3]=255;
        }
        return ASTER_OK;
    }
    for(uint32_t row=0;row<b.count;++row){
        const uint32_t *pixels=s->bitmap->pixels+(size_t)(row+b.destination)*s->width+a.destination;
        uint8_t *q=out+(size_t)(row+b.source)*stride+(size_t)a.source*4;
        aster_native_to_rgba(q,pixels,a.count);
    }
    return ASTER_OK;
}
AsterStatus canvas_surface_put_rgba(CanvasSurface *s,int64_t x,int64_t y,
    uint32_t w,uint32_t h,const uint8_t *in,size_t stride,size_t length)
{
    AsterStatus status=state(s);if(status!=ASTER_OK)return status;
    status=buffer(w,h,in,stride,length);if(status!=ASTER_OK || !w || !h)return status;
    Span a=clip(w,s->width,x),b=clip(h,s->height,y);
    if(!a.count || !b.count)return ASTER_OK;
    status=writable(s,a.count!=s->width || b.count!=s->height);if(status!=ASTER_OK)return status;
    for(uint32_t row=0;row<b.count;++row){
        uint32_t *pixels=s->bitmap->pixels+(size_t)(row+b.destination)*s->width+a.destination;
        const uint8_t *q=in+(size_t)(row+b.source)*stride+(size_t)a.source*4;
        aster_rgba_to_native(pixels,q,a.count,s->opaque);
    }
    ++s->revision;return ASTER_OK;
}
AsterStatus canvas_surface_clear(CanvasSurface *s,int64_t x,int64_t y,uint32_t w,uint32_t h)
{
    AsterStatus status=state(s);if(status!=ASTER_OK)return status;
    Span a=clip(w,s->width,x),b=clip(h,s->height,y);
    if(!s->bitmap || !a.count || !b.count)return ASTER_OK;
    if(a.count==s->width && b.count==s->height){
        aster_bitmap_release(s->bitmap);s->bitmap=NULL;
    }else{
        status=writable(s,true);if(status!=ASTER_OK)return status;
        for(uint32_t row=0;row<b.count;++row){
            uint32_t *p=s->bitmap->pixels+(size_t)(row+b.destination)*s->width+a.destination;
            if(s->opaque)for(uint32_t col=0;col<a.count;++col)p[col]=UINT32_C(0xff000000);
            else memset(p,0,(size_t)a.count*4);
        }
    }
    ++s->revision;return ASTER_OK;
}
