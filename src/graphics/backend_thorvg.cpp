/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "internal.h"
#include "../canvas/renderer.h"
#include "thorvg_alloc.hpp"
#include <thorvg_capi.h>
#include <atomic>

extern "C" {
void aster_tvg_forget_initializer();
void aster_tvg_forget_scheduler();
void aster_tvg_forget_loaders();
void aster_tvg_forget_pool();
void aster_tvg_forget_renderer();
void aster_tvg_set_parallel(void *, void *, uint32_t);
void aster_tvg_flush_tasks();
void aster_tvg_discard_tasks();
void aster_tvg_gradient_raster(void *,const AsterRasterSource *);
}
static std::atomic_flag occupied = ATOMIC_FLAG_INIT;
struct TvgState { Tvg_Canvas canvas; Tvg_Paint background; };
struct TvgError { Tvg_Result result; };
static void check(Tvg_Result result)
{ if (result != TVG_RESULT_SUCCESS) throw TvgError{result}; }
static void clear_handles(AsterGraphics *g)
{
    for (auto n = g->nodes; n; n = n->next_all) {
        n->backend_data = nullptr;
        n->cached_revision = n->cached_path_revision = n->cached_image_revision = n->cached_clip_revision = 0;
    }
    g->target_changed = g->topology_changed = true;
}
/* No thread, file loader or GPU is compiled. After allocation failure the
 * vendor graph may be incomplete: discard its whole domain, keeping Aster's
 * retained resources intact. Globals and allocations belong to the shared
 * domain, so invalidate every sibling's vendor handles before rebuilding. */
static void abandon(AsterGraphics *g)
{
    aster_tvg_forget_initializer();
    aster_tvg_forget_scheduler();
    aster_tvg_forget_loaders();
    aster_tvg_forget_pool();
    aster_tvg_forget_renderer();
    aster_free_tagged(g->domain->owner, g->domain);
    g->domain->initialized=false;
    for(auto context=g->domain->contexts;context;context=context->domain_next){
        *static_cast<TvgState *>(context->backend_data) = {};
        clear_handles(context);
    }
}
/* A nested generated source can fail while an outer scanline still borrows
 * vendor surfaces/RLEs. Keep the failed domain alive until that stack unwinds.
 * The outermost adapter then invalidates all sibling caches exactly once. */
static AsterStatus failed(AsterGraphics *g,AsterStatus status)
{
    if(g->domain->render_error==ASTER_OK)g->domain->render_error=status;
    if(g->domain->render_depth<=1)abandon(g);
    return status;
}
static void reset(AsterGraphics *g)
{
    auto s = static_cast<TvgState *>(g->backend_data);
    AsterVendorScope *previous = aster_vendor_enter(&g->scope);
    try {
        if (s->canvas) check(tvg_canvas_destroy(s->canvas));
        if (g->domain->initialized && aster_graphics_domain_last(g)) {
            check(tvg_engine_term());g->domain->initialized=false;
        }
        *s = {};
        clear_handles(g);
    } catch (const AsterTvgOutOfMemory&) { (void)failed(g,ASTER_NOMEM); }
      catch (const std::bad_alloc&) { (void)failed(g,ASTER_NOMEM); }
      catch (...) { (void)failed(g,ASTER_INVALID); }
    aster_vendor_leave(previous);
}
static AsterStatus create(AsterGraphics *g)
{
    bool first=!g->domain->contexts;
    if (first && occupied.test_and_set()) return ASTER_BUSY;
    auto s = static_cast<TvgState *>(aster_allocate(g->owner, sizeof(TvgState)));
    if (!s) { if(first)occupied.clear(); return ASTER_NOMEM; }
    *s = {};
    g->backend_data = s;
    return ASTER_OK;
}
static void destroy(AsterGraphics *g)
{
    reset(g);
    aster_free(g->owner, g->backend_data);
    g->backend_data = nullptr;
    if(aster_graphics_domain_last(g))occupied.clear();
}
static void path(Tvg_Paint paint, const AsterPath *p)
{
    check(tvg_shape_reset(paint));
    for (size_t i = 0; i < p->count; ++i) {
        const auto& c = p->commands[i];
        switch (c.op) {
        case ASTER_MOVE: check(tvg_shape_move_to(paint,c.p[0],c.p[1])); break;
        case ASTER_LINE: check(tvg_shape_line_to(paint,c.p[0],c.p[1])); break;
        case ASTER_CUBIC: check(tvg_shape_cubic_to(paint,c.p[0],c.p[1],c.p[2],c.p[3],c.p[4],c.p[5])); break;
        case ASTER_CLOSE: check(tvg_shape_close(paint)); break;
        }
    }
}
static void brush(Tvg_Paint p, const AsterBrush& b, bool stroke)
{
    if (b.kind >= ASTER_BRUSH_LINEAR && b.gradient && b.gradient->has_transform) {
        const auto m=b.gradient->transform;
        if (double(m.a)*m.d == double(m.b)*m.c) {
            check(stroke ? tvg_shape_set_stroke_color(p,0,0,0,0) : tvg_shape_set_fill_color(p,0,0,0,0));
            return;
        }
    }
    if (b.kind < ASTER_BRUSH_LINEAR) {
        AsterColor c = b.kind == ASTER_BRUSH_NONE ? AsterColor{} : b.color;
        check(stroke ? tvg_shape_set_stroke_color(p,c.r,c.g,c.b,c.a) : tvg_shape_set_fill_color(p,c.r,c.g,c.b,c.a));
        return;
    }
    Tvg_Gradient gradient = b.kind == ASTER_BRUSH_LINEAR ? tvg_linear_gradient_new() : tvg_radial_gradient_new();
    if (!gradient) throw AsterTvgOutOfMemory{};
    const auto o=b.gradient;
    if (b.kind == ASTER_BRUSH_LINEAR) check(tvg_linear_gradient_set(gradient,b.x1,b.y1,b.x2,b.y2));
    else check(tvg_radial_gradient_set(gradient,b.x1,b.y1,b.radius,o && o->has_focal?o->focal_x:b.x1,
        o && o->has_focal?o->focal_y:b.y1,o && o->has_focal?o->focal_radius:0));
    if(o){
        check(tvg_gradient_set_spread(gradient,static_cast<Tvg_Stroke_Fill>(o->spread)));
        if(o->has_transform){auto m=o->transform;Tvg_Matrix matrix={m.a,m.c,m.e,m.b,m.d,m.f,0,0,1};
            check(tvg_gradient_set_transform(gradient,&matrix));}
    }
    auto stops = static_cast<Tvg_Color_Stop *>(aster_tvg_alloc(b.stop_count * sizeof(Tvg_Color_Stop)));
    for (size_t i = 0; i < b.stop_count; ++i) {
        auto c = b.stops[i].color;
        stops[i] = {b.stops[i].offset,c.r,c.g,c.b,c.a};
    }
    check(tvg_gradient_set_color_stops(gradient, stops, static_cast<uint32_t>(b.stop_count)));
    aster_vendor_free(stops);
    check(stroke ? tvg_shape_set_stroke_gradient(p,gradient) : tvg_shape_set_gradient(p,gradient));
}
static void style(Tvg_Paint p, const AsterPathStyle& s)
{
    brush(p,s.fill,false);
    brush(p,s.stroke,true);
    check(tvg_shape_set_fill_rule(p,s.rule == ASTER_FILL_EVENODD ? TVG_FILL_RULE_EVEN_ODD : TVG_FILL_RULE_NON_ZERO));
    check(tvg_shape_set_stroke_width(p,s.stroke.kind == ASTER_BRUSH_NONE ? 0 : s.stroke_width));
    check(tvg_shape_set_stroke_miterlimit(p,s.miter_limit > 0 ? s.miter_limit : 4));
    check(tvg_shape_set_stroke_cap(p,static_cast<Tvg_Stroke_Cap>(s.cap)));
    check(tvg_shape_set_stroke_join(p,static_cast<Tvg_Stroke_Join>(s.join)));
    float *dashes=nullptr;
    if(s.dash){dashes=static_cast<float *>(aster_tvg_alloc(s.dash->count*sizeof(float)));
        for(size_t i=0;i<s.dash->count;++i)dashes[i]=static_cast<float>(s.dash->lengths[i]);}
    auto result=tvg_shape_set_stroke_dash(p,dashes,s.dash?static_cast<uint32_t>(s.dash->count):0,s.dash?static_cast<float>(s.dash->offset):0);
    aster_vendor_free(dashes);check(result);
}
static Tvg_Paint region(const AsterClip *clip)
{
    if(clip->kind==ASTER_CLIP_PATH_NODE){
        auto paint=tvg_shape_new();if(!paint)throw AsterTvgOutOfMemory{};path(paint,clip->path);
        check(tvg_shape_set_fill_color(paint,255,255,255,255));
        check(tvg_shape_set_fill_rule(paint,clip->rule==ASTER_FILL_EVENODD?TVG_FILL_RULE_EVEN_ODD:TVG_FILL_RULE_NON_ZERO));return paint;
    }
    auto paint=tvg_scene_new();if(!paint)throw AsterTvgOutOfMemory{};
    if(clip->kind==ASTER_CLIP_INTERSECTION_NODE && clip->count){
        check(tvg_scene_add(paint,region(clip->children[0])));
        for(size_t i=1;i<clip->count;++i){
            check(tvg_paint_set_mask_method(paint,region(clip->children[i]),TVG_MASK_METHOD_ALPHA));
            if(i+1<clip->count){auto parent=tvg_scene_new();if(!parent)throw AsterTvgOutOfMemory{};check(tvg_scene_add(parent,paint));paint=parent;}
        }
    }else for(size_t i=0;i<clip->count;++i)check(tvg_scene_add(paint,region(clip->children[i])));
    if(clip->kind==ASTER_CLIP_TRANSFORM_NODE){auto m=clip->transform;Tvg_Matrix matrix={m.a,m.c,m.e,m.b,m.d,m.f,0,0,1};check(tvg_paint_set_transform(paint,&matrix));}
    return paint;
}
static Tvg_Paint update_node(AsterDrawNode *n, unsigned depth)
{
    if (depth > 256) throw TvgError{TVG_RESULT_INVALID_ARGUMENT};
    Tvg_Paint p = static_cast<Tvg_Paint>(n->backend_data);
    bool fresh = !p;
    if (fresh) {
        p = (n->kind == ASTER_NODE_GROUP || n->kind == ASTER_NODE_BACKDROP) ? tvg_scene_new()
            : n->kind != ASTER_NODE_IMAGE ? tvg_shape_new() : tvg_picture_new();
        if (!p) throw AsterTvgOutOfMemory{};
        n->backend_data = p;
    }
    bool changed = fresh || n->revision != n->cached_revision;
    if ((n->kind == ASTER_NODE_PATH || n->kind == ASTER_NODE_RASTER) && (fresh || n->path->revision != n->cached_path_revision)) {
        path(p,n->path);
        n->cached_path_revision = n->path->revision;
        changed = true;
    }
    if (n->kind == ASTER_NODE_IMAGE && (fresh || n->image->revision != n->cached_image_revision)) {
        auto i = n->image;
        check(tvg_picture_load_raw(p,i->pixels,i->width,i->height,TVG_COLORSPACE_ARGB8888,false));
        n->cached_image_revision = i->revision;
    }
    if (changed) {
        if (n->kind == ASTER_NODE_PATH) style(p,n->style);
        if (n->kind == ASTER_NODE_RASTER) {
            auto gradient=tvg_linear_gradient_new();if(!gradient)throw AsterTvgOutOfMemory{};
            check(tvg_linear_gradient_set(gradient,0,0,1,0));
            /* Mark a potentially translucent fill for native group planning;
             * its colors are supplied by the sampler, never this placeholder. */
            Tvg_Color_Stop stops[]={{0,255,255,255,128},{1,255,255,255,128}};
            check(tvg_gradient_set_color_stops(gradient,stops,2));
            aster_tvg_gradient_raster(gradient,n->raster);
            check(tvg_shape_set_gradient(p,gradient));
            check(tvg_shape_set_fill_rule(p,n->style.rule==ASTER_FILL_EVENODD?TVG_FILL_RULE_EVEN_ODD:TVG_FILL_RULE_NON_ZERO));
        }
        if(n->kind==ASTER_NODE_IMAGE)check(tvg_picture_set_filter(p,n->image_sampling==ASTER_IMAGE_NEAREST?TVG_FILTER_METHOD_NEAREST:TVG_FILTER_METHOD_BILINEAR));
        auto m = n->transform;
        Tvg_Matrix matrix = {m.a,m.c,m.e,m.b,m.d,m.f,0,0,1};
        check(tvg_paint_set_transform(p,&matrix));
        check(tvg_paint_set_opacity(p,n->opacity));
    }
    if (changed || (n->clip && n->clip->revision != n->cached_clip_revision) || (n->clip_region && n->graphics->path_epoch!=n->cached_clip_revision)) {
        /* Replacing a clip/mask alone does not mark ThorVG's source Paint.
         * Reapply its matrix so update() cannot skip the new mask's prepare. */
        if(!changed){auto m=n->transform;Tvg_Matrix matrix={m.a,m.c,m.e,m.b,m.d,m.f,0,0,1};check(tvg_paint_set_transform(p,&matrix));}
        if(!fresh){if(!(n->first && n->first->mask_source))check(tvg_paint_set_mask_method(p,nullptr,TVG_MASK_METHOD_NONE));check(tvg_paint_set_clip(p,nullptr));}
        if(n->clip_region){
            AsterPath *simplePath=nullptr;AsterFillRule rule;AsterTransform local;
            bool simple=aster_clip_simple(n->clip_region,&simplePath,&rule,&local);
            auto clip=simple?tvg_shape_new():region(n->clip_region);if(!clip)throw AsterTvgOutOfMemory{};
            auto m=n->transform;Tvg_Matrix matrix={m.a,m.c,m.e,m.b,m.d,m.f,0,0,1};
            /* Wrap, preserving any transform stored on the region itself. */
            if(simple){path(clip,simplePath);check(tvg_shape_set_fill_rule(clip,rule==ASTER_FILL_EVENODD?TVG_FILL_RULE_EVEN_ODD:TVG_FILL_RULE_NON_ZERO));
                auto b=local;matrix={m.a*b.a+m.c*b.b,m.a*b.c+m.c*b.d,m.a*b.e+m.c*b.f+m.e,m.b*b.a+m.d*b.b,m.b*b.c+m.d*b.d,m.b*b.e+m.d*b.f+m.f,0,0,1};
                check(tvg_paint_set_transform(clip,&matrix));check(tvg_paint_set_clip(p,clip));}
            else {auto wrapper=tvg_scene_new();if(!wrapper)throw AsterTvgOutOfMemory{};
                check(tvg_scene_add(wrapper,clip));check(tvg_paint_set_transform(wrapper,&matrix));check(tvg_paint_set_mask_method(p,wrapper,TVG_MASK_METHOD_ALPHA));}
            n->cached_clip_revision=n->graphics->path_epoch;
        }else if (n->clip) {
            Tvg_Paint clip = tvg_shape_new();
            path(clip,n->clip);
            check(tvg_shape_set_fill_rule(clip,n->clip_rule == ASTER_FILL_EVENODD ? TVG_FILL_RULE_EVEN_ODD : TVG_FILL_RULE_NON_ZERO));
            /* ThorVG clips are siblings in the parent's coordinate system.
             * Aster clips are local to this node (as in the Cairo adapter), so
             * apply the node transform to the clip as well. Ancestor transforms
             * are applied by ThorVG's traversal; do not bake the world matrix. */
            auto m = n->transform;
            Tvg_Matrix matrix = {m.a,m.c,m.e,m.b,m.d,m.f,0,0,1};
            check(tvg_paint_set_transform(clip,&matrix));
            check(tvg_paint_set_clip(p,clip));
            n->cached_clip_revision = n->clip->revision;
        } else if (!fresh) check(tvg_paint_set_clip(p,nullptr));
    }
    n->cached_revision = n->revision;
    for (auto c = n->first; c; c = c->next) {
        Tvg_Paint child = update_node(c,depth+1);
        if (fresh) {
            if(c->mask_source)check(tvg_paint_set_mask_method(p,child,TVG_MASK_METHOD_ALPHA));
            else check(tvg_scene_add(p,child));
        }
    }
    return p;
}
static AsterStatus render(AsterGraphics *g, AsterColor clear, bool clear_target)
{
    auto s = static_cast<TvgState *>(g->backend_data);
    uint32_t workers = aster_parallel_workers(g->domain->owner);
    if (workers > 4u) workers = 4u;
    struct ParallelGuard {
        Aster *owner; void *tag; uint32_t workers; bool active;
        ParallelGuard(Aster *o, void *t, uint32_t w) : owner(o), tag(t), workers(w), active(false) {}
        void enable() { aster_tvg_set_parallel(owner, tag, workers); active = true; }
        void disable() { if (active) { aster_tvg_set_parallel(nullptr, nullptr, 1u); active = false; } }
        ~ParallelGuard() { if (active) { aster_tvg_discard_tasks(); aster_tvg_set_parallel(nullptr, nullptr, 1u); } }
    } par(g->domain->owner, g->domain, workers);
    try {
        if (g->topology_changed && s->canvas) reset(g);
        if(g->domain->render_error!=ASTER_OK)return failed(g,g->domain->render_error);
        if (!g->domain->initialized) {
            check(tvg_engine_init(workers > 1u ? workers - 1u : 0u));
            g->domain->initialized = true;
        }
        bool fresh = !s->canvas;
        if (fresh) {
            s->canvas = tvg_swcanvas_create(TVG_ENGINE_OPTION_NONE);
            if (!s->canvas) throw AsterTvgOutOfMemory{};
        }
        auto t = g->target;
        if (g->target_surface) {
            AsterStatus sst = aster_graphics_sync_target_cpu(g);
            if (sst != ASTER_OK) return failed(g, sst);
        }
        if (fresh || g->target_changed) check(tvg_swcanvas_set_target(s->canvas,t.pixels,t.stride_pixels,t.width,t.height,TVG_COLORSPACE_ARGB8888));
        const auto region=g->region;
        check(tvg_canvas_set_viewport(s->canvas,region.width?region.x:0,region.width?region.y:0,
            region.width?region.width:t.width,region.width?region.height:t.height));
        if (fresh) {
            s->background = tvg_shape_new();
            check(tvg_canvas_add(s->canvas,s->background));
        }
        if (fresh || g->target_changed) {
            check(tvg_shape_reset(s->background));
            check(tvg_shape_append_rect(s->background,0,0,static_cast<float>(t.width),static_cast<float>(t.height),0,0,true));
        }
        check(tvg_shape_set_fill_color(s->background,clear.r,clear.g,clear.b,clear.a));
        check(tvg_paint_set_opacity(s->background,clear_target?255:0));
        Tvg_Paint root = update_node(g->root,0);
        if (fresh) check(tvg_canvas_add(s->canvas,root));
        if (workers > 1u && g->domain->render_depth <= 1) par.enable();
        check(tvg_canvas_update(s->canvas));
        aster_tvg_flush_tasks();
        // The vendor clear operates on the complete target. The background
        // shape covers the clipped region; transparent clears need zero pixels.
        if(region.width && clear_target) {
            if (workers > 1u && region.height >= 32u &&
                (uint64_t)region.width * (uint64_t)region.height >= 8192u) {
                struct RegClr { uint32_t *pixels; uint32_t stride, x, y, w; };
                RegClr rc{t.pixels, t.stride_pixels, region.x, region.y, region.width};
                aster_parallel_for(g->domain->owner, region.height, 16u,
                    [](void *u, uint32_t begin, uint32_t end, uint32_t) {
                        auto *c = static_cast<RegClr *>(u);
                        for (uint32_t row = begin; row < end; ++row)
                            memset(c->pixels + size_t(c->y + row) * c->stride + c->x, 0, size_t(c->w) * sizeof(uint32_t));
                    }, &rc);
            } else {
                for(uint32_t y=region.y;y<region.y+region.height;++y)
                    memset(t.pixels+size_t(y)*t.stride_pixels+region.x,0,size_t(region.width)*sizeof(uint32_t));
            }
        }
        check(tvg_canvas_draw(s->canvas,clear_target && !region.width));
        check(tvg_canvas_sync(s->canvas));
        par.disable();
        if (g->target_surface) g->target_surface->domain = ASTER_2D_DOMAIN_CPU_DIRTY;
        if(g->domain->render_error!=ASTER_OK)return failed(g,g->domain->render_error);
        return ASTER_OK;
    } catch (const AsterTvgOutOfMemory&) {
        return failed(g,ASTER_NOMEM);
    } catch (const std::bad_alloc&) {
        return failed(g,ASTER_NOMEM);
    } catch (const AsterTvgRasterError& error) {
        return failed(g,error.status);
    } catch (...) {
        return failed(g,ASTER_INVALID);
    }
}
extern "C" const AsterGraphicsBackend aster_thorvg_backend = {create,render,reset,destroy,aster_pixels_composite};
