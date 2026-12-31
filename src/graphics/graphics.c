/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "internal.h"
#include "../canvas/renderer.h"
#include <math.h>
#include <float.h>
extern const CanvasRendererOps aster_canvas_renderer;

#if ASTER_BACKEND_ROMAN
extern const AsterGraphicsBackend aster_roman_backend;
#endif
bool aster_backend_compiled(AsterBackend b)
{
    switch (b) {
#if ASTER_BACKEND_ROMAN
    case ASTER_ROMAN: return true;
#endif
#if ASTER_BACKEND_CAIRO
    case ASTER_CAIRO: return true;
#endif
#if ASTER_BACKEND_THORVG
    case ASTER_THORVG: return true;
#endif
#if ASTER_BACKEND_GPU
    case ASTER_GPU: return true;
#endif
    default: return false;
    }
}
static const AsterGraphicsBackend *backend_ops(AsterBackend b)
{
    switch (b) {
#if ASTER_BACKEND_ROMAN
    case ASTER_ROMAN: return &aster_roman_backend;
#endif
#if ASTER_BACKEND_CAIRO
    case ASTER_CAIRO: return &aster_cairo_backend;
#endif
#if ASTER_BACKEND_THORVG
    case ASTER_THORVG: return &aster_thorvg_backend;
#endif
#if ASTER_BACKEND_GPU
    case ASTER_GPU: return &aster_gpu_backend;
#endif
    default: return NULL;
    }
}
#if !ASTER_BACKEND_GPU
bool aster_gpu_backend_compiled(AsterGpuBackendKind kind)
{
    (void)kind;
    return false;
}
AsterStatus aster_gpu_device_create(AsterGpuBackendKind kind,
                                    const AsterGpuConfig *config,
                                    AsterGpuDevice *out_device)
{
    (void)kind;
    (void)config;
    if (out_device) memset(out_device, 0, sizeof(*out_device));
    return ASTER_UNSUPPORTED;
}
void aster_gpu_device_destroy(AsterGpuDevice *device)
{
    if (device) memset(device, 0, sizeof(*device));
}
AsterStatus aster_graphics_set_gpu_device(AsterGraphics *graphics,
                                          const AsterGpuDevice *device,
                                          bool take_ownership)
{
    (void)graphics;
    (void)device;
    (void)take_ownership;
    return ASTER_UNSUPPORTED;
}
AsterStatus aster_graphics_set_gpu_surface(AsterGraphics *graphics,
                                           void *native_surface,
                                           uint32_t width, uint32_t height)
{
    (void)graphics; (void)native_surface; (void)width; (void)height;
    return ASTER_UNSUPPORTED;
}
AsterStatus aster_graphics_gpu_present(AsterGraphics *graphics)
{
    (void)graphics;
    return ASTER_UNSUPPORTED;
}
bool aster_gpu_filter_scene(AsterGraphics *dst_gfx, AsterGraphics *source,
                            const AsterFilterOp *ops, size_t count,
                            double box_x, double box_y, double scale, AsterImage *output)
{
    (void)dst_gfx; (void)source; (void)ops; (void)count;
    (void)box_x; (void)box_y; (void)scale; (void)output;
    return false;
}
AsterStatus aster_gpu_atlas_upload_glyph(AsterGraphics *g, uint64_t key, uint32_t w, uint32_t h,
                                         const uint8_t *alpha, int32_t stride,
                                         float *u0, float *v0, float *u1, float *v1, uint32_t *out_gen)
{
    (void)g; (void)key; (void)w; (void)h; (void)alpha; (void)stride;
    (void)u0; (void)v0; (void)u1; (void)v1; (void)out_gen;
    return ASTER_UNSUPPORTED;
}
AsterStatus aster_gpu_video_create(AsterGraphics *g, uint32_t w, uint32_t h,
                                   AsterGpuVideoFormat fmt, bool full_range,
                                   AsterGpuVideoSurface **out_video)
{
    (void)g; (void)w; (void)h; (void)fmt; (void)full_range;
    if (out_video) *out_video = NULL;
    return ASTER_UNSUPPORTED;
}
AsterStatus aster_gpu_video_update_yuv420(AsterGpuVideoSurface *v,
                                          const uint8_t *y, uint32_t ys,
                                          const uint8_t *u, uint32_t us,
                                          const uint8_t *vp, uint32_t vs)
{ (void)v; (void)y; (void)ys; (void)u; (void)us; (void)vp; (void)vs; return ASTER_UNSUPPORTED; }
AsterStatus aster_gpu_video_update_nv12(AsterGpuVideoSurface *v,
                                        const uint8_t *y, uint32_t ys,
                                        const uint8_t *uv, uint32_t uvs)
{ (void)v; (void)y; (void)ys; (void)uv; (void)uvs; return ASTER_UNSUPPORTED; }
AsterStatus aster_gpu_video_import_external(AsterGpuVideoSurface *v,
                                            const AsterGpuExternalTextureDesc *p0,
                                            const AsterGpuExternalTextureDesc *p1,
                                            const AsterGpuExternalTextureDesc *p2)
{ (void)v; (void)p0; (void)p1; (void)p2; return ASTER_UNSUPPORTED; }
void aster_gpu_video_destroy(AsterGpuVideoSurface *v) { (void)v; }
AsterStatus aster_gpu_ensure_attached(AsterGraphics *g) { (void)g; return ASTER_OK; }
AsterStatus aster_gpu_flush_present(AsterGraphicsDomain *d) { (void)d; return ASTER_OK; }
#endif
static AsterStatus new_node(AsterGraphics *g, AsterNodeKind kind, AsterDrawNode **out)
{
    if (!out) return ASTER_INVALID;
    *out = NULL;
    if (!g) return ASTER_INVALID;
    AsterDrawNode *n = aster_allocate(g->owner, sizeof(*n));
    if (!n) return ASTER_NOMEM;
    *n = (AsterDrawNode){.graphics = g, .kind = kind, .opacity = 255,
        .transform = ASTER_TRANSFORM_IDENTITY, .revision = 1, .next_all = g->nodes};
    g->nodes = n;
    *out = n;
    return ASTER_OK;
}
static void close_graphics(void *opaque)
{
    Aster *a=opaque;
    while(a->graphics){
        AsterGraphics *g=((AsterGraphicsDomain *)a->graphics)->contexts;
        while(g && g->owner!=a)g=g->domain_next;
        if(!g)break;
        aster_graphics_destroy(g);
    }
}
static AsterStatus create_context(AsterGraphicsDomain *domain,Aster *a,bool primary,AsterGraphics **out)
{
    AsterBackend b=domain->backend;
    const AsterGraphicsBackend *ops=backend_ops(b);
    AsterGraphics *g = aster_allocate(a, sizeof(*g));
    if (!g) return ASTER_NOMEM;
    *g = (AsterGraphics){.owner = a, .domain=domain, .backend = b, .ops = ops,
        .topology_changed = true, .target_changed = true};
    g->scope = (AsterVendorScope){.owner = domain->owner, .tag = domain};
    g->primary=primary;
    AsterStatus s = new_node(g, ASTER_NODE_GROUP, &g->root);
    if (s == ASTER_OK) s = ops->create(g);
    if (s != ASTER_OK) {
        aster_free(a, g->root);
        aster_free(a, g);
        return s;
    }
    g->domain_next=domain->contexts;domain->contexts=g;
    if(primary && a==domain->owner)domain->primary=g;
    a->graphics = domain;
    a->graphics_close = close_graphics;
    a->canvas_renderer = &aster_canvas_renderer;
    *out = g;
    return ASTER_OK;
}
AsterStatus aster_graphics_create(Aster *a, AsterBackend b, AsterGraphics **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!a)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    if(a->presentation_owner){
        AsterGraphicsDomain *shared=a->presentation_owner->graphics;
        if(!shared || shared->backend!=b)return ASTER_BUSY;
        for(AsterGraphics *g=shared->contexts;g;g=g->domain_next)
            if(g->owner==a && g->primary)return ASTER_BUSY;
        return create_context(shared,a,true,out);
    }
    AsterGraphicsDomain *domain=a->graphics;
    if(domain){
        if(domain->primary || domain->backend!=b)return ASTER_BUSY;
        return create_context(domain,a,true,out);
    }
    if(!backend_ops(b))return ASTER_UNSUPPORTED;
    domain=aster_allocate(a,sizeof(*domain));if(!domain)return ASTER_NOMEM;
    *domain=(AsterGraphicsDomain){.owner=a,.backend=b};
    AsterStatus status=create_context(domain,a,true,out);
    if(status!=ASTER_OK)aster_free(a,domain);
    return status;
}
AsterStatus aster_graphics_create_offscreen(AsterGraphics *source,AsterGraphics **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!source)return ASTER_INVALID;
    if(source->owner->closed)return ASTER_CLOSED;
    return create_context(source->domain,source->owner,false,out);
}
AsterStatus aster_graphics_canvas_context(Aster *owner,AsterGraphics **out)
{
    return owner->graphics?create_context(owner->graphics,owner,false,out):ASTER_UNSUPPORTED;
}
static void clear_graph(AsterGraphics *g, bool keep_root)
{
    AsterDrawNode *n = g->nodes;
    while (n) {
        AsterDrawNode *next = n->next_all;
        aster_free(g->owner, n->kind==ASTER_NODE_RASTER?(void *)n->raster:
                             n->kind==ASTER_NODE_BACKDROP?(void *)n->backdrop:
                             n->kind==ASTER_NODE_SHADOW?(void *)n->shadow:
                             n->kind==ASTER_NODE_GLYPHS?(void *)n->glyphs:
                             n->kind==ASTER_NODE_VIDEO?(void *)n->video:(void *)n->stops);
        aster_free(g->owner, n->persp);
        if (!keep_root || n != g->root) aster_free(g->owner, n);
        else { n->stops=NULL; n->persp=NULL; }
        n = next;
    }
    while (g->clips) {
        AsterClip *clip=g->clips;g->clips=clip->next;
        aster_free(g->owner,clip->children);aster_free(g->owner,clip);
    }
    while (g->paths) {
        AsterPath *p = g->paths;
        g->paths = p->next;
        aster_free(g->owner, p->commands);
        aster_free(g->owner, p);
    }
    AsterImage **ilink = &g->images;
    while (*ilink) {
        AsterImage *i = *ilink;
        if (keep_root && i->persistent) {
            i->users = 0; /* All draw nodes have just been released. */
            ilink = &i->next;
            continue;
        }
        i->users = 0; /* All draw nodes have just been released. */
        (void)aster_image_destroy(i);
    }
    if (keep_root) {
        *g->root = (AsterDrawNode){.graphics = g, .kind = ASTER_NODE_GROUP,
            .transform = ASTER_TRANSFORM_IDENTITY, .opacity = 255, .revision = 1};
        g->nodes = g->root;
    } else g->root = g->nodes = NULL;
    g->topology_changed = true;
}
void aster_graphics_reset(AsterGraphics *g)
{
    if (!g) return;
    g->ops->reset(g);
    clear_graph(g, true);
}
void aster_graphics_reset_surface(AsterGraphics *g)
{
    if (!g) return;
#if ASTER_BACKEND_CAIRO
    if (g->backend == ASTER_CAIRO) {
        aster_cairo_reset_surface(g);
        return;
    }
#endif
    g->ops->reset(g);
}
void aster_graphics_clear_scene(AsterGraphics *g)
{
    if (!g) return;
    aster_graphics_reset_surface(g);
    clear_graph(g, true);
}
void aster_graphics_destroy(AsterGraphics *g)
{
    if (!g) return;
    Aster *a = g->owner;
    g->ops->destroy(g);
    clear_graph(g, false);
    AsterGraphicsDomain *domain=g->domain;
    AsterGraphics **p=&domain->contexts;while(*p!=g)p=&(*p)->domain_next;
    *p=g->domain_next;
    if(domain->primary==g)domain->primary=NULL;
    aster_free(a, g);
    AsterGraphics *remaining=domain->contexts;
    while(remaining && remaining->owner!=a)remaining=remaining->domain_next;
    if(!remaining && (!domain->contexts || a!=domain->owner)){a->graphics=NULL;a->graphics_close=NULL;}
    if(!domain->contexts){
#if ASTER_BACKEND_GPU
        aster_gpu_detach_domain(domain);
#endif
        aster_acc2d_detach_domain(domain);
        aster_pixels_close(domain);
        aster_free(domain->owner,domain);
    }
}
AsterDrawNode *aster_graphics_root(AsterGraphics *g) { return g ? g->root : NULL; }
AsterStatus aster_graphics_target(AsterGraphics *g, AsterDrawTarget t)
{
    bool gpu_direct = (g && g->backend == ASTER_GPU && !t.pixels && g->domain && g->domain->gpu_surface);
    if (!g || (!t.pixels && !gpu_direct) || !t.width || !t.height ||
        (!gpu_direct && (t.stride_pixels < t.width || t.stride_pixels > INT32_MAX / 4 ||
                         (uintptr_t)t.pixels % _Alignof(uint32_t) ||
                         (uint64_t)t.stride_pixels * t.height > SIZE_MAX / sizeof(uint32_t))) ||
        t.width > INT32_MAX / 4 || t.height > INT32_MAX) return ASTER_INVALID;
    if (g->owner->closed) return ASTER_CLOSED;
#if ASTER_BACKEND_GPU
    if (g->backend == ASTER_GPU) {
        (void)aster_gpu_ensure_attached(g);
    }
#endif
    if(g->target.pixels==t.pixels && g->target.width==t.width && g->target.height==t.height && g->target.stride_pixels==t.stride_pixels)return ASTER_OK;
    g->target = t;
    g->target_changed = true;
    return ASTER_OK;
}
static AsterStatus render(AsterGraphics *g,AsterColor clear,bool clear_target)
{
    bool gpu_direct = (g && g->backend == ASTER_GPU && !g->target.pixels && g->domain && g->domain->gpu_surface && g->target.width && g->target.height);
    if (!g || (!g->target.pixels && !gpu_direct)) return ASTER_INVALID;
    if (g->owner->closed) return ASTER_CLOSED;
    if(g->rendering)return ASTER_BUSY;
    if(g->domain->render_depth>=4)return ASTER_LIMIT;
    if(g->domain->render_depth && g->domain->render_error!=ASTER_OK)return g->domain->render_error;
    /* Bound vendor dash expansion before entering uninterruptible raster code.
     * Cubic control polygons bound arc length from above. Recheck mutable paths
     * here; style validation alone cannot cover a later aster_path_set(). */
    double work=0;
    for(AsterDrawNode *n=g->nodes;n;n=n->next_all){
        if(n->kind!=ASTER_NODE_PATH || !n->style.dash || n->style.stroke.kind==ASTER_BRUSH_NONE || !n->style.stroke_width)continue;
        AsterDrawNode *ancestor=n;while(ancestor && ancestor!=g->root)ancestor=ancestor->parent;
        if(!ancestor)continue; /* Detached retained resources are not submitted. */
        const AsterStrokeDash *d=n->style.dash;double period=0,length=0,x=0,y=0,sx=0,sy=0;size_t starts=0;
        for(size_t i=0;i<d->count;++i)period+=d->lengths[i];if(d->count&1)period*=2;
        for(size_t i=0;i<n->path->count;++i){const AsterPathCommand *c=n->path->commands+i;
            if(c->op==ASTER_MOVE){x=sx=c->p[0];y=sy=c->p[1];++starts;}
            else if(c->op==ASTER_CLOSE){length+=hypot(sx-x,sy-y);x=sx;y=sy;}
            else for(size_t j=0;j<(c->op==ASTER_CUBIC?6u:2u);j+=2){length+=hypot(c->p[j]-x,c->p[j+1]-y);x=c->p[j];y=c->p[j+1];}
        }
        work+=(ceil(length/period)+starts)*d->count*(1+(d->count&1))+3*n->path->count;
        if(work>262144)return ASTER_LIMIT;
    }
    g->scope.failed = false;
    if(!g->domain->render_depth)g->domain->render_error=ASTER_OK;
    ++g->domain->render_depth;g->rendering=true;
    AsterVendorScope *previous = aster_vendor_enter(&g->scope);
    AsterStatus s = g->ops->render(g, clear, clear_target);
    aster_vendor_leave(previous);
    if (g->scope.failed) s = ASTER_NOMEM;
    g->rendering=false;--g->domain->render_depth;
    if(s!=ASTER_OK && g->domain->render_error==ASTER_OK)g->domain->render_error=s;
    if(g->domain->render_error!=ASTER_OK)s=g->domain->render_error;
    if (s == ASTER_OK) g->topology_changed = g->target_changed = false;
    return s;
}
AsterStatus aster_graphics_render(AsterGraphics *g,AsterColor clear)
{return render(g,clear,true);}
AsterStatus aster_graphics_render_region(AsterGraphics *g,AsterColor clear,AsterPixelRect rect)
{
    if (!g || !rect.width || !rect.height || rect.x>=g->target.width || rect.y>=g->target.height ||
        rect.width>g->target.width-rect.x || rect.height>g->target.height-rect.y) return ASTER_INVALID;
    if (g->rendering) return ASTER_BUSY;
    g->region=rect;
    AsterStatus status=render(g,clear,true);
    g->region=(AsterPixelRect){0};
    return status;
}
AsterStatus aster_graphics_render_over(AsterGraphics *g)
{return render(g,(AsterColor){0},false);}
AsterStatus aster_draw_group(AsterGraphics *g, AsterDrawNode **out)
{ return new_node(g, ASTER_NODE_GROUP, out); }
static bool brush_valid(const AsterBrush *b)
{
    if ((unsigned)b->kind > ASTER_BRUSH_RADIAL) return false;
    if (b->kind < ASTER_BRUSH_LINEAR) return true;
    if (!isfinite(b->x1) || !isfinite(b->y1) || !isfinite(b->x2) || !isfinite(b->y2) ||
        !isfinite(b->radius) || (b->kind == ASTER_BRUSH_RADIAL && b->radius < 0) ||
        b->stop_count < 2 || b->stop_count > UINT32_MAX || !b->stops) return false;
    const AsterGradientOptions *o=b->gradient;
    if(o){
        if((unsigned)o->spread>ASTER_SPREAD_REPEAT)return false;
        if(o->has_transform){AsterTransform m=o->transform;
            if(!isfinite(m.a)||!isfinite(m.b)||!isfinite(m.c)||!isfinite(m.d)||!isfinite(m.e)||!isfinite(m.f))return false;}
        if(o->has_focal && (!isfinite(o->focal_x)||!isfinite(o->focal_y)||!isfinite(o->focal_radius)||o->focal_radius<0))return false;
    }
    float last = 0;
    for (size_t i = 0; i < b->stop_count; ++i) {
        float offset = b->stops[i].offset;
        if (!isfinite(offset) || offset < last || offset > 1) return false;
        last = offset;
    }
    return true;
}
/* Update retained ink without replacing path, dash storage or fill rule. */
AsterStatus aster_graphics_recolor(AsterDrawNode *node,bool stroke,AsterColor color)
{
    if(!node || node->kind!=ASTER_NODE_PATH)return ASTER_INVALID;
    AsterBrush *brush=stroke?&node->style.stroke:&node->style.fill;
    if(brush->kind!=ASTER_BRUSH_SOLID)return ASTER_INVALID;
    brush->color=color;
    ++node->revision;
    return ASTER_OK;
}
AsterStatus aster_draw_style(AsterDrawNode *n, const AsterPathStyle *s)
{
    if (!n || n->kind != ASTER_NODE_PATH || !s || !brush_valid(&s->fill) ||
        !brush_valid(&s->stroke) || !isfinite(s->stroke_width) || s->stroke_width < 0 ||
        !isfinite(s->miter_limit) || s->miter_limit < 0 || (unsigned)s->cap > ASTER_CAP_SQUARE ||
        (unsigned)s->join > ASTER_JOIN_BEVEL || (unsigned)s->rule > ASTER_FILL_EVENODD) return ASTER_INVALID;
    double period=0;
    if(s->dash){
        if(!isfinite(s->dash->offset) || (s->dash->count && !s->dash->lengths))return ASTER_INVALID;
        if(s->dash->count>4096)return ASTER_LIMIT;
        for(size_t i=0;i<s->dash->count;++i){double length=s->dash->lengths[i];
            if(!isfinite(length)||length<0)return ASTER_INVALID;
            /* The pinned software engines cannot represent smaller intervals
             * consistently. Keep the canonical JS list, fail the draw explicitly. */
            if(length>0 && length<.001)return ASTER_LIMIT;period+=length;}
        if(s->dash->count&1)period*=2;
        if(!isfinite(period)||period>FLT_MAX/2)return ASTER_LIMIT;
    }
    size_t nd=period>0?s->dash->count:0;
    size_t nf = s->fill.kind >= ASTER_BRUSH_LINEAR ? s->fill.stop_count : 0;
    size_t ns = s->stroke.kind >= ASTER_BRUSH_LINEAR ? s->stroke.stop_count : 0;
    if (nf > SIZE_MAX / sizeof(AsterColorStop) || ns > SIZE_MAX / sizeof(AsterColorStop) - nf) return ASTER_LIMIT;
    size_t bytes=(nf+ns)*sizeof(AsterColorStop),options=(nf && s->fill.gradient?1u:0u)+(ns && s->stroke.gradient?1u:0u);
    if(options>(SIZE_MAX-bytes)/sizeof(AsterGradientOptions))return ASTER_LIMIT;
    _Static_assert(sizeof(AsterColorStop)%_Alignof(AsterGradientOptions)==0,"gradient options follow aligned stops");
    size_t storage=bytes+options*sizeof(AsterGradientOptions),dash_offset=0;
    if(nd){size_t align=_Alignof(AsterStrokeDash),padding=(align-storage%align)%align;
        if(storage>SIZE_MAX-padding-sizeof(AsterStrokeDash)-nd*sizeof(double))return ASTER_LIMIT;
        dash_offset=storage+padding;storage=dash_offset+sizeof(AsterStrokeDash)+nd*sizeof(double);}
    AsterColorStop *stops = storage ? aster_allocate(n->graphics->owner,storage) : NULL;
    if (storage && !stops) return ASTER_NOMEM;
    if (nf) memcpy(stops, s->fill.stops, nf * sizeof(*stops));
    if (ns) memcpy(stops + nf, s->stroke.stops, ns * sizeof(*stops));
    AsterPathStyle copy = *s;
    copy.fill.stops = nf ? stops : NULL;
    copy.stroke.stops = ns ? stops + nf : NULL;
    copy.fill.stop_count = nf;
    copy.stroke.stop_count = ns;
    AsterGradientOptions *option=stops?(AsterGradientOptions *)((unsigned char *)stops+bytes):NULL;
    copy.fill.gradient=NULL;copy.stroke.gradient=NULL;
    if(nf && s->fill.gradient){*option=*s->fill.gradient;copy.fill.gradient=option++;}
    if(ns && s->stroke.gradient){*option=*s->stroke.gradient;copy.stroke.gradient=option;}
    copy.dash=NULL;
    if(nd){AsterStrokeDash *dash=(AsterStrokeDash *)((unsigned char *)stops+dash_offset);
        double *lengths=(double *)(dash+1);memcpy(lengths,s->dash->lengths,nd*sizeof(double));
        double phase=fmod(s->dash->offset,period);if(phase<0)phase+=period;
        *dash=(AsterStrokeDash){lengths,nd,phase};copy.dash=dash;}
    aster_free(n->graphics->owner, n->stops);
    n->stops = stops;
    n->style = copy;
    n->revision++;
    aster_draw_invalidate_bounds(n);
    return ASTER_OK;
}
AsterStatus aster_draw_path(AsterGraphics *g, AsterPath *p, const AsterPathStyle *s, AsterDrawNode **out)
{
    if (!g || !p || p->graphics != g || !out) return ASTER_INVALID;
    AsterStatus status = new_node(g, ASTER_NODE_PATH, out);
    if (status != ASTER_OK) return status;
    (*out)->path = p;
    p->users++;
    status = aster_draw_style(*out, s);
    if (status != ASTER_OK) { aster_draw_destroy(*out); *out = NULL; }
    return status;
}
AsterStatus aster_draw_image(AsterGraphics *g, AsterImage *i, AsterDrawNode **out)
{
    if (!g || !i || i->graphics != g || !out) return ASTER_INVALID;
    AsterStatus s = new_node(g, ASTER_NODE_IMAGE, out);
    if (s == ASTER_OK) { (*out)->image = i; i->users++; }
    return s;
}
void aster_draw_replace_image(AsterDrawNode *n, AsterImage *i)
{
    if (!n || n->kind != ASTER_NODE_IMAGE || !i || i->graphics != n->graphics || n->image == i) return;
    if (n->image && n->image->users) --n->image->users;
    n->image = i;
    ++i->users;
    n->cached_image_revision = 0;
    ++n->revision;
    aster_draw_invalidate_bounds(n);
}
AsterStatus aster_draw_raster(AsterGraphics *g,AsterPath *p,AsterFillRule rule,const AsterRasterSource *source,AsterDrawNode **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!g || !p || p->graphics!=g || (unsigned)rule>ASTER_FILL_EVENODD || !source || !source->sample)return ASTER_INVALID;
    AsterRasterSource *copy=aster_allocate(g->owner,sizeof(*copy));if(!copy)return ASTER_NOMEM;
    *copy=*source;AsterStatus status=new_node(g,ASTER_NODE_RASTER,out);
    if(status!=ASTER_OK){aster_free(g->owner,copy);return status;}
    (*out)->raster=copy;(*out)->path=p;(*out)->style.rule=rule;++p->users;return ASTER_OK;
}
AsterStatus aster_draw_raster_update(AsterDrawNode *n,const AsterRasterSource *source)
{
    if(!n || n->kind!=ASTER_NODE_RASTER || !source || !source->sample)return ASTER_INVALID;
    *n->raster=*source;++n->revision;return ASTER_OK;
}
AsterStatus aster_draw_image_sampling(AsterDrawNode *n,AsterImageSampling value)
{
    if(!n || n->kind!=ASTER_NODE_IMAGE || (unsigned)value>ASTER_IMAGE_NEAREST)return ASTER_INVALID;
    if(n->image_sampling!=(uint8_t)value){n->image_sampling=(uint8_t)value;++n->revision;}
    return ASTER_OK;
}
AsterStatus aster_draw_backdrop(AsterGraphics *g,AsterRect bounds,AsterPath *clip_path,
                                const AsterFilterOp *ops,size_t op_count,double filter_scale,
                                uint32_t halo_px,AsterDrawNode **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!g || !ops || !op_count || (clip_path && clip_path->graphics!=g))return ASTER_INVALID;
    size_t sz=sizeof(AsterBackdropPayload)+(op_count>1?(op_count-1)*sizeof(AsterFilterOp):0);
    AsterBackdropPayload *bp=aster_allocate(g->owner,sz);
    if(!bp)return ASTER_NOMEM;
    bp->use_parent_surface=false;bp->bounds=bounds;bp->filter_scale=filter_scale;bp->halo_px=halo_px;bp->op_count=op_count;
    memcpy(bp->ops,ops,op_count*sizeof(AsterFilterOp));
    AsterStatus status=new_node(g,ASTER_NODE_BACKDROP,out);
    if(status!=ASTER_OK){aster_free(g->owner,bp);return status;}
    (*out)->backdrop=bp;
    if(clip_path){(*out)->clip=clip_path;(*out)->clip_rule=ASTER_FILL_NONZERO;++clip_path->users;}
    return ASTER_OK;
}
AsterStatus aster_draw_rrect_shadow(AsterGraphics *g,float x,float y,float w,float h,
                                    const float radii[4],float sigma,AsterColor color,
                                    bool cutout,AsterDrawNode **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!g || w<=0.0f || h<=0.0f || sigma<0.0f)return ASTER_INVALID;
    AsterShadowPayload *sp=aster_allocate(g->owner,sizeof(*sp));
    if(!sp)return ASTER_NOMEM;
    *sp=(AsterShadowPayload){.x=x,.y=y,.w=w,.h=h,.sigma=sigma,.color=color,.cutout=cutout};
    if(radii)memcpy(sp->radii,radii,sizeof(sp->radii));
    AsterStatus status=new_node(g,ASTER_NODE_SHADOW,out);
    if(status!=ASTER_OK){aster_free(g->owner,sp);return status;}
    (*out)->shadow=sp;
    return ASTER_OK;
}
AsterStatus aster_draw_glyph_run(AsterGraphics *g,const AsterGlyphInstance *items,size_t count,
                                 AsterRect bounds,uint32_t atlas_gen,AsterDrawNode **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!g || !items || !count || count>65535u)return ASTER_INVALID;
    size_t sz=sizeof(AsterGlyphRunPayload)+(count>1u?(count-1u)*sizeof(AsterGlyphInstance):0u);
    AsterGlyphRunPayload *gp=aster_allocate(g->owner,sz);
    if(!gp)return ASTER_NOMEM;
    gp->bounds=bounds;gp->atlas_gen=atlas_gen;gp->count=(uint32_t)count;
    memcpy(gp->items,items,count*sizeof(AsterGlyphInstance));
    AsterStatus status=new_node(g,ASTER_NODE_GLYPHS,out);
    if(status!=ASTER_OK){aster_free(g->owner,gp);return status;}
    (*out)->glyphs=gp;
    return ASTER_OK;
}
AsterStatus aster_draw_video(AsterGraphics *g,AsterGpuVideoSurface *video,
                             AsterRect dst_rect,const float radii[4],AsterDrawNode **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!g || !video || dst_rect.width<=0.0 || dst_rect.height<=0.0)return ASTER_INVALID;
    AsterVideoPayload *vp=aster_allocate(g->owner,sizeof(*vp));
    if(!vp)return ASTER_NOMEM;
    memset(vp,0,sizeof(*vp));
    vp->surface=video;vp->dst_rect=dst_rect;
    if(radii)memcpy(vp->radii,radii,sizeof(vp->radii));
    AsterStatus status=new_node(g,ASTER_NODE_VIDEO,out);
    if(status!=ASTER_OK){aster_free(g->owner,vp);return status;}
    (*out)->video=vp;
    return ASTER_OK;
}
AsterStatus aster_draw_blend_mode(AsterDrawNode *n,AsterBlendMode mode)
{
    if(!n || (unsigned)mode>ASTER_BLEND_LUMINOSITY)return ASTER_INVALID;
    if(mode>ASTER_BLEND_DEST_OUT && n->graphics->backend!=ASTER_ROMAN &&
       n->graphics->backend!=ASTER_CAIRO)return ASTER_UNSUPPORTED;
    if(n->blend_mode!=(uint8_t)mode){n->blend_mode=(uint8_t)mode;++n->revision;}
    return ASTER_OK;
}
AsterStatus aster_draw_perspective(AsterDrawNode *n,const double h[9],AsterRect bounds)
{
    if(!n || !h)return ASTER_INVALID;
    if(!n->persp){
        n->persp=aster_allocate(n->graphics->owner,sizeof(*n->persp));
        if(!n->persp)return ASTER_NOMEM;
    }
    memcpy(n->persp->h,h,sizeof(n->persp->h));
    n->persp->bounds=bounds;
    ++n->revision;
    aster_draw_invalidate_bounds(n);
    return ASTER_OK;
}
static void detach(AsterDrawNode *n)
{
    if (!n->parent) return;
    AsterDrawNode *parent = n->parent;
    if (n->prev) n->prev->next = n->next; else parent->first = n->next;
    if (n->next) n->next->prev = n->prev; else parent->last = n->prev;
    n->parent = n->next = n->prev = NULL;
    aster_draw_invalidate_bounds(parent);
}
AsterStatus aster_draw_append(AsterDrawNode *parent, AsterDrawNode *child)
{
    if (!parent || !child || parent->kind != ASTER_NODE_GROUP || parent->graphics != child->graphics ||
        child == child->graphics->root) return ASTER_INVALID;
    unsigned parent_depth=0;
    for (AsterDrawNode *p=parent;p;p=p->parent) {
        if (p==child) return ASTER_INVALID;
        if (++parent_depth>256) return ASTER_LIMIT;
    }
    /* Check the entire moved subtree before changing either parent. */
    AsterDrawNode *cursor=child; unsigned depth=parent_depth;
    for (;;) {
        if (depth>256) return ASTER_LIMIT;
        if (cursor->first) { cursor=cursor->first; ++depth; continue; }
        while (cursor!=child && !cursor->next) { cursor=cursor->parent; --depth; }
        if (cursor==child) break;
        cursor=cursor->next;
    }
    detach(child);
    child->parent = parent;
    child->prev = parent->last;
    if (parent->last) parent->last->next = child; else parent->first = child;
    parent->last = child;
    aster_draw_invalidate_bounds(parent);
    parent->graphics->topology_changed = true;
    return ASTER_OK;
}
void aster_draw_move_after(AsterDrawNode *parent, AsterDrawNode *child, AsterDrawNode *after)
{
    if (!parent || !child || child->parent != parent || child == after) return;
    if (after && after->parent != parent) return;
    if ((after && after->next == child) || (!after && parent->first == child)) return;
    if (child->prev) child->prev->next = child->next; else parent->first = child->next;
    if (child->next) child->next->prev = child->prev; else parent->last = child->prev;
    if (after) {
        child->prev = after;
        child->next = after->next;
        if (after->next) after->next->prev = child; else parent->last = child;
        after->next = child;
    } else {
        child->prev = NULL;
        child->next = parent->first;
        if (parent->first) parent->first->prev = child; else parent->last = child;
        parent->first = child;
    }
    parent->graphics->topology_changed = true;
}
/* Both branches have ordinary scene ownership and share local coordinates.
 * Only the content is painted into the parent. Keeping coverage in the tree
 * also keeps vector paths, animated transforms and images alive. */
AsterStatus aster_draw_mask_group(AsterGraphics *g,AsterDrawNode *parent,AsterDrawNode **coverage,AsterDrawNode **content)
{
    AsterDrawNode *wrapper=NULL;
    AsterStatus status=aster_draw_group(g,&wrapper);
    if(status==ASTER_OK)status=aster_draw_group(g,coverage);
    if(status==ASTER_OK)status=aster_draw_group(g,content);
    if(status==ASTER_OK)status=aster_draw_append(wrapper,*coverage);
    if(status==ASTER_OK)status=aster_draw_append(wrapper,*content);
    if(status==ASTER_OK){(*coverage)->mask_source=true;status=aster_draw_append(parent,wrapper);}
    return status;
}
static void destroy_node(AsterDrawNode *n)
{
    while (n->first) destroy_node(n->first);
    detach(n);
    AsterGraphics *g = n->graphics;
    AsterDrawNode **link = &g->nodes;
    while (*link != n) link = &(*link)->next_all;
    *link = n->next_all;
    if (n->path) n->path->users--;
    if (n->clip) n->clip->users--;
    if (n->clip_region) n->clip_region->users--;
    if (n->image) n->image->users--;
    aster_free(g->owner, n->kind==ASTER_NODE_RASTER?(void *)n->raster:
                         n->kind==ASTER_NODE_BACKDROP?(void *)n->backdrop:
                         n->kind==ASTER_NODE_SHADOW?(void *)n->shadow:
                         n->kind==ASTER_NODE_GLYPHS?(void *)n->glyphs:
                         n->kind==ASTER_NODE_VIDEO?(void *)n->video:(void *)n->stops);
    aster_free(g->owner, n->persp);
    aster_free(g->owner, n);
}
void aster_draw_destroy(AsterDrawNode *n)
{
    if (!n || n == n->graphics->root) return;
    AsterGraphics *g = n->graphics;
    g->ops->reset(g);
    destroy_node(n);
    g->topology_changed = true;
}
void aster_draw_destroy_detached(AsterDrawNode *n)
{
    if (!n || n == n->graphics->root) return;
    AsterGraphics *g = n->graphics;
    if (g->backend != ASTER_CAIRO && g->backend != ASTER_ROMAN) g->ops->reset(g);
    destroy_node(n);
    if (g->backend != ASTER_CAIRO && g->backend != ASTER_ROMAN) g->topology_changed = true;
}
static void destroy_subtree_resources(AsterDrawNode *n)
{
    while (n->first) destroy_subtree_resources(n->first);
    AsterPath *p = n->path, *c = n->clip;
    AsterClip *r = n->clip_region;
    AsterImage *img = n->image;
    if (p) p->users++;
    if (c) c->users++;
    destroy_node(n);
    if (r && !r->users) aster_clip_release_tree(r);
    if (p && !--p->users) (void)aster_path_destroy(p);
    if (c && !--c->users) (void)aster_path_destroy(c);
    if (img && !img->users && !img->persistent) (void)aster_image_destroy(img);
}
/* Replace a retained group's children in place without tearing down the rest
 * of the scene or flushing Cairo static font caches. */
void aster_draw_clear_children(AsterDrawNode *parent)
{
    if (!parent || parent->kind != ASTER_NODE_GROUP || !parent->first) return;
    AsterGraphics *g = parent->graphics;
    if (g->backend != ASTER_CAIRO && g->backend != ASTER_ROMAN) g->ops->reset(g);
    while (parent->first) destroy_subtree_resources(parent->first);
    ++parent->revision;
    aster_draw_invalidate_bounds(parent);
    g->topology_changed = true;
}
AsterStatus aster_draw_transform(AsterDrawNode *n, AsterTransform m)
{
    if (!n || !isfinite(m.a) || !isfinite(m.b) || !isfinite(m.c) || !isfinite(m.d) ||
        !isfinite(m.e) || !isfinite(m.f)) return ASTER_INVALID;
    AsterTransform old = n->transform;
    if (m.a == old.a && m.b == old.b && m.c == old.c && m.d == old.d &&
        m.e == old.e && m.f == old.f) return ASTER_OK;
    n->transform = m;
    n->revision++;
    aster_draw_invalidate_bounds(n->parent);
    return ASTER_OK;
}
AsterStatus aster_draw_opacity(AsterDrawNode *n, uint8_t opacity)
{
    if (!n) return ASTER_INVALID;
    if (n->opacity == opacity) return ASTER_OK;
    bool zero_changed = (n->opacity == 0) != (opacity == 0);
    n->opacity = opacity;
    n->revision++;
    if (zero_changed) aster_draw_invalidate_bounds(n);
    return ASTER_OK;
}
AsterStatus aster_draw_clip(AsterDrawNode *n, AsterPath *path, AsterFillRule rule)
{
    if (!n || (path && path->graphics != n->graphics) || (unsigned)rule > ASTER_FILL_EVENODD) return ASTER_INVALID;
    if (n->clip_region) n->clip_region->users--;
    n->clip_region=NULL;
    if (n->clip) n->clip->users--;
    n->clip = path;
    if (path) path->users++;
    n->clip_rule = rule;
    n->revision++;
    aster_draw_invalidate_bounds(n);
    return ASTER_OK;
}
