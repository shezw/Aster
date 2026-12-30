/* Aster | Unified software-paint bitmap cache | 2026-11-28
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Caches expensive software-rasterized primitives (radial gradients, large
 * linear gradients, dashed/complex stroked vector paths, and static SVG
 * subtrees) as content-hashed premultiplied ARGB32 bitmaps inside the
 * ViewCompositor budget. Entries persist across partial-damage frames and
 * scene rebuilds, and gracefully fall back to direct rendering on budget
 * pressure or OOM. */
#include "view_internal.h"
#include "../graphics/gfx_internal.h"
#include "../image/bitmap_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct ViewPaintCacheEntry {
    ViewPaintCacheEntry *prev, *next;
    uint64_t hash;
    uint32_t width, height;
    AsterBitmap *bitmap;
    size_t bytes;
    bool in_use;
    bool opaque;
};

typedef struct ViewPaintSplice {
    AsterDrawNode *orig;
    AsterDrawNode *picture;
    AsterImage *image;
    ViewPaintCacheEntry *entry;
} ViewPaintSplice;

enum { PAINT_CACHE_MAX_SPLICES = 128 };

typedef struct {
    ViewPaintSplice items[PAINT_CACHE_MAX_SPLICES];
    unsigned count;
} PaintSpliceList;

/* Per-submit active splice list; view_compositor_draw is non-reentrant per view. */
static PaintSpliceList active_splices;

static inline uint64_t fnv_u32(uint64_t h, uint32_t v)
{
    h ^= (uint64_t)v;
    h *= 1099511628211ULL;
    return h;
}

static inline uint64_t fnv_bytes(uint64_t h, const void *data, size_t n)
{
    const uint8_t *p = (const uint8_t *)data;
    while (n >= 4) {
        uint32_t w;
        memcpy(&w, p, 4);
        h = fnv_u32(h, w);
        p += 4;
        n -= 4;
    }
    for (size_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static inline uint64_t fnv_q(uint64_t h, double v)
{
    int64_t q = isfinite(v) ? (int64_t)llround(v * 64.0) : INT64_MAX;
    h = fnv_u32(h, (uint32_t)q);
    return fnv_u32(h, (uint32_t)((uint64_t)q >> 32));
}

static AsterTransform mul_t(AsterTransform a, AsterTransform b)
{
    return (AsterTransform){
        a.a * b.a + a.c * b.b,
        a.b * b.a + a.d * b.b,
        a.a * b.c + a.c * b.d,
        a.b * b.c + a.d * b.d,
        a.a * b.e + a.c * b.f + a.e,
        a.b * b.e + a.d * b.f + a.f,
    };
}

static void unlink_entry(ViewCompositor *c, ViewPaintCacheEntry *e)
{
    if (e->prev) e->prev->next = e->next; else c->paint_first = e->next;
    if (e->next) e->next->prev = e->prev; else c->paint_last = e->prev;
    e->prev = e->next = NULL;
}

static void touch_entry(ViewCompositor *c, ViewPaintCacheEntry *e)
{
    if (c->paint_first == e) return;
    unlink_entry(c, e);
    e->next = c->paint_first;
    if (c->paint_first) c->paint_first->prev = e; else c->paint_last = e;
    c->paint_first = e;
}

static void drop_entry(ViewCompositor *c, ViewPaintCacheEntry *e)
{
    unlink_entry(c, e);
    c->paint_bytes -= e->bytes;
    aster_bitmap_release(e->bitmap);
    aster_free(c->owner, e);
}

void view_paint_cache_clear(ViewCompositor *c)
{
    for (ViewPaintCacheEntry *e = c->paint_last; e;) {
        ViewPaintCacheEntry *prev = e->prev;
        if (!e->in_use) drop_entry(c, e);
        e = prev;
    }
}

static bool evict_for(ViewCompositor *c, size_t needed, size_t budget)
{
    if (needed > budget) return false;
    while (c->paint_bytes + needed > budget) {
        ViewPaintCacheEntry *victim = c->paint_last;
        while (victim && victim->in_use) victim = victim->prev;
        if (!victim) return false;
        drop_entry(c, victim);
    }
    return true;
}

static uint64_t hash_path_rel(uint64_t h, const AsterPath *p, double ox, double oy)
{
    if (!p) return fnv_u32(h, 0);
    h = fnv_u32(h, (uint32_t)p->count);
    for (size_t i = 0; i < p->count; ++i) {
        const AsterPathCommand *cmd = &p->commands[i];
        h = fnv_u32(h, (uint32_t)cmd->op);
        unsigned pairs = cmd->op == ASTER_CLOSE ? 0 : cmd->op == ASTER_CUBIC ? 3 : 1;
        for (unsigned k = 0; k < pairs; ++k) {
            h = fnv_q(h, cmd->p[k * 2] - ox);
            h = fnv_q(h, cmd->p[k * 2 + 1] - oy);
        }
    }
    return h;
}

static uint64_t hash_brush_rel(uint64_t h, const AsterBrush *b, double ox, double oy)
{
    h = fnv_u32(h, (uint32_t)b->kind);
    if (b->kind == ASTER_BRUSH_NONE) return h;
    if (b->kind == ASTER_BRUSH_SOLID) {
        return fnv_bytes(h, &b->color, sizeof(b->color));
    }
    if (b->gradient && b->gradient->has_transform) {
        const AsterGradientOptions *o = b->gradient;
        h = fnv_u32(h, 1);
        h = fnv_q(h, b->x1); h = fnv_q(h, b->y1);
        h = fnv_q(h, b->x2); h = fnv_q(h, b->y2);
        h = fnv_q(h, b->radius);
        h = fnv_u32(h, (uint32_t)o->spread);
        h = fnv_u32(h, o->has_focal ? 1u : 0u);
        if (o->has_focal) {
            h = fnv_q(h, o->focal_x); h = fnv_q(h, o->focal_y); h = fnv_q(h, o->focal_radius);
        }
        h = fnv_q(h, o->transform.a); h = fnv_q(h, o->transform.b);
        h = fnv_q(h, o->transform.c); h = fnv_q(h, o->transform.d);
        h = fnv_q(h, o->transform.e - ox); h = fnv_q(h, o->transform.f - oy);
    } else {
        h = fnv_u32(h, 0);
        h = fnv_q(h, b->x1 - ox); h = fnv_q(h, b->y1 - oy);
        h = fnv_q(h, b->x2 - ox); h = fnv_q(h, b->y2 - oy);
        h = fnv_q(h, b->radius);
        if (b->gradient) {
            const AsterGradientOptions *o = b->gradient;
            h = fnv_u32(h, (uint32_t)o->spread);
            h = fnv_u32(h, o->has_focal ? 1u : 0u);
            if (o->has_focal) {
                h = fnv_q(h, o->focal_x - ox); h = fnv_q(h, o->focal_y - oy); h = fnv_q(h, o->focal_radius);
            }
        }
    }
    h = fnv_u32(h, (uint32_t)b->stop_count);
    for (size_t i = 0; i < b->stop_count; ++i) {
        h = fnv_q(h, b->stops[i].offset);
        h = fnv_bytes(h, &b->stops[i].color, sizeof(b->stops[i].color));
    }
    return h;
}

static uint64_t hash_node_rel(uint64_t h, const AsterDrawNode *n, double ox, double oy, unsigned depth)
{
    if (!n || depth > 64) return h;
    h = fnv_u32(h, (uint32_t)n->kind);
    h = fnv_u32(h, depth > 0 ? (uint32_t)n->opacity : 255u);
    h = fnv_u32(h, n->mask_source ? 1u : 0u);
    if (depth > 0) {
        h = fnv_q(h, n->transform.a); h = fnv_q(h, n->transform.b);
        h = fnv_q(h, n->transform.c); h = fnv_q(h, n->transform.d);
        h = fnv_q(h, n->transform.e); h = fnv_q(h, n->transform.f);
    }
    if (n->clip) {
        h = fnv_u32(h, (uint32_t)n->clip_rule + 1u);
        h = hash_path_rel(h, n->clip, depth == 0 ? ox : 0.0, depth == 0 ? oy : 0.0);
    }
    if (n->kind == ASTER_NODE_PATH) {
        double rx = depth == 0 ? ox : 0.0;
        double ry = depth == 0 ? oy : 0.0;
        h = hash_path_rel(h, n->path, rx, ry);
        h = fnv_u32(h, (uint32_t)n->style.rule);
        h = hash_brush_rel(h, &n->style.fill, rx, ry);
        h = hash_brush_rel(h, &n->style.stroke, rx, ry);
        if (n->style.stroke.kind != ASTER_BRUSH_NONE) {
            h = fnv_q(h, n->style.stroke_width);
            h = fnv_q(h, n->style.miter_limit);
            h = fnv_u32(h, (uint32_t)n->style.cap);
            h = fnv_u32(h, (uint32_t)n->style.join);
            if (n->style.dash) {
                h = fnv_u32(h, (uint32_t)n->style.dash->count);
                h = fnv_q(h, n->style.dash->offset);
                for (size_t i = 0; i < n->style.dash->count; ++i)
                    h = fnv_q(h, n->style.dash->lengths[i]);
            }
        }
    } else if (n->kind == ASTER_NODE_IMAGE && n->image) {
        uintptr_t id = (uintptr_t)(n->image->bitmap ? (const void *)n->image->bitmap : (const void *)n->image);
        h = fnv_bytes(h, &id, sizeof(id));
        h = fnv_bytes(h, &n->image->revision, sizeof(n->image->revision));
        h = fnv_u32(h, n->image_sampling);
    } else if (n->kind == ASTER_NODE_GROUP) {
        for (const AsterDrawNode *c = n->first; c; c = c->next)
            h = hash_node_rel(h, c, ox, oy, depth + 1);
    }
    return h;
}

static bool path_has_cubic(const AsterPath *p)
{
    if (!p) return false;
    for (size_t i = 0; i < p->count; ++i)
        if (p->commands[i].op == ASTER_CUBIC) return true;
    return false;
}

/* Smooth large gradient fills (no hard color-stop discontinuities, no stroke,
 * axis-aligned rectangular path) are low-frequency signals: rasterize at
 * reduced resolution (<= 320px long edge) so first-frame raster and cache
 * memory stay tiny while bilinear upscaling stays visually indistinguishable.
 * Note: view_round_rect emits 4 degenerate zero-length cubics when radius == 0,
 * so accept degenerate cubics that collapse to the current point. */
static bool is_plain_rect_path(const AsterPath *p)
{
    if (!p || p->count < 4 || p->count > 12 || p->commands[0].op != ASTER_MOVE) return false;
    double cx = p->commands[0].p[0], cy = p->commands[0].p[1];
    unsigned moves = 0, lines = 0;
    for (size_t i = 0; i < p->count; ++i) {
        const AsterPathCommand *cmd = &p->commands[i];
        if (cmd->op == ASTER_MOVE) {
            if (++moves > 1) return false;
            cx = cmd->p[0]; cy = cmd->p[1];
        } else if (cmd->op == ASTER_LINE) {
            double nx = cmd->p[0], ny = cmd->p[1];
            if (fabs(nx - cx) > 1e-3 && fabs(ny - cy) > 1e-3) return false;
            cx = nx; cy = ny;
            ++lines;
        } else if (cmd->op == ASTER_CUBIC) {
            for (unsigned k = 0; k < 3; ++k) {
                if (fabs(cmd->p[k * 2] - cx) > 1e-3 || fabs(cmd->p[k * 2 + 1] - cy) > 1e-3)
                    return false;
            }
        }
    }
    return lines >= 3 && lines <= 4;
}

static bool smooth_gradient_stops(const AsterBrush *b, double span_px)
{
    if (b->stop_count < 2 || span_px < 32.0) return false;
    if (b->gradient && b->gradient->spread != ASTER_SPREAD_PAD) return false;
    for (size_t i = 1; i < b->stop_count; ++i) {
        const AsterColorStop *a = &b->stops[i - 1], *c = &b->stops[i];
        int dr = abs((int)c->color.r - (int)a->color.r);
        int dg = abs((int)c->color.g - (int)a->color.g);
        int db = abs((int)c->color.b - (int)a->color.b);
        int da = abs((int)c->color.a - (int)a->color.a);
        int dmax = dr > dg ? dr : dg;
        if (db > dmax) dmax = db;
        if (da > dmax) dmax = da;
        if (dmax <= 4) continue;
        double dist = fabs((double)c->offset - (double)a->offset) * span_px;
        if (dist < 1.0 || (double)dmax / dist > 4.0) return false;
    }
    return true;
}

static bool path_is_expensive(const AsterDrawNode *n, AsterBounds b, double *downsample, bool *clip_wrap)
{
    *downsample = 1.0;
    *clip_wrap = false;
    if (n->kind != ASTER_NODE_PATH || !n->path || n->clip_region) return false;
    double w = b.x2 - b.x1, h = b.y2 - b.y1;
    double area = w * h;
    if (!(w >= 4.0 && h >= 4.0 && area >= 64.0)) return false;

    const AsterPathStyle *s = &n->style;
    bool has_fill = s->fill.kind != ASTER_BRUSH_NONE;
    bool has_stroke = s->stroke.kind != ASTER_BRUSH_NONE && s->stroke_width > 0;
    if (!has_fill && !has_stroke) return false;

    /* Radial gradients always evaluate per-pixel quadratic + sqrt in software.
     * Smooth radial fills (plain rect or rounded/clipped shape) downsample to
     * <= 160px long edge; non-rect shapes retain full-resolution native clip. */
    if ((has_fill && s->fill.kind == ASTER_BRUSH_RADIAL) ||
        (has_stroke && s->stroke.kind == ASTER_BRUSH_RADIAL)) {
        if (has_fill && !has_stroke && !n->clip && area >= 4096.0) {
            double rspan = s->fill.radius;
            if (s->fill.gradient && s->fill.gradient->has_transform) {
                double sx = hypot(s->fill.gradient->transform.a, s->fill.gradient->transform.b);
                double sy = hypot(s->fill.gradient->transform.c, s->fill.gradient->transform.d);
                rspan *= fmin(sx, sy);
            }
            if (smooth_gradient_stops(&s->fill, rspan)) {
                double long_side = fmax(w, h);
                double ratio = fmin(0.25, 160.0 / long_side);
                if (ratio < 0.08) ratio = 0.08;
                *downsample = ratio;
                *clip_wrap = !is_plain_rect_path(n->path);
            }
        }
        return true;
    }

    /* Large linear gradients (>= 64x64): skip trivial 2-stop axis-aligned fills
     * (Pixman already evaluates them via a single 1D scanline LUT). Cache
     * diagonal, multi-stop, or stroked linear gradients. */
    if ((has_fill && s->fill.kind == ASTER_BRUSH_LINEAR) ||
        (has_stroke && s->stroke.kind == ASTER_BRUSH_LINEAR)) {
        bool trivial_axis_linear = has_fill && !has_stroke && s->fill.kind == ASTER_BRUSH_LINEAR &&
            s->fill.stop_count <= 2 &&
            !(s->fill.gradient && s->fill.gradient->has_transform) &&
            (fabs((double)s->fill.x2 - s->fill.x1) < 1e-3 || fabs((double)s->fill.y2 - s->fill.y1) < 1e-3);
        if (area >= 4096.0 && !trivial_axis_linear) {
            if (has_fill && !has_stroke && !n->clip && area >= 131072.0 && is_plain_rect_path(n->path)) {
                double lspan = hypot((double)s->fill.x2 - s->fill.x1, (double)s->fill.y2 - s->fill.y1);
                if (smooth_gradient_stops(&s->fill, lspan)) {
                    double long_side = fmax(w, h);
                    double ratio = fmin(0.25, 160.0 / long_side);
                    if (ratio < 0.08) ratio = 0.08;
                    *downsample = ratio;
                }
            }
            return true;
        }
    }

    /* Dashed strokes and curved/complex vector strokes. */
    if (has_stroke && s->dash && s->dash->count > 0) return true;
    if (has_stroke && area >= 2048.0 && path_has_cubic(n->path)) return true;
    if (area >= 4096.0 && n->path->count >= 24) return true;
    return false;
}

static bool subtree_is_cacheable(const AsterDrawNode *n, AsterBounds b)
{
    if (n->kind != ASTER_NODE_GROUP || !n->cache_subtree || n->clip_region) return false;
    if (!n->first || (n->first->mask_source)) return false;
    double w = b.x2 - b.x1, h = b.y2 - b.y1;
    if (!(w >= 8.0 && h >= 8.0 && w * h >= 1024.0)) return false;

    /* Reject subtrees containing raster nodes or complex clip_regions. */
    unsigned leaves = 0;
    bool has_costly = false;
    for (const AsterDrawNode *c = n->first; c;) {
        if (c->clip_region || c->kind == ASTER_NODE_RASTER) return false;
        if (c->kind == ASTER_NODE_PATH) {
            ++leaves;
            if (c->style.fill.kind >= ASTER_BRUSH_LINEAR ||
                c->style.stroke.kind != ASTER_BRUSH_NONE ||
                path_has_cubic(c->path))
                has_costly = true;
        } else if (c->kind == ASTER_NODE_IMAGE) {
            ++leaves;
        }
        if (c->first) { c = c->first; continue; }
        while (c != n && !c->next) c = c->parent;
        if (c == n) break;
        c = c->next;
    }
    return leaves >= 2 || has_costly;
}

static bool world_intersects_region(AsterBounds b, AsterTransform world, AsterPixelRect r)
{
    if (!r.width) return true;
    double xs[2] = {b.x1, b.x2}, ys[2] = {b.y1, b.y2};
    double min_x = 1e30, min_y = 1e30, max_x = -1e30, max_y = -1e30;
    for (unsigned i = 0; i < 2; ++i) {
        for (unsigned j = 0; j < 2; ++j) {
            double wx = world.a * xs[i] + world.c * ys[j] + world.e;
            double wy = world.b * xs[i] + world.d * ys[j] + world.f;
            if (wx < min_x) min_x = wx;
            if (wy < min_y) min_y = wy;
            if (wx > max_x) max_x = wx;
            if (wy > max_y) max_y = wy;
        }
    }
    return max_x >= (double)r.x - 2.0 && min_x <= (double)(r.x + r.width) + 2.0 &&
           max_y >= (double)r.y - 2.0 && min_y <= (double)(r.y + r.height) + 2.0;
}

static void splice_replace(AsterDrawNode *orig, AsterDrawNode *replacement)
{
    AsterDrawNode *parent = orig->parent;
    replacement->parent = parent;
    replacement->prev = orig->prev;
    replacement->next = orig->next;
    if (orig->prev) orig->prev->next = replacement; else parent->first = replacement;
    if (orig->next) orig->next->prev = replacement; else parent->last = replacement;
    aster_draw_invalidate_bounds(parent);
}

static void splice_undo(AsterDrawNode *orig, AsterDrawNode *replacement)
{
    AsterDrawNode *parent = replacement->parent;
    orig->parent = parent;
    orig->prev = replacement->prev;
    orig->next = replacement->next;
    if (replacement->prev) replacement->prev->next = orig; else parent->first = orig;
    if (replacement->next) replacement->next->prev = orig; else parent->last = orig;
    replacement->parent = replacement->prev = replacement->next = NULL;
    aster_draw_invalidate_bounds(parent);
}

static ViewPaintCacheEntry *lookup_entry(ViewCompositor *c, uint64_t hash, uint32_t w, uint32_t h)
{
    for (ViewPaintCacheEntry *e = c->paint_first; e; e = e->next) {
        if (e->hash == hash && e->width == w && e->height == h) {
            touch_entry(c, e);
            return e;
        }
    }
    return NULL;
}

static bool try_cache_node(AsterView *v, AsterDrawNode *orig, AsterTransform world, AsterPixelRect dirty)
{
    if (active_splices.count >= PAINT_CACHE_MAX_SPLICES || !orig->parent || !orig->opacity) return false;
    /* Only cache axis-aligned positive-scale transforms so rotated/skewed
     * geometry stays vector-sharp and CSS scale/scroll uses exact device scale. */
    if (fabsf(world.b) > 1e-4f || fabsf(world.c) > 1e-4f ||
        !(world.a > 1e-4f) || !(world.d > 1e-4f))
        return false;
    AsterBounds b = aster_node_local_bounds(orig);
    if (!b.valid) return false;
    if (!world_intersects_region(b, world, dirty)) return false;

    double downsample = 1.0;
    bool is_path = false, clip_wrap = false;
    if (orig->kind == ASTER_NODE_PATH) {
        if (!path_is_expensive(orig, b, &downsample, &clip_wrap)) return false;
        is_path = true;
    } else if (orig->kind == ASTER_NODE_GROUP) {
        if (!subtree_is_cacheable(orig, b)) return false;
    } else {
        return false;
    }

    ViewCompositor *c = &v->compositor;
    AsterGraphics *g = v->graphics;
    double eff_sx = (double)world.a;
    double eff_sy = (double)world.d;
    double fringe = (downsample < 1.0) ? 0.0 : 2.0;

    /* Compute local origin & raster dimensions in effective device space
     * (pixel_ratio * CSS scale) and align subpixel phase so blits stay 1:1. */
    double local_x, local_y, local_w, local_h;
    double scale_x, scale_y;
    uint32_t rw, rh;

    if (downsample < 1.0) {
        local_x = b.x1;
        local_y = b.y1;
        local_w = b.x2 - b.x1;
        local_h = b.y2 - b.y1;
        double target_w = ceil(local_w * eff_sx * downsample);
        double target_h = ceil(local_h * eff_sy * downsample);
        if (target_w < 24.0) target_w = fmin(ceil(local_w * eff_sx), 24.0);
        if (target_h < 24.0) target_h = fmin(ceil(local_h * eff_sy), 24.0);
        if (!(target_w >= 1.0 && target_h >= 1.0 && target_w <= 2048.0 && target_h <= 2048.0)) return false;
        rw = (uint32_t)target_w;
        rh = (uint32_t)target_h;
        scale_x = (double)rw / local_w;
        scale_y = (double)rh / local_h;
    } else {
        double dx1 = floor(b.x1 * eff_sx + (double)world.e) - fringe;
        double dy1 = floor(b.y1 * eff_sy + (double)world.f) - fringe;
        double dx2 = ceil(b.x2 * eff_sx + (double)world.e) + fringe;
        double dy2 = ceil(b.y2 * eff_sy + (double)world.f) + fringe;
        double dw = dx2 - dx1, dh = dy2 - dy1;
        if (!(dw >= 1.0 && dh >= 1.0 && dw <= 2048.0 && dh <= 2048.0) ||
            fabs(dx1) > 0x1p20 || fabs(dy1) > 0x1p20)
            return false;
        rw = (uint32_t)dw;
        rh = (uint32_t)dh;
        local_x = (dx1 - (double)world.e) / eff_sx;
        local_y = (dy1 - (double)world.f) / eff_sy;
        local_w = dw / eff_sx;
        local_h = dh / eff_sy;
        scale_x = eff_sx;
        scale_y = eff_sy;
    }

    /* Hash content relative to (local_x, local_y) so identical shapes/gradients
     * at different integer-phase positions share a single cached bitmap while
     * distinct effective scales and subpixel phases never collide. */
    uint64_t h = 14695981039346656037ULL;
    h = fnv_u32(h, clip_wrap ? 3u : is_path ? 1u : 2u);
    h = fnv_u32(h, rw);
    h = fnv_u32(h, rh);
    h = fnv_q(h, scale_x * 4.0);
    h = fnv_q(h, scale_y * 4.0);
    h = fnv_q(h, (b.x1 - local_x) * scale_x);
    h = fnv_q(h, (b.y1 - local_y) * scale_y);
    h = fnv_q(h, local_w);
    h = fnv_q(h, local_h);
    if (clip_wrap) h = hash_brush_rel(h, &orig->style.fill, local_x, local_y);
    else h = hash_node_rel(h, orig, local_x, local_y, 0);

    ViewPaintCacheEntry *entry = lookup_entry(c, h, rw, rh);
    if (!entry) {
        size_t pixel_bytes = (size_t)rw * (size_t)rh * 4u;
        size_t entry_bytes = sizeof(ViewPaintCacheEntry) + sizeof(AsterBitmap) + pixel_bytes;
        size_t used_other = c->layer_bytes + c->group_bytes;
        if (used_other >= c->limit) return false;
        size_t budget = c->limit - used_other;
        /* Never let a single cached paint monopolize more than half the compositor cache. */
        if (entry_bytes > c->limit / 2 || entry_bytes > budget) return false;
        if (!evict_for(c, entry_bytes, budget)) return false;
        AsterBitmap *bm = aster_allocate(v->owner, sizeof(*bm));
        if (!bm) return false;
        *bm = (AsterBitmap){.owner = v->owner, .width = rw, .height = rh, .references = 1};
        if (!aster_bitmap_alloc_pixels(bm, rw, rh, 1u << 3, false)) { aster_bitmap_release(bm); return false; }

        AsterPath *saved_path = orig->path, *rect_path = NULL;
        if (clip_wrap) {
            AsterPathCommand cmds[5] = {
                {ASTER_MOVE, {(float)local_x, (float)local_y}},
                {ASTER_LINE, {(float)(local_x + local_w), (float)local_y}},
                {ASTER_LINE, {(float)(local_x + local_w), (float)(local_y + local_h)}},
                {ASTER_LINE, {(float)local_x, (float)(local_y + local_h)}},
                {ASTER_CLOSE, {0}},
            };
            if (aster_path_create(g, &rect_path) != ASTER_OK ||
                aster_path_set(rect_path, cmds, 5) != ASTER_OK) {
                if (rect_path) aster_path_destroy(rect_path);
                aster_bitmap_release(bm);
                return false;
            }
            orig->path = rect_path;
        }

        /* Capture orig into bm->pixels in isolation using the active backend. */
        AsterDrawTarget saved_target = g->target;
        Aster2DSurface *saved_surface = g->target_surface;
        AsterDrawNode *saved_root = g->root;
        AsterPixelRect saved_region = g->region;
        AsterDrawNode *saved_parent = orig->parent, *saved_prev = orig->prev, *saved_next = orig->next;
        AsterTransform saved_transform = orig->transform;
        uint8_t saved_opacity = orig->opacity;

        orig->parent = orig->prev = orig->next = NULL;
        orig->opacity = 255;
        if (saved_opacity == 0u) aster_draw_invalidate_bounds(orig);
        orig->transform = (AsterTransform){
            (float)scale_x, 0.0f, 0.0f, (float)scale_y,
            (float)(-local_x * scale_x), (float)(-local_y * scale_y)
        };

        aster_graphics_reset_surface(g);
        g->root = orig;
        g->region = (AsterPixelRect){0};
        AsterAcc2DOwnedSurface *bm_hw = (AsterAcc2DOwnedSurface *)bm->hw_surface;
        AsterStatus status = bm_hw
            ? aster_graphics_target_surface(g, &bm_hw->surface)
            : aster_graphics_target(g, (AsterDrawTarget){bm->pixels, rw, rh, rw});
        if (status == ASTER_OK) status = aster_graphics_render(g, (AsterColor){0});
        if (status == ASTER_OK && bm_hw) status = aster_graphics_sync_target_cpu(g);
        aster_graphics_reset_surface(g);
        g->root = saved_root;
        g->target = saved_target;
        g->target_surface = saved_surface;
        g->region = saved_region;
        g->target_changed = g->topology_changed = true;

        orig->parent = saved_parent;
        orig->prev = saved_prev;
        orig->next = saved_next;
        orig->transform = saved_transform;
        orig->opacity = saved_opacity;
        if (saved_opacity == 0u) aster_draw_invalidate_bounds(orig);
        orig->path = saved_path;
        if (rect_path) aster_path_destroy(rect_path);

        if (status != ASTER_OK) { aster_bitmap_release(bm); return false; }

        bool all_opaque = true;
        size_t total_px = (size_t)rw * (size_t)rh;
        for (size_t i = 0; i < total_px; ++i) {
            if ((bm->pixels[i] >> 24) != 0xFFu) { all_opaque = false; break; }
        }

        entry = aster_allocate(v->owner, sizeof(*entry));
        if (!entry) { aster_bitmap_release(bm); return false; }
        *entry = (ViewPaintCacheEntry){
            .hash = h, .width = rw, .height = rh,
            .bitmap = bm, .bytes = entry_bytes,
            .opaque = all_opaque,
        };
        entry->next = c->paint_first;
        if (c->paint_first) c->paint_first->prev = entry; else c->paint_last = entry;
        c->paint_first = entry;
        c->paint_bytes += entry_bytes;
        size_t peak = c->tiles_bytes + c->group_bytes + c->layer_bytes + c->paint_bytes + c->document->idle_image_bytes;
        if (c->stats.peak_bytes < peak) c->stats.peak_bytes = peak;
    }

    AsterImage *img = NULL;
    AsterDrawNode *pic = NULL;
    if (aster_image_from_bitmap(g, entry->bitmap, &img) != ASTER_OK) return false;
    img->opaque = entry->opaque;
    if (aster_draw_image(g, img, &pic) != ASTER_OK) { aster_image_destroy(img); return false; }

    AsterTransform local_to_img = {
        (float)(1.0 / scale_x), 0.0f, 0.0f, (float)(1.0 / scale_y),
        (float)local_x, (float)local_y
    };

    /* Exact 1:1 integer-aligned device blit whenever captured at effective world scale. */
    pic->image_sampling = (downsample >= 1.0) ? ASTER_IMAGE_NEAREST : ASTER_IMAGE_BILINEAR;

    AsterDrawNode *replacement = pic;
    if (clip_wrap) {
        AsterDrawNode *wrapper = NULL;
        if (aster_draw_group(g, &wrapper) != ASTER_OK ||
            aster_draw_clip(wrapper, orig->path, orig->style.rule) != ASTER_OK ||
            aster_draw_append(wrapper, pic) != ASTER_OK) {
            if (wrapper) aster_draw_destroy_detached(wrapper);
            else aster_draw_destroy_detached(pic);
            aster_image_destroy(img);
            return false;
        }
        wrapper->transform = orig->transform;
        wrapper->opacity = orig->opacity;
        pic->transform = local_to_img;
        pic->opacity = 255;
        replacement = wrapper;
    } else {
        pic->transform = mul_t(orig->transform, local_to_img);
        pic->opacity = orig->opacity;
    }

    splice_replace(orig, replacement);
    entry->in_use = true;
    active_splices.items[active_splices.count++] = (ViewPaintSplice){
        .orig = orig, .picture = replacement, .image = img, .entry = entry,
    };
    if (g->backend != ASTER_CAIRO && g->backend != ASTER_ROMAN) g->topology_changed = true;
    return true;
}

static void walk_and_cache(AsterView *v, AsterDrawNode *n, AsterTransform parent_world, AsterPixelRect dirty, unsigned depth)
{
    if (!n || depth > 128 || !n->opacity || n->mask_source) return;
    AsterTransform world = mul_t(parent_world, n->transform);
    if (dirty.width && n != v->graphics->root) {
        AsterBounds b = aster_node_local_bounds(n);
        if (!b.valid || !world_intersects_region(b, world, dirty)) return;
    }
    if (n != v->graphics->root && (n->kind == ASTER_NODE_PATH || (n->kind == ASTER_NODE_GROUP && n->cache_subtree))) {
        if (try_cache_node(v, n, world, dirty)) return;
    }
    if (n->kind == ASTER_NODE_GROUP) {
        for (AsterDrawNode *c = n->first; c;) {
            AsterDrawNode *next = c->next;
            walk_and_cache(v, c, world, dirty, depth + 1);
            c = next;
        }
    }
}

void view_paint_cache_prepare(AsterView *v, AsterPixelRect region)
{
    active_splices.count = 0;
    ViewCompositor *c = &v->compositor;
    if (c->limit < 4096 || v->filters || v->backdrop_painted || v->ui) return;
    for (ViewPaintCacheEntry *e = c->paint_first; e; e = e->next) e->in_use = false;
    walk_and_cache(v, v->graphics->root, ASTER_TRANSFORM_IDENTITY, region, 0);
}

void view_paint_cache_restore(AsterView *v)
{
    if (!active_splices.count) return;
    for (unsigned i = active_splices.count; i > 0; --i) {
        ViewPaintSplice *s = &active_splices.items[i - 1];
        splice_undo(s->orig, s->picture);
        s->entry->in_use = false;
        aster_draw_destroy_detached(s->picture);
        aster_image_destroy(s->image);
    }
    active_splices.count = 0;
    if (v->graphics->backend != ASTER_CAIRO && v->graphics->backend != ASTER_ROMAN) v->graphics->topology_changed = true;
}
