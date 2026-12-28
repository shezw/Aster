/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "internal.h"
#include "prof_internal.h"
#include "cairo_pixels.h"
#ifdef ASTER_XTENSA_ROWS
#include "platform/xtensa/cairo_blit.h"
#endif
#include <cairo.h>
#include <stdatomic.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    bool enabled;
    uint64_t t_path, t_raster, t_img_hw, t_img_cpu, t_opgrp_cpu, t_opgrp_hw, t_sync_cpu, t_backdrop, t_persp;
    uint64_t t_fill_solid, t_fill_grad, t_stroke_solid, t_stroke_grad;
    unsigned n_path, n_raster, n_img_hw, n_img_cpu, n_opgrp, n_sync_cpu, n_backdrop, n_persp;
    unsigned n_fill_solid, n_fill_grad, n_stroke_solid, n_stroke_grad;
} CairoProf;
static CairoProf g_cprof;
static int g_cprof_env = -1;
static inline bool cprof_wanted(void)
{
    if (g_cprof_env < 0) g_cprof_env = getenv("ASTER_ACC2D_PROF") != NULL ? 1 : 0;
    return g_cprof_env != 0;
}

int aster_pixman_init(void);
void aster_pixman_term(void);
void aster_pixman_clear_cache(void);
/* Process-wide caches belong to one Aster domain. Its page and offscreen
 * contexts share that lifetime; another application's domain remains BUSY. */
static atomic_flag occupied = ATOMIC_FLAG_INIT;
typedef struct {
    double ox1, oy1, ox2, oy2;
    double rx, ry;
} DeviceRoundClip;

enum { MAX_ROUND_CLIPS = 8 };

typedef struct {
    cairo_surface_t *surface,*raster_surface;
    cairo_t *cr;
    uint32_t *raster_pixels;
    Aster2DSurface *active_hw_dst;
    cairo_surface_t *active_cairo_surface;
    Aster2DSurface *parent_hw_dst;
    cairo_surface_t *parent_cairo_surface;
    DeviceRoundClip round_clips[MAX_ROUND_CLIPS];
    unsigned round_clip_count;
    bool non_round_clip;
    uint8_t round_clip_asymmetric;
    AsterStatus error;
} CairoState;
static AsterStatus status(cairo_status_t s)
{ return s == CAIRO_STATUS_SUCCESS ? ASTER_OK : s == CAIRO_STATUS_NO_MEMORY ? ASTER_NOMEM : ASTER_INVALID; }
static AsterStatus create(AsterGraphics *g)
{
    bool first=!g->domain->contexts;
    if (first && atomic_flag_test_and_set(&occupied)) return ASTER_BUSY;
    CairoState *s = aster_allocate(g->owner, sizeof(*s));
    if (!s) { if(first)atomic_flag_clear(&occupied); return ASTER_NOMEM; }
    *s = (CairoState){0};
    if(!first){g->backend_data=s;return ASTER_OK;}
    AsterVendorScope *previous = aster_vendor_enter(&g->scope);
    bool ok = aster_pixman_init();
    aster_vendor_leave(previous);
    if (!ok) {
        aster_free_tagged(g->owner, g->domain);
        aster_free(g->owner, s);
        atomic_flag_clear(&occupied);
        return ASTER_NOMEM;
    }
    g->backend_data = s;
    return ASTER_OK;
}
void aster_cairo_reset_surface(AsterGraphics *g)
{
    CairoState *s = g->backend_data;
    if (s->cr) cairo_destroy(s->cr);
    if (s->surface) cairo_surface_destroy(s->surface);
    if (s->raster_surface) cairo_surface_destroy(s->raster_surface);
    aster_free(g->owner,s->raster_pixels);
    *s = (CairoState){0};
    g->target_changed = true;
}
static void reset(AsterGraphics *g)
{
    aster_cairo_reset_surface(g);
    if(aster_graphics_domain_last(g))cairo_debug_reset_static_data();
}
static void destroy(AsterGraphics *g)
{
    reset(g);
    bool last=aster_graphics_domain_last(g);
    if(last){aster_pixman_clear_cache();aster_pixman_term();}
    aster_free(g->owner, g->backend_data);
    g->backend_data = NULL;
    if(last)atomic_flag_clear(&occupied);
}
static void append_path(cairo_t *cr, const AsterPath *p)
{
    cairo_new_path(cr);
    for (size_t i = 0; i < p->count; ++i) {
        const AsterPathCommand *c = &p->commands[i];
        switch (c->op) {
        case ASTER_MOVE: cairo_move_to(cr,c->p[0],c->p[1]); break;
        case ASTER_LINE: cairo_line_to(cr,c->p[0],c->p[1]); break;
        case ASTER_CUBIC: cairo_curve_to(cr,c->p[0],c->p[1],c->p[2],c->p[3],c->p[4],c->p[5]); break;
        case ASTER_CLOSE: cairo_close_path(cr); break;
        }
    }
}
static void color(cairo_t *cr, AsterColor c) { cairo_set_source_rgba(cr,c.r/255.,c.g/255.,c.b/255.,c.a/255.); }
static void brush_alpha(cairo_t *cr, const AsterBrush *b, double alpha)
{
    if (b->kind == ASTER_BRUSH_SOLID) {
        AsterColor c = b->color;
        cairo_set_source_rgba(cr, c.r/255., c.g/255., c.b/255., (c.a/255.) * alpha);
        return;
    }
    const AsterGradientOptions *o=b->gradient;
    cairo_matrix_t matrix={1,0,0,1,0,0};
    if(o && o->has_transform){AsterTransform m=o->transform;matrix=(cairo_matrix_t){m.a,m.b,m.c,m.d,m.e,m.f};
        if(cairo_matrix_invert(&matrix)!=CAIRO_STATUS_SUCCESS){color(cr,(AsterColor){0});return;}}
    cairo_pattern_t *p = b->kind == ASTER_BRUSH_LINEAR ?
        cairo_pattern_create_linear(b->x1,b->y1,b->x2,b->y2) :
        cairo_pattern_create_radial(o && o->has_focal?o->focal_x:b->x1,o && o->has_focal?o->focal_y:b->y1,
            o && o->has_focal?o->focal_radius:0,b->x1,b->y1,b->radius);
    for (size_t i = 0; i < b->stop_count; ++i) {
        AsterColor c = b->stops[i].color;
        cairo_pattern_add_color_stop_rgba(p,b->stops[i].offset,c.r/255.,c.g/255.,c.b/255.,(c.a/255.)*alpha);
    }
    static const cairo_extend_t modes[]={CAIRO_EXTEND_PAD,CAIRO_EXTEND_REFLECT,CAIRO_EXTEND_REPEAT};
    cairo_pattern_set_extend(p,modes[o?o->spread:ASTER_SPREAD_PAD]);
    cairo_pattern_set_matrix(p,&matrix);
    cairo_set_source(cr, p);
    cairo_pattern_destroy(p);
}
static void brush(cairo_t *cr, const AsterBrush *b) { brush_alpha(cr, b, 1.0); }
static void region(cairo_t *cr,const AsterClip *clip)
{
    if(cairo_status(cr)!=CAIRO_STATUS_SUCCESS)return;
    cairo_save(cr);cairo_set_operator(cr,CAIRO_OPERATOR_OVER);
    if(clip->kind==ASTER_CLIP_PATH_NODE){
        cairo_new_path(cr);append_path(cr,clip->path);
        cairo_set_fill_rule(cr,clip->rule==ASTER_FILL_EVENODD?CAIRO_FILL_RULE_EVEN_ODD:CAIRO_FILL_RULE_WINDING);
        cairo_set_source_rgba(cr,1,1,1,1);cairo_fill(cr);
    }else if(clip->kind==ASTER_CLIP_TRANSFORM_NODE){
        AsterTransform m=clip->transform;
        if((double)m.a*m.d!=(double)m.b*m.c){cairo_matrix_t matrix={m.a,m.b,m.c,m.d,m.e,m.f};cairo_transform(cr,&matrix);region(cr,clip->children[0]);}
    }else if(clip->kind==ASTER_CLIP_UNION_NODE){
        for(size_t i=0;i<clip->count;++i)region(cr,clip->children[i]);
    }else if(clip->count){
        cairo_push_group_with_content(cr,CAIRO_CONTENT_ALPHA);region(cr,clip->children[0]);
        for(size_t i=1;i<clip->count;++i){
            cairo_push_group_with_content(cr,CAIRO_CONTENT_ALPHA);region(cr,clip->children[i]);
            cairo_pop_group_to_source(cr);cairo_set_operator(cr,CAIRO_OPERATOR_DEST_IN);cairo_paint(cr);
        }
        cairo_pop_group_to_source(cr);cairo_set_operator(cr,CAIRO_OPERATOR_OVER);cairo_paint(cr);
    }
    cairo_restore(cr);
}
/* A shared device-space tile avoids a complete intermediate bitmap for every
 * repeated/generated background. Cairo still applies the vector coverage and
 * ancestor groups; integer tile boundaries introduce no extra antialiasing. */
static AsterStatus raster(cairo_t *cr,AsterDrawNode *n,CairoState *state,double alpha)
{
    enum {WIDTH=256,HEIGHT=16};
    cairo_matrix_t inverse;cairo_get_matrix(cr,&inverse);
    if(cairo_matrix_invert(&inverse)!=CAIRO_STATUS_SUCCESS)return ASTER_OK;
    append_path(cr,n->path);
    cairo_set_fill_rule(cr,n->style.rule==ASTER_FILL_EVENODD?CAIRO_FILL_RULE_EVEN_ODD:CAIRO_FILL_RULE_WINDING);
    cairo_clip(cr);cairo_identity_matrix(cr);
    double l=0,t=0,r=0,b=0;cairo_clip_extents(cr,&l,&t,&r,&b);
    l=fmax(0,floor(l));t=fmax(0,floor(t));r=fmin(n->graphics->target.width,ceil(r));b=fmin(n->graphics->target.height,ceil(b));
    if(l>=r || t>=b || cairo_status(cr)!=CAIRO_STATUS_SUCCESS)return status(cairo_status(cr));
    if(!state->raster_pixels){
        state->raster_pixels=aster_allocate(n->graphics->owner,WIDTH*HEIGHT*sizeof(uint32_t));
        if(!state->raster_pixels)return ASTER_NOMEM;
        state->raster_surface=cairo_image_surface_create_for_data((unsigned char *)state->raster_pixels,CAIRO_FORMAT_ARGB32,WIDTH,HEIGHT,WIDTH*4);
        AsterStatus result=status(cairo_surface_status(state->raster_surface));if(result!=ASTER_OK)return result;
    }
    for(uint32_t y=(uint32_t)t;y<(uint32_t)b;y+=HEIGHT)for(uint32_t x=(uint32_t)l;x<(uint32_t)r;x+=WIDTH){
        uint32_t width=(uint32_t)r-x,height=(uint32_t)b-y;if(width>WIDTH)width=WIDTH;if(height>HEIGHT)height=HEIGHT;
        cairo_surface_flush(state->raster_surface);
        for(uint32_t row=0;row<height;++row){
            double sx=x+.5,sy=y+row+.5;cairo_matrix_transform_point(&inverse,&sx,&sy);
            AsterRasterSpan span={sx,sy,inverse.xx,inverse.yx,inverse.xy,inverse.yy,width};
            AsterStatus result=n->raster->sample(n->raster->context,&span,state->raster_pixels+row*WIDTH);
            if(result!=ASTER_OK)return result;
        }
        cairo_surface_mark_dirty(state->raster_surface);
        cairo_set_source_surface(cr,state->raster_surface,x,y);
        cairo_pattern_set_filter(cairo_get_source(cr),CAIRO_FILTER_NEAREST);
        if(alpha<1.0){
            cairo_save(cr);cairo_rectangle(cr,x,y,width,height);cairo_clip(cr);
            cairo_paint_with_alpha(cr,alpha);cairo_restore(cr);
        }else{
            cairo_rectangle(cr,x,y,width,height);cairo_fill(cr);
        }
        if(cairo_status(cr)!=CAIRO_STATUS_SUCCESS)return status(cairo_status(cr));
    }
    return ASTER_OK;
}
/* A group that isolates opacity around a single image or single-operation path
 * (fill-only or stroke-only) has no internal self-occlusion; paint directly
 * with multiplied alpha instead of pushing an offscreen group. */
static bool single_path_op(const AsterDrawNode *n)
{
    bool has_fill = n->style.fill.kind != ASTER_BRUSH_NONE;
    bool has_stroke = n->style.stroke.kind != ASTER_BRUSH_NONE && n->style.stroke_width > 0;
    return has_fill != has_stroke;
}
static bool single_direct_chain(const AsterDrawNode *n, unsigned depth)
{
    if (!n || depth > 16 || !n->opacity || n->mask_source) return false;
    if (n->kind == ASTER_NODE_IMAGE || n->kind == ASTER_NODE_RASTER)
        return !n->clip_region;
    if (n->kind == ASTER_NODE_PATH)
        return !n->clip_region && single_path_op(n);
    if (n->kind != ASTER_NODE_GROUP) return false;
    if (n->clip_region || !n->first || n->first != n->last || n->first->mask_source) return false;
    return single_direct_chain(n->first, depth + 1);
}
static inline AsterTransform mul_transform(AsterTransform p, AsterTransform c)
{
    return (AsterTransform){
        p.a * c.a + p.c * c.b,
        p.b * c.a + p.d * c.b,
        p.a * c.c + p.c * c.d,
        p.b * c.c + p.d * c.d,
        p.a * c.e + p.c * c.f + p.e,
        p.b * c.e + p.d * c.f + p.f,
    };
}
static inline bool bounds_intersects_rect(AsterBounds b, AsterTransform w, double rx1, double ry1, double rx2, double ry2)
{
    if (!b.valid) return false;
    if (w.b == 0.0f && w.c == 0.0f) {
        double x1 = (double)w.a * b.x1 + (double)w.e;
        double x2 = (double)w.a * b.x2 + (double)w.e;
        if (x1 > x2) { double t = x1; x1 = x2; x2 = t; }
        if (x2 < rx1 || x1 > rx2) return false;
        double y1 = (double)w.d * b.y1 + (double)w.f;
        double y2 = (double)w.d * b.y2 + (double)w.f;
        if (y1 > y2) { double t = y1; y1 = y2; y2 = t; }
        return y2 >= ry1 && y1 <= ry2;
    }
    double xs[2] = {b.x1, b.x2}, ys[2] = {b.y1, b.y2};
    double min_x = 1e30, min_y = 1e30, max_x = -1e30, max_y = -1e30;
    for (unsigned i = 0; i < 2; ++i) {
        for (unsigned j = 0; j < 2; ++j) {
            double wx = (double)w.a * xs[i] + (double)w.c * ys[j] + (double)w.e;
            double wy = (double)w.b * xs[i] + (double)w.d * ys[j] + (double)w.f;
            if (wx < min_x) min_x = wx;
            if (wy < min_y) min_y = wy;
            if (wx > max_x) max_x = wx;
            if (wy > max_y) max_y = wy;
        }
    }
    return max_x >= rx1 && min_x <= rx2 && max_y >= ry1 && min_y <= ry2;
}
static void ensure_cairo_cpu_write(AsterGraphics *g, CairoState *state, cairo_t *cr)
{
    Aster2DSurface *dst = state->active_hw_dst;
    if (!dst || cairo_get_group_target(cr) != state->active_cairo_surface) return;
    if (dst->domain == ASTER_2D_DOMAIN_HW_DIRTY) {
        uint64_t ts = g_cprof.enabled ? aster_now_ns(g->owner) : 0;
        if (aster_acc2d_ensure_cpu(g, dst, NULL) != ASTER_OK) {
            state->error = ASTER_IO;
            return;
        }
        if (g_cprof.enabled) { g_cprof.t_sync_cpu += aster_now_ns(g->owner) - ts; g_cprof.n_sync_cpu++; }
        cairo_surface_mark_dirty(state->active_cairo_surface);
    }
    dst->domain = ASTER_2D_DOMAIN_CPU_DIRTY;
}

/* Recognize an axis-aligned rectangle (5 cmds) or view_round_rect (10 cmds)
 * and convert its outer box + max corner radii into device space. */
static bool extract_device_round_clip(const AsterPath *p, const cairo_matrix_t *ctm,
                                      DeviceRoundClip *out, bool *out_uniform)
{
    if (!p || !ctm) return false;
    if (fabs(ctm->xy) > 1e-6 || fabs(ctm->yx) > 1e-6 || fabs(ctm->xx) < 1e-6 || fabs(ctm->yy) < 1e-6)
        return false;
    double lx1, ly1, lx2, ly2, lrx = 0.0, lry = 0.0;
    bool uniform_radii = true;
    if (p->count == 5 &&
        p->commands[0].op == ASTER_MOVE && p->commands[1].op == ASTER_LINE &&
        p->commands[2].op == ASTER_LINE && p->commands[3].op == ASTER_LINE &&
        p->commands[4].op == ASTER_CLOSE) {
        lx1 = fmin(fmin(p->commands[0].p[0], p->commands[1].p[0]), fmin(p->commands[2].p[0], p->commands[3].p[0]));
        lx2 = fmax(fmax(p->commands[0].p[0], p->commands[1].p[0]), fmax(p->commands[2].p[0], p->commands[3].p[0]));
        ly1 = fmin(fmin(p->commands[0].p[1], p->commands[1].p[1]), fmin(p->commands[2].p[1], p->commands[3].p[1]));
        ly2 = fmax(fmax(p->commands[0].p[1], p->commands[1].p[1]), fmax(p->commands[2].p[1], p->commands[3].p[1]));
        for (int i = 0; i < 4; ++i) {
            double px = p->commands[i].p[0], py = p->commands[i].p[1];
            if ((fabs(px - lx1) > 1e-3 && fabs(px - lx2) > 1e-3) ||
                (fabs(py - ly1) > 1e-3 && fabs(py - ly2) > 1e-3))
                return false;
        }
    } else if (p->count == 10 &&
               p->commands[0].op == ASTER_MOVE && p->commands[1].op == ASTER_LINE &&
               p->commands[2].op == ASTER_CUBIC && p->commands[3].op == ASTER_LINE &&
               p->commands[4].op == ASTER_CUBIC && p->commands[5].op == ASTER_LINE &&
               p->commands[6].op == ASTER_CUBIC && p->commands[7].op == ASTER_LINE &&
               p->commands[8].op == ASTER_CUBIC && p->commands[9].op == ASTER_CLOSE) {
        /* view_round_rect order: top(0->1), TR(2), right(3), BR(4), bot(5), BL(6), left(7), TL(8) */
        ly1 = p->commands[0].p[1];
        lx2 = p->commands[2].p[4];
        ly2 = p->commands[4].p[5];
        lx1 = p->commands[6].p[4];
        if (fabs(p->commands[1].p[1] - ly1) > 1e-3 || fabs(p->commands[3].p[0] - lx2) > 1e-3 ||
            fabs(p->commands[5].p[1] - ly2) > 1e-3 || fabs(p->commands[7].p[0] - lx1) > 1e-3 ||
            lx2 <= lx1 || ly2 <= ly1)
            return false;
        double rx0 = p->commands[0].p[0] - lx1;
        double rx1 = lx2 - p->commands[1].p[0];
        double rx2 = lx2 - p->commands[4].p[4];
        double rx3 = p->commands[5].p[0] - lx1;
        double ry0 = p->commands[7].p[1] - ly1;
        double ry1 = p->commands[2].p[5] - ly1;
        double ry2 = ly2 - p->commands[3].p[1];
        double ry3 = ly2 - p->commands[6].p[5];
        if (rx0 < -1e-3 || rx1 < -1e-3 || rx2 < -1e-3 || rx3 < -1e-3 ||
            ry0 < -1e-3 || ry1 < -1e-3 || ry2 < -1e-3 || ry3 < -1e-3)
            return false;
        lrx = fmax(fmax(rx0, rx1), fmax(rx2, rx3));
        lry = fmax(fmax(ry0, ry1), fmax(ry2, ry3));
        uniform_radii =
            fabs(rx0 - lrx) <= 1e-3 && fabs(rx1 - lrx) <= 1e-3 &&
            fabs(rx2 - lrx) <= 1e-3 && fabs(rx3 - lrx) <= 1e-3 &&
            fabs(ry0 - lry) <= 1e-3 && fabs(ry1 - lry) <= 1e-3 &&
            fabs(ry2 - lry) <= 1e-3 && fabs(ry3 - lry) <= 1e-3;
    } else {
        return false;
    }
    double p1x = ctm->xx * lx1 + ctm->x0, p2x = ctm->xx * lx2 + ctm->x0;
    double p1y = ctm->yy * ly1 + ctm->y0, p2y = ctm->yy * ly2 + ctm->y0;
    out->ox1 = fmin(p1x, p2x);
    out->ox2 = fmax(p1x, p2x);
    out->oy1 = fmin(p1y, p2y);
    out->oy2 = fmax(p1y, p2y);
    out->rx = lrx * fabs(ctm->xx) + 1.0;
    out->ry = lry * fabs(ctm->yy) + 1.0;
    if (out_uniform) *out_uniform = uniform_radii;
    return isfinite(out->ox1) && isfinite(out->oy1) && isfinite(out->ox2) && isfinite(out->oy2);
}

static inline uint32_t premul_over(uint32_t dst, uint32_t src)
{
    if (!src) return dst;
    uint32_t sa = src >> 24;
    if (!dst || sa == 255u) return src;
    uint32_t inv = 255u - sa;
    uint32_t rb0 = (dst & 0x00ff00ffu) * inv + 0x00800080u;
    uint32_t rb = ((rb0 + ((rb0 >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
    uint32_t ag0 = ((dst >> 8) & 0x00ff00ffu) * inv + 0x00800080u;
    uint32_t ag = ((ag0 + ((ag0 >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
    return src + rb + (ag << 8);
}

static void blend_const_span(uint32_t *row, int x0, int x1, uint32_t src)
{
    if (!src || x0 >= x1) return;
    uint32_t sa = src >> 24;
    if (sa == 255u) {
        for (int x = x0; x < x1; ++x) row[x] = src;
        return;
    }
    uint32_t inv = 255u - sa;
    for (int x = x0; x < x1; ++x) {
        uint32_t dst = row[x];
        if (!dst) {
            row[x] = src;
        } else {
            uint32_t rb0 = (dst & 0x00ff00ffu) * inv + 0x00800080u;
            uint32_t rb = ((rb0 + ((rb0 >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
            uint32_t ag0 = ((dst >> 8) & 0x00ff00ffu) * inv + 0x00800080u;
            uint32_t ag = ((ag0 + ((ag0 >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
            row[x] = src + rb + (ag << 8);
        }
    }
}

/* Fast concentric radial gradient fill for axis-aligned rectangles.
 * Eliminates Pixman's per-pixel double-precision quadratic discriminant,
 * skips fully transparent outer regions, and uses a 512-entry premul LUT. */
typedef struct {
    uint32_t *pixels;
    int stride_px;
    int ix0, ix1, iy0;
    const uint32_t *lut;
    const uint32_t *inner_lut;
    uint32_t c_inner, c_outer;
    bool use_d2_lut;
    double r0_sq_d, dr2_d;
    float r0_f, r0_sq, r1_sq, inv_dr, inv_dr2, step_x;
    float inner_r0_f, inner_r0_sq, inner_inv_dr;
    double cx_pat, cy_pat, inv_mxx;
    cairo_matrix_t M;
} FastRadialJob;

static void fast_radial_rows(const FastRadialJob *j, int y_start, int y_end)
{
    enum { LUT_N = 1024 };
    const cairo_matrix_t M = j->M;
    const uint32_t *lut = j->lut;
    const uint32_t c_inner = j->c_inner, c_outer = j->c_outer;
    const int ix0 = j->ix0, ix1 = j->ix1, stride_px = j->stride_px;
    const float r0_f = j->r0_f, r0_sq = j->r0_sq, r1_sq = j->r1_sq;
    const float inv_dr = j->inv_dr, inv_dr2 = j->inv_dr2, step_x = j->step_x;
    const double cx_pat = j->cx_pat, cy_pat = j->cy_pat, inv_mxx = j->inv_mxx;
    const double r0_sq_d = j->r0_sq_d, dr2_d = j->dr2_d;
    const bool use_d2_lut = j->use_d2_lut;

    for (int py = y_start; py < y_end; ++py) {
        uint32_t *row = j->pixels + py * stride_px;
        float dy = (float)(M.yy * ((double)py + 0.5) + M.y0 - cy_pat);
        float dy2 = dy * dy;
        if (dy2 >= r1_sq) {
            blend_const_span(row, ix0, ix1, c_outer);
            continue;
        }
        double max_dx = sqrt((double)r1_sq - (double)dy2);
        double p_lo = (cx_pat - max_dx - M.x0) * inv_mxx - 0.5;
        double p_hi = (cx_pat + max_dx - M.x0) * inv_mxx - 0.5;
        if (p_lo > p_hi) { double tmp = p_lo; p_lo = p_hi; p_hi = tmp; }
        int sx0 = (int)floor(p_lo);
        int sx1 = (int)ceil(p_hi) + 1;
        if (sx0 < ix0) sx0 = ix0;
        if (sx0 > ix1) sx0 = ix1;
        if (sx1 < sx0) sx1 = sx0;
        if (sx1 > ix1) sx1 = ix1;

        if (c_outer) {
            blend_const_span(row, ix0, sx0, c_outer);
            blend_const_span(row, sx1, ix1, c_outer);
        }

        float dx = (float)(M.xx * ((double)sx0 + 0.5) + M.x0 - cx_pat);
        if (use_d2_lut) {
            int in0 = sx0, in1 = sx0;
            if (dy2 < r0_sq) {
                double max_in = sqrt((double)r0_sq - (double)dy2);
                double ilo = (cx_pat - max_in - M.x0) * inv_mxx - 0.5;
                double ihi = (cx_pat + max_in - M.x0) * inv_mxx - 0.5;
                if (ilo > ihi) { double tmp = ilo; ilo = ihi; ihi = tmp; }
                in0 = (int)ceil(ilo);
                in1 = (int)floor(ihi) + 1;
                if (in0 < sx0) in0 = sx0; if (in0 > sx1) in0 = sx1;
                if (in1 < in0) in1 = in0; if (in1 > sx1) in1 = sx1;
                if (!j->inner_lut) {
                    blend_const_span(row, in0, in1, c_inner);
                } else if (in0 < in1) {
                    enum { INNER_N = 128 };
                    float idx_dx = (float)(M.xx * ((double)in0 + 0.5) + M.x0 - cx_pat);
                    for (int px = in0; px < in1; ++px) {
                        float d2 = idx_dx * idx_dx + dy2;
                        idx_dx += step_x;
                        uint32_t src;
                        if (d2 <= j->inner_r0_sq) {
                            src = c_inner;
                        } else {
                            float dist;
#if defined(__arm__) && defined(__VFP_FP__) && !defined(__SOFTFP__)
                            __asm__("vsqrt.f32 %0, %1" : "=t"(dist) : "t"(d2));
#else
                            dist = sqrtf(d2);
#endif
                            float fi = (dist - j->inner_r0_f) * j->inner_inv_dr + 0.5f;
                            unsigned ii = fi <= 0.0f ? 0u : fi >= (float)INNER_N ? (unsigned)INNER_N : (unsigned)fi;
                            src = j->inner_lut[ii];
                        }
                        if (src) {
                            uint32_t dst = row[px];
                            row[px] = (!dst || (src >> 24) == 255u) ? src : premul_over(dst, src);
                        }
                    }
                }
            }
            double scale_q = (double)((int64_t)LUT_N << 16) / dr2_d;
            double ddu_d = 2.0 * M.xx * M.xx * scale_q;
            bool fd_safe = fabs(ddu_d) < 1e7 && (double)(sx1 - sx0) * fabs(ddu_d) < 5e8;
            int spans[2][2] = { { sx0, in0 }, { in1, sx1 } };
            for (int sp = 0; sp < 2; ++sp) {
                int ax0 = spans[sp][0], ax1 = spans[sp][1];
                if (ax0 >= ax1) continue;
                if (fd_safe) {
                    double dx0 = M.xx * ((double)ax0 + 0.5) + M.x0 - cx_pat;
                    int32_t u = (int32_t)llround((dx0 * dx0 + (double)dy2 - r0_sq_d) * scale_q + 32768.0);
                    int32_t du = (int32_t)llround((2.0 * dx0 * M.xx + M.xx * M.xx) * scale_q);
                    int32_t ddu = (int32_t)llround(ddu_d);
                    for (int px = ax0; px < ax1; ++px) {
                        int32_t idx = u >> 16;
                        u += du;
                        du += ddu;
                        uint32_t src = idx <= 0 ? c_inner : idx >= LUT_N ? c_outer : lut[idx];
                        if (src) {
                            uint32_t dst = row[px];
                            row[px] = (!dst || (src >> 24) == 255u) ? src : premul_over(dst, src);
                        }
                    }
                } else {
                    float fdx = (float)(M.xx * ((double)ax0 + 0.5) + M.x0 - cx_pat);
                    for (int px = ax0; px < ax1; ++px) {
                        float d2 = fdx * fdx + dy2;
                        fdx += step_x;
                        uint32_t src;
                        if (d2 <= r0_sq) src = c_inner;
                        else if (d2 >= r1_sq) src = c_outer;
                        else {
                            unsigned idx = (unsigned)((d2 - r0_sq) * inv_dr2 + 0.5f);
                            if (idx > (unsigned)LUT_N) idx = (unsigned)LUT_N;
                            src = lut[idx];
                        }
                        if (src) {
                            uint32_t dst = row[px];
                            row[px] = (!dst || (src >> 24) == 255u) ? src : premul_over(dst, src);
                        }
                    }
                }
            }
        } else {
            for (int px = sx0; px < sx1; ++px) {
                float d2 = dx * dx + dy2;
                dx += step_x;
                uint32_t src;
                if (d2 <= r0_sq) {
                    src = c_inner;
                } else if (d2 >= r1_sq) {
                    src = c_outer;
                } else {
                    float dist;
#if defined(__arm__) && defined(__VFP_FP__) && !defined(__SOFTFP__)
                    __asm__("vsqrt.f32 %0, %1" : "=t"(dist) : "t"(d2));
#else
                    dist = sqrtf(d2);
#endif
                    float idx_f = (dist - r0_f) * inv_dr + 0.5f;
                    unsigned idx = idx_f <= 0.0f ? 0u : idx_f >= (float)LUT_N ? (unsigned)LUT_N : (unsigned)idx_f;
                    src = lut[idx];
                }
                if (src) {
                    uint32_t dst = row[px];
                    if (!dst || (src >> 24) == 255u) row[px] = src;
                    else row[px] = premul_over(dst, src);
                }
            }
        }
    }
}

static void fast_radial_slice(void *user, uint32_t begin, uint32_t end, uint32_t worker_id)
{
    (void)worker_id;
    const FastRadialJob *j = (const FastRadialJob *)user;
    fast_radial_rows(j, j->iy0 + (int)begin, j->iy0 + (int)end);
}

static bool try_fast_concentric_radial(Aster *owner, const CairoState *state, cairo_t *cr, const AsterPath *p,
                                       const AsterBrush *b, double alpha)
{
    if (!p || !b || b->kind != ASTER_BRUSH_RADIAL || b->stop_count < 2 || !b->stops)
        return false;
    if (cairo_get_operator(cr) != CAIRO_OPERATOR_OVER) return false;

    const AsterGradientOptions *o = b->gradient;
    if (o && o->spread != ASTER_SPREAD_PAD) return false;
    double fx = (o && o->has_focal) ? o->focal_x : b->x1;
    double fy = (o && o->has_focal) ? o->focal_y : b->y1;
    double r0 = (o && o->has_focal) ? o->focal_radius : 0.0;
    double r1 = b->radius;
    if (fabs(fx - b->x1) > 1e-6 || fabs(fy - b->y1) > 1e-6 || !(r1 > r0) || r0 < 0.0)
        return false;
    /* Fall back to Cairo if there are hard color-stop discontinuities. */
    for (size_t k = 0; k + 1 < b->stop_count; ++k) {
        if (b->stops[k + 1].offset - b->stops[k].offset < 1e-4f) return false;
    }

    cairo_surface_t *surf = cairo_get_group_target(cr);
    if (!surf || (state && surf != state->active_cairo_surface) ||
        cairo_surface_get_type(surf) != CAIRO_SURFACE_TYPE_IMAGE ||
        cairo_image_surface_get_format(surf) != CAIRO_FORMAT_ARGB32)
        return false;
    unsigned char *data = cairo_image_surface_get_data(surf);
    int sw = cairo_image_surface_get_width(surf);
    int sh = cairo_image_surface_get_height(surf);
    int stride = cairo_image_surface_get_stride(surf);
    if (!data || sw <= 0 || sh <= 0 || (stride & 3) != 0) return false;
    double dox = 0.0, doy = 0.0;
    cairo_surface_get_device_offset(surf, &dox, &doy);
    if (fabs(dox) > 1e-6 || fabs(doy) > 1e-6) return false;

    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);
    DeviceRoundClip drc;
    if (!extract_device_round_clip(p, &ctm, &drc, NULL) || drc.rx > 1.001 || drc.ry > 1.001)
        return false;

    /* Compute device -> pattern affine matrix M = inv(grad_xform) * inv(ctm). */
    cairo_matrix_t inv_ctm = ctm;
    if (cairo_matrix_invert(&inv_ctm) != CAIRO_STATUS_SUCCESS) return false;
    cairo_matrix_t M = inv_ctm;
    if (o && o->has_transform) {
        AsterTransform t = o->transform;
        cairo_matrix_t ginv = { t.a, t.b, t.c, t.d, t.e, t.f };
        if (cairo_matrix_invert(&ginv) != CAIRO_STATUS_SUCCESS) return false;
        cairo_matrix_multiply(&M, &inv_ctm, &ginv);
    }
    if (fabs(M.xy) > 1e-6 || fabs(M.yx) > 1e-6 || fabs(M.xx) < 1e-9 || fabs(M.yy) < 1e-9 ||
        !isfinite(M.xx) || !isfinite(M.yy) || !isfinite(M.x0) || !isfinite(M.y0))
        return false;

    /* Clip rectangle intersection. */
    double cx1 = 0.0, cy1 = 0.0, cx2 = (double)sw, cy2 = (double)sh;
    cairo_rectangle_list_t *clips = cairo_copy_clip_rectangle_list(cr);
    if (!clips) return false;
    if (clips->status != CAIRO_STATUS_SUCCESS || clips->num_rectangles > 1) {
        cairo_rectangle_list_destroy(clips);
        return false;
    }
    if (clips->num_rectangles == 0) {
        cairo_rectangle_list_destroy(clips);
        return true;
    }
    cairo_rectangle_t ur = clips->rectangles[0];
    cairo_rectangle_list_destroy(clips);
    double p1x = ctm.xx * ur.x + ctm.x0;
    double p2x = ctm.xx * (ur.x + ur.width) + ctm.x0;
    double p1y = ctm.yy * ur.y + ctm.y0;
    double p2y = ctm.yy * (ur.y + ur.height) + ctm.y0;
    cx1 = fmax(cx1, fmin(p1x, p2x));
    cx2 = fmin(cx2, fmax(p1x, p2x));
    cy1 = fmax(cy1, fmin(p1y, p2y));
    cy2 = fmin(cy2, fmax(p1y, p2y));

    double x1 = fmax(drc.ox1, cx1), x2 = fmin(drc.ox2, cx2);
    double y1 = fmax(drc.oy1, cy1), y2 = fmin(drc.oy2, cy2);
    if (x2 <= x1 || y2 <= y1) return true;
    if (fabs(x1 - round(x1)) > 1e-3 || fabs(x2 - round(x2)) > 1e-3 ||
        fabs(y1 - round(y1)) > 1e-3 || fabs(y2 - round(y2)) > 1e-3)
        return false;

    int ix0 = (int)llround(x1), ix1 = (int)llround(x2);
    int iy0 = (int)llround(y1), iy1 = (int)llround(y2);
    if (ix0 < 0) ix0 = 0; if (ix1 > sw) ix1 = sw;
    if (iy0 < 0) iy0 = 0; if (iy1 > sh) iy1 = sh;
    if (ix0 >= ix1 || iy0 >= iy1) return true;

    /* Build premultiplied ARGB32 color ramp LUT.
     * Index the outer annulus [r_split^2, r1^2] directly by d^2 (99.36%+ of disk area)
     * so the inner loop uses pure integer forward-differencing with ZERO sqrtf().
     * When r0 < 0.08*r1, a tiny 128-entry linear-r inner_lut keeps exact precision inside r < 0.08*r1. */
    enum { LUT_N = 1024, INNER_N = 128 };
    uint32_t lut[LUT_N + 1];
    uint32_t inner_lut_buf[INNER_N + 1];
    bool need_inner = (r0 < 0.08 * r1);
    double r_split = need_inner ? (0.08 * r1) : r0;
    bool use_d2_lut = true;
    double r0_sq_d = r_split * r_split, r1_sq_d = r1 * r1, dr2_d = r1_sq_d - r0_sq_d;
    size_t sc = b->stop_count;
    size_t seg = 0;
    for (unsigned i = 0; i <= LUT_N; ++i) {
        double r = sqrt(r0_sq_d + dr2_d * ((double)i / (double)LUT_N));
        double u = (r - r0) / (r1 - r0);
        double pa, pr, pg, pb;
        if (u <= b->stops[0].offset) {
            AsterColor c = b->stops[0].color;
            pa = c.a * alpha;
            pr = c.r * pa / 255.0; pg = c.g * pa / 255.0; pb = c.b * pa / 255.0;
        } else if (u >= b->stops[sc - 1].offset) {
            AsterColor c = b->stops[sc - 1].color;
            pa = c.a * alpha;
            pr = c.r * pa / 255.0; pg = c.g * pa / 255.0; pb = c.b * pa / 255.0;
        } else {
            while (seg + 2 < sc && u > b->stops[seg + 1].offset) ++seg;
            double o0 = b->stops[seg].offset, o1 = b->stops[seg + 1].offset;
            double f = (o1 > o0) ? (u - o0) / (o1 - o0) : 0.0;
            AsterColor c0 = b->stops[seg].color, c1 = b->stops[seg + 1].color;
            double a0 = c0.a * alpha, a1 = c1.a * alpha;
            double sr = c0.r + (c1.r - c0.r) * f;
            double sg = c0.g + (c1.g - c0.g) * f;
            double sb = c0.b + (c1.b - c0.b) * f;
            pa = a0 + (a1 - a0) * f;
            pr = sr * pa / 255.0;
            pg = sg * pa / 255.0;
            pb = sb * pa / 255.0;
        }
        uint32_t qa = pa <= 0.0 ? 0u : pa >= 255.0 ? 255u : (uint32_t)(pa + 0.5);
        uint32_t qr = pr <= 0.0 ? 0u : pr >= 255.0 ? 255u : (uint32_t)(pr + 0.5);
        uint32_t qg = pg <= 0.0 ? 0u : pg >= 255.0 ? 255u : (uint32_t)(pg + 0.5);
        uint32_t qb = pb <= 0.0 ? 0u : pb >= 255.0 ? 255u : (uint32_t)(pb + 0.5);
        if (qr > qa) qr = qa; if (qg > qa) qg = qa; if (qb > qa) qb = qa;
        lut[i] = (qa << 24) | (qr << 16) | (qg << 8) | qb;
    }
    if (need_inner) {
        size_t iseg = 0;
        for (unsigned i = 0; i <= INNER_N; ++i) {
            double r = r0 + (r_split - r0) * ((double)i / (double)INNER_N);
            double u = (r - r0) / (r1 - r0);
            double pa, pr, pg, pb;
            if (u <= b->stops[0].offset) {
                AsterColor c = b->stops[0].color;
                pa = c.a * alpha;
                pr = c.r * pa / 255.0; pg = c.g * pa / 255.0; pb = c.b * pa / 255.0;
            } else if (u >= b->stops[sc - 1].offset) {
                AsterColor c = b->stops[sc - 1].color;
                pa = c.a * alpha;
                pr = c.r * pa / 255.0; pg = c.g * pa / 255.0; pb = c.b * pa / 255.0;
            } else {
                while (iseg + 2 < sc && u > b->stops[iseg + 1].offset) ++iseg;
                double o0 = b->stops[iseg].offset, o1 = b->stops[iseg + 1].offset;
                double f = (o1 > o0) ? (u - o0) / (o1 - o0) : 0.0;
                AsterColor c0 = b->stops[iseg].color, c1 = b->stops[iseg + 1].color;
                double a0 = c0.a * alpha, a1 = c1.a * alpha;
                double sr = c0.r + (c1.r - c0.r) * f;
                double sg = c0.g + (c1.g - c0.g) * f;
                double sb = c0.b + (c1.b - c0.b) * f;
                pa = a0 + (a1 - a0) * f;
                pr = sr * pa / 255.0;
                pg = sg * pa / 255.0;
                pb = sb * pa / 255.0;
            }
            uint32_t qa = pa <= 0.0 ? 0u : pa >= 255.0 ? 255u : (uint32_t)(pa + 0.5);
            uint32_t qr = pr <= 0.0 ? 0u : pr >= 255.0 ? 255u : (uint32_t)(pr + 0.5);
            uint32_t qg = pg <= 0.0 ? 0u : pg >= 255.0 ? 255u : (uint32_t)(pg + 0.5);
            uint32_t qb = pb <= 0.0 ? 0u : pb >= 255.0 ? 255u : (uint32_t)(pb + 0.5);
            if (qr > qa) qr = qa; if (qg > qa) qg = qa; if (qb > qa) qb = qa;
            inner_lut_buf[i] = (qa << 24) | (qr << 16) | (qg << 8) | qb;
        }
    }
    uint32_t c_inner = need_inner ? inner_lut_buf[0] : lut[0];
    uint32_t c_outer = lut[LUT_N];

    cairo_surface_flush(surf);
    int stride_px = stride >> 2;
    uint32_t *pixels = (uint32_t *)data;
    float r0_f = (float)r_split, r1_f = (float)r1;
    float r0_sq = r0_f * r0_f, r1_sq = r1_f * r1_f;
    float inv_dr = (float)LUT_N / (r1_f - r0_f);
    float inv_dr2 = (float)LUT_N / (r1_sq - r0_sq);
    float inner_r0_f = (float)r0;
    float inner_inv_dr = need_inner ? ((float)INNER_N / (float)(r_split - r0)) : 0.0f;
    float step_x = (float)M.xx;
    double cx_pat = b->x1, cy_pat = b->y1;
    double inv_mxx = 1.0 / M.xx;

    FastRadialJob job = {
        .pixels = pixels,
        .stride_px = stride_px,
        .ix0 = ix0,
        .ix1 = ix1,
        .iy0 = iy0,
        .lut = lut,
        .inner_lut = need_inner ? inner_lut_buf : NULL,
        .c_inner = c_inner,
        .c_outer = c_outer,
        .use_d2_lut = use_d2_lut,
        .r0_sq_d = r0_sq_d,
        .dr2_d = dr2_d,
        .r0_f = r0_f,
        .r0_sq = r0_sq,
        .r1_sq = r1_sq,
        .inv_dr = inv_dr,
        .inv_dr2 = inv_dr2,
        .step_x = step_x,
        .inner_r0_f = inner_r0_f,
        .inner_r0_sq = inner_r0_f * inner_r0_f,
        .inner_inv_dr = inner_inv_dr,
        .cx_pat = cx_pat,
        .cy_pat = cy_pat,
        .inv_mxx = inv_mxx,
        .M = M,
    };
    uint32_t rows = (uint32_t)(iy1 - iy0);
    if (rows >= 32u && (uint64_t)(ix1 - ix0) * (uint64_t)rows >= 8192u &&
        aster_parallel_workers(owner) > 1u) {
        aster_parallel_for(owner, rows, 16u, fast_radial_slice, &job);
    } else {
        fast_radial_rows(&job, iy0, iy1);
    }
    cairo_surface_mark_dirty(surf);
    return true;
}

static inline float fast_sqrtf(float x)
{
#if defined(__arm__) && defined(__VFP_FP__) && !defined(__SOFTFP__)
    float res;
    __asm__("vsqrt.f32 %0, %1" : "=t"(res) : "t"(x));
    return res;
#else
    return sqrtf(x);
#endif
}

static inline uint32_t scale_premul_cov(uint32_t c, uint32_t cov)
{
    if (cov >= 255u) return c;
    if (!cov) return 0u;
    uint32_t rb0 = (c & 0x00ff00ffu) * cov + 0x00800080u;
    uint32_t rb = ((rb0 + ((rb0 >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
    uint32_t ag0 = ((c >> 8) & 0x00ff00ffu) * cov + 0x00800080u;
    uint32_t ag = ((ag0 + ((ag0 >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
    return rb | (ag << 8);
}

static inline uint32_t pack_premul_color(AsterColor c, double alpha)
{
    double pa = c.a * alpha;
    if (pa <= 0.0) return 0u;
    if (pa > 255.0) pa = 255.0;
    double pr = c.r * pa / 255.0, pg = c.g * pa / 255.0, pb = c.b * pa / 255.0;
    uint32_t qa = (uint32_t)(pa + 0.5);
    uint32_t qr = (uint32_t)(pr + 0.5), qg = (uint32_t)(pg + 0.5), qb = (uint32_t)(pb + 0.5);
    if (qr > qa) qr = qa; if (qg > qa) qg = qa; if (qb > qa) qb = qa;
    return (qa << 24) | (qr << 16) | (qg << 8) | qb;
}

static bool get_simple_image_clip(const CairoState *state, cairo_t *cr, cairo_surface_t **out_surf,
                                  uint32_t **out_pixels, int *out_sw, int *out_sh, int *out_stride_px,
                                  int *out_cx0, int *out_cy0, int *out_cx1, int *out_cy1,
                                  cairo_matrix_t *out_ctm)
{
    if (cairo_get_operator(cr) != CAIRO_OPERATOR_OVER) return false;
    cairo_surface_t *surf = cairo_get_group_target(cr);
    if (!surf || (state && surf != state->active_cairo_surface) ||
        cairo_surface_get_type(surf) != CAIRO_SURFACE_TYPE_IMAGE ||
        cairo_image_surface_get_format(surf) != CAIRO_FORMAT_ARGB32)
        return false;
    unsigned char *data = cairo_image_surface_get_data(surf);
    int sw = cairo_image_surface_get_width(surf);
    int sh = cairo_image_surface_get_height(surf);
    int stride = cairo_image_surface_get_stride(surf);
    if (!data || sw <= 0 || sh <= 0 || (stride & 3) != 0) return false;
    double dox = 0.0, doy = 0.0;
    cairo_surface_get_device_offset(surf, &dox, &doy);
    if (fabs(dox) > 1e-6 || fabs(doy) > 1e-6) return false;

    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);
    if (fabs(ctm.xy) > 1e-6 || fabs(ctm.yx) > 1e-6 || fabs(ctm.xx) < 1e-6 || fabs(ctm.yy) < 1e-6)
        return false;
    if (fabs(fabs(ctm.xx) - fabs(ctm.yy)) > 1e-4 * fmax(fabs(ctm.xx), fabs(ctm.yy)))
        return false;

    double cx1 = 0.0, cy1 = 0.0, cx2 = (double)sw, cy2 = (double)sh;
    cairo_rectangle_list_t *clips = cairo_copy_clip_rectangle_list(cr);
    if (!clips) return false;
    if (clips->status != CAIRO_STATUS_SUCCESS || clips->num_rectangles > 1) {
        cairo_rectangle_list_destroy(clips);
        return false;
    }
    if (clips->num_rectangles == 0) {
        cairo_rectangle_list_destroy(clips);
        *out_surf = surf;
        *out_cx0 = *out_cx1 = *out_cy0 = *out_cy1 = 0;
        *out_ctm = ctm;
        return true;
    }
    cairo_rectangle_t ur = clips->rectangles[0];
    cairo_rectangle_list_destroy(clips);
    double p1x = ctm.xx * ur.x + ctm.x0, p2x = ctm.xx * (ur.x + ur.width) + ctm.x0;
    double p1y = ctm.yy * ur.y + ctm.y0, p2y = ctm.yy * (ur.y + ur.height) + ctm.y0;
    cx1 = fmax(cx1, fmin(p1x, p2x)); cx2 = fmin(cx2, fmax(p1x, p2x));
    cy1 = fmax(cy1, fmin(p1y, p2y)); cy2 = fmin(cy2, fmax(p1y, p2y));
    if (fabs(cx1 - round(cx1)) > 1e-3 || fabs(cx2 - round(cx2)) > 1e-3 ||
        fabs(cy1 - round(cy1)) > 1e-3 || fabs(cy2 - round(cy2)) > 1e-3)
        return false;

    *out_surf = surf;
    *out_pixels = (uint32_t *)data;
    *out_sw = sw; *out_sh = sh; *out_stride_px = stride >> 2;
    *out_cx0 = (int)llround(cx1); *out_cy0 = (int)llround(cy1);
    *out_cx1 = (int)llround(cx2); *out_cy1 = (int)llround(cy2);
    *out_ctm = ctm;
    return true;
}

/* Fast analytical AA rasterizer for single-segment solid strokes (e.g. ticks, orbit segments). */
static bool try_fast_line_stroke(const CairoState *state, cairo_t *cr, const AsterPath *p, const AsterPathStyle *s, double alpha)
{
    if (!p || p->count != 2 || p->commands[0].op != ASTER_MOVE || p->commands[1].op != ASTER_LINE)
        return false;
    if (s->dash || s->stroke.kind != ASTER_BRUSH_SOLID || s->stroke_width <= 0.0f)
        return false;
    if (s->cap != ASTER_CAP_ROUND && s->cap != ASTER_CAP_BUTT && s->cap != ASTER_CAP_SQUARE)
        return false;

    cairo_surface_t *surf = NULL;
    uint32_t *pixels = NULL;
    int sw = 0, sh = 0, stride_px = 0, cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
    cairo_matrix_t ctm;
    if (!get_simple_image_clip(state, cr, &surf, &pixels, &sw, &sh, &stride_px, &cx0, &cy0, &cx1, &cy1, &ctm))
        return false;
    if (cx0 >= cx1 || cy0 >= cy1) return true;

    uint32_t col = pack_premul_color(s->stroke.color, alpha);
    if (!col) return true;

    double scale = fabs(ctm.xx);
    double ax = ctm.xx * p->commands[0].p[0] + ctm.x0;
    double ay = ctm.yy * p->commands[0].p[1] + ctm.y0;
    double bx = ctm.xx * p->commands[1].p[0] + ctm.x0;
    double by = ctm.yy * p->commands[1].p[1] + ctm.y0;
    double hw = 0.5 * (double)s->stroke_width * scale;
    if (!isfinite(ax) || !isfinite(ay) || !isfinite(bx) || !isfinite(by) || !(hw > 0.0))
        return false;

    double dx = bx - ax, dy = by - ay;
    double len2 = dx * dx + dy * dy;
    if (len2 < 1e-8) {
        if (s->cap != ASTER_CAP_ROUND) return false;
        /* Degenerate round-cap segment is a solid circle at (ax, ay) with radius hw. */
        float r = (float)hw;
        float ro = r + 0.5f, ri = r > 0.5f ? r - 0.5f : 0.0f;
        float ro2 = ro * ro, ri2 = ri * ri;
        float max_cov = r < 0.5f ? 2.0f * r : 1.0f;
        int x0 = (int)floor(ax - ro - 1.0), x1 = (int)ceil(ax + ro + 1.0);
        int y0 = (int)floor(ay - ro - 1.0), y1 = (int)ceil(ay + ro + 1.0);
        if (x0 < cx0) x0 = cx0; if (x1 > cx1) x1 = cx1;
        if (y0 < cy0) y0 = cy0; if (y1 > cy1) y1 = cy1;
        if (x0 >= x1 || y0 >= y1) return true;
        cairo_surface_flush(surf);
        for (int py = y0; py < y1; ++py) {
            float fy = (float)((double)py + 0.5 - ay);
            float fy2 = fy * fy;
            if (fy2 >= ro2) continue;
            uint32_t *row = pixels + py * stride_px;
            for (int px = x0; px < x1; ++px) {
                float fx = (float)((double)px + 0.5 - ax);
                float d2 = fx * fx + fy2;
                if (d2 >= ro2) continue;
                uint32_t src = col;
                if (d2 > ri2 || ri == 0.0f) {
                    float cov = ro - fast_sqrtf(d2);
                    if (cov <= 0.0f) continue;
                    if (cov > max_cov) cov = max_cov;
                    src = scale_premul_cov(col, (uint32_t)(cov * 255.0f + 0.5f));
                }
                row[px] = premul_over(row[px], src);
            }
        }
        cairo_surface_mark_dirty(surf);
        return true;
    }

    double pad = hw + 1.5;
    int x0 = (int)floor(fmin(ax, bx) - pad), x1 = (int)ceil(fmax(ax, bx) + pad);
    int y0 = (int)floor(fmin(ay, by) - pad), y1 = (int)ceil(fmax(ay, by) + pad);
    if (x0 < cx0) x0 = cx0; if (x1 > cx1) x1 = cx1;
    if (y0 < cy0) y0 = cy0; if (y1 > cy1) y1 = cy1;
    if (x0 >= x1 || y0 >= y1) return true;

    cairo_surface_flush(surf);
    float fax = (float)ax, fay = (float)ay;
    float fdx = (float)dx, fdy = (float)dy;
    float fhw = (float)hw;
    float ro = fhw + 0.5f;
    float ri = fhw > 0.5f ? fhw - 0.5f : 0.0f;
    float ro2 = ro * ro, ri2 = ri * ri;
    float max_cov = fhw < 0.5f ? 2.0f * fhw : 1.0f;

    if (s->cap == ASTER_CAP_ROUND) {
        float inv_len2 = 1.0f / (float)len2;
        for (int py = y0; py < y1; ++py) {
            float ry = ((float)py + 0.5f) - fay;
            uint32_t *row = pixels + py * stride_px;
            for (int px = x0; px < x1; ++px) {
                float rx = ((float)px + 0.5f) - fax;
                float t = (rx * fdx + ry * fdy) * inv_len2;
                if (t < 0.0f) t = 0.0f;
                else if (t > 1.0f) t = 1.0f;
                float ex = rx - t * fdx;
                float ey = ry - t * fdy;
                float d2 = ex * ex + ey * ey;
                if (d2 >= ro2) continue;
                uint32_t src = col;
                if (d2 > ri2 || ri == 0.0f) {
                    float cov = ro - fast_sqrtf(d2);
                    if (cov <= 0.0f) continue;
                    if (cov > max_cov) cov = max_cov;
                    src = scale_premul_cov(col, (uint32_t)(cov * 255.0f + 0.5f));
                }
                row[px] = premul_over(row[px], src);
            }
        }
    } else {
        float len = fast_sqrtf((float)len2);
        float inv_len = 1.0f / len;
        float ux = fdx * inv_len, uy = fdy * inv_len;
        float half_len = 0.5f * len + (s->cap == ASTER_CAP_SQUARE ? fhw : 0.0f);
        float mx = 0.5f * (float)(ax + bx), my = 0.5f * (float)(ay + by);
        float max_along = half_len < 0.5f ? 2.0f * half_len : 1.0f;
        for (int py = y0; py < y1; ++py) {
            float ry = ((float)py + 0.5f) - my;
            uint32_t *row = pixels + py * stride_px;
            for (int px = x0; px < x1; ++px) {
                float rx = ((float)px + 0.5f) - mx;
                float along = fabsf(rx * ux + ry * uy);
                if (along >= half_len + 0.5f) continue;
                float perp = fabsf(rx * uy - ry * ux);
                if (perp >= ro) continue;
                float ca = half_len + 0.5f - along;
                if (ca > max_along) ca = max_along;
                float cp = ro - perp;
                if (cp > max_cov) cp = max_cov;
                float cov = ca * cp;
                if (cov <= 0.0f) continue;
                uint32_t src = cov >= 0.998f ? col : scale_premul_cov(col, (uint32_t)(cov * 255.0f + 0.5f));
                row[px] = premul_over(row[px], src);
            }
        }
    }
    cairo_surface_mark_dirty(surf);
    return true;
}

typedef struct {
    uint32_t *pixels;
    int stride_px;
    int ix0, ix1, iy0;
    const uint32_t *lut;
    uint32_t c_start, c_end;
    bool all_opaque;
    double t_origin, dt_dx, dt_dy;
    double cx, cy, ix, iy, rx, ry;
    int corner_top_end, corner_bot_start;
    int corner_left_end, corner_right_start;
} FastLinearJob;

static inline void linear_blend_px(uint32_t *dst_p, uint32_t src, uint32_t cov)
{
    if (cov == 0u || src == 0u) return;
    if (cov < 255u) src = scale_premul_cov(src, cov);
    if (!src) return;
    uint32_t dst = *dst_p;
    if (!dst || (src >> 24) == 255u) *dst_p = src;
    else *dst_p = premul_over(dst, src);
}

static inline float linear_corner_sdf(float ax, float ay, float rx, float ry)
{
    if (rx <= 0.5f && ry <= 0.5f) return fmaxf(ax, ay);
    float qx = ax > 0.0f ? ax : 0.0f;
    float qy = ay > 0.0f ? ay : 0.0f;
    if (qx <= 0.0f && qy <= 0.0f) return fmaxf(ax - rx, ay - ry);
    if (fabsf(rx - ry) <= 0.5f) return fast_sqrtf(qx * qx + qy * qy) - rx;
    float nx = qx / rx, ny = qy / ry;
    float d = fast_sqrtf(nx * nx + ny * ny);
    float gx = nx / rx, gy = ny / ry;
    float gl = fast_sqrtf(gx * gx + gy * gy);
    return gl > 1e-6f ? ((d - 1.0f) * d / gl) : (d - 1.0f) * fminf(rx, ry);
}

static void fast_linear_rows(const FastLinearJob *j, int y_start, int y_end)
{
    enum { LUT_N = 1024 };
    const uint32_t *lut = j->lut;
    const uint32_t c_start = j->c_start, c_end = j->c_end;
    const int ix0 = j->ix0, ix1 = j->ix1, stride_px = j->stride_px;
    const double scale_q = (double)((int64_t)LUT_N << 16);
    const int64_t du = (int64_t)llround(j->dt_dx * scale_q);
    const bool has_r = j->rx > 0.5 || j->ry > 0.5 || j->corner_top_end > j->iy0 || j->corner_left_end > j->ix0;
    const bool all_opaque = j->all_opaque;

    for (int py = y_start; py < y_end; ++py) {
        uint32_t *row = j->pixels + (size_t)py * (size_t)stride_px;
        double t0 = j->t_origin + ((double)py + 0.5) * j->dt_dy + ((double)ix0 + 0.5) * j->dt_dx;
        int64_t u = (int64_t)llround(t0 * scale_q) + 32768;

        bool corner_row = has_r && (py < j->corner_top_end || py >= j->corner_bot_start);
        int mid_lo = corner_row ? (j->corner_left_end > ix0 ? (j->corner_left_end < ix1 ? j->corner_left_end : ix1) : ix0) : ix0;
        int mid_hi = corner_row ? (j->corner_right_start < ix1 ? (j->corner_right_start > mid_lo ? j->corner_right_start : mid_lo) : ix1) : ix1;

        if (corner_row && ix0 < mid_lo) {
            float ay = (float)(fabs(((double)py + 0.5) - j->cy) - j->iy);
            float rxf = (float)j->rx, ryf = (float)j->ry;
            for (int px = ix0; px < mid_lo; ++px) {
                int64_t idx = u >> 16; u += du;
                uint32_t src = idx <= 0 ? c_start : idx >= LUT_N ? c_end : lut[idx];
                float ax = (float)(fabs(((double)px + 0.5) - j->cx) - j->ix);
                float sdf = linear_corner_sdf(ax, ay, rxf, ryf);
                float cov_f = 0.5f - sdf;
                if (cov_f <= 0.0f) continue;
                uint32_t cov = cov_f >= 1.0f ? 255u : (uint32_t)(cov_f * 255.0f + 0.5f);
                linear_blend_px(&row[px], src, cov);
            }
        }

        if (all_opaque) {
            for (int px = mid_lo; px < mid_hi; ++px) {
                int64_t idx = u >> 16; u += du;
                row[px] = idx <= 0 ? c_start : idx >= LUT_N ? c_end : lut[idx];
            }
        } else {
            for (int px = mid_lo; px < mid_hi; ++px) {
                int64_t idx = u >> 16; u += du;
                uint32_t src = idx <= 0 ? c_start : idx >= LUT_N ? c_end : lut[idx];
                if (src) {
                    uint32_t dst = row[px];
                    row[px] = (!dst || (src >> 24) == 255u) ? src : premul_over(dst, src);
                }
            }
        }

        if (corner_row && mid_hi < ix1) {
            float ay = (float)(fabs(((double)py + 0.5) - j->cy) - j->iy);
            float rxf = (float)j->rx, ryf = (float)j->ry;
            for (int px = mid_hi; px < ix1; ++px) {
                int64_t idx = u >> 16; u += du;
                uint32_t src = idx <= 0 ? c_start : idx >= LUT_N ? c_end : lut[idx];
                float ax = (float)(fabs(((double)px + 0.5) - j->cx) - j->ix);
                float sdf = linear_corner_sdf(ax, ay, rxf, ryf);
                float cov_f = 0.5f - sdf;
                if (cov_f <= 0.0f) continue;
                uint32_t cov = cov_f >= 1.0f ? 255u : (uint32_t)(cov_f * 255.0f + 0.5f);
                linear_blend_px(&row[px], src, cov);
            }
        }
    }
}

static void fast_linear_slice(void *user, uint32_t begin, uint32_t end, uint32_t worker_id)
{
    (void)worker_id;
    const FastLinearJob *j = (const FastLinearJob *)user;
    fast_linear_rows(j, j->iy0 + (int)begin, j->iy0 + (int)end);
}

static const char *g_lin_skip_reason = NULL;
static bool try_fast_linear_gradient(Aster *owner, const CairoState *state, cairo_t *cr, const AsterPath *p,
                                     const AsterBrush *b, double alpha)
{
    g_lin_skip_reason = NULL;
    if (!p || !b || b->kind != ASTER_BRUSH_LINEAR || b->stop_count < 2 || !b->stops)
        { g_lin_skip_reason = "args"; return false; }
    if (cairo_get_operator(cr) != CAIRO_OPERATOR_OVER) { g_lin_skip_reason = "op"; return false; }
    const AsterGradientOptions *o = b->gradient;
    if (o && o->spread != ASTER_SPREAD_PAD) { g_lin_skip_reason = "spread"; return false; }
    double gx = b->x2 - b->x1, gy = b->y2 - b->y1;
    double len2 = gx * gx + gy * gy;
    if (!(len2 > 1e-6) || !isfinite(len2)) { g_lin_skip_reason = "len"; return false; }
    for (size_t k = 0; k + 1 < b->stop_count; ++k) {
        if (b->stops[k + 1].offset - b->stops[k].offset < 1e-4f) { g_lin_skip_reason = "disc"; return false; }
    }

    cairo_surface_t *surf = cairo_get_group_target(cr);
    if (!surf || (state && surf != state->active_cairo_surface) ||
        cairo_surface_get_type(surf) != CAIRO_SURFACE_TYPE_IMAGE ||
        cairo_image_surface_get_format(surf) != CAIRO_FORMAT_ARGB32)
        { g_lin_skip_reason = "surf"; return false; }
    unsigned char *data = cairo_image_surface_get_data(surf);
    int sw = cairo_image_surface_get_width(surf);
    int sh = cairo_image_surface_get_height(surf);
    int stride = cairo_image_surface_get_stride(surf);
    if (!data || sw <= 0 || sh <= 0 || (stride & 3) != 0) { g_lin_skip_reason = "data"; return false; }
    double dox = 0.0, doy = 0.0;
    cairo_surface_get_device_offset(surf, &dox, &doy);
    if (fabs(dox) > 1e-6 || fabs(doy) > 1e-6) { g_lin_skip_reason = "devoff"; return false; }

    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);
    DeviceRoundClip drc;
    bool path_uniform = true;
    if (!extract_device_round_clip(p, &ctm, &drc, &path_uniform) || !path_uniform)
        { g_lin_skip_reason = "shape"; return false; }
    /* extract_device_round_clip adds +1.0 conservative margin to rx/ry; recover true radius. */
    double true_rx = drc.rx > 1.0 ? (drc.rx - 1.0) : 0.0;
    double true_ry = drc.ry > 1.0 ? (drc.ry - 1.0) : 0.0;
    drc.rx = true_rx;
    drc.ry = true_ry;

    cairo_matrix_t inv_ctm = ctm;
    if (cairo_matrix_invert(&inv_ctm) != CAIRO_STATUS_SUCCESS) { g_lin_skip_reason = "inv"; return false; }
    cairo_matrix_t M = inv_ctm;
    if (o && o->has_transform) {
        AsterTransform t = o->transform;
        cairo_matrix_t ginv = { t.a, t.b, t.c, t.d, t.e, t.f };
        if (cairo_matrix_invert(&ginv) != CAIRO_STATUS_SUCCESS) { g_lin_skip_reason = "ginv"; return false; }
        cairo_matrix_multiply(&M, &inv_ctm, &ginv);
    }

    double cx1 = 0.0, cy1 = 0.0, cx2 = (double)sw, cy2 = (double)sh;
    cairo_rectangle_list_t *clips = cairo_copy_clip_rectangle_list(cr);
    if (!clips) { g_lin_skip_reason = "clipnull"; return false; }
    if (clips->status == CAIRO_STATUS_SUCCESS) {
        if (clips->num_rectangles > 1) {
            cairo_rectangle_list_destroy(clips);
            g_lin_skip_reason = "clipN";
            return false;
        }
        if (clips->num_rectangles == 0) {
            cairo_rectangle_list_destroy(clips);
            return true;
        }
        cairo_rectangle_t ur = clips->rectangles[0];
        cairo_rectangle_list_destroy(clips);
        double ux[4] = { ur.x, ur.x + ur.width, ur.x + ur.width, ur.x };
        double uy[4] = { ur.y, ur.y, ur.y + ur.height, ur.y + ur.height };
        double cl = 1e30, ct = 1e30, cr_x = -1e30, cb = -1e30;
        for (int k = 0; k < 4; ++k) {
            double dx = ctm.xx * ux[k] + ctm.xy * uy[k] + ctm.x0;
            double dy = ctm.yx * ux[k] + ctm.yy * uy[k] + ctm.y0;
            if (dx < cl) cl = dx; if (dx > cr_x) cr_x = dx;
            if (dy < ct) ct = dy; if (dy > cb) cb = dy;
        }
        cx1 = fmax(cx1, cl); cy1 = fmax(cy1, ct);
        cx2 = fmin(cx2, cr_x); cy2 = fmin(cy2, cb);
    } else {
        cairo_rectangle_list_destroy(clips);
        /* Intersect all axis-aligned rectangular clips in state->round_clips[],
         * and allow at most one actual rounded-corner clip (true_rx/ry > 0.5). */
        if (!state || state->non_round_clip || state->round_clip_count == 0u)
            { g_lin_skip_reason = "rclip_cnt"; return false; }
        bool has_round = false;
        DeviceRoundClip rclip = {0};
        for (unsigned ci = 0; ci < state->round_clip_count; ++ci) {
            DeviceRoundClip rc = state->round_clips[ci];
            rc.rx = rc.rx > 1.0 ? (rc.rx - 1.0) : 0.0;
            rc.ry = rc.ry > 1.0 ? (rc.ry - 1.0) : 0.0;
            cx1 = fmax(cx1, rc.ox1); cy1 = fmax(cy1, rc.oy1);
            cx2 = fmin(cx2, rc.ox2); cy2 = fmin(cy2, rc.oy2);
            if (rc.rx > 0.5 || rc.ry > 0.5) {
                /* Skip ancestor rounded clips that strictly enclose the entire path without cutting corners. */
                bool strictly_outside =
                    (drc.ox1 >= rc.ox1 + rc.rx && drc.ox2 <= rc.ox2 - rc.rx) ||
                    (drc.oy1 >= rc.oy1 + rc.ry && drc.oy2 <= rc.oy2 - rc.ry);
                if (strictly_outside) continue;
                bool rc_asym = (state->round_clip_asymmetric & (uint8_t)(1u << ci)) != 0u;
                if (rc_asym || has_round) { g_lin_skip_reason = "rclip_2"; return false; }
                has_round = true;
                rclip = rc;
            }
        }
        if (has_round) {
            if (drc.rx > 0.5 || drc.ry > 0.5) {
                if (fabs(rclip.ox1 - drc.ox1) > 1.5 || fabs(rclip.oy1 - drc.oy1) > 1.5 ||
                    fabs(rclip.ox2 - drc.ox2) > 1.5 || fabs(rclip.oy2 - drc.oy2) > 1.5 ||
                    fabs(rclip.rx - drc.rx) > 1.5 || fabs(rclip.ry - drc.ry) > 1.5)
                    { g_lin_skip_reason = "rclip_dbl"; return false; }
                /* Use the tighter (inner) rounded rect. */
                if (drc.ox1 >= rclip.ox1 - 0.5 && drc.ox2 <= rclip.ox2 + 0.5 &&
                    drc.oy1 >= rclip.oy1 - 0.5 && drc.oy2 <= rclip.oy2 + 0.5) {
                    /* keep drc */
                } else {
                    drc = rclip;
                }
            } else {
                /* Rect(drc) ∩ RoundRect(rclip) ∩ Clip == RoundRect(rclip) ∩ (Rect(drc) ∩ Clip). */
                cx1 = fmax(cx1, drc.ox1); cy1 = fmax(cy1, drc.oy1);
                cx2 = fmin(cx2, drc.ox2); cy2 = fmin(cy2, drc.oy2);
                drc = rclip;
            }
        }
        double ex1 = 0.0, ey1 = 0.0, ex2 = 0.0, ey2 = 0.0;
        cairo_clip_extents(cr, &ex1, &ey1, &ex2, &ey2);
        double ux[4] = { ex1, ex2, ex2, ex1 };
        double uy[4] = { ey1, ey1, ey2, ey2 };
        double cl = 1e30, ct = 1e30, cr_x = -1e30, cb = -1e30;
        for (int k = 0; k < 4; ++k) {
            double dx = ctm.xx * ux[k] + ctm.xy * uy[k] + ctm.x0;
            double dy = ctm.yx * ux[k] + ctm.yy * uy[k] + ctm.y0;
            if (dx < cl) cl = dx; if (dx > cr_x) cr_x = dx;
            if (dy < ct) ct = dy; if (dy > cb) cb = dy;
        }
        cx1 = fmax(cx1, cl); cy1 = fmax(cy1, ct);
        cx2 = fmin(cx2, cr_x); cy2 = fmin(cy2, cb);
    }

    double x1 = fmax(drc.ox1, cx1), x2 = fmin(drc.ox2, cx2);
    double y1 = fmax(drc.oy1, cy1), y2 = fmin(drc.oy2, cy2);
    if (x2 <= x1 || y2 <= y1) return true;
    /* Fall back to Cairo for fractional device edges so straight edges and
     * clips receive exact analytical antialiasing instead of integer snapping. */
    if (fabs(x1 - round(x1)) > 1e-3 || fabs(x2 - round(x2)) > 1e-3 ||
        fabs(y1 - round(y1)) > 1e-3 || fabs(y2 - round(y2)) > 1e-3)
        { g_lin_skip_reason = "frac"; return false; }
    if ((drc.rx > 0.5 || drc.ry > 0.5) &&
        (fabs(drc.ox1 - round(drc.ox1)) > 1e-3 || fabs(drc.ox2 - round(drc.ox2)) > 1e-3 ||
         fabs(drc.oy1 - round(drc.oy1)) > 1e-3 || fabs(drc.oy2 - round(drc.oy2)) > 1e-3))
        { g_lin_skip_reason = "frac_round"; return false; }
    int ix0 = (int)llround(x1), ix1 = (int)llround(x2);
    int iy0 = (int)llround(y1), iy1 = (int)llround(y2);
    if (ix0 < 0) ix0 = 0; if (ix1 > sw) ix1 = sw;
    if (iy0 < 0) iy0 = 0; if (iy1 > sh) iy1 = sh;
    if (ix0 >= ix1 || iy0 >= iy1) return true;

    double dt_dx = (M.xx * gx + M.yx * gy) / len2;
    double dt_dy = (M.xy * gx + M.yy * gy) / len2;
    double t_origin = ((M.x0 - b->x1) * gx + (M.y0 - b->y1) * gy) / len2;
    if (!isfinite(dt_dx) || !isfinite(dt_dy) || !isfinite(t_origin) ||
        fabs(dt_dx) > 100.0 || fabs(dt_dy) > 100.0)
        return false;

    enum { LUT_N = 1024 };
    uint32_t lut[LUT_N + 1];
    bool all_opaque = true;
    size_t sc = b->stop_count, seg = 0;
    for (unsigned i = 0; i <= LUT_N; ++i) {
        double u = (double)i / (double)LUT_N;
        double pa, pr, pg, pb;
        if (u <= b->stops[0].offset) {
            AsterColor c = b->stops[0].color;
            pa = c.a * alpha;
            pr = c.r * pa / 255.0; pg = c.g * pa / 255.0; pb = c.b * pa / 255.0;
        } else if (u >= b->stops[sc - 1].offset) {
            AsterColor c = b->stops[sc - 1].color;
            pa = c.a * alpha;
            pr = c.r * pa / 255.0; pg = c.g * pa / 255.0; pb = c.b * pa / 255.0;
        } else {
            while (seg + 2 < sc && u > b->stops[seg + 1].offset) ++seg;
            double o0 = b->stops[seg].offset, o1 = b->stops[seg + 1].offset;
            double t = o1 > o0 ? (u - o0) / (o1 - o0) : 0.0;
            if (t < 0.0) t = 0.0; else if (t > 1.0) t = 1.0;
            AsterColor c0 = b->stops[seg].color, c1 = b->stops[seg + 1].color;
            double a0 = c0.a * alpha, a1 = c1.a * alpha;
            double sr = c0.r + (c1.r - c0.r) * t;
            double sg = c0.g + (c1.g - c0.g) * t;
            double sb = c0.b + (c1.b - c0.b) * t;
            pa = a0 + (a1 - a0) * t;
            pr = sr * pa / 255.0;
            pg = sg * pa / 255.0;
            pb = sb * pa / 255.0;
        }
        if (pa < 0.0) pa = 0.0; else if (pa > 255.0) pa = 255.0;
        uint32_t qa = (uint32_t)(pa + 0.5);
        uint32_t qr = pr <= 0.0 ? 0u : pr >= 255.0 ? 255u : (uint32_t)(pr + 0.5);
        uint32_t qg = pg <= 0.0 ? 0u : pg >= 255.0 ? 255u : (uint32_t)(pg + 0.5);
        uint32_t qb = pb <= 0.0 ? 0u : pb >= 255.0 ? 255u : (uint32_t)(pb + 0.5);
        if (qr > qa) qr = qa; if (qg > qa) qg = qa; if (qb > qa) qb = qa;
        if (qa < 255u) all_opaque = false;
        lut[i] = (qa << 24) | (qr << 16) | (qg << 8) | qb;
    }

    double hx = 0.5 * (drc.ox2 - drc.ox1), hy = 0.5 * (drc.oy2 - drc.oy1);
    double rx = fmax(0.0, fmin(drc.rx, hx));
    double ry = fmax(0.0, fmin(drc.ry, hy));
    int rx_ceil = (int)ceil(rx) + 1;
    int ry_ceil = (int)ceil(ry) + 1;
    bool has_corner = (rx > 0.5 || ry > 0.5);
    int c_top = has_corner ? ((int)floor(drc.oy1) + ry_ceil) : iy0;
    int c_bot = has_corner ? ((int)ceil(drc.oy2) - ry_ceil) : iy1;
    int c_left = has_corner ? ((int)floor(drc.ox1) + rx_ceil) : ix0;
    int c_right = has_corner ? ((int)ceil(drc.ox2) - rx_ceil) : ix1;

    cairo_surface_flush(surf);
    FastLinearJob job = {
        .pixels = (uint32_t *)data,
        .stride_px = stride >> 2,
        .ix0 = ix0, .ix1 = ix1, .iy0 = iy0,
        .lut = lut,
        .c_start = lut[0], .c_end = lut[LUT_N],
        .all_opaque = all_opaque,
        .t_origin = t_origin, .dt_dx = dt_dx, .dt_dy = dt_dy,
        .cx = 0.5 * (drc.ox1 + drc.ox2), .cy = 0.5 * (drc.oy1 + drc.oy2),
        .ix = hx - rx, .iy = hy - ry, .rx = rx, .ry = ry,
        .corner_top_end = c_top,
        .corner_bot_start = c_bot,
        .corner_left_end = c_left,
        .corner_right_start = c_right,
    };
    uint32_t rows = (uint32_t)(iy1 - iy0);
    if (rows >= 32u && (uint64_t)(ix1 - ix0) * (uint64_t)rows >= 8192u &&
        aster_parallel_workers(owner) > 1u) {
        aster_parallel_for(owner, rows, 16u, fast_linear_slice, &job);
    } else {
        fast_linear_rows(&job, iy0, iy1);
    }
    cairo_surface_mark_dirty(surf);
    return true;
}

/* Fast analytical AA rasterizer for 8-cubic full circles produced by ctx.arc(..., 0, 2*PI). */
static bool try_fast_circle_fill(const CairoState *state, cairo_t *cr, const AsterPath *p, const AsterBrush *b, double alpha)
{
    if (!p || !b || b->kind != ASTER_BRUSH_SOLID) return false;
    if (p->count != 9 && !(p->count == 10 && p->commands[9].op == ASTER_CLOSE)) return false;
    if (p->commands[0].op != ASTER_MOVE) return false;
    for (unsigned i = 1; i <= 8; ++i) {
        if (p->commands[i].op != ASTER_CUBIC) return false;
    }
    double x0 = p->commands[0].p[0], y0 = p->commands[0].p[1];
    double x4 = p->commands[4].p[4], y4 = p->commands[4].p[5];
    double x8 = p->commands[8].p[4], y8 = p->commands[8].p[5];
    double cx = 0.5 * (x0 + x4), cy = 0.5 * (y0 + y4);
    double r = hypot(x0 - cx, y0 - cy);
    if (!(r > 0.0) || r > 256.0) return false;
    double tol = fmax(1e-3, r * 2e-3);
    if (fabs(x8 - x0) > tol || fabs(y8 - y0) > tol) return false;
    /* Verify all 8 endpoints lie at radius r and equal 45-degree spacing (chord = 2*r*sin(pi/8)). */
    double chord = 2.0 * r * 0.3826834323650898;
    double px_prev = x0, py_prev = y0;
    for (unsigned i = 1; i <= 8; ++i) {
        double ex = p->commands[i].p[4], ey = p->commands[i].p[5];
        if (fabs(hypot(ex - cx, ey - cy) - r) > tol) return false;
        if (fabs(hypot(ex - px_prev, ey - py_prev) - chord) > tol * 2.0) return false;
        px_prev = ex; py_prev = ey;
    }

    cairo_surface_t *surf = NULL;
    uint32_t *pixels = NULL;
    int sw = 0, sh = 0, stride_px = 0, cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
    cairo_matrix_t ctm;
    if (!get_simple_image_clip(state, cr, &surf, &pixels, &sw, &sh, &stride_px, &cx0, &cy0, &cx1, &cy1, &ctm))
        return false;
    if (cx0 >= cx1 || cy0 >= cy1) return true;

    uint32_t col = pack_premul_color(b->color, alpha);
    if (!col) return true;

    double dcx = ctm.xx * cx + ctm.x0;
    double dcy = ctm.yy * cy + ctm.y0;
    double dr = r * fabs(ctm.xx);
    float fr = (float)dr;
    float ro = fr + 0.5f, ri = fr > 0.5f ? fr - 0.5f : 0.0f;
    float ro2 = ro * ro, ri2 = ri * ri;
    float max_cov = fr < 0.5f ? 2.0f * fr : 1.0f;

    int bx0 = (int)floor(dcx - ro - 1.0), bx1 = (int)ceil(dcx + ro + 1.0);
    int by0 = (int)floor(dcy - ro - 1.0), by1 = (int)ceil(dcy + ro + 1.0);
    if (bx0 < cx0) bx0 = cx0; if (bx1 > cx1) bx1 = cx1;
    if (by0 < cy0) by0 = cy0; if (by1 > cy1) by1 = cy1;
    if (bx0 >= bx1 || by0 >= by1) return true;

    cairo_surface_flush(surf);
    for (int py = by0; py < by1; ++py) {
        float fy = (float)((double)py + 0.5 - dcy);
        float fy2 = fy * fy;
        if (fy2 >= ro2) continue;
        uint32_t *row = pixels + py * stride_px;
        for (int px = bx0; px < bx1; ++px) {
            float fx = (float)((double)px + 0.5 - dcx);
            float d2 = fx * fx + fy2;
            if (d2 >= ro2) continue;
            uint32_t src = col;
            if (d2 > ri2 || ri == 0.0f) {
                float cov = ro - fast_sqrtf(d2);
                if (cov <= 0.0f) continue;
                if (cov > max_cov) cov = max_cov;
                src = scale_premul_cov(col, (uint32_t)(cov * 255.0f + 0.5f));
            }
            row[px] = premul_over(row[px], src);
        }
    }
    cairo_surface_mark_dirty(surf);
    return true;
}

/* Fast analytical AA rasterizer for 8-cubic full circle strokes (e.g. guide rings). */
static bool try_fast_circle_stroke(const CairoState *state, cairo_t *cr, const AsterPath *p, const AsterPathStyle *s, double alpha)
{
    if (!p || !s || s->dash || s->stroke.kind != ASTER_BRUSH_SOLID || s->stroke_width <= 0.0f)
        return false;
    if (p->count != 9 && !(p->count == 10 && p->commands[9].op == ASTER_CLOSE)) return false;
    if (p->commands[0].op != ASTER_MOVE) return false;
    for (unsigned i = 1; i <= 8; ++i) {
        if (p->commands[i].op != ASTER_CUBIC) return false;
    }
    double x0 = p->commands[0].p[0], y0 = p->commands[0].p[1];
    double x4 = p->commands[4].p[4], y4 = p->commands[4].p[5];
    double x8 = p->commands[8].p[4], y8 = p->commands[8].p[5];
    double cx = 0.5 * (x0 + x4), cy = 0.5 * (y0 + y4);
    double r = hypot(x0 - cx, y0 - cy);
    if (!(r > 0.0) || r > 512.0) return false;
    double tol = fmax(1e-3, r * 2e-3);
    if (fabs(x8 - x0) > tol || fabs(y8 - y0) > tol) return false;
    double chord = 2.0 * r * 0.3826834323650898;
    double px_prev = x0, py_prev = y0;
    for (unsigned i = 1; i <= 8; ++i) {
        double ex = p->commands[i].p[4], ey = p->commands[i].p[5];
        if (fabs(hypot(ex - cx, ey - cy) - r) > tol) return false;
        if (fabs(hypot(ex - px_prev, ey - py_prev) - chord) > tol * 2.0) return false;
        px_prev = ex; py_prev = ey;
    }

    cairo_surface_t *surf = NULL;
    uint32_t *pixels = NULL;
    int sw = 0, sh = 0, stride_px = 0, cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
    cairo_matrix_t ctm;
    if (!get_simple_image_clip(state, cr, &surf, &pixels, &sw, &sh, &stride_px, &cx0, &cy0, &cx1, &cy1, &ctm))
        return false;
    if (cx0 >= cx1 || cy0 >= cy1) return true;

    uint32_t col = pack_premul_color(s->stroke.color, alpha);
    if (!col) return true;

    double scale = fabs(ctm.xx);
    double dcx = ctm.xx * cx + ctm.x0;
    double dcy = ctm.yy * cy + ctm.y0;
    double dr = r * scale;
    double hw = 0.5 * (double)s->stroke_width * scale;
    float fdr = (float)dr, fhw = (float)hw;
    float ro = fdr + fhw + 0.5f;
    float ri = fdr - fhw - 0.5f;
    if (ri < 0.0f) ri = 0.0f;
    float ro2 = ro * ro, ri2 = ri * ri;
    float max_cov = fhw < 0.5f ? 2.0f * fhw : 1.0f;

    int bx0 = (int)floor(dcx - ro - 1.0), bx1 = (int)ceil(dcx + ro + 1.0);
    int by0 = (int)floor(dcy - ro - 1.0), by1 = (int)ceil(dcy + ro + 1.0);
    if (bx0 < cx0) bx0 = cx0; if (bx1 > cx1) bx1 = cx1;
    if (by0 < cy0) by0 = cy0; if (by1 > cy1) by1 = cy1;
    if (bx0 >= bx1 || by0 >= by1) return true;

    cairo_surface_flush(surf);
    for (int py = by0; py < by1; ++py) {
        float fy = (float)((double)py + 0.5 - dcy);
        float fy2 = fy * fy;
        if (fy2 >= ro2) continue;
        float max_ox = fast_sqrtf(ro2 - fy2);
        int ox0 = (int)floor(dcx - (double)max_ox) - 1;
        int ox1 = (int)ceil(dcx + (double)max_ox) + 1;
        if (ox0 < bx0) ox0 = bx0; if (ox1 > bx1) ox1 = bx1;
        int ix0_s = ox1, ix1_s = ox1;
        if (fy2 < ri2) {
            float max_ix = fast_sqrtf(ri2 - fy2);
            ix0_s = (int)ceil(dcx - (double)max_ix);
            ix1_s = (int)floor(dcx + (double)max_ix);
            if (ix0_s < ox0) ix0_s = ox0; if (ix0_s > ox1) ix0_s = ox1;
            if (ix1_s < ix0_s) ix1_s = ix0_s; if (ix1_s > ox1) ix1_s = ox1;
        }
        uint32_t *row = pixels + py * stride_px;
        int spans[2][2] = { { ox0, ix0_s }, { ix1_s, ox1 } };
        for (int sp = 0; sp < 2; ++sp) {
            for (int px = spans[sp][0]; px < spans[sp][1]; ++px) {
                float fx = (float)((double)px + 0.5 - dcx);
                float d2 = fx * fx + fy2;
                if (d2 >= ro2 || d2 <= ri2) continue;
                float dist = fabsf(fast_sqrtf(d2) - fdr);
                float cov = fhw + 0.5f - dist;
                if (cov <= 0.0f) continue;
                if (cov > max_cov) cov = max_cov;
                uint32_t src = cov >= 0.998f ? col : scale_premul_cov(col, (uint32_t)(cov * 255.0f + 0.5f));
                row[px] = premul_over(row[px], src);
            }
        }
    }
    cairo_surface_mark_dirty(surf);
    return true;
}

typedef struct { float x0, y0, x1, y1; } FastSeg;

static bool flatten_cubic_dev(float x0, float y0, float x1, float y1,
                              float x2, float y2, float x3, float y3,
                              unsigned depth, FastSeg *out, unsigned *count, unsigned max_segs)
{
    float dx = x3 - x0, dy = y3 - y0;
    float d2 = dx * dx + dy * dy;
    bool flat = false;
    if (d2 < 1e-6f) {
        float e1 = (x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0);
        float e2 = (x2 - x0) * (x2 - x0) + (y2 - y0) * (y2 - y0);
        flat = (e1 <= 0.09f && e2 <= 0.09f);
    } else {
        float c1 = (x1 - x0) * dy - (y1 - y0) * dx;
        float c2 = (x2 - x0) * dy - (y2 - y0) * dx;
        /* Flatness <= 0.30 px (0.30^2 = 0.09). */
        float lim = 0.09f * d2;
        flat = (c1 * c1 <= lim && c2 * c2 <= lim);
    }
    if (flat || depth >= 5u) {
        if (*count >= max_segs) return false;
        out[(*count)++] = (FastSeg){ x0, y0, x3, y3 };
        return true;
    }
    float x01 = 0.5f * (x0 + x1), y01 = 0.5f * (y0 + y1);
    float x12 = 0.5f * (x1 + x2), y12 = 0.5f * (y1 + y2);
    float x23 = 0.5f * (x2 + x3), y23 = 0.5f * (y2 + y3);
    float x012 = 0.5f * (x01 + x12), y012 = 0.5f * (y01 + y12);
    float x123 = 0.5f * (x12 + x23), y123 = 0.5f * (y12 + y23);
    float xm = 0.5f * (x012 + x123), ym = 0.5f * (y012 + y123);
    return flatten_cubic_dev(x0, y0, x01, y01, x012, y012, xm, ym, depth + 1, out, count, max_segs) &&
           flatten_cubic_dev(xm, ym, x123, y123, x23, y23, x3, y3, depth + 1, out, count, max_segs);
}

/* Fast analytical union-of-capsules rasterizer for curved/multi-segment strokes
 * with round caps & round joins (solid or linear gradient). Eliminates Cairo's
 * Bentley-Ottmann tessellator on arcs, ribbons, and splines with zero joint overlap. */
static bool try_fast_curve_stroke(const CairoState *state, cairo_t *cr, const AsterPath *p, const AsterPathStyle *s, double alpha)
{
    if (!p || !s || s->dash || s->stroke_width <= 0.0f) return false;
    if (p->count < 2 || p->count > 64 || p->commands[0].op != ASTER_MOVE) return false;
    if (s->cap != ASTER_CAP_ROUND) return false;
    if (p->count > 2 && s->join != ASTER_JOIN_ROUND) return false;
    bool is_linear = (s->stroke.kind == ASTER_BRUSH_LINEAR);
    if (s->stroke.kind != ASTER_BRUSH_SOLID && !is_linear) return false;
    if (is_linear) {
        const AsterBrush *b = &s->stroke;
        if (b->stop_count < 2 || !b->stops) return false;
        if (b->gradient && b->gradient->spread != ASTER_SPREAD_PAD) return false;
        for (size_t k = 0; k + 1 < b->stop_count; ++k) {
            if (b->stops[k + 1].offset - b->stops[k].offset < 1e-4f) return false;
        }
    }

    cairo_surface_t *surf = NULL;
    uint32_t *pixels = NULL;
    int sw = 0, sh = 0, stride_px = 0, cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
    cairo_matrix_t ctm;
    if (!get_simple_image_clip(state, cr, &surf, &pixels, &sw, &sh, &stride_px, &cx0, &cy0, &cx1, &cy1, &ctm))
        return false;
    if (cx0 >= cx1 || cy0 >= cy1) return true;

    FastSeg segs[96];
    unsigned nsegs = 0;
    float cur_x = (float)(ctm.xx * p->commands[0].p[0] + ctm.x0);
    float cur_y = (float)(ctm.yy * p->commands[0].p[1] + ctm.y0);
    float start_x = cur_x, start_y = cur_y;
    for (size_t i = 1; i < p->count; ++i) {
        const AsterPathCommand *cmd = &p->commands[i];
        if (cmd->op == ASTER_LINE) {
            float nx = (float)(ctm.xx * cmd->p[0] + ctm.x0);
            float ny = (float)(ctm.yy * cmd->p[1] + ctm.y0);
            if (nsegs >= 96u) return false;
            segs[nsegs++] = (FastSeg){ cur_x, cur_y, nx, ny };
            cur_x = nx; cur_y = ny;
        } else if (cmd->op == ASTER_CUBIC) {
            float x1 = (float)(ctm.xx * cmd->p[0] + ctm.x0), y1 = (float)(ctm.yy * cmd->p[1] + ctm.y0);
            float x2 = (float)(ctm.xx * cmd->p[2] + ctm.x0), y2 = (float)(ctm.yy * cmd->p[3] + ctm.y0);
            float x3 = (float)(ctm.xx * cmd->p[4] + ctm.x0), y3 = (float)(ctm.yy * cmd->p[5] + ctm.y0);
            if (!flatten_cubic_dev(cur_x, cur_y, x1, y1, x2, y2, x3, y3, 0, segs, &nsegs, 96u))
                return false;
            cur_x = x3; cur_y = y3;
        } else if (cmd->op == ASTER_CLOSE) {
            if (fabsf(cur_x - start_x) > 1e-4f || fabsf(cur_y - start_y) > 1e-4f) {
                if (nsegs >= 96u) return false;
                segs[nsegs++] = (FastSeg){ cur_x, cur_y, start_x, start_y };
            }
            cur_x = start_x; cur_y = start_y;
        } else {
            return false;
        }
    }
    if (!nsegs) return true;

    float fhw = 0.5f * s->stroke_width * (float)fabs(ctm.xx);
    if (!(fhw > 0.0f) || !isfinite(fhw)) return false;
    float ro = fhw + 0.5f;
    float ri = fhw > 0.5f ? fhw - 0.5f : 0.0f;
    float ro2 = ro * ro, ri2 = ri * ri;
    float max_cov = fhw < 0.5f ? 2.0f * fhw : 1.0f;
    float pad = ro + 1.0f;

    float minx = segs[0].x0, maxx = segs[0].x0, miny = segs[0].y0, maxy = segs[0].y0;
    for (unsigned i = 0; i < nsegs; ++i) {
        if (segs[i].x0 < minx) minx = segs[i].x0; if (segs[i].x0 > maxx) maxx = segs[i].x0;
        if (segs[i].x1 < minx) minx = segs[i].x1; if (segs[i].x1 > maxx) maxx = segs[i].x1;
        if (segs[i].y0 < miny) miny = segs[i].y0; if (segs[i].y0 > maxy) maxy = segs[i].y0;
        if (segs[i].y1 < miny) miny = segs[i].y1; if (segs[i].y1 > maxy) maxy = segs[i].y1;
    }
    int bx0 = (int)floorf(minx - pad), bx1 = (int)ceilf(maxx + pad);
    int by0 = (int)floorf(miny - pad), by1 = (int)ceilf(maxy + pad);
    if (bx0 < cx0) bx0 = cx0; if (bx1 > cx1) bx1 = cx1;
    if (by0 < cy0) by0 = cy0; if (by1 > cy1) by1 = cy1;
    if (bx0 >= bx1 || by0 >= by1) return true;
    int bw = bx1 - bx0, bh = by1 - by0;
    enum { COV_MAX = 32768 };
    if ((int64_t)bw * (int64_t)bh > COV_MAX) return false;

    /* Prepare linear gradient parameters BEFORE modifying anything (may fail on singular matrix). */
    enum { GLUT_N = 256 };
    uint32_t glut[GLUT_N + 1];
    float gtx = 0.0f, gty = 0.0f, gt0 = 0.0f;
    uint32_t solid_col = 0u;
    if (!is_linear) {
        solid_col = pack_premul_color(s->stroke.color, alpha);
        if (!solid_col) return true;
    } else {
        const AsterBrush *b = &s->stroke;
        double vx = (double)b->x2 - (double)b->x1, vy = (double)b->y2 - (double)b->y1;
        double vlen2 = vx * vx + vy * vy;
        if (!(vlen2 > 1e-12)) return false;
        cairo_matrix_t inv_ctm = ctm;
        if (cairo_matrix_invert(&inv_ctm) != CAIRO_STATUS_SUCCESS) return false;
        cairo_matrix_t M = inv_ctm;
        if (b->gradient && b->gradient->has_transform) {
            AsterTransform t = b->gradient->transform;
            cairo_matrix_t ginv = { t.a, t.b, t.c, t.d, t.e, t.f };
            if (cairo_matrix_invert(&ginv) != CAIRO_STATUS_SUCCESS) return false;
            cairo_matrix_multiply(&M, &inv_ctm, &ginv);
        }
        double inv_v = 1.0 / vlen2;
        double ax = (M.xx * vx + M.yx * vy) * inv_v;
        double ay = (M.xy * vx + M.yy * vy) * inv_v;
        double a0 = ((M.x0 - b->x1) * vx + (M.y0 - b->y1) * vy) * inv_v;
        gtx = (float)(ax * (double)GLUT_N);
        gty = (float)(ay * (double)GLUT_N);
        gt0 = (float)((a0 + 0.5 * ax + 0.5 * ay) * (double)GLUT_N);
        if (!isfinite(gtx) || !isfinite(gty) || !isfinite(gt0)) return false;

        size_t sc = b->stop_count, seg_i = 0;
        for (unsigned i = 0; i <= GLUT_N; ++i) {
            double u = (double)i / (double)GLUT_N;
            double pa, pr, pg, pb;
            if (u <= b->stops[0].offset) {
                AsterColor c = b->stops[0].color;
                pa = c.a * alpha; pr = c.r * pa / 255.0; pg = c.g * pa / 255.0; pb = c.b * pa / 255.0;
            } else if (u >= b->stops[sc - 1].offset) {
                AsterColor c = b->stops[sc - 1].color;
                pa = c.a * alpha; pr = c.r * pa / 255.0; pg = c.g * pa / 255.0; pb = c.b * pa / 255.0;
            } else {
                while (seg_i + 2 < sc && u > b->stops[seg_i + 1].offset) ++seg_i;
                double o0 = b->stops[seg_i].offset, o1 = b->stops[seg_i + 1].offset;
                double f = (o1 > o0) ? (u - o0) / (o1 - o0) : 0.0;
                AsterColor c0 = b->stops[seg_i].color, c1 = b->stops[seg_i + 1].color;
                double a0c = c0.a * alpha, a1c = c1.a * alpha;
                double sr = c0.r + (c1.r - c0.r) * f;
                double sg = c0.g + (c1.g - c0.g) * f;
                double sb = c0.b + (c1.b - c0.b) * f;
                pa = a0c + (a1c - a0c) * f;
                pr = sr * pa / 255.0;
                pg = sg * pa / 255.0;
                pb = sb * pa / 255.0;
            }
            uint32_t qa = pa <= 0.0 ? 0u : pa >= 255.0 ? 255u : (uint32_t)(pa + 0.5);
            uint32_t qr = pr <= 0.0 ? 0u : pr >= 255.0 ? 255u : (uint32_t)(pr + 0.5);
            uint32_t qg = pg <= 0.0 ? 0u : pg >= 255.0 ? 255u : (uint32_t)(pg + 0.5);
            uint32_t qb = pb <= 0.0 ? 0u : pb >= 255.0 ? 255u : (uint32_t)(pb + 0.5);
            if (qr > qa) qr = qa; if (qg > qa) qg = qa; if (qb > qa) qb = qa;
            glut[i] = (qa << 24) | (qr << 16) | (qg << 8) | qb;
        }
    }

    uint8_t cov_buf[COV_MAX];
    memset(cov_buf, 0, (size_t)bw * (size_t)bh);

    for (unsigned i = 0; i < nsegs; ++i) {
        float ax = segs[i].x0, ay = segs[i].y0, bx = segs[i].x1, by = segs[i].y1;
        float fdx = bx - ax, fdy = by - ay;
        float len2 = fdx * fdx + fdy * fdy;
        int sx0 = (int)floorf((ax < bx ? ax : bx) - pad);
        int sx1 = (int)ceilf((ax > bx ? ax : bx) + pad);
        int sy0 = (int)floorf((ay < by ? ay : by) - pad);
        int sy1 = (int)ceilf((ay > by ? ay : by) + pad);
        if (sx0 < bx0) sx0 = bx0; if (sx1 > bx1) sx1 = bx1;
        if (sy0 < by0) sy0 = by0; if (sy1 > by1) sy1 = by1;
        if (sx0 >= sx1 || sy0 >= sy1) continue;
        float inv_len2 = len2 > 1e-8f ? 1.0f / len2 : 0.0f;
        for (int py = sy0; py < sy1; ++py) {
            float ry = ((float)py + 0.5f) - ay;
            uint8_t *crow = cov_buf + (py - by0) * bw;
            for (int px = sx0; px < sx1; ++px) {
                float rx = ((float)px + 0.5f) - ax;
                float d2;
                if (inv_len2 > 0.0f) {
                    float t = (rx * fdx + ry * fdy) * inv_len2;
                    if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
                    float ex = rx - t * fdx, ey = ry - t * fdy;
                    d2 = ex * ex + ey * ey;
                } else {
                    d2 = rx * rx + ry * ry;
                }
                if (d2 >= ro2) continue;
                uint8_t c;
                if (ri > 0.0f && d2 <= ri2) {
                    c = 255u;
                } else {
                    float cf = ro - fast_sqrtf(d2);
                    if (cf <= 0.0f) continue;
                    if (cf > max_cov) cf = max_cov;
                    c = (uint8_t)(cf * 255.0f + 0.5f);
                }
                uint8_t *slot = crow + (px - bx0);
                if (c > *slot) *slot = c;
            }
        }
    }

    cairo_surface_flush(surf);
    if (!is_linear) {
        for (int py = by0; py < by1; ++py) {
            const uint8_t *crow = cov_buf + (py - by0) * bw;
            uint32_t *drow = pixels + py * stride_px + bx0;
            for (int x = 0; x < bw; ++x) {
                uint8_t c = crow[x];
                if (c) drow[x] = premul_over(drow[x], scale_premul_cov(solid_col, c));
            }
        }
    } else {
        for (int py = by0; py < by1; ++py) {
            const uint8_t *crow = cov_buf + (py - by0) * bw;
            uint32_t *drow = pixels + py * stride_px + bx0;
            float row_t = gt0 + gty * (float)py + gtx * (float)bx0;
            for (int x = 0; x < bw; ++x) {
                uint8_t c = crow[x];
                if (c) {
                    float tf = row_t + gtx * (float)x + 0.5f;
                    unsigned idx = tf <= 0.0f ? 0u : tf >= (float)GLUT_N ? (unsigned)GLUT_N : (unsigned)tf;
                    uint32_t gc = glut[idx];
                    if (gc) drow[x] = premul_over(drow[x], scale_premul_cov(gc, c));
                }
            }
        }
    }
    cairo_surface_mark_dirty(surf);
    return true;
}

static bool try_hw_solid_rect_fill(AsterGraphics *g, CairoState *state, cairo_t *cr,
                                   const AsterPath *p, AsterColor c, double alpha)
{
    Aster2DSurface *dst = state->active_hw_dst;
    if (!dst || cairo_get_group_target(cr) != state->active_cairo_surface) return false;
    if (cairo_get_operator(cr) != CAIRO_OPERATOR_OVER) return false;
    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);
    DeviceRoundClip drc;
    if (!extract_device_round_clip(p, &ctm, &drc, NULL))
        return false;

    double cx1 = 0.0, cy1 = 0.0, cx2 = (double)dst->width, cy2 = (double)dst->height;
    cairo_rectangle_list_t *clips = cairo_copy_clip_rectangle_list(cr);
    if (!clips) return false;
    bool using_round_clips = false;
    if (clips->status == CAIRO_STATUS_SUCCESS) {
        if (clips->num_rectangles == 0) {
            cairo_rectangle_list_destroy(clips);
            return true;
        }
        if (clips->num_rectangles > 1) {
            cairo_rectangle_list_destroy(clips);
            return false;
        }
        cairo_rectangle_t ur = clips->rectangles[0];
        cairo_rectangle_list_destroy(clips);
        double p1x = ctm.xx * ur.x + ctm.x0, p2x = ctm.xx * (ur.x + ur.width) + ctm.x0;
        double p1y = ctm.yy * ur.y + ctm.y0, p2y = ctm.yy * (ur.y + ur.height) + ctm.y0;
        cx1 = fmax(cx1, fmin(p1x, p2x)); cx2 = fmin(cx2, fmax(p1x, p2x));
        cy1 = fmax(cy1, fmin(p1y, p2y)); cy2 = fmin(cy2, fmax(p1y, p2y));
    } else {
        cairo_rectangle_list_destroy(clips);
        if (state->non_round_clip || state->round_clip_count == 0) return false;
        using_round_clips = true;
        if (g->region.width) {
            cx1 = fmax(cx1, (double)g->region.x);
            cy1 = fmax(cy1, (double)g->region.y);
            cx2 = fmin(cx2, (double)(g->region.x + g->region.width));
            cy2 = fmin(cy2, (double)(g->region.y + g->region.height));
        }
        for (unsigned k = 0; k < state->round_clip_count; ++k) {
            const DeviceRoundClip *rc = &state->round_clips[k];
            cx1 = fmax(cx1, rc->ox1); cy1 = fmax(cy1, rc->oy1);
            cx2 = fmin(cx2, rc->ox2); cy2 = fmin(cy2, rc->oy2);
        }
    }

    double x1 = fmax(drc.ox1, cx1), x2 = fmin(drc.ox2, cx2);
    double y1 = fmax(drc.oy1, cy1), y2 = fmin(drc.oy2, cy2);
    if (x2 <= x1 || y2 <= y1) return true;
    /* Verify clipped area does not touch any rounded corner of the path or active round clips. */
    if (drc.rx > 1.001 || drc.ry > 1.001) {
        bool in_h = (x1 >= drc.ox1 + drc.rx && x2 <= drc.ox2 - drc.rx);
        bool in_v = (y1 >= drc.oy1 + drc.ry && y2 <= drc.oy2 - drc.ry);
        if (!in_h && !in_v) return false;
    }
    if (using_round_clips) {
        for (unsigned k = 0; k < state->round_clip_count; ++k) {
            const DeviceRoundClip *rc = &state->round_clips[k];
            if (rc->rx > 1.001 || rc->ry > 1.001) {
                bool in_h = (x1 >= rc->ox1 + rc->rx && x2 <= rc->ox2 - rc->rx);
                bool in_v = (y1 >= rc->oy1 + rc->ry && y2 <= rc->oy2 - rc->ry);
                if (!in_h && !in_v) return false;
            }
        }
    }
    if (fabs(x1 - round(x1)) > 1e-3 || fabs(x2 - round(x2)) > 1e-3 ||
        fabs(y1 - round(y1)) > 1e-3 || fabs(y2 - round(y2)) > 1e-3)
        return false;

    int64_t ix1 = llround(x1), iy1 = llround(y1), ix2 = llround(x2), iy2 = llround(y2);
    if (ix1 < 0) ix1 = 0; if (iy1 < 0) iy1 = 0;
    if (ix2 > (int64_t)dst->width) ix2 = (int64_t)dst->width;
    if (iy2 > (int64_t)dst->height) iy2 = (int64_t)dst->height;
    if (ix2 <= ix1 || iy2 <= iy1) return true;

    if (alpha < 1.0) {
        double a = c.a * alpha;
        c.a = a <= 0.0 ? 0u : a >= 255.0 ? 255u : (uint8_t)(a + 0.5);
    }
    if (!c.a) return true;
    if (dst->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
        cairo_surface_flush(state->active_cairo_surface);
    AsterPixelRect rect = { (uint32_t)ix1, (uint32_t)iy1, (uint32_t)(ix2 - ix1), (uint32_t)(iy2 - iy1) };
    return aster_acc2d_try_fill(g, dst, rect, NULL, c, c.a == 255u);
}

static bool try_hw_a8_mask_fill(AsterGraphics *g, CairoState *state, cairo_t *cr,
                                const AsterPath *p, AsterFillRule rule, AsterColor c, double alpha)
{
    Aster2DSurface *dst = state->active_hw_dst;
    if (!dst || !g || !g->domain || !g->domain->acc2d_active || !p) return false;
    if (cairo_get_group_target(cr) != state->active_cairo_surface) return false;
    if (cairo_get_operator(cr) != CAIRO_OPERATOR_OVER) return false;
    const Aster2DCaps *caps = &g->domain->acc2d_caps;
    if (!(caps->op_caps & ASTER_2D_CAP_MASK_A8_FILL) || !g->domain->acc2d.mask_fill) return false;
    if (state->non_round_clip || state->round_clip_count > 0u) return false;

    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);
    double cx1 = 0.0, cy1 = 0.0, cx2 = (double)dst->width, cy2 = (double)dst->height;
    cairo_rectangle_list_t *clips = cairo_copy_clip_rectangle_list(cr);
    if (!clips) return false;
    if (clips->status != CAIRO_STATUS_SUCCESS || clips->num_rectangles > 1) {
        cairo_rectangle_list_destroy(clips);
        return false;
    }
    if (clips->num_rectangles == 0) {
        cairo_rectangle_list_destroy(clips);
        return true;
    }
    cairo_rectangle_t ur = clips->rectangles[0];
    cairo_rectangle_list_destroy(clips);
    double ux[4] = { ur.x, ur.x + ur.width, ur.x + ur.width, ur.x };
    double uy[4] = { ur.y, ur.y, ur.y + ur.height, ur.y + ur.height };
    double cl = 1e30, ct = 1e30, cr_x = -1e30, cb = -1e30;
    for (int k = 0; k < 4; ++k) {
        double dx = ctm.xx * ux[k] + ctm.xy * uy[k] + ctm.x0;
        double dy = ctm.yx * ux[k] + ctm.yy * uy[k] + ctm.y0;
        if (dx < cl) cl = dx;
        if (dx > cr_x) cr_x = dx;
        if (dy < ct) ct = dy;
        if (dy > cb) cb = dy;
    }
    cx1 = fmax(cx1, cl); cy1 = fmax(cy1, ct);
    cx2 = fmin(cx2, cr_x); cy2 = fmin(cy2, cb);
    if (g->region.width) {
        cx1 = fmax(cx1, (double)g->region.x);
        cy1 = fmax(cy1, (double)g->region.y);
        cx2 = fmin(cx2, (double)(g->region.x + g->region.width));
        cy2 = fmin(cy2, (double)(g->region.y + g->region.height));
    }

    AsterBounds pb = aster_path_bounds(p);
    if (!pb.valid) return true;
    double px[4] = { pb.x1, pb.x2, pb.x2, pb.x1 };
    double py[4] = { pb.y1, pb.y1, pb.y2, pb.y2 };
    double pl = 1e30, pt = 1e30, pr = -1e30, pbt = -1e30;
    for (int k = 0; k < 4; ++k) {
        double dx = ctm.xx * px[k] + ctm.xy * py[k] + ctm.x0;
        double dy = ctm.yx * px[k] + ctm.yy * py[k] + ctm.y0;
        if (dx < pl) pl = dx;
        if (dx > pr) pr = dx;
        if (dy < pt) pt = dy;
        if (dy > pbt) pbt = dy;
    }
    int64_t ix1 = (int64_t)floor(fmax(cx1, pl - 1.0));
    int64_t iy1 = (int64_t)floor(fmax(cy1, pt - 1.0));
    int64_t ix2 = (int64_t)ceil(fmin(cx2, pr + 1.0));
    int64_t iy2 = (int64_t)ceil(fmin(cy2, pbt + 1.0));
    if (ix1 < 0) ix1 = 0;
    if (iy1 < 0) iy1 = 0;
    if (ix2 > (int64_t)dst->width) ix2 = (int64_t)dst->width;
    if (iy2 > (int64_t)dst->height) iy2 = (int64_t)dst->height;
    if (ix2 <= ix1 || iy2 <= iy1) return true;

    uint32_t w = (uint32_t)(ix2 - ix1);
    uint32_t h = (uint32_t)(iy2 - iy1);
    uint64_t area = (uint64_t)w * (uint64_t)h;
    bool in_hw_flow = g->domain->acc2d_in_batch || dst->domain == ASTER_2D_DOMAIN_HW_DIRTY;
    uint32_t min_area = in_hw_flow ? 256u : (caps->min_blend_area_px ? caps->min_blend_area_px : 1024u);
    if (area < min_area) return false;

    if (alpha < 1.0) {
        double a = c.a * alpha;
        c.a = a <= 0.0 ? 0u : a >= 255.0 ? 255u : (uint8_t)(a + 0.5);
    }
    if (!c.a) return true;

    Aster2DSurface *a8 = aster_acc2d_acquire_a8_staging(g, w, h);
    if (!a8 || !a8->vaddr) return false;
    for (uint32_t y = 0; y < h; ++y)
        memset((uint8_t *)a8->vaddr + (size_t)y * a8->stride_bytes, 0, w);

    cairo_surface_t *ms = cairo_image_surface_create_for_data(
        (unsigned char *)a8->vaddr, CAIRO_FORMAT_A8, (int)w, (int)h, (int)a8->stride_bytes);
    if (cairo_surface_status(ms) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(ms);
        return false;
    }
    cairo_t *mcr = cairo_create(ms);
    if (cairo_status(mcr) != CAIRO_STATUS_SUCCESS) {
        cairo_destroy(mcr);
        cairo_surface_destroy(ms);
        return false;
    }
    cairo_matrix_t local = ctm;
    local.x0 -= (double)ix1;
    local.y0 -= (double)iy1;
    cairo_set_matrix(mcr, &local);
    append_path(mcr, p);
    cairo_set_fill_rule(mcr, rule == ASTER_FILL_EVENODD ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
    cairo_set_source_rgba(mcr, 1.0, 1.0, 1.0, 1.0);
    cairo_fill(mcr);
    cairo_surface_flush(ms);
    cairo_destroy(mcr);
    cairo_surface_destroy(ms);
    a8->domain = ASTER_2D_DOMAIN_CPU_DIRTY;

    if (dst->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
        cairo_surface_flush(state->active_cairo_surface);
    AsterPixelRect mrect = { 0u, 0u, w, h };
    AsterPixelRect drect = { (uint32_t)ix1, (uint32_t)iy1, w, h };
    return aster_acc2d_try_mask_fill(g, a8, mrect, dst, drect, NULL, c, ASTER_2D_BLEND_SRC_OVER_PREMUL);
}

static const char *g_blit_skip_reason = NULL;
static bool try_hw_image_blit(AsterGraphics *g, CairoState *state, cairo_t *cr,
                              AsterDrawNode *n, double eff_alpha)
{
    Aster2DSurface *dst = state->active_hw_dst;
    if (!dst || cairo_get_group_target(cr) != state->active_cairo_surface) {
        if (g_cprof.enabled) g_blit_skip_reason = !dst ? "no_dst" : "cairo_group";
        return false;
    }
    if (g_cprof.enabled) g_blit_skip_reason = NULL;
    AsterImage *i = n->image;
    Aster2DSurface *src = aster_acc2d_resolve_image(g, i);
    if (!src) { g_blit_skip_reason = "no_src_hw"; return false; }

    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);

    uint32_t xform = ASTER_2D_XFORM_NONE;
    double dx1 = 0, dy1 = 0, dx2 = 0, dy2 = 0;
    bool axis_0 = fabs(ctm.yx) < 1e-6 && fabs(ctm.xy) < 1e-6 && fabs(ctm.xx) > 1e-6 && fabs(ctm.yy) > 1e-6;
    bool axis_90 = fabs(ctm.xx) < 1e-6 && fabs(ctm.yy) < 1e-6 && fabs(ctm.yx) > 1e-6 && fabs(ctm.xy) > 1e-6;
    if (!axis_0 && !axis_90) { g_blit_skip_reason = "skew_rot"; return false; }

    if (axis_0) {
        double p1x = ctm.x0, p2x = ctm.x0 + ctm.xx * (double)i->width;
        double p1y = ctm.y0, p2y = ctm.y0 + ctm.yy * (double)i->height;
        dx1 = fmin(p1x, p2x); dx2 = fmax(p1x, p2x);
        dy1 = fmin(p1y, p2y); dy2 = fmax(p1y, p2y);
        if (ctm.xx < 0.0 && ctm.yy < 0.0) xform = ASTER_2D_XFORM_ROT180;
        else if (ctm.xx < 0.0) xform = ASTER_2D_XFORM_FLIP_H;
        else if (ctm.yy < 0.0) xform = ASTER_2D_XFORM_FLIP_V;
    } else {
        /* 90 deg CW: x' = -s*y + x0, y' = +s*x + y0 (xy < 0, yx > 0)
         * 270 deg CW: x' = +s*y + x0, y' = -s*x + y0 (xy > 0, yx < 0) */
        double p1x = ctm.x0, p2x = ctm.x0 + ctm.xy * (double)i->height;
        double p1y = ctm.y0, p2y = ctm.y0 + ctm.yx * (double)i->width;
        dx1 = fmin(p1x, p2x); dx2 = fmax(p1x, p2x);
        dy1 = fmin(p1y, p2y); dy2 = fmax(p1y, p2y);
        if (ctm.yx > 0.0 && ctm.xy < 0.0) xform = ASTER_2D_XFORM_ROT90;
        else if (ctm.yx < 0.0 && ctm.xy > 0.0) xform = ASTER_2D_XFORM_ROT270;
        else return false;
    }

    if (!isfinite(dx1) || !isfinite(dy1) || !isfinite(dx2) || !isfinite(dy2)) return false;

    /* Snap fractional CSS positions/extents to integer device pixels so hardware blit
     * covers smooth-scrolled and CSS-scaled elements instead of falling back to CPU. */
    int64_t ix1 = llround(dx1), iy1 = llround(dy1);
    int64_t ix2 = llround(dx2), iy2 = llround(dy2);
    if (axis_0 && xform == ASTER_2D_XFORM_NONE &&
        fabs(ctm.xx - 1.0) < 1e-4 && fabs(ctm.yy - 1.0) < 1e-4) {
        ix2 = ix1 + (int64_t)i->width;
        iy2 = iy1 + (int64_t)i->height;
    }
    if (ix2 <= ix1 || iy2 <= iy1) return true;

    double cx1 = 0.0, cy1 = 0.0, cx2 = (double)dst->width, cy2 = (double)dst->height;
    cairo_rectangle_list_t *clips = cairo_copy_clip_rectangle_list(cr);
    if (!clips) { g_blit_skip_reason = "no_clips"; return false; }
    if (clips->status == CAIRO_STATUS_SUCCESS) {
        if (clips->num_rectangles == 0) {
            cairo_rectangle_list_destroy(clips);
            return true;
        }
        if (clips->num_rectangles > 1) {
            cairo_rectangle_list_destroy(clips);
            g_blit_skip_reason = "multi_clip";
            return false;
        }
        cairo_rectangle_t ur = clips->rectangles[0];
        cairo_rectangle_list_destroy(clips);

        /* Transform user-space clip rect corners to device space (works for rot/flip too). */
        double ux[2] = { ur.x, ur.x + ur.width };
        double uy[2] = { ur.y, ur.y + ur.height };
        cx1 = 1e30; cy1 = 1e30; cx2 = -1e30; cy2 = -1e30;
        for (int a = 0; a < 2; ++a) {
            for (int b = 0; b < 2; ++b) {
                double px = ctm.xx * ux[a] + ctm.xy * uy[b] + ctm.x0;
                double py = ctm.yx * ux[a] + ctm.yy * uy[b] + ctm.y0;
                if (px < cx1) cx1 = px;
                if (px > cx2) cx2 = px;
                if (py < cy1) cy1 = py;
                if (py > cy2) cy2 = py;
            }
        }
    } else {
        cairo_rectangle_list_destroy(clips);
        /* Rounded-rect clip interior fast path: if every active non-rect clip is a known
         * rounded rectangle and the clipped image never enters any corner quadrant, the
         * effective clip coverage is 100% rectangular and safe for hardware blit. */
        if (state->non_round_clip || state->round_clip_count == 0) {
            g_blit_skip_reason = "non_rect_clip";
            return false;
        }
        if (g->region.width) {
            cx1 = (double)g->region.x;
            cy1 = (double)g->region.y;
            cx2 = (double)(g->region.x + g->region.width);
            cy2 = (double)(g->region.y + g->region.height);
        }
        for (unsigned k = 0; k < state->round_clip_count; ++k) {
            const DeviceRoundClip *rc = &state->round_clips[k];
            if (rc->ox1 > cx1) cx1 = rc->ox1;
            if (rc->oy1 > cy1) cy1 = rc->oy1;
            if (rc->ox2 < cx2) cx2 = rc->ox2;
            if (rc->oy2 < cy2) cy2 = rc->oy2;
        }
        double tx1 = fmax(dx1, cx1), ty1 = fmax(dy1, cy1);
        double tx2 = fmin(dx2, cx2), ty2 = fmin(dy2, cy2);
        if (tx2 <= tx1 || ty2 <= ty1) return true;
        for (unsigned k = 0; k < state->round_clip_count; ++k) {
            const DeviceRoundClip *rc = &state->round_clips[k];
            if (rc->rx <= 1.0 && rc->ry <= 1.0) continue;
            bool in_l = tx1 < rc->ox1 + rc->rx;
            bool in_r = tx2 > rc->ox2 - rc->rx;
            bool in_t = ty1 < rc->oy1 + rc->ry;
            bool in_b = ty2 > rc->oy2 - rc->ry;
            if ((in_l && in_t) || (in_r && in_t) || (in_l && in_b) || (in_r && in_b)) {
                g_blit_skip_reason = "non_rect_clip";
                return false;
            }
        }
    }
    if (cx1 < 0.0) cx1 = 0.0;
    if (cy1 < 0.0) cy1 = 0.0;
    if (cx2 > (double)dst->width) cx2 = (double)dst->width;
    if (cy2 > (double)dst->height) cy2 = (double)dst->height;

    int64_t icx1 = llround(cx1), icy1 = llround(cy1);
    int64_t icx2 = llround(cx2), icy2 = llround(cy2);
    int64_t ox1 = ix1 > icx1 ? ix1 : icx1;
    int64_t oy1 = iy1 > icy1 ? iy1 : icy1;
    int64_t ox2 = ix2 < icx2 ? ix2 : icx2;
    int64_t oy2 = iy2 < icy2 ? iy2 : icy2;
    if (ox2 <= ox1 || oy2 <= oy1) return true;

    bool unscaled = (xform == ASTER_2D_XFORM_NONE) &&
                    ((uint64_t)(ix2 - ix1) == i->width) &&
                    ((uint64_t)(iy2 - iy1) == i->height);
    AsterPixelRect src_rect, dst_rect;

    if (unscaled) {
        src_rect = (AsterPixelRect){
            .x = (uint32_t)(ox1 - ix1),
            .y = (uint32_t)(oy1 - iy1),
            .width = (uint32_t)(ox2 - ox1),
            .height = (uint32_t)(oy2 - oy1),
        };
        dst_rect = (AsterPixelRect){
            .x = (uint32_t)ox1,
            .y = (uint32_t)oy1,
            .width = (uint32_t)(ox2 - ox1),
            .height = (uint32_t)(oy2 - oy1),
        };
    } else if (ox1 == ix1 && oy1 == iy1 && ox2 == ix2 && oy2 == iy2) {
        src_rect = (AsterPixelRect){ 0, 0, i->width, i->height };
        dst_rect = (AsterPixelRect){
            .x = (uint32_t)ix1,
            .y = (uint32_t)iy1,
            .width = (uint32_t)(ix2 - ix1),
            .height = (uint32_t)(iy2 - iy1),
        };
    } else if (xform == ASTER_2D_XFORM_NONE) {
        /* Partially clipped scaled image: crop proportionally in source space so
         * off-screen sliding elements stay on the hardware scaler without CPU fallback. */
        double sx1 = ((double)ox1 - (double)ix1) * (double)i->width / (double)(ix2 - ix1);
        double sy1 = ((double)oy1 - (double)iy1) * (double)i->height / (double)(iy2 - iy1);
        double sx2 = ((double)ox2 - (double)ix1) * (double)i->width / (double)(ix2 - ix1);
        double sy2 = ((double)oy2 - (double)iy1) * (double)i->height / (double)(iy2 - iy1);
        int64_t isx1 = llround(sx1), isy1 = llround(sy1);
        int64_t isx2 = llround(sx2), isy2 = llround(sy2);
        if (isx1 < 0) isx1 = 0;
        if (isy1 < 0) isy1 = 0;
        if (isx2 > (int64_t)i->width) isx2 = (int64_t)i->width;
        if (isy2 > (int64_t)i->height) isy2 = (int64_t)i->height;
        if (isx2 <= isx1 || isy2 <= isy1) return true;
        src_rect = (AsterPixelRect){
            .x = (uint32_t)isx1, .y = (uint32_t)isy1,
            .width = (uint32_t)(isx2 - isx1), .height = (uint32_t)(isy2 - isy1),
        };
        dst_rect = (AsterPixelRect){
            .x = (uint32_t)ox1, .y = (uint32_t)oy1,
            .width = (uint32_t)(ox2 - ox1), .height = (uint32_t)(oy2 - oy1),
        };
    } else {
        return false;
    }

    if (dst->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
        cairo_surface_flush(state->active_cairo_surface);

    uint8_t ga = eff_alpha >= 1.0 ? 255u : (uint8_t)llround(eff_alpha * 255.0);
    AsterImageSampling samp = unscaled ? ASTER_IMAGE_NEAREST : (AsterImageSampling)n->image_sampling;
    bool ok = aster_acc2d_try_blit(g, src, src_rect, dst, dst_rect, NULL, i->opaque, ga, samp, xform);
    if (!ok && g_cprof.enabled) g_blit_skip_reason = "acc2d_gate";
    return ok;
}

static void draw_node_alpha(cairo_t *cr, AsterDrawNode *n, unsigned depth, CairoState *state, double inherited_alpha,
                            AsterTransform parent_world, bool has_region, double rx1, double ry1, double rx2, double ry2);

static cairo_operator_t cairo_blend_op(uint8_t mode)
{
    switch ((AsterBlendMode)mode) {
    case ASTER_BLEND_MULTIPLY: return CAIRO_OPERATOR_MULTIPLY;
    case ASTER_BLEND_SCREEN: return CAIRO_OPERATOR_SCREEN;
    case ASTER_BLEND_OVERLAY: return CAIRO_OPERATOR_OVERLAY;
    case ASTER_BLEND_DARKEN: return CAIRO_OPERATOR_DARKEN;
    case ASTER_BLEND_LIGHTEN: return CAIRO_OPERATOR_LIGHTEN;
    case ASTER_BLEND_PLUS_LIGHTER: return CAIRO_OPERATOR_ADD;
    case ASTER_BLEND_DEST_OUT: return CAIRO_OPERATOR_DEST_OUT;
    case ASTER_BLEND_COLOR_DODGE: return CAIRO_OPERATOR_COLOR_DODGE;
    case ASTER_BLEND_COLOR_BURN: return CAIRO_OPERATOR_COLOR_BURN;
    case ASTER_BLEND_HARD_LIGHT: return CAIRO_OPERATOR_HARD_LIGHT;
    case ASTER_BLEND_SOFT_LIGHT: return CAIRO_OPERATOR_SOFT_LIGHT;
    case ASTER_BLEND_DIFFERENCE: return CAIRO_OPERATOR_DIFFERENCE;
    case ASTER_BLEND_EXCLUSION: return CAIRO_OPERATOR_EXCLUSION;
    case ASTER_BLEND_HUE: return CAIRO_OPERATOR_HSL_HUE;
    case ASTER_BLEND_SATURATION: return CAIRO_OPERATOR_HSL_SATURATION;
    case ASTER_BLEND_COLOR: return CAIRO_OPERATOR_HSL_COLOR;
    case ASTER_BLEND_LUMINOSITY: return CAIRO_OPERATOR_HSL_LUMINOSITY;
    default: return CAIRO_OPERATOR_OVER;
    }
}

static bool acc2d_blend_for_mode(AsterGraphics *g, uint8_t mode, Aster2DBlendMode *out)
{
    if (mode == ASTER_BLEND_NORMAL) {
        *out = ASTER_2D_BLEND_SRC_OVER_PREMUL;
        return true;
    }
    if (!g || !g->domain || !g->domain->acc2d_active ||
        !(g->domain->acc2d_caps.op_caps & ASTER_2D_CAP_BLEND_MODES_EXT))
        return false;
    switch ((AsterBlendMode)mode) {
    case ASTER_BLEND_PLUS_LIGHTER: *out = ASTER_2D_BLEND_PLUS_LIGHTER; return true;
    case ASTER_BLEND_SCREEN:       *out = ASTER_2D_BLEND_SCREEN; return true;
    case ASTER_BLEND_MULTIPLY:     *out = ASTER_2D_BLEND_MULTIPLY; return true;
    default: return false;
    }
}

/* Analytical anti-aliased signed-distance rasterizer for a single device-space
 * rounded rectangle into an A8 surface (used for GPU mask_blit on rounded frosted glass). */
static void rasterize_round_clip_a8(uint8_t *dst, uint32_t stride, uint32_t w, uint32_t h,
                                    double dx, double dy, const DeviceRoundClip *rc)
{
    double cx = 0.5 * (rc->ox1 + rc->ox2);
    double cy = 0.5 * (rc->oy1 + rc->oy2);
    double hx = 0.5 * (rc->ox2 - rc->ox1);
    double hy = 0.5 * (rc->oy2 - rc->oy1);
    double r = fmin(fmin(rc->rx, rc->ry), fmin(hx, hy));
    if (r < 0.0) r = 0.0;
    double ix = hx - r, iy = hy - r;
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t *row = dst + (size_t)y * stride;
        double py = fabs((dy + (double)y + 0.5) - cy) - iy;
        double qy = py > 0.0 ? py : 0.0;
        for (uint32_t x = 0; x < w; ++x) {
            double px = fabs((dx + (double)x + 0.5) - cx) - ix;
            double qx = px > 0.0 ? px : 0.0;
            double outside = hypot(qx, qy);
            double inside = fmin(fmax(px, py), 0.0);
            double sdf = outside + inside - r;
            double cov = fmax(0.0, fmin(1.0, 0.5 - sdf));
            row[x] = (uint8_t)llround(cov * 255.0);
        }
    }
}

typedef struct {
    const uint32_t *pixels;
    uint32_t stride_px;
    int32_t surf_w, surf_h;
    int32_t dox, doy;
    int32_t left, top, right, bottom;
} BackdropCpuSrc;

static int32_t bd_mirror(int32_t p, int32_t lo, int32_t hi)
{
    int32_t sz = hi - lo;
    if (sz <= 1) return lo;
    int32_t period = sz * 2;
    int32_t off = (p - lo) % period;
    if (off < 0) off += period;
    return lo + (off < sz ? off : period - 1 - off);
}

static AsterStatus bd_cpu_read(void *ctx, double x, double y, uint32_t w, uint32_t h, uint32_t *out)
{
    const BackdropCpuSrc *s = (const BackdropCpuSrc *)ctx;
    int32_t x0 = (int32_t)floor(x), y0 = (int32_t)floor(y);
    for (uint32_t row = 0; row < h; ++row) {
        int32_t sy = y0 + (int32_t)row + s->doy;
        uint32_t *dst = out + (size_t)row * w;
        if (sy < 0 || sy >= s->surf_h) {
            memset(dst, 0, (size_t)w * 4u);
            continue;
        }
        const uint32_t *src = s->pixels + (size_t)sy * s->stride_px;
        for (uint32_t col = 0; col < w; ++col) {
            int32_t sx = x0 + (int32_t)col + s->dox;
            dst[col] = (sx >= 0 && sx < s->surf_w) ? src[sx] : 0u;
        }
    }
    return ASTER_OK;
}

static AsterStatus bd_cpu_edge(void *ctx, AsterFilterRead read, void *prefix, bool mirror,
                               double x, double y, uint32_t w, uint32_t h, uint32_t *out)
{
    (void)read; (void)prefix;
    const BackdropCpuSrc *s = (const BackdropCpuSrc *)ctx;
    int32_t x0 = (int32_t)floor(x), y0 = (int32_t)floor(y);
    if (!mirror) {
        for (uint32_t row = 0; row < h; ++row) {
            int32_t dy = y0 + (int32_t)row;
            uint32_t *dst = out + (size_t)row * w;
            if (dy < s->top || dy >= s->bottom) {
                memset(dst, 0, (size_t)w * 4u);
                continue;
            }
            int32_t sy = dy + s->doy;
            if (sy < 0 || sy >= s->surf_h) {
                memset(dst, 0, (size_t)w * 4u);
                continue;
            }
            const uint32_t *src = s->pixels + (size_t)sy * s->stride_px;
            for (uint32_t col = 0; col < w; ++col) {
                int32_t dx = x0 + (int32_t)col;
                if (dx < s->left || dx >= s->right) { dst[col] = 0u; continue; }
                int32_t sx = dx + s->dox;
                dst[col] = (sx >= 0 && sx < s->surf_w) ? src[sx] : 0u;
            }
        }
        return ASTER_OK;
    }
    for (uint32_t row = 0; row < h; ++row) {
        int32_t my = bd_mirror(y0 + (int32_t)row, s->top, s->bottom);
        int32_t sy = my + s->doy;
        uint32_t *dst = out + (size_t)row * w;
        if (sy < 0 || sy >= s->surf_h) {
            memset(dst, 0, (size_t)w * 4u);
            continue;
        }
        const uint32_t *src = s->pixels + (size_t)sy * s->stride_px;
        for (uint32_t col = 0; col < w; ++col) {
            int32_t mx = bd_mirror(x0 + (int32_t)col, s->left, s->right);
            int32_t sx = mx + s->dox;
            dst[col] = (sx >= 0 && sx < s->surf_w) ? src[sx] : 0u;
        }
    }
    return ASTER_OK;
}

static bool backdrop_ops_fast_capable(const AsterFilterOp *ops, size_t count, float *out_max_blur)
{
    if (!ops || !count) return false;
    float max_b = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        if (ops[i].kind == ASTER_FILTER_BLUR) {
            if ((float)ops[i].amount > max_b) max_b = (float)ops[i].amount;
        } else {
            float mat[20];
            if (!aster_filter_op_matrix(ops[i], mat)) return false;
        }
    }
    if (max_b < 5.0f) return false;
    *out_max_blur = max_b;
    return true;
}

static void backdrop_box_blur_h(const uint32_t *src, uint32_t src_stride,
                                uint32_t *dst, uint32_t dst_stride,
                                uint32_t w, uint32_t h, uint32_t r)
{
    uint32_t win = 2u * r + 1u;
    uint32_t inv = (uint32_t)(((1ull << 24) + (win >> 1)) / win);
    int32_t iw = (int32_t)w, ir = (int32_t)r;
    for (uint32_t y = 0; y < h; ++y) {
        const uint32_t *srow = src + (size_t)y * src_stride;
        uint32_t *drow = dst + (size_t)y * dst_stride;
        uint32_t sa = 0, sr = 0, sg = 0, sb = 0;
        for (int32_t k = -ir; k <= ir; ++k) {
            int32_t x = k < 0 ? 0 : (k >= iw ? iw - 1 : k);
            uint32_t p = srow[x];
            sa += (p >> 24) & 0xFFu;
            sr += (p >> 16) & 0xFFu;
            sg += (p >> 8) & 0xFFu;
            sb += p & 0xFFu;
        }
        for (int32_t x = 0; x < iw; ++x) {
            uint32_t oa = (sa * inv + (1u << 23)) >> 24;
            uint32_t or_ = (sr * inv + (1u << 23)) >> 24;
            uint32_t og = (sg * inv + (1u << 23)) >> 24;
            uint32_t ob = (sb * inv + (1u << 23)) >> 24;
            drow[x] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
            int32_t x_rem = x - ir; if (x_rem < 0) x_rem = 0;
            int32_t x_add = x + ir + 1; if (x_add >= iw) x_add = iw - 1;
            uint32_t pr = srow[x_rem], pa = srow[x_add];
            sa += ((pa >> 24) & 0xFFu) - ((pr >> 24) & 0xFFu);
            sr += ((pa >> 16) & 0xFFu) - ((pr >> 16) & 0xFFu);
            sg += ((pa >> 8) & 0xFFu) - ((pr >> 8) & 0xFFu);
            sb += (pa & 0xFFu) - (pr & 0xFFu);
        }
    }
}

static void backdrop_box_blur_v(const uint32_t *src, uint32_t src_stride,
                                uint32_t *dst, uint32_t dst_stride,
                                uint32_t w, uint32_t h, uint32_t r)
{
    uint32_t win = 2u * r + 1u;
    uint32_t inv = (uint32_t)(((1ull << 24) + (win >> 1)) / win);
    int32_t ih = (int32_t)h, ir = (int32_t)r;
    for (uint32_t x = 0; x < w; ++x) {
        uint32_t sa = 0, sr = 0, sg = 0, sb = 0;
        for (int32_t k = -ir; k <= ir; ++k) {
            int32_t y = k < 0 ? 0 : (k >= ih ? ih - 1 : k);
            uint32_t p = src[(size_t)y * src_stride + x];
            sa += (p >> 24) & 0xFFu;
            sr += (p >> 16) & 0xFFu;
            sg += (p >> 8) & 0xFFu;
            sb += p & 0xFFu;
        }
        for (int32_t y = 0; y < ih; ++y) {
            uint32_t oa = (sa * inv + (1u << 23)) >> 24;
            uint32_t or_ = (sr * inv + (1u << 23)) >> 24;
            uint32_t og = (sg * inv + (1u << 23)) >> 24;
            uint32_t ob = (sb * inv + (1u << 23)) >> 24;
            dst[(size_t)y * dst_stride + x] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
            int32_t y_rem = y - ir; if (y_rem < 0) y_rem = 0;
            int32_t y_add = y + ir + 1; if (y_add >= ih) y_add = ih - 1;
            uint32_t pr = src[(size_t)y_rem * src_stride + x];
            uint32_t pa = src[(size_t)y_add * src_stride + x];
            sa += ((pa >> 24) & 0xFFu) - ((pr >> 24) & 0xFFu);
            sr += ((pa >> 16) & 0xFFu) - ((pr >> 16) & 0xFFu);
            sg += ((pa >> 8) & 0xFFu) - ((pr >> 8) & 0xFFu);
            sb += (pa & 0xFFu) - (pr & 0xFFu);
        }
    }
}

/* Kovesi 3-pass symmetric box blur matching Gaussian sigma with clamp-to-edge. */
static void backdrop_box_blur_clamp(uint32_t *px, uint32_t stride_px, uint32_t *tmp,
                                    uint32_t w, uint32_t h, double sigma)
{
    if (!px || !tmp || !w || !h || sigma <= 0.2) return;
    if (sigma > 64.0) sigma = 64.0;
    double wl_f = floor(sqrt(4.0 * sigma * sigma + 1.0));
    uint32_t wl = wl_f < 1.0 ? 1u : (uint32_t)wl_f;
    if ((wl & 1u) == 0u && wl > 1u) wl--;
    uint32_t r_lo = (wl - 1u) >> 1;
    uint32_t r_hi = r_lo + 1u;
    double denom = -4.0 * (double)wl - 4.0;
    double m_f = (12.0 * sigma * sigma - 3.0 * (double)wl * (double)wl - 12.0 * (double)wl - 9.0) / denom;
    int m = (int)llround(m_f);
    if (m < 0) m = 0;
    if (m > 3) m = 3;
    for (int pass = 0; pass < 3; ++pass) {
        uint32_t r = (pass < m) ? r_lo : r_hi;
        if (r == 0u) continue;
        backdrop_box_blur_h(px, stride_px, tmp, w, w, h, r);
        backdrop_box_blur_v(tmp, w, px, stride_px, w, h, r);
    }
}

/* Q12 fixed-point premultiplied ARGB8888 color matrix (zero float in pixel loop). */
static void backdrop_apply_color_op_q12(uint32_t *px, uint32_t stride_px,
                                        uint32_t w, uint32_t h, AsterFilterOp op)
{
    float fm[20];
    if (!aster_filter_op_matrix(op, fm)) return;
    if (op.kind == ASTER_FILTER_OPACITY) {
        int32_t as = (int32_t)llround((double)fm[18] * 4096.0);
        if (as < 0) as = 0;
        if (as >= 4096) return;
        for (uint32_t y = 0; y < h; ++y) {
            uint32_t *row = px + (size_t)y * stride_px;
            for (uint32_t x = 0; x < w; ++x) {
                uint32_t p = row[x];
                int32_t a = (((int32_t)((p >> 24) & 0xFFu) * as) + 2048) >> 12;
                int32_t r = (((int32_t)((p >> 16) & 0xFFu) * as) + 2048) >> 12;
                int32_t g = (((int32_t)((p >> 8) & 0xFFu) * as) + 2048) >> 12;
                int32_t b = (((int32_t)(p & 0xFFu) * as) + 2048) >> 12;
                if (a > 255) a = 255;
                if (r > a) r = a; if (g > a) g = a; if (b > a) b = a;
                row[x] = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
        return;
    }
    int32_t m00 = (int32_t)llround((double)fm[0] * 4096.0);
    int32_t m01 = (int32_t)llround((double)fm[1] * 4096.0);
    int32_t m02 = (int32_t)llround((double)fm[2] * 4096.0);
    int32_t b0  = (int32_t)llround((double)fm[4] * 4096.0);
    int32_t m10 = (int32_t)llround((double)fm[5] * 4096.0);
    int32_t m11 = (int32_t)llround((double)fm[6] * 4096.0);
    int32_t m12 = (int32_t)llround((double)fm[7] * 4096.0);
    int32_t b1  = (int32_t)llround((double)fm[9] * 4096.0);
    int32_t m20 = (int32_t)llround((double)fm[10] * 4096.0);
    int32_t m21 = (int32_t)llround((double)fm[11] * 4096.0);
    int32_t m22 = (int32_t)llround((double)fm[12] * 4096.0);
    int32_t b2  = (int32_t)llround((double)fm[14] * 4096.0);
    for (uint32_t y = 0; y < h; ++y) {
        uint32_t *row = px + (size_t)y * stride_px;
        for (uint32_t x = 0; x < w; ++x) {
            uint32_t p = row[x];
            int32_t a = (int32_t)((p >> 24) & 0xFFu);
            if (!a) continue;
            int32_t r = (int32_t)((p >> 16) & 0xFFu);
            int32_t g = (int32_t)((p >> 8) & 0xFFu);
            int32_t b = (int32_t)(p & 0xFFu);
            int32_t nr = (m00 * r + m01 * g + m02 * b + b0 * a + 2048) >> 12;
            int32_t ng = (m10 * r + m11 * g + m12 * b + b1 * a + 2048) >> 12;
            int32_t nb = (m20 * r + m21 * g + m22 * b + b2 * a + 2048) >> 12;
            if (nr < 0) nr = 0; else if (nr > a) nr = a;
            if (ng < 0) ng = 0; else if (ng > a) ng = a;
            if (nb < 0) nb = 0; else if (nb > a) nb = a;
            row[x] = ((uint32_t)a << 24) | ((uint32_t)nr << 16) | ((uint32_t)ng << 8) | (uint32_t)nb;
        }
    }
}

static void backdrop_downsample_cpu(const uint32_t *src_px, uint32_t src_stride,
                                    int32_t surf_w, int32_t surf_h,
                                    int32_t sx0, int32_t sy0, uint32_t bw, uint32_t bh,
                                    uint32_t ds, uint32_t *dst_px, uint32_t sw, uint32_t sh)
{
    for (uint32_t dy = 0; dy < sh; ++dy) {
        uint32_t y_base = dy * ds;
        uint32_t y_end = y_base + ds;
        if (y_end > bh) y_end = bh;
        uint32_t *drow = dst_px + (size_t)dy * sw;
        for (uint32_t dx = 0; dx < sw; ++dx) {
            uint32_t x_base = dx * ds;
            uint32_t x_end = x_base + ds;
            if (x_end > bw) x_end = bw;
            uint32_t sa = 0, sr = 0, sg = 0, sb = 0, cnt = 0;
            for (uint32_t yy = y_base; yy < y_end; ++yy) {
                int32_t py = sy0 + (int32_t)yy;
                if (py < 0) py = 0; else if (py >= surf_h) py = surf_h - 1;
                const uint32_t *srow = src_px + (size_t)py * src_stride;
                for (uint32_t xx = x_base; xx < x_end; ++xx) {
                    int32_t px_i = sx0 + (int32_t)xx;
                    if (px_i < 0) px_i = 0; else if (px_i >= surf_w) px_i = surf_w - 1;
                    uint32_t p = srow[px_i];
                    sa += (p >> 24) & 0xFFu;
                    sr += (p >> 16) & 0xFFu;
                    sg += (p >> 8) & 0xFFu;
                    sb += p & 0xFFu;
                    cnt++;
                }
            }
            if (!cnt) { drow[dx] = 0u; continue; }
            uint32_t half = cnt >> 1;
            drow[dx] = (((sa + half) / cnt) << 24) |
                       (((sr + half) / cnt) << 16) |
                       (((sg + half) / cnt) << 8) |
                       ((sb + half) / cnt);
        }
    }
}

static bool backdrop_ops_hw_capable(AsterGraphics *g, const AsterFilterOp *ops, size_t count, float *out_max_blur)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !ops || !count) return false;
    uint64_t caps = g->domain->acc2d_caps.op_caps;
    float max_b = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        if (ops[i].kind == ASTER_FILTER_BLUR) {
            if (!(caps & ASTER_2D_CAP_GAUSSIAN_BLUR)) return false;
            if ((float)ops[i].amount > max_b) max_b = (float)ops[i].amount;
        } else {
            float mat[20];
            if (!aster_filter_op_matrix(ops[i], mat)) return false;
            if (!(caps & ASTER_2D_CAP_COLOR_MATRIX)) return false;
        }
    }
    *out_max_blur = max_b;
    return true;
}

static void render_backdrop_node(cairo_t *cr, AsterDrawNode *n, CairoState *state, double eff_alpha)
{
    AsterBackdropPayload *bd = n->backdrop;
    if (!bd || !bd->op_count || bd->bounds.width <= 0.0 || bd->bounds.height <= 0.0) return;
    AsterGraphics *g = n->graphics;

    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);
    double bx[2] = { bd->bounds.x, bd->bounds.x + bd->bounds.width };
    double by[2] = { bd->bounds.y, bd->bounds.y + bd->bounds.height };
    double ex1 = 1e30, ey1 = 1e30, ex2 = -1e30, ey2 = -1e30;
    for (int a = 0; a < 2; ++a) for (int b = 0; b < 2; ++b) {
        double px = ctm.xx * bx[a] + ctm.xy * by[b] + ctm.x0;
        double py = ctm.yx * bx[a] + ctm.yy * by[b] + ctm.y0;
        if (px < ex1) ex1 = px;
        if (px > ex2) ex2 = px;
        if (py < ey1) ey1 = py;
        if (py > ey2) ey2 = py;
    }
    if (!isfinite(ex1) || !isfinite(ey1) || !isfinite(ex2) || !isfinite(ey2)) return;

    cairo_surface_t *dst_cs = cairo_get_group_target(cr);
    cairo_surface_t *src_cs = (bd->use_parent_surface && state->parent_cairo_surface)
        ? state->parent_cairo_surface : dst_cs;
    if (!src_cs || cairo_surface_get_type(src_cs) != CAIRO_SURFACE_TYPE_IMAGE ||
        cairo_image_surface_get_format(src_cs) != CAIRO_FORMAT_ARGB32)
        return;

    double dox = 0.0, doy = 0.0;
    cairo_surface_get_device_offset(src_cs, &dox, &doy);
    int surf_w = cairo_image_surface_get_width(src_cs);
    int surf_h = cairo_image_surface_get_height(src_cs);
    if (surf_w <= 0 || surf_h <= 0) return;

    int32_t min_dx = (int32_t)floor(-dox);
    int32_t min_dy = (int32_t)floor(-doy);
    int32_t max_dx = min_dx + surf_w;
    int32_t max_dy = min_dy + surf_h;

    int32_t dx1 = (int32_t)floor(ex1), dy1 = (int32_t)floor(ey1);
    int32_t dx2 = (int32_t)ceil(ex2),  dy2 = (int32_t)ceil(ey2);
    if (dx1 < min_dx) dx1 = min_dx;
    if (dy1 < min_dy) dy1 = min_dy;
    if (dx2 > max_dx) dx2 = max_dx;
    if (dy2 > max_dy) dy2 = max_dy;
    if (dx2 <= dx1 || dy2 <= dy1) return;

    uint32_t bw = (uint32_t)(dx2 - dx1);
    uint32_t bh = (uint32_t)(dy2 - dy1);

    /* Hardware acc2d path (GPU blur + color_matrix + optional rounded-rect mask_blit). */
    Aster2DSurface *src_hw = (bd->use_parent_surface && state->parent_hw_dst)
        ? state->parent_hw_dst
        : ((dst_cs == state->active_cairo_surface) ? state->active_hw_dst : NULL);
    Aster2DSurface *dst_hw = (dst_cs == state->active_cairo_surface) ? state->active_hw_dst : NULL;
    float max_blur = 0.0f;
    if (src_hw && fabs(dox) < 1e-6 && fabs(doy) < 1e-6 &&
        dx1 >= 0 && dy1 >= 0 && (uint32_t)dx2 <= src_hw->width && (uint32_t)dy2 <= src_hw->height &&
        backdrop_ops_hw_capable(g, bd->ops, bd->op_count, &max_blur)) {
        uint32_t ds = (max_blur >= 12.0f && bw >= 32u && bh >= 32u) ? 4u
                    : (max_blur >= 5.0f && bw >= 16u && bh >= 16u) ? 2u : 1u;
        uint32_t sw = (bw + ds - 1u) / ds;
        uint32_t sh = (bh + ds - 1u) / ds;
        if (sw < 1u) sw = 1u;
        if (sh < 1u) sh = 1u;
        Aster2DSurface *tmp_a = aster_acc2d_acquire_group_surface(g, sw, sh);
        Aster2DSurface *tmp_b = tmp_a ? aster_acc2d_acquire_group_surface(g, sw, sh) : NULL;
        if (tmp_a && tmp_b) {
            if (src_hw->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
                cairo_surface_flush(src_cs);
            AsterPixelRect src_r = { (uint32_t)dx1, (uint32_t)dy1, bw, bh };
            AsterPixelRect full_s = { 0, 0, sw, sh };
            bool ok = aster_acc2d_try_blit_blend(g, src_hw, src_r, tmp_a, full_s, NULL, false, 255u,
                                                 ds > 1u ? ASTER_IMAGE_BILINEAR : ASTER_IMAGE_NEAREST,
                                                 ASTER_2D_XFORM_NONE, ASTER_2D_BLEND_SRC);
            Aster2DSurface *cur = tmp_a, *nxt = tmp_b;
            for (size_t i = 0; ok && i < bd->op_count; ++i) {
                if (bd->ops[i].kind == ASTER_FILTER_BLUR) {
                    float rad = (float)(bd->ops[i].amount / (double)ds);
                    if (rad > 0.05f) {
                        if (rad > 64.0f) rad = 64.0f;
                        ok = aster_acc2d_try_blur(g, cur, full_s, nxt, full_s, rad, rad);
                        if (ok) { Aster2DSurface *t = cur; cur = nxt; nxt = t; }
                    }
                } else {
                    float mat[20];
                    if (aster_filter_op_matrix(bd->ops[i], mat)) {
                        ok = aster_acc2d_try_color_matrix(g, cur, full_s, nxt, full_s, mat);
                        if (ok) { Aster2DSurface *t = cur; cur = nxt; nxt = t; }
                    }
                }
            }
            if (ok) {
                uint8_t ga = eff_alpha >= 1.0 ? 255u : (uint8_t)llround(eff_alpha * 255.0);
                AsterImageSampling samp = ds > 1u ? ASTER_IMAGE_BILINEAR : ASTER_IMAGE_NEAREST;
                bool composited = false;
                if (dst_hw && !state->non_round_clip && state->round_clip_count == 0u) {
                    if (dst_hw->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
                        cairo_surface_flush(dst_cs);
                    composited = aster_acc2d_try_blit_blend(g, cur, full_s, dst_hw, src_r, NULL, false,
                                                            ga, samp, ASTER_2D_XFORM_NONE,
                                                            ASTER_2D_BLEND_SRC_OVER_PREMUL);
                } else if (dst_hw && !state->non_round_clip && state->round_clip_count == 1u &&
                           (g->domain->acc2d_caps.op_caps & ASTER_2D_CAP_MASK_BLIT)) {
                    AsterAcc2DOwnedSurface *mask_owned = NULL;
                    if (aster_acc2d_alloc_a8_surface(g, bw, bh, &mask_owned) && mask_owned) {
                        if (aster_acc2d_ensure_cpu(g, &mask_owned->surface, NULL) == ASTER_OK &&
                            mask_owned->surface.vaddr) {
                            rasterize_round_clip_a8((uint8_t *)mask_owned->surface.vaddr,
                                                    mask_owned->surface.stride_bytes, bw, bh,
                                                    (double)dx1, (double)dy1, &state->round_clips[0]);
                            mask_owned->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
                            if (dst_hw->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
                                cairo_surface_flush(dst_cs);
                            AsterPixelRect mr = { 0, 0, bw, bh };
                            composited = aster_acc2d_try_mask_blit(g, cur, full_s, &mask_owned->surface, mr,
                                                                   dst_hw, src_r, NULL,
                                                                   ASTER_2D_BLEND_SRC_OVER_PREMUL, ga, samp);
                        }
                        aster_acc2d_free_owned_surface(mask_owned);
                    }
                }
                if (!composited && aster_acc2d_ensure_cpu(g, cur, NULL) == ASTER_OK && cur->vaddr) {
                    ensure_cairo_cpu_write(g, state, cr);
                    cairo_surface_t *cs = cairo_image_surface_create_for_data(
                        (unsigned char *)cur->vaddr, CAIRO_FORMAT_ARGB32,
                        (int)sw, (int)sh, (int)cur->stride_bytes);
                    cairo_save(cr);
                    cairo_identity_matrix(cr);
                    cairo_translate(cr, (double)dx1, (double)dy1);
                    if (ds > 1u) cairo_scale(cr, (double)bw / (double)sw, (double)bh / (double)sh);
                    cairo_set_source_surface(cr, cs, 0.0, 0.0);
                    cairo_pattern_set_filter(cairo_get_source(cr),
                                             ds > 1u ? CAIRO_FILTER_BILINEAR : CAIRO_FILTER_NEAREST);
                    cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
                    if (eff_alpha < 1.0) cairo_paint_with_alpha(cr, eff_alpha);
                    else cairo_paint(cr);
                    cairo_restore(cr);
                    cairo_surface_destroy(cs);
                    composited = true;
                }
                if (composited) {
                    aster_acc2d_release_group_surface(g, tmp_b);
                    aster_acc2d_release_group_surface(g, tmp_a);
                    return;
                }
            }
        }
        if (tmp_b) aster_acc2d_release_group_surface(g, tmp_b);
        if (tmp_a) aster_acc2d_release_group_surface(g, tmp_a);
    }

    /* Fast hybrid/downsampled frosted-glass path (blur >= 5px + optional color matrices):
     * Avoids full-res 128x64 halo tiling and fp64 Eigen transfers on embedded SoCs (e.g. RK3506).
     * Uses HW bilinear downscale/upscale when surfaces live in HW domain, or direct L1-cache
     * CPU 4x4 box downsample + 3-pass edge-clamped O(1) box blur + Q12 integer color matrix. */
    if (backdrop_ops_fast_capable(bd->ops, bd->op_count, &max_blur)) {
        uint32_t ds = (max_blur >= 12.0f && bw >= 32u && bh >= 32u) ? 4u
                    : (bw >= 16u && bh >= 16u) ? 2u : 1u;
        uint32_t sw = (bw + ds - 1u) / ds;
        uint32_t sh = (bh + ds - 1u) / ds;
        if (sw < 1u) sw = 1u;
        if (sh < 1u) sh = 1u;
        uint32_t *scratch = aster_allocate(g->owner, (size_t)sw * (size_t)sh * 4u);
        if (scratch) {
            Aster2DSurface *tmp_hw = NULL;
            uint32_t *work_px = NULL;
            uint32_t work_stride = sw;
            bool hw_downscaled = false;

            /* If src_hw is already HW_DIRTY, downscale via HW RGA/GPU to avoid full-FB sync_for_cpu. */
            if (src_hw && src_hw->domain == ASTER_2D_DOMAIN_HW_DIRTY &&
                fabs(dox) < 1e-6 && fabs(doy) < 1e-6 &&
                dx1 >= 0 && dy1 >= 0 && (uint32_t)dx2 <= src_hw->width && (uint32_t)dy2 <= src_hw->height &&
                (g->domain->acc2d_caps.op_caps & ASTER_2D_CAP_SCALE_BILINEAR)) {
                tmp_hw = aster_acc2d_acquire_group_surface(g, sw, sh);
                if (tmp_hw) {
                    AsterPixelRect src_r = { (uint32_t)dx1, (uint32_t)dy1, bw, bh };
                    AsterPixelRect full_s = { 0, 0, sw, sh };
                    if (aster_acc2d_try_blit_blend(g, src_hw, src_r, tmp_hw, full_s, NULL, false, 255u,
                                                   ds > 1u ? ASTER_IMAGE_BILINEAR : ASTER_IMAGE_NEAREST,
                                                   ASTER_2D_XFORM_NONE, ASTER_2D_BLEND_SRC) &&
                        aster_acc2d_ensure_cpu(g, tmp_hw, NULL) == ASTER_OK && tmp_hw->vaddr &&
                        (tmp_hw->stride_bytes & 3u) == 0u) {
                        work_px = (uint32_t *)tmp_hw->vaddr;
                        work_stride = tmp_hw->stride_bytes >> 2;
                        hw_downscaled = true;
                    } else {
                        aster_acc2d_release_group_surface(g, tmp_hw);
                        tmp_hw = NULL;
                    }
                }
            }

            uint32_t *cpu_work = NULL;
            if (!hw_downscaled) {
                if (src_hw && src_hw->domain == ASTER_2D_DOMAIN_HW_DIRTY) {
                    if (aster_acc2d_ensure_cpu(g, src_hw, NULL) != ASTER_OK) {
                        aster_free(g->owner, scratch);
                        state->error = ASTER_IO;
                        return;
                    }
                    cairo_surface_mark_dirty(src_cs);
                }
                cairo_surface_flush(src_cs);
                const uint32_t *spx = (const uint32_t *)cairo_image_surface_get_data(src_cs);
                int sstride = cairo_image_surface_get_stride(src_cs);
                if (spx && (sstride & 3) == 0) {
                    cpu_work = aster_allocate(g->owner, (size_t)sw * (size_t)sh * 4u);
                    if (cpu_work) {
                        backdrop_downsample_cpu(spx, (uint32_t)(sstride >> 2), surf_w, surf_h,
                                                dx1 + (int32_t)llround(dox), dy1 + (int32_t)llround(doy),
                                                bw, bh, ds, cpu_work, sw, sh);
                        work_px = cpu_work;
                        work_stride = sw;
                    }
                }
            }

            if (work_px) {
                for (size_t i = 0; i < bd->op_count; ++i) {
                    if (bd->ops[i].kind == ASTER_FILTER_BLUR) {
                        double sigma = bd->ops[i].amount / (double)ds;
                        backdrop_box_blur_clamp(work_px, work_stride, scratch, sw, sh, sigma);
                    } else {
                        backdrop_apply_color_op_q12(work_px, work_stride, sw, sh, bd->ops[i]);
                    }
                }
                bool composited = false;
                if (tmp_hw) {
                    tmp_hw->domain = ASTER_2D_DOMAIN_CPU_DIRTY;
                    if (dst_hw && dst_hw->domain == ASTER_2D_DOMAIN_HW_DIRTY &&
                        !state->non_round_clip && state->round_clip_count == 0u &&
                        dx1 >= 0 && dy1 >= 0 && (uint32_t)dx2 <= dst_hw->width && (uint32_t)dy2 <= dst_hw->height) {
                        uint8_t ga = eff_alpha >= 1.0 ? 255u : (uint8_t)llround(eff_alpha * 255.0);
                        AsterPixelRect full_s = { 0, 0, sw, sh };
                        AsterPixelRect dst_r = { (uint32_t)dx1, (uint32_t)dy1, bw, bh };
                        composited = aster_acc2d_try_blit_blend(
                            g, tmp_hw, full_s, dst_hw, dst_r, NULL, false, ga,
                            ds > 1u ? ASTER_IMAGE_BILINEAR : ASTER_IMAGE_NEAREST,
                            ASTER_2D_XFORM_NONE, ASTER_2D_BLEND_SRC_OVER_PREMUL);
                    }
                }
                if (!composited) {
                    ensure_cairo_cpu_write(g, state, cr);
                    cairo_surface_t *cs = cairo_image_surface_create_for_data(
                        (unsigned char *)work_px, CAIRO_FORMAT_ARGB32,
                        (int)sw, (int)sh, (int)(work_stride * 4u));
                    cairo_save(cr);
                    cairo_identity_matrix(cr);
                    cairo_translate(cr, (double)dx1, (double)dy1);
                    if (ds > 1u) cairo_scale(cr, (double)bw / (double)sw, (double)bh / (double)sh);
                    cairo_set_source_surface(cr, cs, 0.0, 0.0);
                    cairo_pattern_set_filter(cairo_get_source(cr),
                                             ds > 1u ? CAIRO_FILTER_BILINEAR : CAIRO_FILTER_NEAREST);
                    cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
                    if (eff_alpha < 1.0) cairo_paint_with_alpha(cr, eff_alpha);
                    else cairo_paint(cr);
                    cairo_restore(cr);
                    cairo_surface_destroy(cs);
                }
                if (cpu_work) aster_free(g->owner, cpu_work);
                if (tmp_hw) aster_acc2d_release_group_surface(g, tmp_hw);
                aster_free(g->owner, scratch);
                return;
            }
            if (tmp_hw) aster_acc2d_release_group_surface(g, tmp_hw);
            aster_free(g->owner, scratch);
        }
    }

    /* Pure-CPU region compositing path: reads directly from src_cs (zero behind-scene re-renders). */
    if (src_hw) {
        if (aster_acc2d_ensure_cpu(g, src_hw, NULL) != ASTER_OK) { state->error = ASTER_IO; return; }
        cairo_surface_mark_dirty(src_cs);
    }
    cairo_surface_flush(src_cs);
    const uint32_t *src_px = (const uint32_t *)cairo_image_surface_get_data(src_cs);
    int src_stride = cairo_image_surface_get_stride(src_cs);
    if (!src_px || (src_stride & 3) != 0) return;

    uint32_t *out_px = aster_allocate(g->owner, (size_t)bw * (size_t)bh * 4u);
    if (!out_px) { state->error = ASTER_NOMEM; return; }

    BackdropCpuSrc bsrc = {
        .pixels = src_px,
        .stride_px = (uint32_t)(src_stride >> 2),
        .surf_w = surf_w,
        .surf_h = surf_h,
        .dox = (int32_t)llround(dox),
        .doy = (int32_t)llround(doy),
        .left = dx1,
        .top = dy1,
        .right = dx2,
        .bottom = dy2,
    };

    uint32_t tw = bw < 512u ? bw : 512u, th = bh < 256u ? bh : 256u;
    uint32_t *tile = aster_allocate(g->owner, (size_t)tw * (size_t)th * 4u);
    if (!tile) {
        aster_free(g->owner, out_px);
        state->error = ASTER_NOMEM;
        return;
    }
    AsterStatus st = ASTER_OK;
    for (uint32_t y = 0; st == ASTER_OK && y < bh; y += th) {
        for (uint32_t x = 0; st == ASTER_OK && x < bw; x += tw) {
            uint32_t cols = bw - x < tw ? bw - x : tw;
            uint32_t rows = bh - y < th ? bh - y : th;
            st = aster_filter_tile(g->owner, bd->ops, bd->op_count, bd_cpu_read, bd_cpu_edge, &bsrc,
                                   (double)dx1 + (double)x, (double)dy1 + (double)y, cols, rows, tile);
            if (st == ASTER_OK) {
                for (uint32_t r = 0; r < rows; ++r)
                    memcpy(out_px + (size_t)(y + r) * bw + x, tile + (size_t)r * cols, (size_t)cols * 4u);
            }
        }
    }
    aster_free(g->owner, tile);
    if (st != ASTER_OK) {
        aster_free(g->owner, out_px);
        state->error = st;
        return;
    }

    ensure_cairo_cpu_write(g, state, cr);
    cairo_surface_t *res = cairo_image_surface_create_for_data(
        (unsigned char *)out_px, CAIRO_FORMAT_ARGB32, (int)bw, (int)bh, (int)(bw * 4u));
    cairo_save(cr);
    cairo_identity_matrix(cr);
    cairo_set_source_surface(cr, res, (double)dx1, (double)dy1);
    if (eff_alpha < 1.0) cairo_paint_with_alpha(cr, eff_alpha);
    else cairo_paint(cr);
    cairo_restore(cr);
    cairo_surface_destroy(res);
    aster_free(g->owner, out_px);
}

static bool invert_3x3(const double m[9], double inv[9])
{
    double c00 = m[4]*m[8] - m[5]*m[7];
    double c01 = m[5]*m[6] - m[3]*m[8];
    double c02 = m[3]*m[7] - m[4]*m[6];
    double det = m[0]*c00 + m[1]*c01 + m[2]*c02;
    if (fabs(det) < 1e-12) return false;
    double id = 1.0 / det;
    inv[0] = c00 * id;
    inv[1] = (m[2]*m[7] - m[1]*m[8]) * id;
    inv[2] = (m[1]*m[5] - m[2]*m[4]) * id;
    inv[3] = c01 * id;
    inv[4] = (m[0]*m[8] - m[2]*m[6]) * id;
    inv[5] = (m[2]*m[3] - m[0]*m[5]) * id;
    inv[6] = c02 * id;
    inv[7] = (m[1]*m[6] - m[0]*m[7]) * id;
    inv[8] = (m[0]*m[4] - m[1]*m[3]) * id;
    return true;
}

typedef struct {
    const uint32_t *sp;
    uint32_t *out_px;
    uint32_t sw, sh, sstride;
    int32_t ox1, oy1, tw, th;
    /* Homography mapping device (dx, dy, 1) -> Q8 source coords (u/w, v/w). */
    float m[9];
} FastPerspJob;

static void fast_persp_rows(const FastPerspJob *j, int32_t y_start, int32_t y_end)
{
    const uint32_t *sp = j->sp;
    uint32_t *out = j->out_px;
    const int32_t sw = (int32_t)j->sw, sh = (int32_t)j->sh;
    const uint32_t sstride = j->sstride;
    const int32_t tw = j->tw;
    const float m0 = j->m[0], m1 = j->m[1], m2 = j->m[2];
    const float m3 = j->m[3], m4 = j->m[4], m5 = j->m[5];
    const float m6 = j->m[6], m7 = j->m[7], m8 = j->m[8];
    const float dx0 = (float)j->ox1 + 0.5f;

    for (int32_t y = y_start; y < y_end; ++y) {
        float dy = (float)(j->oy1 + y) + 0.5f;
        float u = m0 * dx0 + m1 * dy + m2;
        float v = m3 * dx0 + m4 * dy + m5;
        float w = m6 * dx0 + m7 * dy + m8;
        uint32_t *drow = out + (size_t)y * (size_t)tw;
        for (int32_t x = 0; x < tw; ++x, u += m0, v += m3, w += m6) {
            if (fabsf(w) < 1e-6f) continue;
            float inv_w = 1.0f / w;
            float sxf = u * inv_w;
            float syf = v * inv_w;
            /* Fast integer floor via shift (handle negative coords up to -1 safely). */
            int32_t sx_q8 = (int32_t)(sxf >= 0.0f ? (sxf + 0.5f) : (sxf - 0.5f));
            int32_t sy_q8 = (int32_t)(syf >= 0.0f ? (syf + 0.5f) : (syf - 0.5f));
            int32_t ix = sx_q8 >> 8;
            int32_t iy = sy_q8 >> 8;
            if (ix < -1 || iy < -1 || ix >= sw || iy >= sh) continue;
            uint32_t fx = (uint32_t)(sx_q8 & 255);
            uint32_t fy = (uint32_t)(sy_q8 & 255);
            uint32_t p00, p10, p01, p11;
            if (ix >= 0 && iy >= 0 && ix + 1 < sw && iy + 1 < sh) {
                const uint32_t *r0 = sp + (size_t)iy * sstride + (uint32_t)ix;
                const uint32_t *r1 = r0 + sstride;
                p00 = r0[0]; p10 = r0[1];
                p01 = r1[0]; p11 = r1[1];
            } else {
                p00 = (ix >= 0 && iy >= 0 && ix < sw && iy < sh) ? sp[(size_t)iy * sstride + (uint32_t)ix] : 0u;
                p10 = (ix + 1 >= 0 && iy >= 0 && ix + 1 < sw && iy < sh) ? sp[(size_t)iy * sstride + (uint32_t)(ix + 1)] : 0u;
                p01 = (ix >= 0 && iy + 1 >= 0 && ix < sw && iy + 1 < sh) ? sp[(size_t)(iy + 1) * sstride + (uint32_t)ix] : 0u;
                p11 = (ix + 1 >= 0 && iy + 1 >= 0 && ix + 1 < sw && iy + 1 < sh) ? sp[(size_t)(iy + 1) * sstride + (uint32_t)(ix + 1)] : 0u;
            }
            if ((p00 | p10 | p01 | p11) == 0u) continue;
            uint32_t wx0 = 256u - fx, wy0 = 256u - fy;
            uint32_t w00 = (wx0 * wy0) >> 8;
            uint32_t w10 = (fx  * wy0) >> 8;
            uint32_t w01 = (wx0 * fy)  >> 8;
            uint32_t w11 = 256u - w00 - w10 - w01;
            uint32_t rb = (((p00 & 0x00FF00FFu) * w00 + (p10 & 0x00FF00FFu) * w10 +
                            (p01 & 0x00FF00FFu) * w01 + (p11 & 0x00FF00FFu) * w11 +
                            0x00800080u) >> 8) & 0x00FF00FFu;
            uint32_t ag = ((((p00 >> 8) & 0x00FF00FFu) * w00 + ((p10 >> 8) & 0x00FF00FFu) * w10 +
                            ((p01 >> 8) & 0x00FF00FFu) * w01 + ((p11 >> 8) & 0x00FF00FFu) * w11 +
                            0x00800080u) >> 8) & 0x00FF00FFu;
            drow[x] = rb | (ag << 8);
        }
    }
}

static void fast_persp_slice(void *user, uint32_t begin, uint32_t end, uint32_t worker_id)
{
    (void)worker_id;
    const FastPerspJob *j = (const FastPerspJob *)user;
    fast_persp_rows(j, (int32_t)begin, (int32_t)end);
}

static void render_persp_node(cairo_t *cr, AsterDrawNode *n, unsigned depth, CairoState *state,
                              double eff_alpha, AsterTransform world,
                              bool has_region, double rx1, double ry1, double rx2, double ry2)
{
    uint64_t ts_persp = g_cprof.enabled ? aster_now_ns(n->graphics->owner) : 0;
    AsterGraphics *g = n->graphics;
    const AsterPerspPayload *pp = n->persp;
    if (!pp || pp->bounds.width <= 0.0 || pp->bounds.height <= 0.0) return;

    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);
    double sx = hypot(ctm.xx, ctm.yx), sy = hypot(ctm.xy, ctm.yy);
    if (sx < 1e-3 || sy < 1e-3) return;
    uint32_t sw = (uint32_t)ceil(pp->bounds.width * sx);
    uint32_t sh = (uint32_t)ceil(pp->bounds.height * sy);
    if (sw < 1u || sh < 1u || sw > 4096u || sh > 4096u) return;

    /* Project the 4 local corners through homography h[9] then device CTM. */
    double lx[4] = { pp->bounds.x, pp->bounds.x + pp->bounds.width,
                     pp->bounds.x + pp->bounds.width, pp->bounds.x };
    double ly[4] = { pp->bounds.y, pp->bounds.y,
                     pp->bounds.y + pp->bounds.height, pp->bounds.y + pp->bounds.height };
    float dst_xy[8], dst_w[4];
    double minx = 1e30, miny = 1e30, maxx = -1e30, maxy = -1e30;
    for (int i = 0; i < 4; ++i) {
        double px = pp->h[0]*lx[i] + pp->h[1]*ly[i] + pp->h[2];
        double py = pp->h[3]*lx[i] + pp->h[4]*ly[i] + pp->h[5];
        double pw = pp->h[6]*lx[i] + pp->h[7]*ly[i] + pp->h[8];
        if (pw <= 1e-4) return;
        double ux = px / pw, uy = py / pw;
        double dx = ctm.xx * ux + ctm.xy * uy + ctm.x0;
        double dy = ctm.yx * ux + ctm.yy * uy + ctm.y0;
        dst_xy[i*2 + 0] = (float)dx;
        dst_xy[i*2 + 1] = (float)dy;
        dst_w[i] = (float)pw;
        if (dx < minx) minx = dx;
        if (dx > maxx) maxx = dx;
        if (dy < miny) miny = dy;
        if (dy > maxy) maxy = dy;
    }

    /* Render child subtree into an offscreen scratch surface. */
    Aster2DSurface *dst_hw = (cairo_get_group_target(cr) == state->active_cairo_surface)
        ? state->active_hw_dst : NULL;
    Aster2DBlendMode hw_blend = ASTER_2D_BLEND_SRC_OVER_PREMUL;
    bool hw_ok = dst_hw && !state->non_round_clip && state->round_clip_count == 0u &&
                 g->domain->acc2d_active && (g->domain->acc2d_caps.op_caps & ASTER_2D_CAP_PERSPECTIVE) &&
                 acc2d_blend_for_mode(g, n->blend_mode, &hw_blend);

    Aster2DSurface *hw_src = hw_ok ? aster_acc2d_acquire_group_surface(g, sw, sh) : NULL;
    uint32_t *cpu_src = NULL;
    cairo_surface_t *gcs = NULL;
    if (hw_src) {
        if (!aster_acc2d_clear_staging(g, hw_src, (AsterPixelRect){0, 0, sw, sh})) {
            if (aster_acc2d_ensure_cpu(g, hw_src, NULL) == ASTER_OK && hw_src->vaddr) {
                for (uint32_t y = 0; y < sh; ++y)
                    memset((uint8_t *)hw_src->vaddr + (size_t)y * hw_src->stride_bytes, 0, (size_t)sw * 4u);
                hw_src->domain = ASTER_2D_DOMAIN_CPU_DIRTY;
            }
        }
        gcs = cairo_image_surface_create_for_data(
            (unsigned char *)hw_src->vaddr, CAIRO_FORMAT_ARGB32, (int)sw, (int)sh, (int)hw_src->stride_bytes);
    } else {
        cpu_src = aster_allocate(g->owner, (size_t)sw * (size_t)sh * 4u);
        if (!cpu_src) { state->error = ASTER_NOMEM; return; }
        memset(cpu_src, 0, (size_t)sw * (size_t)sh * 4u);
        gcs = cairo_image_surface_create_for_data(
            (unsigned char *)cpu_src, CAIRO_FORMAT_ARGB32, (int)sw, (int)sh, (int)(sw * 4u));
    }
    cairo_t *gcr = cairo_create(gcs);
    cairo_set_antialias(gcr, CAIRO_ANTIALIAS_GRAY);
    cairo_scale(gcr, (double)sw / pp->bounds.width, (double)sh / pp->bounds.height);
    cairo_translate(gcr, -pp->bounds.x, -pp->bounds.y);

    Aster2DSurface *prev_hw = state->active_hw_dst;
    cairo_surface_t *prev_cs = state->active_cairo_surface;
    Aster2DSurface *prev_phw = state->parent_hw_dst;
    cairo_surface_t *prev_pcs = state->parent_cairo_surface;
    unsigned prev_rc = state->round_clip_count;
    bool prev_nrc = state->non_round_clip;
    uint8_t prev_rc_asym = state->round_clip_asymmetric;
    state->parent_hw_dst = prev_hw;
    state->parent_cairo_surface = prev_cs;
    state->active_hw_dst = hw_src;
    state->active_cairo_surface = gcs;
    state->round_clip_count = 0;
    state->non_round_clip = false;
    state->round_clip_asymmetric = 0;

    for (AsterDrawNode *child = n->first; child; child = child->next)
        draw_node_alpha(gcr, child, depth + 1, state, 1.0, world, false, 0, 0, 0, 0);

    state->active_hw_dst = prev_hw;
    state->active_cairo_surface = prev_cs;
    state->parent_hw_dst = prev_phw;
    state->parent_cairo_surface = prev_pcs;
    state->round_clip_count = prev_rc;
    state->non_round_clip = prev_nrc;
    state->round_clip_asymmetric = prev_rc_asym;
    cairo_surface_flush(gcs);
    cairo_destroy(gcr);

    if (state->error == ASTER_OK && hw_src) {
        if (dst_hw->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
            cairo_surface_flush(prev_cs);
        uint8_t ga = eff_alpha >= 1.0 ? 255u : (uint8_t)llround(eff_alpha * 255.0);
        if (aster_acc2d_try_persp_blit(g, hw_src, (AsterPixelRect){0, 0, sw, sh}, dst_hw,
                                       dst_xy, dst_w, NULL, hw_blend, ga, ASTER_IMAGE_BILINEAR)) {
            cairo_surface_destroy(gcs);
            aster_acc2d_release_group_surface(g, hw_src);
            return;
        }
        /* HW persp declined: read back to CPU warp below. */
        if (aster_acc2d_ensure_cpu(g, hw_src, NULL) != ASTER_OK) {
            cairo_surface_destroy(gcs);
            aster_acc2d_release_group_surface(g, hw_src);
            state->error = ASTER_IO;
            return;
        }
    }

    /* Fast parallel float32 + Q8 integer projective bilinear warp fallback. */
    if (state->error == ASTER_OK) {
        int32_t ox1 = (int32_t)floor(minx), oy1 = (int32_t)floor(miny);
        int32_t ox2 = (int32_t)ceil(maxx),  oy2 = (int32_t)ceil(maxy);
        if (has_region) {
            int32_t cl = (int32_t)floor(rx1), ct = (int32_t)floor(ry1);
            int32_t cr_x = (int32_t)ceil(rx2), cb = (int32_t)ceil(ry2);
            if (ox1 < cl) ox1 = cl; if (oy1 < ct) oy1 = ct;
            if (ox2 > cr_x) ox2 = cr_x; if (oy2 > cb) oy2 = cb;
        }
        int32_t tw = ox2 - ox1, th = oy2 - oy1;
        if (tw > 0 && th > 0 && tw <= 4096 && th <= 4096) {
            /* Compose total 3x3: device = CTM * H * local_from_src */
            double c3[9] = { ctm.xx, ctm.xy, ctm.x0, ctm.yx, ctm.yy, ctm.y0, 0, 0, 1 };
            double ch[9] = {0};
            for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c)
                ch[r*3+c] = c3[r*3+0]*pp->h[0*3+c] + c3[r*3+1]*pp->h[1*3+c] + c3[r*3+2]*pp->h[2*3+c];
            double inv[9];
            if (invert_3x3(ch, inv)) {
                uint32_t *out_px = aster_allocate(g->owner, (size_t)tw * (size_t)th * 4u);
                if (out_px) {
                    memset(out_px, 0, (size_t)tw * (size_t)th * 4u);
                    const uint32_t *sp = hw_src ? (const uint32_t *)hw_src->vaddr : cpu_src;
                    uint32_t sstride = hw_src ? (hw_src->stride_bytes >> 2) : sw;
                    double scale_x = (double)sw / pp->bounds.width;
                    double scale_y = (double)sh / pp->bounds.height;
                    /* Fold ((inv_x/w - bx)*scale_x - 0.5) * 256 directly into 3x3 matrix:
                     * num_u = 256 * (scale_x * inv_x - (bx*scale_x + 0.5) * inv_w). */
                    double off_x = pp->bounds.x * scale_x + 0.5;
                    double off_y = pp->bounds.y * scale_y + 0.5;
                    FastPerspJob pjob = {
                        .sp = sp, .out_px = out_px,
                        .sw = sw, .sh = sh, .sstride = sstride,
                        .ox1 = ox1, .oy1 = oy1, .tw = tw, .th = th,
                        .m = {
                            (float)(256.0 * (scale_x * inv[0] - off_x * inv[6])),
                            (float)(256.0 * (scale_x * inv[1] - off_x * inv[7])),
                            (float)(256.0 * (scale_x * inv[2] - off_x * inv[8])),
                            (float)(256.0 * (scale_y * inv[3] - off_y * inv[6])),
                            (float)(256.0 * (scale_y * inv[4] - off_y * inv[7])),
                            (float)(256.0 * (scale_y * inv[5] - off_y * inv[8])),
                            (float)inv[6], (float)inv[7], (float)inv[8],
                        },
                    };
                    if (th >= 24 && (uint64_t)tw * (uint64_t)th >= 4096u &&
                        aster_parallel_workers(g->owner) > 1u) {
                        aster_parallel_for(g->owner, (uint32_t)th, 12u, fast_persp_slice, &pjob);
                    } else {
                        fast_persp_rows(&pjob, 0, th);
                    }
                    ensure_cairo_cpu_write(g, state, cr);
                    cairo_surface_t *os = cairo_image_surface_create_for_data(
                        (unsigned char *)out_px, CAIRO_FORMAT_ARGB32, tw, th, tw * 4);
                    cairo_save(cr);
                    cairo_identity_matrix(cr);
                    if (n->blend_mode != ASTER_BLEND_NORMAL)
                        cairo_set_operator(cr, cairo_blend_op(n->blend_mode));
                    cairo_set_source_surface(cr, os, (double)ox1, (double)oy1);
                    if (eff_alpha < 1.0) cairo_paint_with_alpha(cr, eff_alpha);
                    else cairo_paint(cr);
                    cairo_restore(cr);
                    cairo_surface_destroy(os);
                    aster_free(g->owner, out_px);
                }
            }
        }
    }
    if (g_cprof.enabled) { g_cprof.t_persp += aster_now_ns(g->owner) - ts_persp; g_cprof.n_persp++; }
    cairo_surface_destroy(gcs);
    if (hw_src) aster_acc2d_release_group_surface(g, hw_src);
    aster_free(g->owner, cpu_src);
}

static bool try_hw_opacity_group(cairo_t *cr, AsterDrawNode *n, unsigned depth, CairoState *state,
                                 double eff_alpha, AsterBounds local_bounds, AsterTransform world,
                                 bool has_region, double rx1, double ry1, double rx2, double ry2)
{
    AsterGraphics *g = n->graphics;
    Aster2DSurface *dst = state->active_hw_dst;
    if (!dst || cairo_get_group_target(cr) != state->active_cairo_surface) return false;
    if (!aster_acc2d_supports_opacity_group(g)) return false;
    Aster2DBlendMode hw_blend = ASTER_2D_BLEND_SRC_OVER_PREMUL;
    if (!acc2d_blend_for_mode(g, n->blend_mode, &hw_blend)) return false;

    cairo_rectangle_list_t *clips = cairo_copy_clip_rectangle_list(cr);
    if (!clips) return false;
    if (clips->status != CAIRO_STATUS_SUCCESS || clips->num_rectangles > 1) {
        cairo_rectangle_list_destroy(clips);
        return false;
    }
    if (clips->num_rectangles == 0) {
        cairo_rectangle_list_destroy(clips);
        return true;
    }
    cairo_rectangle_t ur = clips->rectangles[0];
    cairo_rectangle_list_destroy(clips);

    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);

    double cx1 = 1e30, cy1 = 1e30, cx2 = -1e30, cy2 = -1e30;
    double ux[2] = { ur.x, ur.x + ur.width };
    double uy[2] = { ur.y, ur.y + ur.height };
    for (int a = 0; a < 2; ++a) {
        for (int b = 0; b < 2; ++b) {
            double px = ctm.xx * ux[a] + ctm.xy * uy[b] + ctm.x0;
            double py = ctm.yx * ux[a] + ctm.yy * uy[b] + ctm.y0;
            if (px < cx1) cx1 = px;
            if (px > cx2) cx2 = px;
            if (py < cy1) cy1 = py;
            if (py > cy2) cy2 = py;
        }
    }

    double bx1 = 1e30, by1 = 1e30, bx2 = -1e30, by2 = -1e30;
    double lx[2] = { local_bounds.x1, local_bounds.x2 };
    double ly[2] = { local_bounds.y1, local_bounds.y2 };
    for (int a = 0; a < 2; ++a) {
        for (int b = 0; b < 2; ++b) {
            double px = ctm.xx * lx[a] + ctm.xy * ly[b] + ctm.x0;
            double py = ctm.yx * lx[a] + ctm.yy * ly[b] + ctm.y0;
            if (px < bx1) bx1 = px;
            if (px > bx2) bx2 = px;
            if (py < by1) by1 = py;
            if (py > by2) by2 = py;
        }
    }
    if (!isfinite(bx1) || !isfinite(by1) || !isfinite(bx2) || !isfinite(by2)) return false;

    double x1 = fmax(0.0, fmax(floor(cx1), floor(bx1 - 2.0)));
    double y1 = fmax(0.0, fmax(floor(cy1), floor(by1 - 2.0)));
    double x2 = fmin((double)dst->width, fmin(ceil(cx2), ceil(bx2 + 2.0)));
    double y2 = fmin((double)dst->height, fmin(ceil(cy2), ceil(by2 + 2.0)));
    if (x2 <= x1 || y2 <= y1) return true;

    uint32_t gx = (uint32_t)x1, gy = (uint32_t)y1;
    uint32_t gw = (uint32_t)(x2 - x1), gh = (uint32_t)(y2 - y1);
    if ((uint64_t)gw * (uint64_t)gh < 1024u) return false;

    Aster2DSurface *grp = aster_acc2d_acquire_group_surface(g, gw, gh);
    if (!grp) return false;
    /* Prefer hardware transparent clear so pure-image opacity groups stay 100% in
     * hardware/batch domain with zero CPU memset and zero DMA cache syncs. */
    if (!aster_acc2d_clear_staging(g, grp, (AsterPixelRect){ 0, 0, gw, gh })) {
        if (aster_acc2d_ensure_cpu(g, grp, NULL) != ASTER_OK) {
            aster_acc2d_release_group_surface(g, grp);
            return false;
        }
        uint8_t *base = (uint8_t *)grp->vaddr;
        size_t row_bytes = (size_t)gw * 4u;
        if (row_bytes == grp->stride_bytes) {
            memset(base, 0, row_bytes * (size_t)gh);
        } else {
            for (uint32_t y = 0; y < gh; ++y)
                memset(base + (size_t)y * grp->stride_bytes, 0, row_bytes);
        }
        grp->domain = ASTER_2D_DOMAIN_CPU_DIRTY;
    }

    cairo_surface_t *gcs = cairo_image_surface_create_for_data(
        (unsigned char *)grp->vaddr, CAIRO_FORMAT_ARGB32, (int)gw, (int)gh, (int)grp->stride_bytes);
    cairo_t *gcr = cairo_create(gcs);
    if (cairo_surface_status(gcs) != CAIRO_STATUS_SUCCESS || cairo_status(gcr) != CAIRO_STATUS_SUCCESS) {
        cairo_destroy(gcr);
        cairo_surface_destroy(gcs);
        aster_acc2d_release_group_surface(g, grp);
        return false;
    }
    cairo_set_antialias(gcr, CAIRO_ANTIALIAS_GRAY);
    cairo_matrix_t gctm = ctm;
    gctm.x0 -= (double)gx;
    gctm.y0 -= (double)gy;
    cairo_set_matrix(gcr, &gctm);
    cairo_rectangle(gcr, ur.x, ur.y, ur.width, ur.height);
    cairo_clip(gcr);

    Aster2DSurface *prev_hw = state->active_hw_dst;
    cairo_surface_t *prev_cs = state->active_cairo_surface;
    Aster2DSurface *prev_phw = state->parent_hw_dst;
    cairo_surface_t *prev_pcs = state->parent_cairo_surface;
    unsigned prev_rc_count = state->round_clip_count;
    bool prev_non_rc = state->non_round_clip;
    uint8_t prev_rc_asym = state->round_clip_asymmetric;
    state->parent_hw_dst = prev_hw;
    state->parent_cairo_surface = prev_cs;
    state->active_hw_dst = grp;
    state->active_cairo_surface = gcs;
    state->round_clip_count = 0;
    state->non_round_clip = false;
    state->round_clip_asymmetric = 0;

    if (n->kind == ASTER_NODE_GROUP) {
        for (AsterDrawNode *child = n->first; child; child = child->next)
            draw_node_alpha(gcr, child, depth + 1, state, 1.0, world, has_region, rx1, ry1, rx2, ry2);
    } else if (n->kind == ASTER_NODE_RASTER) {
        ensure_cairo_cpu_write(g, state, gcr);
        cairo_save(gcr);
        state->error = raster(gcr, n, state, 1.0);
        cairo_restore(gcr);
    } else if (n->kind == ASTER_NODE_PATH) {
        ensure_cairo_cpu_write(g, state, gcr);
        const AsterPathStyle *s = &n->style;
        append_path(gcr, n->path);
        cairo_set_fill_rule(gcr, s->rule == ASTER_FILL_EVENODD ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
        if (s->fill.kind != ASTER_BRUSH_NONE) {
            brush(gcr, &s->fill);
            cairo_fill_preserve(gcr);
        }
        if (s->stroke.kind != ASTER_BRUSH_NONE && s->stroke_width > 0) {
            static const cairo_line_cap_t caps[] = {CAIRO_LINE_CAP_BUTT,CAIRO_LINE_CAP_ROUND,CAIRO_LINE_CAP_SQUARE};
            static const cairo_line_join_t joins[] = {CAIRO_LINE_JOIN_MITER,CAIRO_LINE_JOIN_ROUND,CAIRO_LINE_JOIN_BEVEL};
            brush(gcr, &s->stroke);
            cairo_set_line_width(gcr, s->stroke_width);
            cairo_set_miter_limit(gcr, s->miter_limit > 0 ? s->miter_limit : 4);
            cairo_set_line_cap(gcr, caps[s->cap]);
            cairo_set_line_join(gcr, joins[s->join]);
            cairo_set_dash(gcr,s->dash?s->dash->lengths:NULL,s->dash?(int)s->dash->count:0,s->dash?s->dash->offset:0);
            cairo_stroke(gcr);
        } else cairo_new_path(gcr);
    }

    state->active_hw_dst = prev_hw;
    state->active_cairo_surface = prev_cs;
    state->parent_hw_dst = prev_phw;
    state->parent_cairo_surface = prev_pcs;
    state->round_clip_count = prev_rc_count;
    state->non_round_clip = prev_non_rc;
    state->round_clip_asymmetric = prev_rc_asym;
    cairo_surface_flush(gcs);
    cairo_destroy(gcr);

    if (state->error == ASTER_OK) {
        if (prev_hw->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
            cairo_surface_flush(prev_cs);
        uint8_t ga = eff_alpha >= 1.0 ? 255u : (uint8_t)llround(eff_alpha * 255.0);
        AsterPixelRect sr = { 0, 0, gw, gh };
        AsterPixelRect dr = { gx, gy, gw, gh };
        uint64_t ts = g_cprof.enabled ? aster_now_ns(g->owner) : 0;
        if (!aster_acc2d_try_blit_blend(g, grp, sr, prev_hw, dr, NULL, false, ga,
                                        ASTER_IMAGE_NEAREST, ASTER_2D_XFORM_NONE, hw_blend)) {
            if (aster_acc2d_ensure_cpu(g, grp, NULL) == ASTER_OK) {
                cairo_surface_mark_dirty(gcs);
                ensure_cairo_cpu_write(g, state, cr);
                cairo_save(cr);
                cairo_identity_matrix(cr);
                if (n->blend_mode != ASTER_BLEND_NORMAL)
                    cairo_set_operator(cr, cairo_blend_op(n->blend_mode));
                cairo_set_source_surface(cr, gcs, (double)gx, (double)gy);
                cairo_paint_with_alpha(cr, eff_alpha);
                cairo_restore(cr);
            } else {
                state->error = ASTER_IO;
            }
        }
        if (g_cprof.enabled) { g_cprof.t_opgrp_hw += aster_now_ns(g->owner) - ts; g_cprof.n_opgrp++; }
    }

    cairo_surface_destroy(gcs);
    aster_acc2d_release_group_surface(g, grp);
    return true;
}

typedef struct {
    const uint32_t *src;
    uint32_t src_stride;
    uint32_t sx, sy;
    uint32_t *dst;
    uint32_t dst_stride;
    uint32_t dx, dy;
    uint32_t w;
    bool opaque;
} FastImgBlitJob;

static void fast_img_blit_slice(void *user, uint32_t begin, uint32_t end, uint32_t worker_id)
{
    (void)worker_id;
    const FastImgBlitJob *j = (const FastImgBlitJob *)user;
    uint32_t w = j->w;
    if (j->opaque) {
        for (uint32_t row = begin; row < end; ++row) {
            const uint32_t *s = j->src + (size_t)(j->sy + row) * j->src_stride + j->sx;
            uint32_t *d = j->dst + (size_t)(j->dy + row) * j->dst_stride + j->dx;
            memcpy(d, s, (size_t)w * sizeof(uint32_t));
        }
        return;
    }
    for (uint32_t row = begin; row < end; ++row) {
        const uint32_t *s = j->src + (size_t)(j->sy + row) * j->src_stride + j->sx;
        uint32_t *d = j->dst + (size_t)(j->dy + row) * j->dst_stride + j->dx;
        for (uint32_t x = 0; x < w; ++x) {
            uint32_t sp = s[x];
            uint32_t sa = sp >> 24;
            if (sa == 0u) continue;
            if (sa == 255u) { d[x] = sp; continue; }
            d[x] = premul_over(d[x], sp);
        }
    }
}

static bool try_fast_parallel_image_blit(Aster *owner, const CairoState *state, cairo_t *cr, const AsterImage *img,
                                         const cairo_matrix_t *ctm)
{
    if (aster_parallel_workers(owner) <= 1u || !img || !img->pixels) return false;
    if (cairo_get_operator(cr) != CAIRO_OPERATOR_OVER) return false;
    cairo_surface_t *surf = cairo_get_group_target(cr);
    if (!surf || (state && surf != state->active_cairo_surface) ||
        cairo_surface_get_type(surf) != CAIRO_SURFACE_TYPE_IMAGE ||
        cairo_image_surface_get_format(surf) != CAIRO_FORMAT_ARGB32)
        return false;
    unsigned char *data = cairo_image_surface_get_data(surf);
    int sw = cairo_image_surface_get_width(surf);
    int sh = cairo_image_surface_get_height(surf);
    int stride = cairo_image_surface_get_stride(surf);
    if (!data || sw <= 0 || sh <= 0 || (stride & 3) != 0) return false;
    double dox = 0.0, doy = 0.0;
    cairo_surface_get_device_offset(surf, &dox, &doy);
    if (fabs(dox) > 1e-6 || fabs(doy) > 1e-6) return false;

    cairo_rectangle_list_t *clips = cairo_copy_clip_rectangle_list(cr);
    if (!clips) return false;
    if (clips->status != CAIRO_STATUS_SUCCESS || clips->num_rectangles > 1) {
        cairo_rectangle_list_destroy(clips);
        return false;
    }
    if (clips->num_rectangles == 0) {
        cairo_rectangle_list_destroy(clips);
        return true;
    }
    cairo_rectangle_t ur = clips->rectangles[0];
    cairo_rectangle_list_destroy(clips);

    double cx1 = ctm->x0 + ur.x, cy1 = ctm->y0 + ur.y;
    double cx2 = cx1 + ur.width, cy2 = cy1 + ur.height;
    if (fabs(cx1 - round(cx1)) > 1e-3 || fabs(cy1 - round(cy1)) > 1e-3 ||
        fabs(cx2 - round(cx2)) > 1e-3 || fabs(cy2 - round(cy2)) > 1e-3)
        return false;
    int ox = (int)llround(ctm->x0), oy = (int)llround(ctm->y0);
    int dx0 = (int)llround(cx1), dy0 = (int)llround(cy1);
    int dx1 = (int)llround(cx2), dy1 = (int)llround(cy2);
    if (dx0 < 0) dx0 = 0; if (dy0 < 0) dy0 = 0;
    if (dx1 > sw) dx1 = sw; if (dy1 > sh) dy1 = sh;
    if (dx0 < ox) dx0 = ox; if (dy0 < oy) dy0 = oy;
    if (dx1 > ox + (int)img->width) dx1 = ox + (int)img->width;
    if (dy1 > oy + (int)img->height) dy1 = oy + (int)img->height;
    if (dx1 <= dx0 || dy1 <= dy0) return true;

    uint32_t w = (uint32_t)(dx1 - dx0), h = (uint32_t)(dy1 - dy0);
    if (h < 32u || (uint64_t)w * (uint64_t)h < 8192u) return false;

    cairo_surface_flush(surf);
    FastImgBlitJob job = {
        .src = img->pixels,
        .src_stride = img->width,
        .sx = (uint32_t)(dx0 - ox),
        .sy = (uint32_t)(dy0 - oy),
        .dst = (uint32_t *)data,
        .dst_stride = (uint32_t)(stride >> 2),
        .dx = (uint32_t)dx0,
        .dy = (uint32_t)dy0,
        .w = w,
        .opaque = img->opaque,
    };
    aster_parallel_for(owner, h, 16u, fast_img_blit_slice, &job);
    cairo_surface_mark_dirty(surf);
    return true;
}

static void draw_node_alpha(cairo_t *cr, AsterDrawNode *n, unsigned depth, CairoState *state, double inherited_alpha,
                            AsterTransform parent_world, bool has_region, double rx1, double ry1, double rx2, double ry2)
{
    if (!n->opacity || inherited_alpha <= 0.0 || depth > 256 || state->error!=ASTER_OK || n->graphics->scope.failed || cairo_status(cr) != CAIRO_STATUS_SUCCESS) return;
    AsterTransform m = n->transform;
    if (fabsf(m.a*m.d-m.b*m.c) < 1e-12f) return;
    AsterTransform world = has_region ? mul_transform(parent_world, m) : parent_world;
    if (has_region) {
        AsterBounds lb = aster_node_local_bounds(n);
        if (!bounds_intersects_rect(lb, world, rx1, ry1, rx2, ry2)) return;
    }
    cairo_save(cr);
    unsigned saved_rc_count = state->round_clip_count;
    bool saved_non_rc = state->non_round_clip;
    uint8_t saved_rc_asym = state->round_clip_asymmetric;
    cairo_matrix_t matrix = {m.a,m.b,m.c,m.d,m.e,m.f};
    cairo_transform(cr, &matrix);
    if (n->clip) {
        cairo_matrix_t ctm;
        cairo_get_matrix(cr, &ctm);
        DeviceRoundClip drc;
        bool uniform = true;
        if (!state->non_round_clip && state->round_clip_count < MAX_ROUND_CLIPS &&
            extract_device_round_clip(n->clip, &ctm, &drc, &uniform)) {
            unsigned idx = state->round_clip_count++;
            state->round_clips[idx] = drc;
            if (!uniform) state->round_clip_asymmetric |= (uint8_t)(1u << idx);
        } else {
            state->non_round_clip = true;
        }
        append_path(cr, n->clip);
        cairo_set_fill_rule(cr, n->clip_rule == ASTER_FILL_EVENODD ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
        cairo_clip(cr);
    }
    AsterPath *simple_path=NULL;AsterFillRule simple_rule;AsterTransform simple_matrix;
    bool simple=n->clip_region && aster_clip_simple(n->clip_region,&simple_path,&simple_rule,&simple_matrix);
    if(simple){
        AsterTransform sm=simple_matrix;cairo_matrix_t original,local={sm.a,sm.b,sm.c,sm.d,sm.e,sm.f};cairo_get_matrix(cr,&original);cairo_new_path(cr);
        if((double)sm.a*sm.d!=(double)sm.b*sm.c){
            cairo_transform(cr,&local);
            cairo_matrix_t ctm;
            cairo_get_matrix(cr, &ctm);
            DeviceRoundClip drc;
            bool uniform = true;
            if (!state->non_round_clip && state->round_clip_count < MAX_ROUND_CLIPS &&
                extract_device_round_clip(simple_path, &ctm, &drc, &uniform)) {
                unsigned idx = state->round_clip_count++;
                state->round_clips[idx] = drc;
                if (!uniform) state->round_clip_asymmetric |= (uint8_t)(1u << idx);
            } else {
                state->non_round_clip = true;
            }
            append_path(cr,simple_path);
            cairo_set_matrix(cr,&original);
        }
        cairo_set_fill_rule(cr,simple_rule==ASTER_FILL_EVENODD?CAIRO_FILL_RULE_EVEN_ODD:CAIRO_FILL_RULE_WINDING);cairo_clip(cr);
    }
    bool masked=n->first && n->first->mask_source;
    bool complex_clip=n->clip_region && !simple;
    bool has_blend = n->blend_mode != ASTER_BLEND_NORMAL;
    double eff_alpha = inherited_alpha * (n->opacity / 255.0);
    if (n->persp && !masked && !complex_clip) {
        render_persp_node(cr, n, depth, state, eff_alpha, world, has_region, rx1, ry1, rx2, ry2);
        state->round_clip_count = saved_rc_count;
        state->non_round_clip = saved_non_rc;
        state->round_clip_asymmetric = saved_rc_asym;
        cairo_restore(cr);
        return;
    }
    bool direct_alpha = !masked && !complex_clip && !has_blend && eff_alpha < 1.0 &&
        (n->kind == ASTER_NODE_IMAGE ||
         n->kind == ASTER_NODE_RASTER ||
         n->kind == ASTER_NODE_BACKDROP ||
         (n->kind == ASTER_NODE_PATH && single_path_op(n)) ||
         (n->kind == ASTER_NODE_GROUP && single_direct_chain(n, 0)));
    bool need_opacity_group = ((eff_alpha < 1.0) && !direct_alpha) || has_blend;
    if (masked || need_opacity_group || complex_clip) {
        AsterBounds b=aster_node_local_bounds(n);
        if (!b.valid) { state->round_clip_count = saved_rc_count; state->non_round_clip = saved_non_rc; state->round_clip_asymmetric = saved_rc_asym; cairo_restore(cr); return; }
        if (need_opacity_group && !masked && !complex_clip) {
            if (try_hw_opacity_group(cr, n, depth, state, eff_alpha, b, world, has_region, rx1, ry1, rx2, ry2)) {
                state->round_clip_count = saved_rc_count;
                state->non_round_clip = saved_non_rc;
                state->round_clip_asymmetric = saved_rc_asym;
                cairo_restore(cr);
                return;
            } else if (g_cprof.enabled) {
                fprintf(stderr, "    [OPGRP_FB] eff_a=%.2f b=(%.0f,%.0f..%.0f,%.0f) rc=%u non_rc=%d grp_match=%d\n",
                        eff_alpha, b.x1, b.y1, b.x2, b.y2, state->round_clip_count, (int)state->non_round_clip,
                        (int)(cairo_get_group_target(cr) == state->active_cairo_surface));
            }
        }
        /* Limit the temporary surface to conservative visible ink bounds. */
        double dx=2,dy=0,ex=0,ey=2;
        cairo_device_to_user_distance(cr,&dx,&dy); cairo_device_to_user_distance(cr,&ex,&ey);
        double pad=fmax(fabs(dx)+fabs(ex),fabs(dy)+fabs(ey));
        if (isfinite(b.x1) && isfinite(b.y1) && isfinite(b.x2) && isfinite(b.y2) && isfinite(pad)) {
            cairo_rectangle(cr,b.x1-pad,b.y1-pad,b.x2-b.x1+2*pad,b.y2-b.y1+2*pad);
            cairo_clip(cr);
        }
    }
    Aster2DSurface *saved_parent_hw = state->parent_hw_dst;
    cairo_surface_t *saved_parent_cs = state->parent_cairo_surface;
    if(need_opacity_group){
        cairo_surface_t *cur_gt = cairo_get_group_target(cr);
        state->parent_cairo_surface = cur_gt;
        state->parent_hw_dst = (cur_gt == state->active_cairo_surface) ? state->active_hw_dst : NULL;
        cairo_push_group(cr);
        state->round_clip_count = 0;
        state->non_round_clip = false;
        state->round_clip_asymmetric = 0;
    }
    cairo_pattern_t *mask=NULL;
    if(masked || complex_clip){
        cairo_push_group_with_content(cr,CAIRO_CONTENT_ALPHA);
        state->round_clip_count = 0;
        state->non_round_clip = false;
        state->round_clip_asymmetric = 0;
        if(masked)draw_node_alpha(cr,n->first,depth+1,state,1.0,world,has_region,rx1,ry1,rx2,ry2);
        else region(cr,n->clip_region);
        mask=cairo_pop_group(cr);
        if(!need_opacity_group){
            cairo_surface_t *cur_gt = cairo_get_group_target(cr);
            state->parent_cairo_surface = cur_gt;
            state->parent_hw_dst = (cur_gt == state->active_cairo_surface) ? state->active_hw_dst : NULL;
        }
        cairo_push_group(cr);
        state->round_clip_count = 0;
        state->non_round_clip = false;
        state->round_clip_asymmetric = 0;
    }
    if (n->kind == ASTER_NODE_GROUP) {
        double child_alpha = direct_alpha ? eff_alpha : 1.0;
        for (AsterDrawNode *child = masked ? n->first->next : n->first; child; child = child->next)
            draw_node_alpha(cr, child, depth + 1, state, child_alpha, world, has_region, rx1, ry1, rx2, ry2);
    } else if (n->kind == ASTER_NODE_BACKDROP) {
        uint64_t ts = g_cprof.enabled ? aster_now_ns(n->graphics->owner) : 0;
        render_backdrop_node(cr, n, state, direct_alpha ? eff_alpha : 1.0);
        if (g_cprof.enabled) { g_cprof.t_backdrop += aster_now_ns(n->graphics->owner) - ts; g_cprof.n_backdrop++; }
    } else if(n->kind==ASTER_NODE_RASTER) {
        /* Restore the local matrix before applying a region mask or opacity
         * group which was created in that coordinate system. */
        uint64_t ts = g_cprof.enabled ? aster_now_ns(n->graphics->owner) : 0;
        ensure_cairo_cpu_write(n->graphics, state, cr);
        cairo_save(cr);state->error=raster(cr,n,state,direct_alpha ? eff_alpha : 1.0);cairo_restore(cr);
        if (g_cprof.enabled) { g_cprof.t_raster += aster_now_ns(n->graphics->owner) - ts; g_cprof.n_raster++; }
    } else if (n->kind == ASTER_NODE_PATH) {
        uint64_t ts = g_cprof.enabled ? aster_now_ns(n->graphics->owner) : 0;
        const AsterPathStyle *s = &n->style;
        double path_alpha = direct_alpha ? eff_alpha : 1.0;
        bool has_fill = s->fill.kind != ASTER_BRUSH_NONE;
        bool has_stroke = s->stroke.kind != ASTER_BRUSH_NONE && s->stroke_width > 0;
        if (has_fill && !has_stroke && s->fill.kind == ASTER_BRUSH_SOLID &&
            (try_hw_solid_rect_fill(n->graphics, state, cr, n->path, s->fill.color, path_alpha) ||
             try_hw_a8_mask_fill(n->graphics, state, cr, n->path, s->rule, s->fill.color, path_alpha))) {
            if (g_cprof.enabled) { g_cprof.t_path += aster_now_ns(n->graphics->owner) - ts; g_cprof.n_path++; }
        } else if (!n->graphics->scope.failed && cairo_status(cr) == CAIRO_STATUS_SUCCESS) {
            ensure_cairo_cpu_write(n->graphics, state, cr);
            if (has_fill && !has_stroke && s->fill.kind == ASTER_BRUSH_RADIAL &&
                try_fast_concentric_radial(n->graphics->owner, state, cr, n->path, &s->fill, path_alpha)) {
                if (g_cprof.enabled) {
                    uint64_t df = aster_now_ns(n->graphics->owner) - ts;
                    g_cprof.t_fill_grad += df; g_cprof.n_fill_grad++;
                    g_cprof.t_path += df; g_cprof.n_path++;
                }
            } else if (has_fill && !has_stroke && s->fill.kind == ASTER_BRUSH_LINEAR &&
                       try_fast_linear_gradient(n->graphics->owner, state, cr, n->path, &s->fill, path_alpha)) {
                if (g_cprof.enabled) {
                    uint64_t df = aster_now_ns(n->graphics->owner) - ts;
                    g_cprof.t_fill_grad += df; g_cprof.n_fill_grad++;
                    g_cprof.t_path += df; g_cprof.n_path++;
                }
            } else if (!has_fill && has_stroke && s->stroke.kind == ASTER_BRUSH_SOLID &&
                       (try_fast_line_stroke(state, cr, n->path, s, path_alpha) ||
                        try_fast_circle_stroke(state, cr, n->path, s, path_alpha) ||
                        try_fast_curve_stroke(state, cr, n->path, s, path_alpha))) {
                if (g_cprof.enabled) {
                    uint64_t df = aster_now_ns(n->graphics->owner) - ts;
                    g_cprof.t_stroke_solid += df; g_cprof.n_stroke_solid++;
                    g_cprof.t_path += df; g_cprof.n_path++;
                }
            } else if (!has_fill && has_stroke && s->stroke.kind == ASTER_BRUSH_LINEAR &&
                       try_fast_curve_stroke(state, cr, n->path, s, path_alpha)) {
                if (g_cprof.enabled) {
                    uint64_t df = aster_now_ns(n->graphics->owner) - ts;
                    g_cprof.t_stroke_grad += df; g_cprof.n_stroke_grad++;
                    g_cprof.t_path += df; g_cprof.n_path++;
                }
            } else if (has_fill && !has_stroke && s->fill.kind == ASTER_BRUSH_SOLID &&
                       try_fast_circle_fill(state, cr, n->path, &s->fill, path_alpha)) {
                if (g_cprof.enabled) {
                    uint64_t df = aster_now_ns(n->graphics->owner) - ts;
                    g_cprof.t_fill_solid += df; g_cprof.n_fill_solid++;
                    g_cprof.t_path += df; g_cprof.n_path++;
                }
            } else {
                append_path(cr, n->path);
                cairo_set_fill_rule(cr, s->rule == ASTER_FILL_EVENODD ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
                if (has_fill && !n->graphics->scope.failed && cairo_status(cr) == CAIRO_STATUS_SUCCESS) {
                    uint64_t tf = g_cprof.enabled ? aster_now_ns(n->graphics->owner) : 0;
                    brush_alpha(cr, &s->fill, path_alpha);
                    cairo_fill_preserve(cr);
                    if (g_cprof.enabled) {
                        uint64_t df = aster_now_ns(n->graphics->owner) - tf;
                        if (s->fill.kind == ASTER_BRUSH_SOLID) { g_cprof.t_fill_solid += df; g_cprof.n_fill_solid++; }
                        else { g_cprof.t_fill_grad += df; g_cprof.n_fill_grad++; }
                        if (df > 5000000ULL) {
                            AsterBounds pb = aster_path_bounds(n->path);
                            fprintf(stderr, "    [SLOW_FILL] %.2fms kind=%d bounds=(%.0f,%.0f..%.0f,%.0f) op=%d lin_skip=%s rc=%u non_rc=%d pcnt=%zu\n",
                                    df/1e6, (int)s->fill.kind, pb.x1, pb.y1, pb.x2, pb.y2, (int)cairo_get_operator(cr),
                                    g_lin_skip_reason ? g_lin_skip_reason : "-",
                                    state->round_clip_count, state->non_round_clip, n->path ? n->path->count : 0u);
                        }
                    }
                }
                if (has_stroke && !n->graphics->scope.failed && cairo_status(cr) == CAIRO_STATUS_SUCCESS) {
                    uint64_t tf = g_cprof.enabled ? aster_now_ns(n->graphics->owner) : 0;
                    static const cairo_line_cap_t caps[] = {CAIRO_LINE_CAP_BUTT,CAIRO_LINE_CAP_ROUND,CAIRO_LINE_CAP_SQUARE};
                    static const cairo_line_join_t joins[] = {CAIRO_LINE_JOIN_MITER,CAIRO_LINE_JOIN_ROUND,CAIRO_LINE_JOIN_BEVEL};
                    brush_alpha(cr, &s->stroke, path_alpha);
                    cairo_set_line_width(cr, s->stroke_width);
                    cairo_set_miter_limit(cr, s->miter_limit > 0 ? s->miter_limit : 4);
                    cairo_set_line_cap(cr, caps[s->cap]);
                    cairo_set_line_join(cr, joins[s->join]);
                    cairo_set_dash(cr,s->dash?s->dash->lengths:NULL,s->dash?(int)s->dash->count:0,s->dash?s->dash->offset:0);
                    cairo_stroke(cr);
                    if (g_cprof.enabled) {
                        uint64_t df = aster_now_ns(n->graphics->owner) - tf;
                        if (s->stroke.kind == ASTER_BRUSH_SOLID) { g_cprof.t_stroke_solid += df; g_cprof.n_stroke_solid++; }
                        else { g_cprof.t_stroke_grad += df; g_cprof.n_stroke_grad++; }
                    }
                } else cairo_new_path(cr);
                if (g_cprof.enabled) { g_cprof.t_path += aster_now_ns(n->graphics->owner) - ts; g_cprof.n_path++; }
            }
        }
    } else {
        double leaf_alpha = direct_alpha ? eff_alpha : 1.0;
        uint64_t ts = g_cprof.enabled ? aster_now_ns(n->graphics->owner) : 0;
        if (!try_hw_image_blit(n->graphics, state, cr, n, leaf_alpha)) {
            ensure_cairo_cpu_write(n->graphics, state, cr);
            AsterImage *i = n->image;
            cairo_matrix_t ctm;
            cairo_get_matrix(cr, &ctm);
            bool axis_aligned = fabs(ctm.yx) < 1e-6 && fabs(ctm.xy) < 1e-6;
            bool unit_int = axis_aligned &&
                fabs(ctm.xx - 1.0) < 1e-6 && fabs(ctm.yy - 1.0) < 1e-6 &&
                fabs(ctm.x0 - round(ctm.x0)) < 1e-6 && fabs(ctm.y0 - round(ctm.y0)) < 1e-6;
            bool handled = false;
#ifdef ASTER_XTENSA_ROWS
            if (!direct_alpha && !i->opaque)
                handled = aster_xtensa_cairo_blit(cr, &ctm, i->pixels, i->width, i->height,
                                                  n->image_sampling == ASTER_IMAGE_NEAREST);
#endif
            if (!handled && unit_int && !direct_alpha)
                handled = try_fast_parallel_image_blit(n->graphics->owner, state, cr, i, &ctm);
            if (!handled) {
            cairo_surface_t *surface = cairo_image_surface_create_for_data((unsigned char *)i->pixels,
                CAIRO_FORMAT_ARGB32, (int)i->width, (int)i->height, (int)i->width*4);
            cairo_set_source_surface(cr, surface, 0, 0);
            if (unit_int) {
                cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
                cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_NONE);
            } else {
                cairo_pattern_set_filter(cairo_get_source(cr),n->image_sampling==ASTER_IMAGE_NEAREST?CAIRO_FILTER_NEAREST:CAIRO_FILTER_BILINEAR);
                cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
            }
            cairo_rectangle(cr, 0, 0, i->width, i->height);
            cairo_clip(cr);
            if (direct_alpha) {
                cairo_paint_with_alpha(cr, eff_alpha);
            } else if (i->opaque) {
                if (axis_aligned) {
                    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
                    cairo_paint(cr);
                    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
                } else {
                    cairo_paint(cr);
                }
            } else {
                cairo_paint(cr);
            }
            cairo_surface_destroy(surface);
            }
            if (g_cprof.enabled) {
                uint64_t dt = aster_now_ns(n->graphics->owner) - ts;
                g_cprof.t_img_cpu += dt; g_cprof.n_img_cpu++;
                if (dt > 500000ULL) {
                    fprintf(stderr, "    [IMG_CPU] %.2fms src=%ux%u bm=%d opq=%d ga=%.2f reason=%s ctm=(%.2f,%.2f,%.1f,%.1f)\n",
                            dt/1e6, i->width, i->height, i->bitmap!=NULL, i->opaque, eff_alpha,
                            g_blit_skip_reason ? g_blit_skip_reason : "?", ctm.xx, ctm.yy, ctm.x0, ctm.y0);
                }
            }
        } else {
            if (g_cprof.enabled) { g_cprof.t_img_hw += aster_now_ns(n->graphics->owner) - ts; g_cprof.n_img_hw++; }
        }
    }
    if(mask){
        cairo_pop_group_to_source(cr);
        ensure_cairo_cpu_write(n->graphics, state, cr);
        cairo_mask(cr,mask);
        cairo_pattern_destroy(mask);
    }
    if (need_opacity_group) {
        cairo_pop_group_to_source(cr);
        state->parent_hw_dst = saved_parent_hw;
        state->parent_cairo_surface = saved_parent_cs;
        ensure_cairo_cpu_write(n->graphics, state, cr);
        if (has_blend) cairo_set_operator(cr, cairo_blend_op(n->blend_mode));
        cairo_paint_with_alpha(cr, eff_alpha);
        if (has_blend) cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    }
    state->parent_hw_dst = saved_parent_hw;
    state->parent_cairo_surface = saved_parent_cs;
    state->round_clip_count = saved_rc_count;
    state->non_round_clip = saved_non_rc;
    state->round_clip_asymmetric = saved_rc_asym;
    cairo_restore(cr);
}
static void draw_node(cairo_t *cr, AsterDrawNode *n, unsigned depth, CairoState *state, AsterPixelRect region)
{
    AsterPixelRect cull = (region.width > 0 && region.height > 0)
        ? region
        : (AsterPixelRect){ 0, 0, n->graphics->target.width, n->graphics->target.height };
    bool has_region = cull.width > 0 && cull.height > 0;
    double rx1 = (double)cull.x - 2.0, ry1 = (double)cull.y - 2.0;
    double rx2 = (double)cull.x + (double)cull.width + 2.0, ry2 = (double)cull.y + (double)cull.height + 2.0;
    draw_node_alpha(cr, n, depth, state, 1.0, ASTER_TRANSFORM_IDENTITY, has_region, rx1, ry1, rx2, ry2);
}
typedef struct {
    uint32_t *pixels;
    uint32_t stride_px;
    AsterPixelRect rect;
    uint32_t color;
} CairoClearJob;

static void cairo_clear_slice(void *user, uint32_t begin, uint32_t end, uint32_t worker_id)
{
    (void)worker_id;
    const CairoClearJob *j = (const CairoClearJob *)user;
    uint32_t c = j->color;
    uint32_t x0 = j->rect.x, w = j->rect.width;
    for (uint32_t y = j->rect.y + begin; y < j->rect.y + end; ++y) {
        uint32_t *row = j->pixels + (size_t)y * j->stride_px + x0;
        if (c == 0u) {
            memset(row, 0, (size_t)w * sizeof(uint32_t));
        } else {
            for (uint32_t x = 0; x < w; ++x) row[x] = c;
        }
    }
}

static AsterStatus render(AsterGraphics *g, AsterColor clear, bool clear_target)
{
    CairoState *s = g->backend_data;
    if (g->target_changed) aster_cairo_reset_surface(g);
    if (!s->surface) {
        AsterDrawTarget t = g->target;
        s->surface = cairo_image_surface_create_for_data((unsigned char *)t.pixels,
            CAIRO_FORMAT_ARGB32, (int)t.width, (int)t.height, (int)t.stride_pixels*4);
        s->cr = cairo_create(s->surface);
        cairo_set_antialias(s->cr, CAIRO_ANTIALIAS_GRAY);
    }
    /* The caller can edit a persistent Canvas target through pixel APIs. */
    cairo_surface_mark_dirty(s->surface);
    s->active_hw_dst = aster_acc2d_active_target(g);
    s->active_cairo_surface = s->surface;
    s->round_clip_count = 0;
    s->non_round_clip = false;
    s->round_clip_asymmetric = 0;
    cairo_save(s->cr);
    if(g->region.width) {
        cairo_rectangle(s->cr,g->region.x,g->region.y,g->region.width,g->region.height);
        cairo_clip(s->cr);
    }
    if(clear_target){
        Aster2DSurface *hw_dst = s->active_hw_dst;
        AsterPixelRect clear_rect = g->region.width ? g->region :
            (AsterPixelRect){0, 0, g->target.width, g->target.height};
        if (hw_dst && hw_dst->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
            cairo_surface_flush(s->surface);
        if (!hw_dst || !aster_acc2d_try_fill(g, hw_dst, clear_rect, NULL, clear, true)) {
            ensure_cairo_cpu_write(g, s, s->cr);
            if (clear_rect.height >= 32u &&
                (uint64_t)clear_rect.width * (uint64_t)clear_rect.height >= 8192u &&
                aster_parallel_workers(g->owner) > 1u) {
                cairo_surface_flush(s->surface);
                CairoClearJob cjob = {
                    .pixels = g->target.pixels,
                    .stride_px = g->target.stride_pixels,
                    .rect = clear_rect,
                    .color = pack_premul_color(clear, 1.0),
                };
                aster_parallel_for(g->owner, clear_rect.height, 16u, cairo_clear_slice, &cjob);
                cairo_surface_mark_dirty(s->surface);
            } else {
                cairo_set_operator(s->cr, CAIRO_OPERATOR_SOURCE);
                color(s->cr, clear);
                cairo_paint(s->cr);
            }
        }
    }
    cairo_set_operator(s->cr, CAIRO_OPERATOR_OVER);
    bool cprof_env_on = cprof_wanted();
    bool cprof_rec = ASTER_PROF_CUR(g->owner) != NULL;
    bool top_prof = (cprof_env_on || cprof_rec) && (s->active_hw_dst != NULL || (!clear_target && g->target.width >= 200) || cprof_rec);
    if (top_prof) g_cprof = (CairoProf){ .enabled = true };
    s->error=ASTER_OK;draw_node(s->cr, g->root, 0, s, g->region);
    if (top_prof) {
        if (cprof_env_on) {
            if (s->active_hw_dst) {
                fprintf(stderr, "  [PROF:gfx] tgt=%ux%u reg=%ux%u | path=%.2fms(%u: fs=%.1f/%u fg=%.1f/%u ss=%.1f/%u) backdrop=%.2fms(%u) persp=%.2fms(%u) raster=%.2fms(%u) img_hw=%.2fms(%u) img_cpu=%.2fms(%u) opgrp_hw=%.2fms(%u) sync_cpu=%.2fms(%u)\n",
                        g->target.width, g->target.height, g->region.width, g->region.height,
                        g_cprof.t_path/1e6, g_cprof.n_path,
                        g_cprof.t_fill_solid/1e6, g_cprof.n_fill_solid,
                        g_cprof.t_fill_grad/1e6, g_cprof.n_fill_grad,
                        g_cprof.t_stroke_solid/1e6, g_cprof.n_stroke_solid,
                        g_cprof.t_backdrop/1e6, g_cprof.n_backdrop,
                        g_cprof.t_persp/1e6, g_cprof.n_persp,
                        g_cprof.t_raster/1e6, g_cprof.n_raster,
                        g_cprof.t_img_hw/1e6, g_cprof.n_img_hw, g_cprof.t_img_cpu/1e6, g_cprof.n_img_cpu,
                        g_cprof.t_opgrp_hw/1e6, g_cprof.n_opgrp, g_cprof.t_sync_cpu/1e6, g_cprof.n_sync_cpu);
            } else {
                fprintf(stderr, "  [PROF:cvs] tgt=%ux%u | path=%.2fms(%u) fill_s=%.2fms(%u) fill_g=%.2fms(%u) strk_s=%.2fms(%u) strk_g=%.2fms(%u)\n",
                        g->target.width, g->target.height,
                        g_cprof.t_path/1e6, g_cprof.n_path,
                        g_cprof.t_fill_solid/1e6, g_cprof.n_fill_solid,
                        g_cprof.t_fill_grad/1e6, g_cprof.n_fill_grad,
                        g_cprof.t_stroke_solid/1e6, g_cprof.n_stroke_solid,
                        g_cprof.t_stroke_grad/1e6, g_cprof.n_stroke_grad);
            }
        }
#if ASTER_INSPECTOR_ENABLE
        if (cprof_rec) {
            AsterFrameProf *fp = ASTER_PROF_CUR(g->owner);
            fp->gfx_path_ns += g_cprof.t_path; fp->gfx_path_cnt += g_cprof.n_path;
            fp->gfx_fill_solid_ns += g_cprof.t_fill_solid; fp->gfx_fill_solid_cnt += g_cprof.n_fill_solid;
            fp->gfx_fill_grad_ns += g_cprof.t_fill_grad; fp->gfx_fill_grad_cnt += g_cprof.n_fill_grad;
            fp->gfx_stroke_solid_ns += g_cprof.t_stroke_solid; fp->gfx_stroke_solid_cnt += g_cprof.n_stroke_solid;
            fp->gfx_stroke_grad_ns += g_cprof.t_stroke_grad; fp->gfx_stroke_grad_cnt += g_cprof.n_stroke_grad;
            fp->gfx_backdrop_ns += g_cprof.t_backdrop; fp->gfx_backdrop_cnt += g_cprof.n_backdrop;
            fp->gfx_persp_ns += g_cprof.t_persp; fp->gfx_persp_cnt += g_cprof.n_persp;
            fp->gfx_raster_ns += g_cprof.t_raster; fp->gfx_raster_cnt += g_cprof.n_raster;
            fp->gfx_img_hw_ns += g_cprof.t_img_hw; fp->gfx_img_hw_cnt += g_cprof.n_img_hw;
            fp->gfx_img_cpu_ns += g_cprof.t_img_cpu; fp->gfx_img_cpu_cnt += g_cprof.n_img_cpu;
            fp->gfx_opgrp_hw_ns += g_cprof.t_opgrp_hw; fp->gfx_opgrp_cnt += g_cprof.n_opgrp;
            fp->gfx_sync_cpu_ns += g_cprof.t_sync_cpu; fp->gfx_sync_cpu_cnt += g_cprof.n_sync_cpu;
            if (g_blit_skip_reason && !fp->acc2d_skip_reason[0]) {
                aster_prof_copy_str(fp->acc2d_skip_reason, sizeof(fp->acc2d_skip_reason), g_blit_skip_reason);
            }
        }
#endif
        g_cprof.enabled = false;
    }
    cairo_restore(s->cr);
    s->active_hw_dst = NULL;
    s->active_cairo_surface = NULL;
    cairo_surface_flush(s->surface);
    if (g->domain->acc2d_active && g->domain->acc2d_frame_depth == 0u) {
        AsterStatus bst = ((g->domain->acc2d_caps.op_caps & ASTER_2D_CAP_ASYNC_BATCH) &&
                           g->domain->acc2d.submit_batch)
            ? aster_acc2d_submit_batch(g->domain)
            : aster_acc2d_finish_batch(g->domain);
        if (s->error == ASTER_OK && bst != ASTER_OK) s->error = bst;
    }
    AsterStatus result = s->error!=ASTER_OK?s->error:status(cairo_status(s->cr));
    if (result != ASTER_OK || g->scope.failed) aster_cairo_reset_surface(g);
    return result;
}
const AsterGraphicsBackend aster_cairo_backend = {create,render,reset,destroy,aster_cairo_composite_tile};
