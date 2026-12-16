/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "acc2d_internal.h"
#include "internal.h"
#include "../canvas/renderer.h"
#include "thorvg_alloc.hpp"
#include <thorvg_capi.h>
#include <atomic>
#include <cmath>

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
static bool node_empty_group(const AsterDrawNode *n)
{
    if (n->kind != ASTER_NODE_GROUP || n->mask_source) return false;
    for (const AsterDrawNode *c = n->first; c; c = c->next)
        if (!node_empty_group(c)) return false;
    return true;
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
        if (node_empty_group(c)) continue;
        Tvg_Paint child = update_node(c,depth+1);
        if (fresh) {
            if(c->mask_source)check(tvg_paint_set_mask_method(p,child,TVG_MASK_METHOD_ALPHA));
            else check(tvg_scene_add(p,child));
        }
    }
    return p;
}
struct TvgAccRoundBox {
    double ox1, oy1, ox2, oy2, rx, ry;
};

static bool extract_round_box_cmds(const AsterPathCommand *c, size_t count,
                                   double sx, double sy, double tx, double ty,
                                   TvgAccRoundBox *out)
{
    double lx1, ly1, lx2, ly2, lrx = 0.0, lry = 0.0;
    if (count == 5 &&
        c[0].op == ASTER_MOVE && c[1].op == ASTER_LINE &&
        c[2].op == ASTER_LINE && c[3].op == ASTER_LINE && c[4].op == ASTER_CLOSE) {
        lx1 = fmin(fmin(c[0].p[0], c[1].p[0]), fmin(c[2].p[0], c[3].p[0]));
        lx2 = fmax(fmax(c[0].p[0], c[1].p[0]), fmax(c[2].p[0], c[3].p[0]));
        ly1 = fmin(fmin(c[0].p[1], c[1].p[1]), fmin(c[2].p[1], c[3].p[1]));
        ly2 = fmax(fmax(c[0].p[1], c[1].p[1]), fmax(c[2].p[1], c[3].p[1]));
        for (int i = 0; i < 4; ++i) {
            if ((fabs(c[i].p[0] - lx1) > 1e-3 && fabs(c[i].p[0] - lx2) > 1e-3) ||
                (fabs(c[i].p[1] - ly1) > 1e-3 && fabs(c[i].p[1] - ly2) > 1e-3))
                return false;
        }
    } else if (count == 10 &&
               c[0].op == ASTER_MOVE && c[1].op == ASTER_LINE &&
               c[2].op == ASTER_CUBIC && c[3].op == ASTER_LINE &&
               c[4].op == ASTER_CUBIC && c[5].op == ASTER_LINE &&
               c[6].op == ASTER_CUBIC && c[7].op == ASTER_LINE &&
               c[8].op == ASTER_CUBIC && c[9].op == ASTER_CLOSE) {
        ly1 = c[0].p[1];
        lx2 = c[2].p[4];
        ly2 = c[4].p[5];
        lx1 = c[6].p[4];
        if (fabs(c[1].p[1] - ly1) > 1e-3 || fabs(c[3].p[0] - lx2) > 1e-3 ||
            fabs(c[5].p[1] - ly2) > 1e-3 || fabs(c[7].p[0] - lx1) > 1e-3 ||
            lx2 <= lx1 || ly2 <= ly1)
            return false;
        double rx0 = c[0].p[0] - lx1, rx1 = lx2 - c[1].p[0];
        double rx2 = lx2 - c[4].p[4], rx3 = c[5].p[0] - lx1;
        double ry0 = c[7].p[1] - ly1, ry1 = c[2].p[5] - ly1;
        double ry2 = ly2 - c[3].p[1], ry3 = ly2 - c[6].p[5];
        if (rx0 < -1e-3 || rx1 < -1e-3 || rx2 < -1e-3 || rx3 < -1e-3 ||
            ry0 < -1e-3 || ry1 < -1e-3 || ry2 < -1e-3 || ry3 < -1e-3)
            return false;
        lrx = fmax(fmax(rx0, rx1), fmax(rx2, rx3));
        lry = fmax(fmax(ry0, ry1), fmax(ry2, ry3));
    } else {
        return false;
    }
    double p1x = sx * lx1 + tx, p2x = sx * lx2 + tx;
    double p1y = sy * ly1 + ty, p2y = sy * ly2 + ty;
    out->ox1 = fmin(p1x, p2x);
    out->ox2 = fmax(p1x, p2x);
    out->oy1 = fmin(p1y, p2y);
    out->oy2 = fmax(p1y, p2y);
    out->rx = fabs(sx) * lrx;
    out->ry = fabs(sy) * lry;
    return out->ox2 > out->ox1 && out->oy2 > out->oy1;
}

static bool rect_strictly_inside_round_box(const TvgAccRoundBox& b,
                                           double x1, double y1, double x2, double y2,
                                           double margin)
{
    double bx1 = b.ox1 + margin, by1 = b.oy1 + margin;
    double bx2 = b.ox2 - margin, by2 = b.oy2 - margin;
    if (x1 < bx1 - 1e-3 || y1 < by1 - 1e-3 || x2 > bx2 + 1e-3 || y2 > by2 + 1e-3)
        return false;
    double rx = b.rx > margin ? (b.rx - margin) : 0.0;
    double ry = b.ry > margin ? (b.ry - margin) : 0.0;
    if (rx <= 1e-3 || ry <= 1e-3) return true;
    const double cx[4] = { x1, x2, x1, x2 };
    const double cy[4] = { y1, y1, y2, y2 };
    for (int i = 0; i < 4; ++i) {
        double dx = 0.0, dy = 0.0;
        if (cx[i] < bx1 + rx) dx = (bx1 + rx) - cx[i];
        else if (cx[i] > bx2 - rx) dx = cx[i] - (bx2 - rx);
        if (cy[i] < by1 + ry) dy = (by1 + ry) - cy[i];
        else if (cy[i] > by2 - ry) dy = cy[i] - (by2 - ry);
        if (dx > 0.0 && dy > 0.0) {
            double u = dx / rx, v = dy / ry;
            if (u * u + v * v > 1.0 - 1e-3) return false;
        }
    }
    return true;
}

static bool intersect_px_rect(AsterPixelRect a, AsterPixelRect b, AsterPixelRect *out)
{
    uint32_t x0 = a.x > b.x ? a.x : b.x;
    uint32_t y0 = a.y > b.y ? a.y : b.y;
    uint32_t ax1 = a.x + a.width, bx1 = b.x + b.width;
    uint32_t ay1 = a.y + a.height, by1 = b.y + b.height;
    uint32_t x1 = ax1 < bx1 ? ax1 : bx1;
    uint32_t y1 = ay1 < by1 ? ay1 : by1;
    if (x1 <= x0 || y1 <= y0) return false;
    *out = { x0, y0, x1 - x0, y1 - y0 };
    return true;
}

struct TvgAccOp {
    enum { FILL, BLIT } kind;
    AsterPixelRect dst_rect;
    AsterColor color;
    bool opaque;
    Aster2DSurface *src;
    AsterPixelRect src_rect;
    uint8_t global_alpha;
    AsterImageSampling sampling;
};

struct TvgAccCollector {
    AsterGraphics *g;
    Aster2DSurface *dst;
    TvgAccOp ops[64];
    unsigned count;
};

static bool collect_acc2d_node(TvgAccCollector *col, AsterDrawNode *n, unsigned depth,
                               double p_sx, double p_sy, double p_tx, double p_ty,
                               uint8_t p_op, AsterPixelRect clip)
{
    if (!n || depth > 64) return false;
    if (n->opacity == 0u || p_op == 0u) return true;
    if (n->mask_source || n->persp || n->blend_mode != 0u) return false;

    const AsterTransform& m = n->transform;
    if (fabs(m.b) > 1e-5 || fabs(m.c) > 1e-5 || m.a < 0.0f || m.d < 0.0f) return false;
    double sx = p_sx * (double)m.a;
    double sy = p_sy * (double)m.d;
    double tx = p_sx * (double)m.e + p_tx;
    double ty = p_sy * (double)m.f + p_ty;
    if (sx <= 1e-6 || sy <= 1e-6) return true;

    AsterPixelRect cur_clip = clip;
    if (n->clip_region) return false;
    if (n->clip) {
        TvgAccRoundBox cb;
        if (!extract_round_box_cmds(n->clip->commands, n->clip->count, sx, sy, tx, ty, &cb))
            return false;
        int64_t ix1 = (int64_t)floor(cb.ox1), iy1 = (int64_t)floor(cb.oy1);
        int64_t ix2 = (int64_t)ceil(cb.ox2), iy2 = (int64_t)ceil(cb.oy2);
        if (ix1 < 0) ix1 = 0; if (iy1 < 0) iy1 = 0;
        if (ix2 > (int64_t)col->dst->width) ix2 = col->dst->width;
        if (iy2 > (int64_t)col->dst->height) iy2 = col->dst->height;
        if (ix2 <= ix1 || iy2 <= iy1) return true;
        AsterPixelRect cbox = { (uint32_t)ix1, (uint32_t)iy1, (uint32_t)(ix2 - ix1), (uint32_t)(iy2 - iy1) };
        if (!intersect_px_rect(cur_clip, cbox, &cur_clip)) return true;
        if (!rect_strictly_inside_round_box(cb, cur_clip.x, cur_clip.y,
                                            cur_clip.x + cur_clip.width, cur_clip.y + cur_clip.height, 0.0))
            return false;
    }

    uint8_t eff_op = (p_op == 255u) ? n->opacity : (uint8_t)(((unsigned)p_op * (unsigned)n->opacity + 127u) / 255u);
    if (eff_op == 0u) return true;

    if (n->kind == ASTER_NODE_GROUP) {
        unsigned before = col->count;
        for (AsterDrawNode *c = n->first; c; c = c->next) {
            if (!collect_acc2d_node(col, c, depth + 1, sx, sy, tx, ty, eff_op, cur_clip))
                return false;
        }
        /* Group opacity across multiple visible leaves is not distributive. */
        if (n->opacity < 255u && (col->count - before) > 1u) return false;
        return true;
    }

    if (n->kind == ASTER_NODE_PATH) {
        if (!n->path || !n->path->count) return true;
        /* Fast reject via local bounds before inspecting geometry. */
        AsterBounds lb = aster_node_local_bounds(n);
        if (lb.valid) {
            double wx1 = sx * lb.x1 + tx, wy1 = sy * lb.y1 + ty;
            double wx2 = sx * lb.x2 + tx, wy2 = sy * lb.y2 + ty;
            if (wx2 <= (double)cur_clip.x - 1.0 || wx1 >= (double)(cur_clip.x + cur_clip.width) + 1.0 ||
                wy2 <= (double)cur_clip.y - 1.0 || wy1 >= (double)(cur_clip.y + cur_clip.height) + 1.0)
                return true;
        }
        if (n->style.stroke.kind != ASTER_BRUSH_NONE || n->style.dash) return false;
        if (n->style.fill.kind == ASTER_BRUSH_NONE) return true;
        if (n->style.fill.kind != ASTER_BRUSH_SOLID) return false;

        /* Skip hollow CSS rounded-border rings (outer + inner view_round_rect EVENODD)
         * when cur_clip lies strictly inside the hollow interior. */
        if (n->path->count == 20 && n->style.rule == ASTER_FILL_EVENODD) {
            TvgAccRoundBox outer_b, inner_b;
            if (extract_round_box_cmds(n->path->commands, 10, sx, sy, tx, ty, &outer_b) &&
                extract_round_box_cmds(n->path->commands + 10, 10, sx, sy, tx, ty, &inner_b) &&
                rect_strictly_inside_round_box(inner_b, cur_clip.x, cur_clip.y,
                                               cur_clip.x + cur_clip.width, cur_clip.y + cur_clip.height, 1.0)) {
                return true;
            }
            return false;
        }

        TvgAccRoundBox rb;
        if (!extract_round_box_cmds(n->path->commands, n->path->count, sx, sy, tx, ty, &rb))
            return false;
        double x1 = fmax(rb.ox1, (double)cur_clip.x);
        double y1 = fmax(rb.oy1, (double)cur_clip.y);
        double x2 = fmin(rb.ox2, (double)(cur_clip.x + cur_clip.width));
        double y2 = fmin(rb.oy2, (double)(cur_clip.y + cur_clip.height));
        if (x2 <= x1 || y2 <= y1) return true;
        if (rb.rx > 1.001 || rb.ry > 1.001) {
            if (!rect_strictly_inside_round_box(rb, x1, y1, x2, y2, 0.5))
                return false;
        }
        if (fabs(x1 - round(x1)) > 1e-3 || fabs(x2 - round(x2)) > 1e-3 ||
            fabs(y1 - round(y1)) > 1e-3 || fabs(y2 - round(y2)) > 1e-3)
            return false;

        AsterColor c = n->style.fill.color;
        if (eff_op < 255u) c.a = (uint8_t)(((unsigned)c.a * (unsigned)eff_op + 127u) / 255u);
        if (c.a == 0u) return true;
        if (col->count >= 64) return false;
        AsterPixelRect dr = {
            (uint32_t)llround(x1), (uint32_t)llround(y1),
            (uint32_t)(llround(x2) - llround(x1)), (uint32_t)(llround(y2) - llround(y1))
        };
        const Aster2DCaps& caps = col->g->domain->acc2d_caps;
        uint64_t area = (uint64_t)dr.width * (uint64_t)dr.height;
        if (caps.min_fill_area_px && area < caps.min_fill_area_px) return false;
        if (c.a == 255u) {
            if (!(caps.op_caps & ASTER_2D_CAP_SOLID_FILL)) return false;
        } else {
            if (!(caps.op_caps & ASTER_2D_CAP_SOLID_FILL_BLEND)) return false;
            if (col->dst->format != ASTER_2D_FMT_XRGB8888 && !(col->dst->flags & ASTER_2D_SURFACE_OPAQUE))
                return false;
        }
        col->ops[col->count++] = { TvgAccOp::FILL, dr, c, c.a == 255u, nullptr, {}, 255u, ASTER_IMAGE_NEAREST };
        return true;
    }

    if (n->kind == ASTER_NODE_IMAGE) {
        AsterImage *img = n->image;
        if (!img || !img->width || !img->height) return true;
        double wx1 = tx, wy1 = ty;
        double wx2 = tx + sx * (double)img->width;
        double wy2 = ty + sy * (double)img->height;
        if (wx2 <= (double)cur_clip.x || wx1 >= (double)(cur_clip.x + cur_clip.width) ||
            wy2 <= (double)cur_clip.y || wy1 >= (double)(cur_clip.y + cur_clip.height))
            return true;
        if (fabs(sx - 1.0) > 1e-4 || fabs(sy - 1.0) > 1e-4) return false;
        if (fabs(tx - round(tx)) > 1e-3 || fabs(ty - round(ty)) > 1e-3) return false;

        int64_t ix = llround(tx), iy = llround(ty);
        int64_t ox1 = ix > (int64_t)cur_clip.x ? ix : (int64_t)cur_clip.x;
        int64_t oy1 = iy > (int64_t)cur_clip.y ? iy : (int64_t)cur_clip.y;
        int64_t ox2 = (ix + (int64_t)img->width) < (int64_t)(cur_clip.x + cur_clip.width)
                          ? (ix + (int64_t)img->width) : (int64_t)(cur_clip.x + cur_clip.width);
        int64_t oy2 = (iy + (int64_t)img->height) < (int64_t)(cur_clip.y + cur_clip.height)
                          ? (iy + (int64_t)img->height) : (int64_t)(cur_clip.y + cur_clip.height);
        if (ox2 <= ox1 || oy2 <= oy1) return true;

        Aster2DSurface *src = aster_acc2d_resolve_image(col->g, img);
        if (!src) return false;
        const Aster2DCaps& caps = col->g->domain->acc2d_caps;
        uint64_t area = (uint64_t)(ox2 - ox1) * (uint64_t)(oy2 - oy1);
        bool need_blend = !img->opaque || eff_op < 255u;
        uint32_t min_a = need_blend ? caps.min_blend_area_px : caps.min_blit_area_px;
        if (min_a && area < min_a) return false;
        if (!need_blend) {
            if (!(caps.op_caps & ASTER_2D_CAP_COPY_BLIT)) return false;
        } else if (img->opaque && eff_op < 255u) {
            if (!(caps.op_caps & ASTER_2D_CAP_GLOBAL_ALPHA)) return false;
            if (!(caps.op_caps & (ASTER_2D_CAP_BLEND_STRAIGHT_SRCOVER | ASTER_2D_CAP_BLEND_PREMUL_SRCOVER)))
                return false;
        } else if (!img->opaque && eff_op == 255u) {
            if (!(caps.op_caps & ASTER_2D_CAP_BLEND_PREMUL_SRCOVER)) return false;
        } else {
            if (!(caps.op_caps & ASTER_2D_CAP_MULTI_ALPHA) ||
                !(caps.op_caps & ASTER_2D_CAP_BLEND_PREMUL_SRCOVER))
                return false;
        }
        if (col->count >= 64) return false;
        AsterPixelRect sr = { (uint32_t)(ox1 - ix), (uint32_t)(oy1 - iy), (uint32_t)(ox2 - ox1), (uint32_t)(oy2 - oy1) };
        AsterPixelRect dr = { (uint32_t)ox1, (uint32_t)oy1, (uint32_t)(ox2 - ox1), (uint32_t)(oy2 - oy1) };
        col->ops[col->count++] = { TvgAccOp::BLIT, dr, {}, img->opaque && eff_op == 255u, src, sr, eff_op, ASTER_IMAGE_NEAREST };
        return true;
    }

    return false;
}

static bool try_thorvg_acc2d_region(AsterGraphics *g, AsterColor clear, bool clear_target)
{
    Aster2DSurface *dst = aster_acc2d_active_target(g);
    if (!dst || !g->root) return false;
    AsterPixelRect region = g->region.width
                                ? g->region
                                : AsterPixelRect{ 0, 0, g->target.width, g->target.height };
    if (!region.width || !region.height) return false;

    TvgAccCollector col = { g, dst, {}, 0 };
    if (!collect_acc2d_node(&col, g->root, 0, 1.0, 1.0, 0.0, 0.0, 255u, region))
        return false;

    /* Skip earlier occluded ops (and clear) if a later opaque op covers the entire region. */
    unsigned start = 0;
    bool need_clear = clear_target;
    for (unsigned i = 0; i < col.count; ++i) {
        const TvgAccOp& op = col.ops[i];
        if (op.opaque &&
            op.dst_rect.x <= region.x && op.dst_rect.y <= region.y &&
            op.dst_rect.x + op.dst_rect.width >= region.x + region.width &&
            op.dst_rect.y + op.dst_rect.height >= region.y + region.height) {
            start = i;
            need_clear = false;
        }
    }

    if (need_clear) {
        if (!aster_acc2d_try_fill(g, dst, region, nullptr, clear, true))
            return false;
    }
    for (unsigned i = start; i < col.count; ++i) {
        const TvgAccOp& op = col.ops[i];
        bool ok = false;
        if (op.kind == TvgAccOp::FILL) {
            ok = aster_acc2d_try_fill(g, dst, op.dst_rect, nullptr, op.color, op.opaque);
        } else {
            ok = aster_acc2d_try_blit(g, op.src, op.src_rect, dst, op.dst_rect, nullptr,
                                      op.opaque || (op.src->flags & ASTER_2D_SURFACE_OPAQUE) != 0u,
                                      op.global_alpha, op.sampling, ASTER_2D_XFORM_NONE);
        }
        if (!ok) return false;
    }
    return true;
}

static AsterStatus render(AsterGraphics *g, AsterColor clear, bool clear_target)
{
    if (g->target_surface && g->domain && g->domain->acc2d_active &&
        try_thorvg_acc2d_region(g, clear, clear_target)) {
        return ASTER_OK;
    }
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
