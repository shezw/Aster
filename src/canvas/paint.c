/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paint.h"
#include "path.h"
#include "renderer.h"
#include "image.h"
#include "gradient.h"
#include "pattern.h"
#include "font.h"
#include "dash.h"
#include "composite.h"
#include "surface_internal.h"
#include "../image/bitmap_internal.h"
#include "../graphics/path_hit.h"
#include "internal.h"
#include <math.h>
#include <float.h>

typedef struct SavedState {
    struct SavedState *next;
    CanvasPaintState value;
    CanvasClip *clip;
} SavedState;
struct CanvasPaint {
    CanvasPaint *next;
    CanvasSurface surface;
    const CanvasRendererOps *ops;
    void *renderer;
    CanvasPaintState state;
    CanvasPath path;
    CanvasClip *clip;
    uint64_t clip_serial,queued_clip_id;
    uint64_t state_epoch;
    SavedState *saved;
    size_t depth,pending,payload;
    CanvasFastRect *fast_rects;
    uint32_t fast_fill_argb;
    uint16_t fast_rect_count,fast_rect_cap;
    bool lost;
    bool will_read_frequently;
    bool change_notified;
    bool fast_state_ok;
    bool fast_fill_opaque;
    CanvasStateObserver observer;
};
static CanvasPaintState defaults(void)
{
    return (CanvasPaintState){.fill={0,0,0,255},.stroke={0,0,0,255},
        .transform=CANVAS_MATRIX_IDENTITY,.alpha=1,.line_width=1,.miter_limit=10,.image_smoothing=true};
}
static AsterStatus available(const CanvasPaint *p)
{
    if(!p)return ASTER_INVALID;
    if(p->surface.owner->closed)return ASTER_CLOSED;
    return p->lost?ASTER_IO:ASTER_OK;
}
static void retain_style(CanvasPaintState *s)
{canvas_gradient_retain(s->fill_gradient);canvas_gradient_retain(s->stroke_gradient);canvas_pattern_retain(s->fill_pattern);canvas_pattern_retain(s->stroke_pattern);canvas_font_retain(s->font);canvas_dash_retain(s->dash);}
static void release_style(CanvasPaintState *s)
{canvas_gradient_release(s->fill_gradient);canvas_gradient_release(s->stroke_gradient);canvas_pattern_release(s->fill_pattern);canvas_pattern_release(s->stroke_pattern);canvas_font_release(s->font);canvas_dash_release(s->dash);}
static void clear_saved(CanvasPaint *p)
{
    while(p->saved){SavedState *s=p->saved;p->saved=s->next;release_style(&s->value);canvas_clip_release(s->clip);aster_free(p->surface.owner,s);}
    p->depth=0;
}
static void close_all(Aster *a)
{while(a->canvases)canvas_paint_destroy(a->canvases);}
AsterStatus canvas_paint_create(Aster *a,uint32_t w,uint32_t h,CanvasPaint **out)
{return canvas_paint_create_options(a,w,h,(CanvasContextOptions){.alpha=true},out);}
CanvasContextOptions canvas_paint_options(const CanvasPaint *p)
{return (CanvasContextOptions){!p || !p->surface.opaque,p && p->will_read_frequently};}
static void update_fast_fill_cache(CanvasPaint *p)
{
    p->fast_state_ok=!p->lost && !p->clip && p->ops->fill_rects &&
        p->state.composite==CANVAS_SOURCE_OVER && p->state.alpha==1.0 &&
        p->state.transform.a==1.0 && p->state.transform.b==0.0 &&
        p->state.transform.c==0.0 && p->state.transform.d==1.0 &&
        p->state.transform.e==0.0 && p->state.transform.f==0.0;
    if(!p->state.fill_gradient && !p->state.fill_pattern && p->state.fill.a>=254.5){
        uint8_t r=(uint8_t)(p->state.fill.r+.5),g=(uint8_t)(p->state.fill.g+.5),b=(uint8_t)(p->state.fill.b+.5);
        p->fast_fill_argb=UINT32_C(0xff000000)|((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)b;
        p->fast_fill_opaque=true;
    }else{
        p->fast_fill_opaque=false;
    }
}
AsterStatus canvas_paint_create_options(Aster *a,uint32_t w,uint32_t h,CanvasContextOptions options,CanvasPaint **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!a)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    CanvasSurface surface;
    AsterStatus status=canvas_surface_init(&surface,a,w,h);if(status!=ASTER_OK)return status;
    surface.opaque=!options.alpha;
    if(!a->canvas_renderer)return ASTER_UNSUPPORTED;
    CanvasPaint *p=aster_allocate(a,sizeof(*p));if(!p)return ASTER_NOMEM;
    *p=(CanvasPaint){.surface=surface,.ops=a->canvas_renderer,.state=defaults(),.path={.owner=a},.will_read_frequently=options.will_read_frequently};
    status=p->ops->create(a,&p->renderer);
    if(status!=ASTER_OK){aster_free(a,p);return status;}
    update_fast_fill_cache(p);
    p->next=a->canvases;a->canvases=p;a->canvases_close=close_all;
    *out=p;return ASTER_OK;
}
void canvas_paint_destroy(CanvasPaint *p)
{
    if(!p)return;
    canvas_paint_observe(p,(CanvasStateObserver){0});
    Aster *a=p->surface.owner;
    CanvasPaint *head=a->canvases;
    if(head==p)a->canvases=p->next;
    else {while(head->next!=p)head=head->next;head->next=p->next;}
    if(!a->canvases)a->canvases_close=NULL;
    clear_saved(p);release_style(&p->state);canvas_clip_release(p->clip);canvas_path_dispose(&p->path);aster_free(a,p->fast_rects);p->ops->destroy(p->renderer);canvas_surface_dispose(&p->surface);aster_free(a,p);
}
void canvas_paint_observe(CanvasPaint *p,CanvasStateObserver observer)
{
    if(!p)return;if(p->observer.destroy)p->observer.destroy(p->observer.context);p->observer=observer;
}
CanvasPaintInfo canvas_paint_info(const CanvasPaint *p)
{
    if(!p)return (CanvasPaintInfo){0};
    return (CanvasPaintInfo){p->surface.width,p->surface.height,p->surface.revision,
        p->pending+p->fast_rect_count,p->payload+(size_t)p->fast_rect_count*sizeof(CanvasFastRect),p->depth,p->lost,p->state_epoch};
}
bool canvas_paint_is_lost(const CanvasPaint *p){return !p || p->lost;}
uint64_t canvas_paint_state_epoch(const CanvasPaint *p){return p?p->state_epoch:0;}
bool canvas_paint_note_change(CanvasPaint *p)
{
    if(!p || p->change_notified)return false;
    p->change_notified=true;
    return true;
}
CanvasPaintState canvas_paint_state(const CanvasPaint *p){return p?p->state:defaults();}
static bool finite_transform(CanvasMatrix m)
{return isfinite(m.a)&&isfinite(m.b)&&isfinite(m.c)&&isfinite(m.d)&&isfinite(m.e)&&isfinite(m.f);}
static bool valid_color(CanvasColor c)
{return isfinite(c.r)&&isfinite(c.g)&&isfinite(c.b)&&isfinite(c.a)&&c.r>=0&&c.g>=0&&c.b>=0&&c.a>=0&&c.r<=255&&c.g<=255&&c.b<=255&&c.a<=255;}
static AsterTransform raster_matrix(CanvasMatrix m)
{return (AsterTransform){(float)m.a,(float)m.b,(float)m.c,(float)m.d,(float)m.e,(float)m.f};}
AsterStatus canvas_paint_set_state(CanvasPaint *p,const CanvasPaintState *s)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(!s || !finite_transform(s->transform) || !valid_color(s->fill) || !valid_color(s->stroke) || !isfinite(s->alpha) || s->alpha<0 || s->alpha>1 ||
       !isfinite(s->line_width) || s->line_width<=0 || !isfinite(s->miter_limit) || s->miter_limit<=0 ||
       (unsigned)s->cap>ASTER_CAP_SQUARE || (unsigned)s->join>ASTER_JOIN_BEVEL || s->image_quality>2 || s->composite>CANVAS_SCREEN)return ASTER_INVALID;
    if((s->fill_gradient && s->fill_gradient->owner!=p->surface.owner) || (s->stroke_gradient && s->stroke_gradient->owner!=p->surface.owner))return ASTER_INVALID;
    if((s->fill_pattern && (s->fill_pattern->owner!=p->surface.owner || s->fill_gradient)) || (s->stroke_pattern && (s->stroke_pattern->owner!=p->surface.owner || s->stroke_gradient)))return ASTER_INVALID;
    if((s->font && s->font->owner!=p->surface.owner) || (unsigned)s->text_align>CANVAS_TEXT_CENTER || (unsigned)s->text_baseline>CANVAS_TEXT_BOTTOM || (unsigned)s->text_direction>CANVAS_TEXT_RTL)return ASTER_INVALID;
    if(!isfinite(s->dash_offset) || (s->dash && s->dash->owner!=p->surface.owner))return ASTER_INVALID;
    CanvasPaintState next=*s;retain_style(&next);release_style(&p->state);p->state=next;update_fast_fill_cache(p);return ASTER_OK;
}
AsterStatus canvas_paint_set_solid_color(CanvasPaint *p,bool stroke,CanvasColor color)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(!valid_color(color))return ASTER_INVALID;
    if(stroke){
        if(p->state.stroke_gradient){canvas_gradient_release(p->state.stroke_gradient);p->state.stroke_gradient=NULL;}
        if(p->state.stroke_pattern){canvas_pattern_release(p->state.stroke_pattern);p->state.stroke_pattern=NULL;}
        p->state.stroke=color;
    }else{
        if(p->state.fill_gradient){canvas_gradient_release(p->state.fill_gradient);p->state.fill_gradient=NULL;}
        if(p->state.fill_pattern){canvas_pattern_release(p->state.fill_pattern);p->state.fill_pattern=NULL;}
        p->state.fill=color;
        if(color.a>=254.5){
            uint8_t r=(uint8_t)(color.r+.5),g=(uint8_t)(color.g+.5),b=(uint8_t)(color.b+.5);
            p->fast_fill_argb=UINT32_C(0xff000000)|((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)b;
            p->fast_fill_opaque=true;
        }else{
            p->fast_fill_opaque=false;
        }
    }
    return ASTER_OK;
}
AsterStatus canvas_paint_set_solid_rgba8(CanvasPaint *p,bool stroke,uint8_t r,uint8_t g,uint8_t b,uint8_t a)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    CanvasColor color={(double)r,(double)g,(double)b,(double)a};
    if(stroke){
        if(p->state.stroke_gradient){canvas_gradient_release(p->state.stroke_gradient);p->state.stroke_gradient=NULL;}
        if(p->state.stroke_pattern){canvas_pattern_release(p->state.stroke_pattern);p->state.stroke_pattern=NULL;}
        p->state.stroke=color;
    }else{
        if(p->state.fill_gradient){canvas_gradient_release(p->state.fill_gradient);p->state.fill_gradient=NULL;}
        if(p->state.fill_pattern){canvas_pattern_release(p->state.fill_pattern);p->state.fill_pattern=NULL;}
        p->state.fill=color;
        p->fast_fill_opaque=(a==255u);
        if(a==255u)p->fast_fill_argb=UINT32_C(0xff000000)|((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)b;
    }
    return ASTER_OK;
}
AsterStatus canvas_paint_save(CanvasPaint *p)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(p->depth==CANVAS_PAINT_SAVED_STATES)return ASTER_LIMIT;
    SavedState *s=aster_allocate(p->surface.owner,sizeof(*s));if(!s)return ASTER_NOMEM;
    *s=(SavedState){p->saved,p->state,p->clip};retain_style(&s->value);canvas_clip_retain(p->clip);p->saved=s;++p->depth;return ASTER_OK;
}
AsterStatus canvas_paint_restore(CanvasPaint *p)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(p->saved){SavedState *s=p->saved;release_style(&p->state);p->state=s->value;canvas_clip_release(p->clip);p->clip=s->clip;
        p->saved=s->next;--p->depth;aster_free(p->surface.owner,s);update_fast_fill_cache(p);}
    return ASTER_OK;
}
AsterStatus canvas_paint_reset(CanvasPaint *p,uint32_t w,uint32_t h)
{
    if(!p)return ASTER_INVALID;
    /* Validate dimensions/owner before discarding the previous state. */
    CanvasSurface check;
    AsterStatus status=canvas_surface_init(&check,p->surface.owner,w,h);if(status!=ASTER_OK)return status;
    p->ops->reset(p->renderer);p->pending=p->payload=0;p->queued_clip_id=0;
    p->fast_rect_count=0;p->change_notified=false;
    aster_free(p->surface.owner,p->fast_rects);p->fast_rects=NULL;p->fast_rect_cap=0;
    status=canvas_surface_reset(&p->surface,w,h);
    clear_saved(p);release_style(&p->state);canvas_clip_release(p->clip);p->clip=NULL;canvas_path_dispose(&p->path);p->state=defaults();++p->state_epoch;p->lost=false;
    update_fast_fill_cache(p);
    if(p->observer.reset)p->observer.reset(p->observer.context);return status;
}
static AsterStatus lose(CanvasPaint *p,AsterStatus reason)
{
    p->ops->reset(p->renderer);p->pending=p->payload=0;p->queued_clip_id=0;
    p->fast_rect_count=0;p->change_notified=false;
    aster_free(p->surface.owner,p->fast_rects);p->fast_rects=NULL;p->fast_rect_cap=0;
    (void)canvas_surface_reset(&p->surface,p->surface.width,p->surface.height);
    clear_saved(p);release_style(&p->state);p->state=defaults();++p->state_epoch;canvas_clip_release(p->clip);p->clip=NULL;canvas_path_dispose(&p->path);p->lost=true;
    p->fast_state_ok=false;p->fast_fill_opaque=false;
    if(p->observer.reset)p->observer.reset(p->observer.context);return reason;
}
void canvas_paint_abandon(CanvasPaint *p){if(p)(void)lose(p,ASTER_LIMIT);}
static AsterStatus flush_fast_rects(CanvasPaint *p)
{
    if(!p->fast_rect_count)return ASTER_OK;
    uint32_t *pixels=NULL;
    AsterStatus status=canvas_surface_draw_pixels(&p->surface,&pixels);
    if(status==ASTER_OK && pixels)
        status=p->ops->fill_rects(p->renderer,pixels,p->surface.width,p->surface.height,p->fast_rects,p->fast_rect_count);
    if(status!=ASTER_OK)return lose(p,status);
    p->fast_rect_count=0;
    if(pixels)canvas_surface_did_draw(&p->surface);
    return ASTER_OK;
}
AsterStatus canvas_paint_flush(CanvasPaint *p)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    p->change_notified=false;
    if(!p->pending && !p->fast_rect_count)return ASTER_OK;
    if(p->fast_rect_count){
        status=flush_fast_rects(p);
        if(status!=ASTER_OK)return status;
    }
    if(!p->pending)return ASTER_OK;
    uint32_t *pixels=NULL;status=canvas_surface_draw_pixels(&p->surface,&pixels);
    if(status==ASTER_OK && pixels)status=p->ops->render(p->renderer,pixels,p->surface.width,p->surface.height);
    if(status!=ASTER_OK)return lose(p,status);
    /* Reset before exposing a snapshot: no resources may keep a stale mutable
     * target or reapply old alpha operations on the next draw. */
    p->ops->reset(p->renderer);p->pending=p->payload=0;p->queued_clip_id=0;
    if(pixels)canvas_surface_did_draw(&p->surface);
    return ASTER_OK;
}
static AsterStatus promote_fast_rects(CanvasPaint *p)
{
    if(!p->fast_rect_count)return ASTER_OK;
    CanvasFastRect *rects=p->fast_rects;
    uint16_t count=p->fast_rect_count;
    p->fast_rect_count=0;
    AsterStatus status=ASTER_OK;
    for(uint16_t i=0;i<count;++i){
        float x0=(float)rects[i].x0,y0=(float)rects[i].y0,x1=(float)rects[i].x1,y1=(float)rects[i].y1;
        uint32_t argb=rects[i].argb;
        AsterPathCommand cmds[5]={
            {ASTER_MOVE,{x0,y0}},{ASTER_LINE,{x1,y0}},
            {ASTER_LINE,{x1,y1}},{ASTER_LINE,{x0,y1}},{ASTER_CLOSE,{0}}
        };
        AsterColor col={(uint8_t)((argb>>16)&0xffu),(uint8_t)((argb>>8)&0xffu),(uint8_t)(argb&0xffu),255u};
        AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=col},.rule=ASTER_FILL_NONZERO,
            .stroke_width=1,.miter_limit=10};
        size_t bytes=sizeof(cmds)+sizeof(style)+sizeof(AsterTransform)+sizeof(uint8_t);
        if(p->pending && (p->pending>=CANVAS_PAINT_BATCH_OPERATIONS || bytes>CANVAS_PAINT_BATCH_BYTES-p->payload)){
            status=canvas_paint_flush(p);
            if(status!=ASTER_OK)return status;
        }
        status=p->ops->path(p->renderer,cmds,5,&style,ASTER_TRANSFORM_IDENTITY,255,(CanvasClipView){NULL,0,0});
        if(status!=ASTER_OK)return lose(p,status);
        ++p->pending;p->payload+=bytes;p->queued_clip_id=0;
    }
    return ASTER_OK;
}
static AsterStatus reserve(CanvasPaint *p,size_t bytes,size_t *charge)
{
    if(p->fast_rect_count){
        AsterStatus status=(p->state.composite!=CANVAS_SOURCE_OVER)?flush_fast_rects(p):promote_fast_rects(p);
        if(status!=ASTER_OK)return status;
    }
    if(p->state.composite!=CANVAS_SOURCE_OVER && p->pending){AsterStatus status=canvas_paint_flush(p);if(status!=ASTER_OK)return status;}
    size_t extra=p->clip && p->clip->id!=p->queued_clip_id?p->clip->payload:0;
    if(bytes>SIZE_MAX-extra)return ASTER_LIMIT;
    *charge=bytes+extra;
    if(p->pending && (p->pending>=CANVAS_PAINT_BATCH_OPERATIONS ||
       *charge>CANVAS_PAINT_BATCH_BYTES-p->payload)){
        AsterStatus status=canvas_paint_flush(p);if(status!=ASTER_OK)return status;
        /* The new batch needs its own copy of the clip, even if the previous
         * batch ended with the same state. Backend allocations remain metered. */
        extra=p->clip?p->clip->payload:0;if(bytes>SIZE_MAX-extra)return ASTER_LIMIT;
        *charge=bytes+extra;
    }
    return ASTER_OK;
}
static AsterStatus submitted(CanvasPaint *p,AsterStatus status,size_t bytes)
{
    if(status!=ASTER_OK)return lose(p,status);
    if(p->state.composite!=CANVAS_SOURCE_OVER){
        status=canvas_composite_render(&p->surface,p->ops,p->renderer,p->clip,(CanvasCompositeOperation)p->state.composite,NULL,NULL);
        p->ops->reset(p->renderer);p->pending=p->payload=0;p->queued_clip_id=0;
        return status==ASTER_OK?status:lose(p,status);
    }
    ++p->pending;p->payload+=bytes;p->queued_clip_id=p->clip?p->clip->id:0;
    return p->pending>=CANVAS_PAINT_BATCH_OPERATIONS || p->payload>=CANVAS_PAINT_BATCH_BYTES?
        canvas_paint_flush(p):ASTER_OK;
}
static bool invisible(const CanvasPaint *p)
{
    CanvasMatrix m=p->state.transform;
    return !p->surface.width || !p->surface.height || (p->clip && p->clip->empty) || (p->state.alpha==0 && !canvas_composite_unbounded((CanvasCompositeOperation)p->state.composite)) ||
           (double)m.a*m.d==(double)m.b*m.c;
}
static CanvasClipView drawing_clip(const CanvasPaint *p)
{return (CanvasClipView){p->state.composite==CANVAS_SOURCE_OVER?p->clip:NULL,0,0};}
AsterStatus canvas_paint_empty_source(CanvasPaint *p)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(invisible(p) || !canvas_composite_unbounded((CanvasCompositeOperation)p->state.composite))return ASTER_OK;
    status=canvas_paint_flush(p);if(status!=ASTER_OK)return status;
    if(!p->surface.bitmap)return ASTER_OK; /* Lazy clear state is already correct, including alpha:false. */
    const CanvasClip *c=p->clip;
    if(!c)return canvas_surface_clear(&p->surface,0,0,p->surface.width,p->surface.height);
    if(c->rectangle && c->left==floor(c->left) && c->top==floor(c->top) && c->right==floor(c->right) && c->bottom==floor(c->bottom))
        return canvas_surface_clear(&p->surface,(int64_t)c->left,(int64_t)c->top,(uint32_t)(c->right-c->left),(uint32_t)(c->bottom-c->top));
    return submitted(p,ASTER_OK,0);
}
static uint8_t opacity(const CanvasPaint *p){return (uint8_t)(p->state.alpha*255+.5f);}
static AsterStatus paint_path(CanvasPaint *p,const AsterPathCommand *commands,size_t count,
                              bool stroke,AsterFillRule rule,CanvasMatrix gradient_matrix)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(count>CANVAS_PAINT_PATH_COMMANDS)return ASTER_LIMIT;
    if((count && (!commands || commands[0].op!=ASTER_MOVE)) || (unsigned)rule>ASTER_FILL_EVENODD)return ASTER_INVALID;
    for(size_t i=0;i<count;++i){
        if((unsigned)commands[i].op>ASTER_CLOSE)return ASTER_INVALID;
        size_t n=commands[i].op==ASTER_CUBIC?6:commands[i].op==ASTER_CLOSE?0:2;
        for(size_t j=0;j<n;++j)if(!isfinite(commands[i].p[j]))return ASTER_INVALID;
    }
    CanvasColor source=stroke?p->state.stroke:p->state.fill;
    CanvasGradient *gradient=stroke?p->state.stroke_gradient:p->state.fill_gradient;
    CanvasPattern *pattern=stroke?p->state.stroke_pattern:p->state.fill_pattern;
    if(!count || invisible(p))return ASTER_OK;
    if(!p->state.alpha || (!gradient && !pattern && !source.a))return canvas_paint_empty_source(p);
    AsterStrokeDash dash={p->state.dash?p->state.dash->lengths:NULL,p->state.dash?p->state.dash->count:0,p->state.dash_offset};
    if(pattern){
        if(!pattern->bitmap)return canvas_paint_empty_source(p);
        status=canvas_paint_flush(p);if(status!=ASTER_OK)return status;
        AsterPathStyle style={.rule=rule,.stroke_width=p->state.line_width,.miter_limit=p->state.miter_limit,.cap=p->state.cap,.join=p->state.join,.dash=stroke&&dash.count?&dash:NULL};
        status=canvas_pattern_draw(pattern,canvas_matrix_multiply(p->state.transform,gradient_matrix),p->state.transform,commands,count,&style,stroke,p->clip,
            &p->surface,p->ops,p->renderer,opacity(p),p->state.image_smoothing,(CanvasCompositeOperation)p->state.composite);
        p->queued_clip_id=0;return status==ASTER_OK?status:lose(p,status);
    }
    AsterColor color={(uint8_t)(source.r+.5),(uint8_t)(source.g+.5),(uint8_t)(source.b+.5),(uint8_t)(source.a+.5)};
    AsterBrush brush={.kind=ASTER_BRUSH_SOLID,.color=color};
    AsterGradientOptions options;AsterColorStop *stops=NULL;
    if(gradient){status=canvas_gradient_brush(gradient,gradient_matrix,&brush,&options,&stops);
        if(status!=ASTER_OK)return status;if(brush.kind==ASTER_BRUSH_NONE)return canvas_paint_empty_source(p);}
    AsterPathStyle style={.rule=rule,.stroke_width=p->state.line_width,.miter_limit=p->state.miter_limit,
        .cap=p->state.cap,.join=p->state.join,.dash=stroke&&dash.count?&dash:NULL};
    if(stroke)style.stroke=brush;else style.fill=brush;
    size_t bytes=count*sizeof(*commands)+sizeof(style)+sizeof(AsterTransform)+sizeof(uint8_t)+brush.stop_count*sizeof(*stops)+(gradient?sizeof(options):0);
    if(stroke&&dash.count)bytes+=sizeof(dash)+dash.count*sizeof(double);
    status=reserve(p,bytes,&bytes);
    if(status==ASTER_OK)status=submitted(p,p->ops->path(p->renderer,commands,count,&style,raster_matrix(p->state.transform),opacity(p),drawing_clip(p)),bytes);
    aster_free(p->surface.owner,stops);return status;
}
AsterStatus canvas_paint_path(CanvasPaint *p,const AsterPathCommand *commands,size_t count,bool stroke,AsterFillRule rule)
{return paint_path(p,commands,count,stroke,rule,CANVAS_MATRIX_IDENTITY);}
static bool enqueue_fast_rect_clipped(CanvasPaint *p,int32_t ix0,int32_t iy0,int32_t ix1,int32_t iy1,uint32_t argb,AsterStatus *status_out)
{
    if(ix0>=ix1 || iy0>=iy1){*status_out=ASTER_OK;return true;}
    if(ix1>INT16_MAX || iy1>INT16_MAX)return false;
    enum { FAST_RECT_CAP = 64 };
    if(!p->fast_rects){
        CanvasFastRect *buf=aster_allocate(p->surface.owner,(size_t)FAST_RECT_CAP*sizeof(*buf));
        if(!buf)return false;
        p->fast_rects=buf;p->fast_rect_cap=FAST_RECT_CAP;
    }
    if(p->fast_rect_count>=p->fast_rect_cap){
        *status_out=flush_fast_rects(p);
        if(*status_out!=ASTER_OK)return true;
    }
    p->fast_rects[p->fast_rect_count++]=(CanvasFastRect){
        (int16_t)ix0,(int16_t)iy0,(int16_t)ix1,(int16_t)iy1,argb
    };
    *status_out=p->fast_rect_count>=p->fast_rect_cap?flush_fast_rects(p):ASTER_OK;
    return true;
}
bool canvas_paint_try_fill_rect_i32(CanvasPaint *p,int32_t x,int32_t y,int32_t w,int32_t h,AsterStatus *status_out)
{
    if(!p || !p->fast_state_ok || !p->fast_fill_opaque || p->pending || p->surface.owner->closed)return false;
    if(!w || !h){*status_out=ASTER_OK;return true;}
    int32_t sw=(int32_t)p->surface.width,sh=(int32_t)p->surface.height;
    if(!sw || !sh){*status_out=ASTER_OK;return true;}
    int64_t x0=x,y0=y,x1=(int64_t)x+(int64_t)w,y1=(int64_t)y+(int64_t)h;
    if(x0>x1){int64_t t=x0;x0=x1;x1=t;}
    if(y0>y1){int64_t t=y0;y0=y1;y1=t;}
    if(x0<0)x0=0;if(y0<0)y0=0;if(x1>sw)x1=sw;if(y1>sh)y1=sh;
    return enqueue_fast_rect_clipped(p,(int32_t)x0,(int32_t)y0,(int32_t)x1,(int32_t)y1,p->fast_fill_argb,status_out);
}
static bool try_fast_fill_rect(CanvasPaint *p,float x,float y,float w,float h,AsterStatus *status_out)
{
    if(!p->ops->fill_rects || p->pending || p->clip || p->state.composite!=CANVAS_SOURCE_OVER)return false;
    if(!p->fast_fill_opaque || p->state.alpha!=1.0)return false;
    if(!p->surface.width || !p->surface.height)return false;
    CanvasMatrix m=p->state.transform;
    if(m.b!=0.0 || m.c!=0.0 || m.a*m.d==0.0)return false;
    double x0,y0,x1,y1;
    if(p->fast_state_ok){
        x0=(double)x;y0=(double)y;x1=(double)x+(double)w;y1=(double)y+(double)h;
    }else{
        x0=m.a*(double)x+m.e;y0=m.d*(double)y+m.f;
        x1=m.a*((double)x+(double)w)+m.e;y1=m.d*((double)y+(double)h)+m.f;
    }
    if(!isfinite(x0)||!isfinite(y0)||!isfinite(x1)||!isfinite(y1))return false;
    if(x0<-2147483647.0||x0>2147483647.0||x1<-2147483647.0||x1>2147483647.0||
       y0<-2147483647.0||y0>2147483647.0||y1<-2147483647.0||y1>2147483647.0)return false;
    int32_t ix0=(int32_t)x0,iy0=(int32_t)y0,ix1=(int32_t)x1,iy1=(int32_t)y1;
    if((double)ix0!=x0 || (double)iy0!=y0 || (double)ix1!=x1 || (double)iy1!=y1)return false;
    if(ix0>ix1){int32_t t=ix0;ix0=ix1;ix1=t;}
    if(iy0>iy1){int32_t t=iy0;iy0=iy1;iy1=t;}
    int32_t sw=(int32_t)p->surface.width,sh=(int32_t)p->surface.height;
    if(ix0<0)ix0=0;if(iy0<0)iy0=0;if(ix1>sw)ix1=sw;if(iy1>sh)iy1=sh;
    return enqueue_fast_rect_clipped(p,ix0,iy0,ix1,iy1,p->fast_fill_argb,status_out);
}
AsterStatus canvas_paint_rect(CanvasPaint *p,float x,float y,float w,float h,bool stroke)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(!isfinite(x)||!isfinite(y)||!isfinite(w)||!isfinite(h)||!isfinite(x+w)||!isfinite(y+h))return ASTER_INVALID;
    if((!stroke && (!w || !h)) || (!w && !h))return ASTER_OK;
    if(!stroke && try_fast_fill_rect(p,x,y,w,h,&status))return status;
    AsterPathCommand commands[]={{ASTER_MOVE,{x,y}},{ASTER_LINE,{x+w,y}},
        {ASTER_LINE,{x+w,y+h}},{ASTER_LINE,{x,y+h}},{ASTER_CLOSE,{0}}};
    return canvas_paint_path(p,commands,5,stroke,ASTER_FILL_NONZERO);
}
AsterStatus canvas_paint_build(CanvasPaint *p,CanvasPathOperation op,const double *values)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    return canvas_path_build(&p->path,p->state.transform,op,values);
}
AsterStatus canvas_paint_current(CanvasPaint *p,bool stroke,AsterFillRule rule)
{
    AsterStatus status=available(p);if(status!=ASTER_OK || !p->path.count)return status;
    CanvasMatrix original=p->state.transform,inverse=CANVAS_MATRIX_IDENTITY;
    /* Stored path coordinates already include each construction-time matrix.
     * Fill ignores the current CTM; stroke maps back into the current pen's
     * local space, then transforms path and pen together at submission. */
    if(stroke && !canvas_matrix_inverse(original,&inverse))return ASTER_OK;
    AsterPathCommand stack_commands[64];
    AsterPathCommand *heap_commands=NULL,*commands=stack_commands;size_t count=p->path.count;
    if(count<=64){
        status=canvas_path_raster_into(&p->path,inverse,stack_commands);
    }else{
        status=canvas_path_raster(&p->path,inverse,&heap_commands);
        commands=heap_commands;
    }
    if(status!=ASTER_OK)return status;
    if(!stroke)p->state.transform=CANVAS_MATRIX_IDENTITY;
    status=paint_path(p,commands,count,stroke,rule,stroke?CANVAS_MATRIX_IDENTITY:original);
    if(!p->lost)p->state.transform=original;aster_free(p->surface.owner,heap_commands);return status;
}
AsterStatus canvas_paint_clip(CanvasPaint *p,AsterFillRule rule)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    status=canvas_clip_intersect(&p->clip,&p->path,rule,p->surface.width,p->surface.height,&p->clip_serial);
    if(status==ASTER_OK)p->fast_state_ok=false;
    return status;
}
AsterStatus canvas_paint_object(CanvasPaint *p,const CanvasPath *path,bool stroke,AsterFillRule rule)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(!path || path->owner!=p->surface.owner)return ASTER_INVALID;
    AsterPathCommand *commands=NULL;status=canvas_path_raster(path,CANVAS_MATRIX_IDENTITY,&commands);
    if(status==ASTER_OK)status=canvas_paint_path(p,commands,path->count,stroke,rule);
    aster_free(p->surface.owner,commands);return status;
}
AsterStatus canvas_paint_clip_object(CanvasPaint *p,const CanvasPath *path,AsterFillRule rule)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(!path || path->owner!=p->surface.owner)return ASTER_INVALID;
    status=canvas_clip_intersect_matrix(&p->clip,path,p->state.transform,rule,p->surface.width,p->surface.height,&p->clip_serial);
    if(status==ASTER_OK)p->fast_state_ok=false;
    return status;
}
AsterStatus canvas_paint_hit(CanvasPaint *p,const CanvasPath *path,bool stroke,AsterFillRule rule,double x,double y,bool *out)
{
    if(!out)return ASTER_INVALID;*out=false;
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(path && path->owner!=p->surface.owner)return ASTER_INVALID;
    if(!isfinite(x) || !isfinite(y))return ASTER_OK;
    CanvasMatrix matrix=path?p->state.transform:CANVAS_MATRIX_IDENTITY;
    double tolerance=1e-4;
    if(stroke){
        CanvasMatrix inverse;if(!canvas_matrix_inverse(p->state.transform,&inverse))return ASTER_OK;
        double px=inverse.a*x+inverse.c*y+inverse.e,py=inverse.b*x+inverse.d*y+inverse.f;x=px;y=py;
        matrix=path?CANVAS_MATRIX_IDENTITY:inverse;
        tolerance=fmax(1e-12,1e-4*fmax(hypot(inverse.a,inverse.b),hypot(inverse.c,inverse.d)));
    }
    const CanvasPath *source=path?path:&p->path;AsterPathCommand *commands=NULL;
    status=canvas_path_raster(source,matrix,&commands);
    AsterPathStyle style={.rule=rule,.stroke_width=stroke?p->state.line_width:0,.miter_limit=p->state.miter_limit,.cap=p->state.cap,.join=p->state.join};
    AsterStrokeDash dash={p->state.dash?p->state.dash->lengths:NULL,p->state.dash?p->state.dash->count:0,p->state.dash_offset};
    if(stroke&&dash.count)style.dash=&dash;
    bool fill_hit=false,stroke_hit=false;
    if(status==ASTER_OK)status=aster_path_geometry_hit(commands,source->count,&style,x,y,tolerance,&fill_hit,&stroke_hit);
    if(status==ASTER_OK)*out=stroke?stroke_hit:fill_hit;
    aster_free(p->surface.owner,commands);return status;
}
AsterStatus canvas_paint_image(CanvasPaint *p,AsterBitmap *bitmap)
{
    AsterImageSize size=aster_bitmap_size(bitmap);
    CanvasImageRect rect={0,0,size.width,size.height,0,0,size.width,size.height};
    return canvas_paint_image_rect(p,bitmap,&rect);
}
AsterStatus canvas_paint_image_rect(CanvasPaint *p,AsterBitmap *bitmap,const CanvasImageRect *rect)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(bitmap && bitmap->owner!=p->surface.owner)return ASTER_INVALID;
    if(!bitmap || invisible(p))return ASTER_OK;
    CanvasImageMapping mapped;status=canvas_image_mapping(bitmap->width,bitmap->height,rect,p->state.transform,&mapped);
    if(status!=ASTER_OK || !mapped.visible)return status;
    if(!p->state.alpha)return canvas_paint_empty_source(p);
    size_t bytes=sizeof(bitmap)+sizeof(mapped)+sizeof(uint8_t);
    status=reserve(p,bytes,&bytes);if(status!=ASTER_OK)return status;
    return submitted(p,p->ops->image(p->renderer,bitmap,mapped.source,mapped.matrix,opacity(p),p->state.image_smoothing,drawing_clip(p)),bytes);
}
AsterStatus canvas_paint_vector(CanvasPaint *p,void *source,double width,double height,const CanvasImageRect *rect)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(!source || !p->ops->vector)return ASTER_UNSUPPORTED;
    if(invisible(p))return ASTER_OK;
    CanvasImageMapping mapped;status=canvas_image_mapping(width,height,rect,p->state.transform,&mapped);
    if(status!=ASTER_OK || !mapped.visible)return status;
    if(!p->state.alpha)return canvas_paint_empty_source(p);
    size_t charge=0;status=reserve(p,sizeof(mapped),&charge);if(status!=ASTER_OK)return status;
    status=submitted(p,p->ops->vector(p->renderer,source,width,height,mapped.source,mapped.matrix,opacity(p),drawing_clip(p)),charge);
    /* A vector image can contain a bounded but large DOM. Flush its completed
     * command transaction now, keeping batch retention independent of its size. */
    return status==ASTER_OK?canvas_paint_flush(p):status;
}
AsterStatus canvas_paint_clear_rect(CanvasPaint *p,double x,double y,double w,double h)
{
    AsterStatus status=available(p);if(status!=ASTER_OK)return status;
    if(!isfinite(x)||!isfinite(y)||!isfinite(w)||!isfinite(h)||!isfinite(x+w)||!isfinite(y+h))return ASTER_INVALID;
    CanvasMatrix m=p->state.transform;
    if(!w || !h || (p->clip && p->clip->empty) || m.a*m.d==m.b*m.c)return ASTER_OK;
    double px[4]={x,x+w,x+w,x},py[4]={y,y,y+h,y+h},left=INFINITY,top=INFINITY,right=-INFINITY,bottom=-INFINITY;
    for(unsigned i=0;i<4;++i){double a=m.a*px[i]+m.c*py[i]+m.e,b=m.b*px[i]+m.d*py[i]+m.f;
        if(!isfinite(a)||!isfinite(b)||fabs(a)>FLT_MAX||fabs(b)>FLT_MAX)return ASTER_LIMIT;
        px[i]=a;py[i]=b;left=fmin(left,a);right=fmax(right,a);top=fmin(top,b);bottom=fmax(bottom,b);}
    if(p->clip){left=fmax(left,p->clip->left);top=fmax(top,p->clip->top);right=fmin(right,p->clip->right);bottom=fmin(bottom,p->clip->bottom);}
    if(left>=right || top>=bottom || right<=0 || bottom<=0 || left>=p->surface.width || top>=p->surface.height)return ASTER_OK;
    status=canvas_paint_flush(p);if(status!=ASTER_OK || !p->surface.bitmap)return status;
    if((!p->clip || p->clip->rectangle) && ((m.b==0 && m.c==0)||(m.a==0 && m.d==0)) && left==floor(left) && top==floor(top) && right==floor(right) && bottom==floor(bottom)){
        left=fmax(0,left);top=fmax(0,top);right=fmin(p->surface.width,right);bottom=fmin(p->surface.height,bottom);
        return canvas_surface_clear(&p->surface,(int64_t)left,(int64_t)top,(uint32_t)(right-left),(uint32_t)(bottom-top));
    }
    uint32_t *target=NULL;status=canvas_surface_draw_pixels(&p->surface,&target);if(status!=ASTER_OK)return status;
    enum{TILE=32};uint32_t *mask=aster_allocate(p->surface.owner,TILE*TILE*4);if(!mask)return ASTER_NOMEM;
    uint32_t x0=(uint32_t)fmax(0,floor(left)),y0=(uint32_t)fmax(0,floor(top));
    uint32_t x1=(uint32_t)fmin(p->surface.width,ceil(right)),y1=(uint32_t)fmin(p->surface.height,ceil(bottom));
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color={255,255,255,255}}};
    for(uint32_t ty=y0;status==ASTER_OK && ty<y1;ty+=TILE)for(uint32_t tx=x0;status==ASTER_OK && tx<x1;tx+=TILE){
        uint32_t tw=x1-tx<TILE?x1-tx:TILE,th=y1-ty<TILE?y1-ty:TILE;memset(mask,0,(size_t)tw*th*4);
        AsterPathCommand commands[5]={0};
        for(unsigned i=0;i<4;++i)commands[i]=(AsterPathCommand){i?ASTER_LINE:ASTER_MOVE,{(float)(px[i]-tx),(float)(py[i]-ty)}};
        commands[4].op=ASTER_CLOSE;
        status=p->ops->path(p->renderer,commands,5,&style,ASTER_TRANSFORM_IDENTITY,255,(CanvasClipView){p->clip,tx,ty});
        if(status==ASTER_OK)status=p->ops->render(p->renderer,mask,tw,th);
        p->ops->reset(p->renderer);
        if(status==ASTER_OK){
            CanvasCompositeTile tile={
                .src={mask,tw,th,tw},
                .dst={target+(size_t)ty*p->surface.width+tx,tw,th,p->surface.width},
                .clip={0,0,tw,th},.op=CANVAS_DESTINATION_OUT,.opaque=p->surface.opaque
            };
            status=p->ops->composite?p->ops->composite(p->renderer,&tile):ASTER_UNSUPPORTED;
        }
    }
    aster_free(p->surface.owner,mask);if(status!=ASTER_OK)return lose(p,status);
    canvas_surface_did_draw(&p->surface);return ASTER_OK;
}
AsterStatus canvas_paint_snapshot(CanvasPaint *p,AsterBitmap **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    AsterStatus status=canvas_paint_flush(p);
    return status==ASTER_OK?canvas_surface_snapshot(&p->surface,out):status;
}
AsterStatus canvas_paint_read_rgba(CanvasPaint *p,int64_t x,int64_t y,uint32_t w,uint32_t h,
                                  uint8_t *out,size_t stride,size_t length)
{
    AsterStatus status=canvas_paint_flush(p);
    return status==ASTER_OK?canvas_surface_read_rgba(&p->surface,x,y,w,h,out,stride,length):status;
}
AsterStatus canvas_paint_put_rgba(CanvasPaint *p,int64_t x,int64_t y,uint32_t w,uint32_t h,
                                 const uint8_t *in,size_t stride,size_t length)
{
    AsterStatus status=canvas_paint_flush(p);
    return status==ASTER_OK?canvas_surface_put_rgba(&p->surface,x,y,w,h,in,stride,length):status;
}
