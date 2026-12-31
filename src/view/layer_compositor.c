/* Aster | Core Layer Compositor (Phase 1) | 2026-12-02
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "layer_compositor.h"
#include "view_internal.h"
#include "prof_internal.h"
#include "scrollbar.h"
#include "ui_theme.h"
#include "shadow.h"
#include "background_paint.h"
#include "filter_layer.h"
#include "../css/document_style_internal.h"
#include "../css/shadow.h"
#include "../css/transition.h"
#include "../canvas/paint.h"
#include "../dom/image.h"
#include "../core/media_internal.h"
#include "../graphics/gfx_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    LAYER_COMP_MAX_LAYERS = 16,
    LAYER_COMP_MAX_PROMOTED = 8,
    LAYER_COMP_MAX_SCROLL_TRACK = 4
};

typedef struct ViewLayerSurface {
    struct ViewLayerSurface *prev, *next;
    AsterNode *owner; /* NULL for BaseLayer; retained DOM node for promoted/scroll layers. */
    AsterImage *image; /* persistent = true; survives aster_graphics_clear_scene. */
    uint32_t width, height;
    int32_t origin_x, origin_y;
    int32_t scroll_px_x, scroll_px_y;
    double pixel_ratio;
    uint64_t content_hash;
    uint64_t raw_subtree_hash;
    uint64_t last_used_frame;
    size_t bytes;
    bool opaque;
    bool valid;
    bool is_scroll_window;
} ViewLayerSurface;

typedef struct {
    ViewLayerKind kind;
    AsterNode *owner;
    uint32_t view_index;
    AsterDrawNode *draw_root;
    AsterDrawNode *hidden_backdrop; /* Leading solid fill temporarily hidden during card capture. */
    ViewLayerMatrix matrix;
    AsterPixelRect screen_rect;
    int32_t origin_x, origin_y;
    uint32_t surf_w, surf_h;
    uint8_t opacity;
    AsterColor solid_color;
    bool opaque;
    bool skip_occluded;
    bool is_base;
    uint64_t content_hash;
    uint64_t raw_subtree_hash;
    ViewLayerSurface *surface;
    AsterImage *direct_image;
    int32_t direct_ox, direct_oy;
} ViewCompLayer;

typedef struct {
    bool valid;
    uint64_t doc_rev;
    uint64_t style_serial;
    uint64_t geom_rev;
    uint64_t anim_serial;
    uint64_t tree_builds;
    uint64_t boxes_laid_out;
    uint64_t local_paragraphs;
    uint64_t context_reflows;
    uint64_t image_change_gen;
    size_t view_count;
    uint32_t tw, th;
    double pixel_ratio;
    bool has_base_hash;
    uint64_t base_hash;
    bool has_overlay_scan;
    bool has_any_overlay_candidate;
    bool has_force_scroll;
    bool has_sw;
    uint32_t sw_idx;
    bool sw_static_ok;
    uint64_t sw_content_hash;
    uint64_t sw_outside_hash;
    unsigned sw_fixed_cnt;
    uint32_t sw_fixed_idx[4];
    uint32_t sw_top_excl;
    uint32_t sw_bot_excl;
    AsterColor sw_bg;
} LayerCompEpochCache;

struct ViewLayerCompState {
    ViewLayerSurface *surf_first, *surf_last;
    size_t surf_bytes;
    uint64_t frame_serial;
    uint64_t last_base_hash;
    uint32_t last_target_w, last_target_h;
    double last_pixel_ratio;
    bool last_frame_single_base;
    bool active_rendering;
    const AsterNode *scroll_outside_node[LAYER_COMP_MAX_SCROLL_TRACK];
    uint64_t scroll_outside_hash[LAYER_COMP_MAX_SCROLL_TRACK];
    unsigned scroll_outside_count;
    LayerCompEpochCache epoch;
    ViewLayerCompTelemetry telemetry;
#if ASTER_INSPECTOR_ENABLE
    ViewLayerSnap last_layers[LAYER_COMP_MAX_LAYERS];
    uint32_t last_layer_count;
#endif
};

#if ASTER_INSPECTOR_ENABLE
static void lcomp_record_prof(Aster *owner, const ViewLayerCompTelemetry *tel, uint64_t dt_ns, bool restore_base)
{
    AsterFrameProf *fp = ASTER_PROF_CUR(owner);
    if (!fp) return;
    fp->layer_comp_handled = true;
    fp->layer_comp_restore_base = restore_base;
    fp->layer_comp_ns += dt_ns;
    fp->layer_count = tel->layer_count;
    fp->layer_solid = tel->solid_layers;
    fp->layer_direct = tel->direct_layers;
    fp->layer_scroll_window = tel->scroll_window_layers;
    fp->layer_scroll_hits = tel->scroll_window_hits;
    fp->layer_scroll_strips = tel->scroll_window_strips;
    fp->layer_surface_hits = tel->surface_hits;
    fp->layer_surface_renders = tel->surface_renders;
    fp->layer_fast_base_snaps = tel->fast_base_snapshots;
    fp->layer_occluded_skips = tel->occluded_skips;
    fp->layer_policy_forced = tel->policy_forced_layers;
    fp->layer_policy_blocked = tel->policy_blocked_layers;
    fp->layer_live_bytes = tel->live_bytes;
}
#endif

static int lcomp_prof_enabled(void)
{
    static int env = -1;
    if (env < 0) env = getenv("ASTER_ACC2D_PROF") != NULL ? 1 : 0;
    return env;
}

static inline uint64_t fnv_mix(uint64_t h, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    while (len--) { h ^= *p++; h *= UINT64_C(1099511628211); }
    return h;
}

static ViewLayerMatrix matrix_2d_translate(float tx, float ty)
{
    ViewLayerMatrix m = { .is_2d = true };
    m.m[0] = 1.0f; m.m[5] = 1.0f; m.m[10] = 1.0f; m.m[15] = 1.0f;
    m.m[12] = tx; m.m[13] = ty;
    return m;
}

static ViewLayerCompState *ensure_state(ViewCompositor *c)
{
    if (c->layer_comp) return c->layer_comp;
    ViewLayerCompState *st = aster_allocate(c->owner, sizeof(*st));
    if (!st) return NULL;
    *st = (ViewLayerCompState){0};
    c->layer_comp = st;
    return st;
}

static size_t layer_budget_bytes(const ViewCompositor *c)
{
    if (c->configured_limit == 0) return 0;
    if (c->configured_limit == ASTER_VIEW_CACHE_AUTO ||
        c->configured_limit == ASTER_VIEW_CACHE_UNLIMITED) {
        size_t b = (c->limit > SIZE_MAX / 5u) ? SIZE_MAX : (c->limit * 5u);
        size_t floor_b = 20u * 1024u * 1024u;
        if (b < floor_b) b = floor_b;
        size_t mem_lim = aster_memory_stats(c->owner).limit_bytes;
        if (mem_lim > 0 && mem_lim != SIZE_MAX) {
            size_t cap = (mem_lim / 8u) * 3u;
            if (b > cap) b = cap;
        }
        return b;
    }
    return c->limit;
}

static void unlink_surface(ViewLayerCompState *st, ViewLayerSurface *s)
{
    if (s->prev) s->prev->next = s->next; else st->surf_first = s->next;
    if (s->next) s->next->prev = s->prev; else st->surf_last = s->prev;
    s->prev = s->next = NULL;
}

static void touch_surface(ViewLayerCompState *st, ViewLayerSurface *s)
{
    if (st->surf_first == s) return;
    if (s->prev || s->next || st->surf_last == s) unlink_surface(st, s);
    s->prev = NULL;
    s->next = st->surf_first;
    if (st->surf_first) st->surf_first->prev = s; else st->surf_last = s;
    st->surf_first = s;
}

static void free_surface(ViewCompositor *c, ViewLayerSurface *s)
{
    ViewLayerCompState *st = c->layer_comp;
    if (!st || !s) return;
    unlink_surface(st, s);
    if (st->surf_bytes >= s->bytes) st->surf_bytes -= s->bytes;
    else st->surf_bytes = 0;
    if (s->image) {
        s->image->persistent = false;
        (void)aster_image_destroy(s->image);
        s->image = NULL;
    }
    if (s->owner) aster_node_release(s->owner);
    aster_free(c->owner, s);
}

static ViewLayerSurface *find_surface(const ViewLayerCompState *st, const AsterNode *owner)
{
    for (ViewLayerSurface *s = st->surf_first; s; s = s->next) {
        if (s->owner == owner) return s;
    }
    return NULL;
}

static bool enforce_budget(ViewCompositor *c, size_t incoming, uint64_t current_frame)
{
    ViewLayerCompState *st = c->layer_comp;
    size_t budget = layer_budget_bytes(c);
    if (!budget || incoming > budget) return false;
    while (st->surf_bytes + incoming > budget) {
        ViewLayerSurface *victim = NULL;
        for (ViewLayerSurface *s = st->surf_last; s; s = s->prev) {
            if (s->last_used_frame != current_frame) { victim = s; break; }
        }
        if (!victim) return false;
        free_surface(c, victim);
        ++c->stats.evictions;
    }
    return true;
}

static bool pixels_all_opaque(const uint32_t *pixels, uint32_t w, uint32_t h)
{
    if (!pixels || !w || !h) return false;
    size_t count = (size_t)w * (size_t)h;
    if ((pixels[0] >> 24) != 0xFFu || (pixels[w - 1] >> 24) != 0xFFu ||
        (pixels[count - 1] >> 24) != 0xFFu || (pixels[count - w] >> 24) != 0xFFu)
        return false;
    for (size_t i = 0; i < count; ++i) {
        if ((pixels[i] >> 24) != 0xFFu) return false;
    }
    return true;
}

static bool intersect_px(AsterPixelRect a, AsterPixelRect b, AsterPixelRect *out)
{
    uint32_t x0 = a.x > b.x ? a.x : b.x;
    uint32_t y0 = a.y > b.y ? a.y : b.y;
    uint32_t ax1 = a.x + a.width, bx1 = b.x + b.width;
    uint32_t ay1 = a.y + a.height, by1 = b.y + b.height;
    uint32_t x1 = ax1 < bx1 ? ax1 : bx1;
    uint32_t y1 = ay1 < by1 ? ay1 : by1;
    if (x1 <= x0 || y1 <= y0) return false;
    *out = (AsterPixelRect){ x0, y0, x1 - x0, y1 - y0 };
    return true;
}

static bool rect_covers(AsterPixelRect outer, AsterPixelRect inner)
{
    return outer.x <= inner.x && outer.y <= inner.y &&
           outer.x + outer.width >= inner.x + inner.width &&
           outer.y + outer.height >= inner.y + inner.height;
}

static bool is_pure_translation(AsterTransform t)
{
    return fabs(t.a - 1.0f) < 1e-4f && fabs(t.d - 1.0f) < 1e-4f &&
           fabs(t.b) < 1e-5f && fabs(t.c) < 1e-5f;
}

static bool ancestor_chain_clean(const AsterView *v, const AsterDrawNode *node,
                                 double *out_tx, double *out_ty)
{
    double tx = 0.0, ty = 0.0;
    const AsterDrawNode *root = aster_graphics_root(v->graphics);
    for (const AsterDrawNode *p = node->parent; p; p = p->parent) {
        if (p->clip || p->clip_region || p->mask_source || p->opacity != 255) return false;
        if (p == root) {
            AsterTransform t = p->transform;
            if (fabs(t.a - (float)v->pixel_ratio) > 1e-4f || fabs(t.d - t.a) > 1e-4f ||
                fabs(t.b) > 1e-5f || fabs(t.c) > 1e-5f)
                return false;
            tx += t.e / v->pixel_ratio;
            ty += t.f / v->pixel_ratio;
        } else {
            if (!is_pure_translation(p->transform)) return false;
            tx += p->transform.e;
            ty += p->transform.f;
        }
    }
    *out_tx = tx;
    *out_ty = ty;
    return true;
}

static bool draw_has_leaves(const AsterDrawNode *group)
{
    if (!group) return false;
    for (const AsterDrawNode *n = group->first; n; ) {
        if (n->kind != ASTER_NODE_GROUP) return true;
        if (n->first) { n = n->first; continue; }
        while (n != group && !n->next) n = n->parent;
        if (n == group) break;
        n = n->next;
    }
    return false;
}

static bool is_in_list(const AsterDrawNode *node, AsterDrawNode *const *list, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) if (list[i] == node) return true;
    return false;
}

/* Verify that every non-empty leaf in g->root AFTER promoted[0] belongs to
 * one of promoted[0..count-1]. Guarantees exact CSS paint order with a single BaseLayer. */
static bool promoted_is_top_suffix(const AsterDrawNode *root,
                                   AsterDrawNode *const *promoted, unsigned count)
{
    bool seen_first = false;
    for (const AsterDrawNode *n = root->first; n; ) {
        if (is_in_list(n, promoted, count)) {
            seen_first = true;
            /* Skip entire promoted subtree. */
            while (n != root && !n->next) n = n->parent;
            if (n == root) break;
            n = n->next;
            continue;
        }
        if (seen_first && n->kind != ASTER_NODE_GROUP) {
            return false;
        }
        if (n->first) { n = n->first; continue; }
        while (n != root && !n->next) n = n->parent;
        if (n == root) break;
        n = n->next;
    }
    return seen_first;
}

/* Order promoted[] in strict scene-graph preorder under root. */
static void sort_promoted_preorder(const AsterDrawNode *root,
                                   AsterDrawNode **promoted, uint32_t *indices, unsigned count)
{
    if (count <= 1) return;
    AsterDrawNode *ordered_d[LAYER_COMP_MAX_PROMOTED];
    uint32_t ordered_i[LAYER_COMP_MAX_PROMOTED];
    unsigned out = 0;
    for (const AsterDrawNode *n = root->first; n && out < count; ) {
        bool hit = false;
        for (unsigned k = 0; k < count; ++k) {
            if (promoted[k] == n) {
                ordered_d[out] = promoted[k];
                ordered_i[out] = indices[k];
                ++out;
                hit = true;
                break;
            }
        }
        if (hit) {
            while (n != root && !n->next) n = n->parent;
            if (n == root) break;
            n = n->next;
            continue;
        }
        if (n->first) { n = n->first; continue; }
        while (n != root && !n->next) n = n->parent;
        if (n == root) break;
        n = n->next;
    }
    if (out == count) {
        memcpy(promoted, ordered_d, count * sizeof(*promoted));
        memcpy(indices, ordered_i, count * sizeof(*indices));
    }
}

static bool path_is_axis_rect(const AsterPath *p, AsterRect *out_rect)
{
    if (!p) return false;
    float x0, y0, x1, y1, x2, y2, x3, y3;
    if (p->count == 5 &&
        p->commands[0].op == ASTER_MOVE &&
        p->commands[1].op == ASTER_LINE &&
        p->commands[2].op == ASTER_LINE &&
        p->commands[3].op == ASTER_LINE &&
        p->commands[4].op == ASTER_CLOSE) {
        x0 = p->commands[0].p[0]; y0 = p->commands[0].p[1];
        x1 = p->commands[1].p[0]; y1 = p->commands[1].p[1];
        x2 = p->commands[2].p[0]; y2 = p->commands[2].p[1];
        x3 = p->commands[3].p[0]; y3 = p->commands[3].p[1];
    } else if (p->count == 10 &&
               p->commands[0].op == ASTER_MOVE &&
               p->commands[1].op == ASTER_LINE &&
               p->commands[2].op == ASTER_CUBIC &&
               p->commands[3].op == ASTER_LINE &&
               p->commands[4].op == ASTER_CUBIC &&
               p->commands[5].op == ASTER_LINE &&
               p->commands[6].op == ASTER_CUBIC &&
               p->commands[7].op == ASTER_LINE &&
               p->commands[8].op == ASTER_CUBIC &&
               p->commands[9].op == ASTER_CLOSE) {
        /* Degenerate 0-radius view_round_rect: each cubic collapses onto its preceding corner. */
        const unsigned idx[4] = { 1, 3, 5, 7 };
        for (unsigned k = 0; k < 4; ++k) {
            const AsterPathCommand *ln = &p->commands[idx[k]];
            const AsterPathCommand *cb = &p->commands[idx[k] + 1];
            if (fabsf(cb->p[0] - ln->p[0]) > 1e-4f || fabsf(cb->p[1] - ln->p[1]) > 1e-4f ||
                fabsf(cb->p[2] - ln->p[0]) > 1e-4f || fabsf(cb->p[3] - ln->p[1]) > 1e-4f ||
                fabsf(cb->p[4] - ln->p[0]) > 1e-4f || fabsf(cb->p[5] - ln->p[1]) > 1e-4f)
                return false;
        }
        x0 = p->commands[0].p[0]; y0 = p->commands[0].p[1];
        x1 = p->commands[1].p[0]; y1 = p->commands[1].p[1];
        x2 = p->commands[3].p[0]; y2 = p->commands[3].p[1];
        x3 = p->commands[5].p[0]; y3 = p->commands[5].p[1];
    } else {
        return false;
    }
    bool rect_h = (fabsf(y0 - y1) < 1e-4f && fabsf(x1 - x2) < 1e-4f &&
                   fabsf(y2 - y3) < 1e-4f && fabsf(x3 - x0) < 1e-4f);
    bool rect_v = (fabsf(x0 - x1) < 1e-4f && fabsf(y1 - y2) < 1e-4f &&
                   fabsf(x2 - x3) < 1e-4f && fabsf(y3 - y0) < 1e-4f);
    if (!rect_h && !rect_v) return false;
    float lx = fminf(fminf(x0, x1), fminf(x2, x3));
    float rx = fmaxf(fmaxf(x0, x1), fmaxf(x2, x3));
    float ty = fminf(fminf(y0, y1), fminf(y2, y3));
    float by = fmaxf(fmaxf(y0, y1), fmaxf(y2, y3));
    if (!(rx > lx && by > ty)) return false;
    *out_rect = (AsterRect){ (double)lx, (double)ty, (double)(rx - lx), (double)(by - ty) };
    return true;
}

static bool intersect_rect_f(AsterRect a, AsterRect b, AsterRect *out)
{
    double x0 = fmax(a.x, b.x), y0 = fmax(a.y, b.y);
    double x1 = fmin(a.x + a.width, b.x + b.width);
    double y1 = fmin(a.y + a.height, b.y + b.height);
    if (!(x1 > x0 && y1 > y0)) return false;
    *out = (AsterRect){ x0, y0, x1 - x0, y1 - y0 };
    return true;
}

/* Detect an axis-aligned solid-color rectangle fill (e.g. modal backdrop / solid mask). */
static bool is_pure_rect_fill(const AsterDrawNode *n, AsterRect *out_rect, AsterColor *out_color)
{
    if (!n || n->kind != ASTER_NODE_PATH || !n->path || n->clip_region || n->mask_source)
        return false;
    if (n->style.fill.kind != ASTER_BRUSH_SOLID || n->style.stroke.kind != ASTER_BRUSH_NONE)
        return false;
    if (!is_pure_translation(n->transform)) return false;
    AsterRect r;
    if (!path_is_axis_rect(n->path, &r)) return false;
    if (n->clip) {
        AsterRect cr;
        if (!path_is_axis_rect(n->clip, &cr) || !intersect_rect_f(r, cr, &r)) return false;
    }
    r.x += n->transform.e;
    r.y += n->transform.f;
    *out_rect = r;
    AsterColor c = n->style.fill.color;
    if (n->opacity < 255u) {
        c.a = (uint8_t)(((unsigned)c.a * n->opacity + 127u) / 255u);
    }
    *out_color = c;
    return true;
}

static bool find_leading_solid_backdrop(AsterDrawNode *z_draw, double acc_tx, double acc_ty,
                                        AsterDrawNode **out_fill, AsterRect *out_rect,
                                        AsterColor *out_color, bool *out_only_leaf)
{
    *out_fill = NULL;
    *out_only_leaf = false;
    if (!z_draw || !z_draw->first) return false;
    AsterDrawNode *cur = z_draw;
    double tx = acc_tx, ty = acc_ty;
    bool has_siblings_above = false;
    bool has_clip = false;
    AsterRect clip_rect = {0};
    for (unsigned depth = 0; depth < 16 && cur && cur->kind == ASTER_NODE_GROUP; ++depth) {
        if (cur != z_draw) {
            if (cur->clip_region || cur->mask_source || cur->opacity != 255 ||
                !is_pure_translation(cur->transform))
                return false;
            tx += cur->transform.e;
            ty += cur->transform.f;
            if (cur->clip) {
                AsterRect cr;
                if (!path_is_axis_rect(cur->clip, &cr)) return false;
                cr.x += tx;
                cr.y += ty;
                if (!has_clip) { clip_rect = cr; has_clip = true; }
                else if (!intersect_rect_f(clip_rect, cr, &clip_rect)) return false;
            }
        }
        if (!cur->first) return false;
        if (cur->first->next) has_siblings_above = true;
        cur = cur->first;
    }
    if (!cur || cur->kind == ASTER_NODE_GROUP) return false;
    AsterRect r;
    AsterColor col;
    if (!is_pure_rect_fill(cur, &r, &col)) return false;
    r.x += tx;
    r.y += ty;
    if (has_clip && !intersect_rect_f(r, clip_rect, &r)) return false;
    *out_fill = cur;
    *out_rect = r;
    *out_color = col;
    *out_only_leaf = !has_siblings_above;
    return true;
}

static bool find_direct_image_leaf(AsterDrawNode *z_draw, double acc_tx, double acc_ty,
                                   AsterImage **out_img, AsterRect *out_rect, uint8_t *out_op)
{
    AsterDrawNode *cur = z_draw;
    double tx = acc_tx, ty = acc_ty;
    unsigned op = z_draw->opacity;
    for (unsigned depth = 0; depth < 6 && cur && cur->kind == ASTER_NODE_GROUP; ++depth) {
        if (cur != z_draw) {
            if (cur->clip || cur->clip_region || cur->mask_source || !is_pure_translation(cur->transform))
                return false;
            tx += cur->transform.e;
            ty += cur->transform.f;
            op = (op * cur->opacity + 127u) / 255u;
        }
        if (!cur->first || cur->first->next) return false;
        cur = cur->first;
    }
    if (!cur || cur->kind != ASTER_NODE_IMAGE || !cur->image || cur->clip || cur->clip_region)
        return false;
    if (!is_pure_translation(cur->transform)) return false;
    op = (op * cur->opacity + 127u) / 255u;
    *out_img = cur->image;
    *out_rect = (AsterRect){
        tx + cur->transform.e, ty + cur->transform.f,
        (double)cur->image->width, (double)cur->image->height
    };
    *out_op = (uint8_t)op;
    return true;
}

/* Hash ViewNodes belonging to a subtree (or BaseLayer when exclude[] is set).
 * Stable across aster_graphics_clear_scene / view_tree_clear rebuilds. */
static uint64_t hash_view_node(uint64_t h, const AsterView *v, uint32_t j, double ref_x, double ref_y, bool *ok)
{
    const ViewNode *n = &v->nodes[j];
    if (!n->style) return h;
    if (n->control) { *ok = false; return 0; }
    if (n->node && dom_is(n->node, "canvas")) {
        extern uint64_t dom_canvas_any_revision(const AsterNode *);
        uint64_t crev = dom_canvas_any_revision(n->node);
        h = fnv_mix(h, &crev, sizeof(crev));
    }
    uintptr_t ptr = (uintptr_t)n->node;
    uint8_t kind = (uint8_t)n->kind, pseudo = (uint8_t)n->pseudo, lo = (uint8_t)n->laid_out;
    uint64_t sver = (n->node && !n->pseudo && !n->owned_style) ? css_document_visual_style_version(n->node) : 0;
    uint16_t vis_kw = n->style->values[CSS_VISIBILITY].keyword;
    h = fnv_mix(h, &ptr, sizeof(ptr));
    h = fnv_mix(h, &kind, sizeof(kind));
    h = fnv_mix(h, &pseudo, sizeof(pseudo));
    h = fnv_mix(h, &lo, sizeof(lo));
    h = fnv_mix(h, &sver, sizeof(sver));
    h = fnv_mix(h, &vis_kw, sizeof(vis_kw));
    double rx = n->x - ref_x, ry = n->y - ref_y;
    double bw = view_box_border_width(&n->box), bh = view_box_border_height(&n->box);
    h = fnv_mix(h, &rx, sizeof(rx));
    h = fnv_mix(h, &ry, sizeof(ry));
    h = fnv_mix(h, &bw, sizeof(bw));
    h = fnv_mix(h, &bh, sizeof(bh));
    if (n->transform) {
        uint8_t ht = 1;
        h = fnv_mix(h, &ht, 1);
        h = fnv_mix(h, n->transform, sizeof(*n->transform));
    }
    if (n->kind != VIEW_TEXT && n->node) {
        double op = n->style->values[CSS_OPACITY].data.number;
        uint32_t anim = (uint32_t)n->style->animation_active;
        h = fnv_mix(h, &op, sizeof(op));
        h = fnv_mix(h, &anim, sizeof(anim));
    }
    h = fnv_mix(h, &n->style->values[CSS_COLOR].data.color, sizeof(n->style->values[CSS_COLOR].data.color));
    h = fnv_mix(h, &n->style->values[CSS_BACKGROUND_COLOR].data.color, sizeof(n->style->values[CSS_BACKGROUND_COLOR].data.color));
    if (n->kind == VIEW_TEXT && n->node) {
        AsterStringView sv = aster_node_data(n->node);
        h = fnv_mix(h, &sv.length, sizeof(sv.length));
        if (sv.length) h = fnv_mix(h, sv.data, sv.length);
    }
    if (n->node && dom_is(n->node, "img")) {
        const AsterBitmap *bm = dom_image_bitmap(n->node);
        uintptr_t bptr = (uintptr_t)bm;
        h = fnv_mix(h, &bptr, sizeof(bptr));
    }
    if (n->node && view_svg(n)) {
        uint64_t arev = n->node->attribute_revision;
        h = fnv_mix(h, &arev, sizeof(arev));
    }
    return h;
}

static bool subtree_all_hidden(const AsterView *v, uint32_t root_idx)
{
    const ViewNode *rn = &v->nodes[root_idx];
    if (!rn->style || rn->style->values[CSS_VISIBILITY].keyword == 0) return false;
    if (rn->z_draw) return !draw_has_leaves(rn->z_draw);
    for (uint32_t j = root_idx + 1; j < rn->subtree_end; ++j) {
        const ViewNode *cn = &v->nodes[j];
        if (cn->style && cn->style->values[CSS_VISIBILITY].keyword == 0) return false;
    }
    return true;
}

static uint64_t compute_base_fingerprint(const AsterView *v, const uint32_t *excl_idx, unsigned excl_cnt)
{
    uint64_t h = UINT64_C(14695981039346656037);
    double pr = v->pixel_ratio;
    h = fnv_mix(h, &v->pixel_width, sizeof(v->pixel_width));
    h = fnv_mix(h, &v->pixel_height, sizeof(v->pixel_height));
    h = fnv_mix(h, &pr, sizeof(pr));
    bool ok = true;
    for (uint32_t i = 1; i < v->count; ) {
        bool skip = false;
        for (unsigned k = 0; k < excl_cnt; ++k) {
            if (i == excl_idx[k]) { skip = true; break; }
        }
        if (skip) {
            i = v->nodes[i].subtree_end;
            continue;
        }
        const ViewNode *n = &v->nodes[i];
        /* Skip opacity:0 or fully visibility:hidden subtrees (e.g. inactive/fading-out .pane.is-hidden). */
        if ((n->style && n->style->values[CSS_OPACITY].data.number <= 0 && !(n->style->animation_active & 1)) ||
            subtree_all_hidden(v, i)) {
            i = n->subtree_end;
            continue;
        }
        /* Skip offscreen deferred strip cards (they paint nothing). */
        if (n->deferred_card_layout) {
            i = n->subtree_end;
            continue;
        }
        h = hash_view_node(h, v, i, 0.0, 0.0, &ok);
        if (!ok) return 0;
        ++i;
    }
    return h ? h : 1u;
}

static uint64_t hash_draw_subtree_content(uint64_t h, const AsterDrawNode *root)
{
    if (!root) return h;
    uint32_t count = 0;
    for (const AsterDrawNode *d = root->first; d; ) {
        uint8_t kind = (uint8_t)d->kind;
        uint8_t op = d->opacity;
        uint8_t flags = (uint8_t)((d->clip != NULL ? 1u : 0u) |
                                  (d->clip_region != NULL ? 2u : 0u) |
                                  (d->mask_source ? 4u : 0u));
        h = fnv_mix(h, &kind, sizeof(kind));
        h = fnv_mix(h, &op, sizeof(op));
        h = fnv_mix(h, &flags, sizeof(flags));
        h = fnv_mix(h, &d->revision, sizeof(d->revision));
        h = fnv_mix(h, &d->transform, sizeof(d->transform));
        if (d->image) {
            uintptr_t ip = (uintptr_t)d->image;
            h = fnv_mix(h, &ip, sizeof(ip));
            h = fnv_mix(h, &d->image->revision, sizeof(d->image->revision));
        }
        if (d->path) h = fnv_mix(h, &d->path->revision, sizeof(d->path->revision));
        if (d->clip) h = fnv_mix(h, &d->clip->revision, sizeof(d->clip->revision));
        ++count;
        if (d->first) { d = d->first; continue; }
        while (d != root && !d->next) d = d->parent;
        if (d == root) break;
        d = d->next;
    }
    return fnv_mix(h, &count, sizeof(count));
}

static bool is_non_isolated_transform_transition(const ViewNode *n)
{
    if (!n || !n->style) return false;
    if (n->style->values[CSS_OPACITY].data.number < 1.0 || (n->style->animation_active & 1u))
        return false;
    if (n->style->animation_active & CSS_MOTION_TRANSFORM_MASK)
        return true;
    if (n->style->motion) {
        CssTransitionParameters timing = {0};
        if ((css_transition_match(n->style, CSS_TRANSFORM, &timing) && timing.duration > 0) ||
            (css_transition_match(n->style, CSS_TRANSLATE, &timing) && timing.duration > 0))
            return true;
    }
    return false;
}

static uint64_t compute_subtree_fingerprint(const AsterView *v, uint32_t root_idx, bool ignore_root_opacity)
{
    if (root_idx >= v->count) return 0;
    const ViewNode *rn = &v->nodes[root_idx];
    uint64_t h = UINT64_C(14695981039346656037);
    double pr = v->pixel_ratio;
    h = fnv_mix(h, &pr, sizeof(pr));
    bool ok = true;
    for (uint32_t j = root_idx; j < rn->subtree_end; ++j) {
        if (j == root_idx && ignore_root_opacity) {
            /* Plane opacity is applied during compositing, not baked into surface pixels.
             * Still include all non-opacity root visual state (box-shadow, visibility,
             * borders, sparse properties, and retained draw-subtree content) so in-place
             * shadow/color/clip updates invalidate cached surfaces immediately. */
            const ViewNode *n = &v->nodes[j];
            if (n->control) return 0;
            uintptr_t ptr = (uintptr_t)n->node;
            uint16_t vis_kw = n->style->values[CSS_VISIBILITY].keyword;
            double bw = view_box_border_width(&n->box), bh = view_box_border_height(&n->box);
            h = fnv_mix(h, &ptr, sizeof(ptr));
            h = fnv_mix(h, &vis_kw, sizeof(vis_kw));
            h = fnv_mix(h, &bw, sizeof(bw));
            h = fnv_mix(h, &bh, sizeof(bh));
            h = fnv_mix(h, n->box.border, sizeof(n->box.border));
            if (n->transform) {
                uint8_t ht = 1;
                h = fnv_mix(h, &ht, 1);
                h = fnv_mix(h, n->transform, sizeof(*n->transform));
            }
            h = fnv_mix(h, &n->style->values[CSS_COLOR].data.color, sizeof(n->style->values[CSS_COLOR].data.color));
            h = fnv_mix(h, &n->style->values[CSS_BACKGROUND_COLOR].data.color, sizeof(n->style->values[CSS_BACKGROUND_COLOR].data.color));
            const CssComputedValue *bs = &n->style->values[CSS_BOX_SHADOW];
            uint8_t bs_kind = (uint8_t)bs->kind;
            uint64_t bs_hash = (bs->kind == CSS_COMPUTED_SHADOW && bs->data.shadow) ? bs->data.shadow->hash : 0u;
            h = fnv_mix(h, &bs_kind, sizeof(bs_kind));
            h = fnv_mix(h, &bs_hash, sizeof(bs_hash));
            for (unsigned side = 0; side < 4; ++side) {
                uint16_t bsk = n->style->values[CSS_BORDER_TOP_STYLE + side].keyword;
                h = fnv_mix(h, &bsk, sizeof(bsk));
                h = fnv_mix(h, &n->style->values[CSS_BORDER_TOP_COLOR + side].data.color,
                            sizeof(n->style->values[CSS_BORDER_TOP_COLOR + side].data.color));
            }
            uintptr_t sparse_ptr = (uintptr_t)n->style->sparse;
            h = fnv_mix(h, &sparse_ptr, sizeof(sparse_ptr));
            h = hash_draw_subtree_content(h, n->z_draw);
            continue;
        }
        h = hash_view_node(h, v, j, rn->x, rn->y, &ok);
        if (!ok) return 0;
    }
    return h ? h : 1u;
}

/* ── CPU software compositing fallbacks (SWAR 2-lane exact premul ARGB8888) ─ */
static inline uint32_t div255(uint32_t x)
{
    x += 128u;
    return (x + (x >> 8)) >> 8;
}

/* Exact 2-lane (RB or AG) divide-by-255 multiply: zero inter-lane overflow for [0..255]. */
static inline uint32_t swar_mul255_pair(uint32_t pair, uint32_t factor)
{
    uint32_t t = pair * factor + 0x00800080u;
    return ((t + ((t >> 8) & 0x00FF00FFu)) >> 8) & 0x00FF00FFu;
}

static inline uint32_t swar_over_premul(uint32_t sp, uint32_t dp, uint32_t inv)
{
    uint32_t rb = (sp & 0x00FF00FFu) + swar_mul255_pair(dp & 0x00FF00FFu, inv);
    uint32_t ag = ((sp >> 8) & 0x00FF00FFu) + swar_mul255_pair((dp >> 8) & 0x00FF00FFu, inv);
    return (rb & 0x00FF00FFu) | ((ag & 0x00FF00FFu) << 8);
}

static inline uint32_t pack_premul(AsterColor c)
{
    uint32_t a = c.a;
    uint32_t r = div255((uint32_t)c.r * a);
    uint32_t g = div255((uint32_t)c.g * a);
    uint32_t b = div255((uint32_t)c.b * a);
    return (a << 24) | (r << 16) | (g << 8) | b;
}

static void cpu_fill_rect(AsterDrawTarget dst, AsterPixelRect rect, AsterColor color, bool replace_src)
{
    uint32_t sp = pack_premul(color);
    if (replace_src || color.a == 255u) {
        for (uint32_t y = rect.y; y < rect.y + rect.height; ++y) {
            uint32_t *row = dst.pixels + (size_t)y * dst.stride_pixels + rect.x;
            for (uint32_t x = 0; x < rect.width; ++x) row[x] = sp;
        }
        return;
    }
    if (color.a == 0u) return;
    uint32_t inv = 255u - color.a;
    uint32_t sp_rb = sp & 0x00FF00FFu;
    uint32_t sp_ag = (sp >> 8) & 0x00FF00FFu;
    for (uint32_t y = rect.y; y < rect.y + rect.height; ++y) {
        uint32_t *row = dst.pixels + (size_t)y * dst.stride_pixels + rect.x;
        for (uint32_t x = 0; x < rect.width; ++x) {
            uint32_t dp = row[x];
            uint32_t rb = sp_rb + swar_mul255_pair(dp & 0x00FF00FFu, inv);
            uint32_t ag = sp_ag + swar_mul255_pair((dp >> 8) & 0x00FF00FFu, inv);
            row[x] = (rb & 0x00FF00FFu) | ((ag & 0x00FF00FFu) << 8);
        }
    }
}

static void cpu_blit_rect(const uint32_t *src_pixels, uint32_t src_stride, AsterPixelRect src_rect,
                          AsterDrawTarget dst, AsterPixelRect dst_rect,
                          bool src_opaque, uint8_t global_alpha)
{
    if (global_alpha == 0u) return;
    if (src_opaque && global_alpha == 255u) {
        for (uint32_t row = 0; row < dst_rect.height; ++row) {
            const uint32_t *s = src_pixels + (size_t)(src_rect.y + row) * src_stride + src_rect.x;
            uint32_t *d = dst.pixels + (size_t)(dst_rect.y + row) * dst.stride_pixels + dst_rect.x;
            memcpy(d, s, (size_t)dst_rect.width * sizeof(uint32_t));
        }
        return;
    }
    if (global_alpha == 255u) {
        for (uint32_t row = 0; row < dst_rect.height; ++row) {
            const uint32_t *s = src_pixels + (size_t)(src_rect.y + row) * src_stride + src_rect.x;
            uint32_t *d = dst.pixels + (size_t)(dst_rect.y + row) * dst.stride_pixels + dst_rect.x;
            for (uint32_t x = 0; x < dst_rect.width; ++x) {
                uint32_t sp = s[x];
                uint32_t sa = sp >> 24;
                if (sa == 0u) continue;
                if (sa == 255u) { d[x] = sp; continue; }
                d[x] = swar_over_premul(sp, d[x], 255u - sa);
            }
        }
        return;
    }
    for (uint32_t row = 0; row < dst_rect.height; ++row) {
        const uint32_t *s = src_pixels + (size_t)(src_rect.y + row) * src_stride + src_rect.x;
        uint32_t *d = dst.pixels + (size_t)(dst_rect.y + row) * dst.stride_pixels + dst_rect.x;
        for (uint32_t x = 0; x < dst_rect.width; ++x) {
            uint32_t sp = s[x];
            if ((sp >> 24) == 0u) continue;
            uint32_t s_rb = swar_mul255_pair(sp & 0x00FF00FFu, global_alpha);
            uint32_t s_ag = swar_mul255_pair((sp >> 8) & 0x00FF00FFu, global_alpha);
            uint32_t sp_scaled = s_rb | (s_ag << 8);
            uint32_t sa = sp_scaled >> 24;
            if (sa == 255u) { d[x] = sp_scaled; continue; }
            d[x] = swar_over_premul(sp_scaled, d[x], 255u - sa);
        }
    }
}

typedef struct {
    AsterDrawTarget dst;
    AsterPixelRect rect;
    AsterColor color;
    bool replace_src;
} CpuFillJob;

static void cpu_fill_slice(void *user, uint32_t begin, uint32_t end, uint32_t worker_id)
{
    (void)worker_id;
    const CpuFillJob *j = (const CpuFillJob *)user;
    AsterPixelRect band = { j->rect.x, j->rect.y + begin, j->rect.width, end - begin };
    cpu_fill_rect(j->dst, band, j->color, j->replace_src);
}

static void cpu_fill_rect_parallel(Aster *owner, AsterDrawTarget dst, AsterPixelRect rect,
                                   AsterColor color, bool replace_src)
{
    if (rect.height >= 32u && (uint64_t)rect.width * (uint64_t)rect.height >= 8192u &&
        aster_parallel_workers(owner) > 1u) {
        CpuFillJob job = { dst, rect, color, replace_src };
        aster_parallel_for(owner, rect.height, 16u, cpu_fill_slice, &job);
        return;
    }
    cpu_fill_rect(dst, rect, color, replace_src);
}

typedef struct {
    const uint32_t *src_pixels;
    uint32_t src_stride;
    AsterPixelRect src_rect;
    AsterDrawTarget dst;
    AsterPixelRect dst_rect;
    bool src_opaque;
    uint8_t global_alpha;
} CpuBlitJob;

static void cpu_blit_slice(void *user, uint32_t begin, uint32_t end, uint32_t worker_id)
{
    (void)worker_id;
    const CpuBlitJob *j = (const CpuBlitJob *)user;
    AsterPixelRect sb = { j->src_rect.x, j->src_rect.y + begin, j->src_rect.width, end - begin };
    AsterPixelRect db = { j->dst_rect.x, j->dst_rect.y + begin, j->dst_rect.width, end - begin };
    cpu_blit_rect(j->src_pixels, j->src_stride, sb, j->dst, db, j->src_opaque, j->global_alpha);
}

static void cpu_blit_rect_parallel(Aster *owner, const uint32_t *src_pixels, uint32_t src_stride,
                                   AsterPixelRect src_rect, AsterDrawTarget dst, AsterPixelRect dst_rect,
                                   bool src_opaque, uint8_t global_alpha)
{
    if (dst_rect.height >= 32u && (uint64_t)dst_rect.width * (uint64_t)dst_rect.height >= 8192u &&
        aster_parallel_workers(owner) > 1u) {
        CpuBlitJob job = { src_pixels, src_stride, src_rect, dst, dst_rect, src_opaque, global_alpha };
        aster_parallel_for(owner, dst_rect.height, 16u, cpu_blit_slice, &job);
        return;
    }
    cpu_blit_rect(src_pixels, src_stride, src_rect, dst, dst_rect, src_opaque, global_alpha);
}

static bool has_hw_image_leaf(const AsterDrawNode *group)
{
    if (!group) return false;
    for (const AsterDrawNode *n = group->first; n; ) {
        if (n->kind == ASTER_NODE_IMAGE && n->image &&
            (n->image->hw_surface || (n->image->bitmap && !n->image->hw_import_failed)))
            return true;
        if (n->first) { n = n->first; continue; }
        while (n != group && !n->next) n = n->parent;
        if (n == group) break;
        n = n->next;
    }
    return false;
}

static ViewLayerSurface *alloc_or_reuse_surface(AsterView *v, AsterNode *owner,
                                                uint32_t w, uint32_t h,
                                                int32_t ox, int32_t oy)
{
    ViewCompositor *c = &v->compositor;
    ViewLayerCompState *st = c->layer_comp;
    ViewLayerSurface *existing = find_surface(st, owner);
    if (existing && existing->image && existing->width == w && existing->height == h &&
        existing->pixel_ratio == v->pixel_ratio) {
        existing->origin_x = ox;
        existing->origin_y = oy;
        existing->last_used_frame = st->frame_serial;
        touch_surface(st, existing);
        return existing;
    }
    if (existing) free_surface(c, existing);

    size_t required = (size_t)w * (size_t)h * 4u + sizeof(ViewLayerSurface) + sizeof(AsterImage);
    if (!enforce_budget(c, required, st->frame_serial)) return NULL;

    AsterImage *img = NULL;
    if (aster_image_create(v->graphics, w, h, &img) != ASTER_OK) return NULL;
    img->persistent = true;

    ViewLayerSurface *s = aster_allocate(c->owner, sizeof(*s));
    if (!s) {
        img->persistent = false;
        (void)aster_image_destroy(img);
        return NULL;
    }
    if (owner && aster_node_retain(owner) != ASTER_OK) {
        aster_free(c->owner, s);
        img->persistent = false;
        (void)aster_image_destroy(img);
        return NULL;
    }
    *s = (ViewLayerSurface){
        .owner = owner,
        .image = img,
        .width = w,
        .height = h,
        .origin_x = ox,
        .origin_y = oy,
        .pixel_ratio = v->pixel_ratio,
        .last_used_frame = st->frame_serial,
        .bytes = required,
    };
    st->surf_bytes += required;
    touch_surface(st, s);
    size_t used = c->tiles_bytes + c->group_bytes + c->layer_bytes + c->aster_bytes + st->surf_bytes + c->document->idle_image_bytes;
    if (c->stats.peak_bytes < used) c->stats.peak_bytes = used;
    return s;
}

static bool fast_snapshot_base_from_target(AsterView *v, ViewLayerSurface *base)
{
    AsterGraphics *g = v->graphics;
    if (!g->target.pixels || g->target.width != base->width || g->target.height != base->height)
        return false;
    AsterPixelRect full = { 0, 0, base->width, base->height };
    if (g->target_surface && base->image->hw_surface) {
        if (aster_acc2d_try_blit(g, g->target_surface, full,
                                 &base->image->hw_surface->surface, full,
                                 NULL, true, 255u, ASTER_IMAGE_NEAREST, 0)) {
            base->opaque = true;
            base->image->opaque = true;
            base->valid = true;
            return true;
        }
    }
    if (aster_graphics_sync_target_cpu(g) != ASTER_OK) return false;
    uint32_t dst_stride = base->image->hw_surface ? (base->image->hw_surface->surface.stride_bytes / 4u) : base->width;
    uint32_t *dst_px = base->image->hw_surface ? (uint32_t *)base->image->hw_surface->surface.vaddr : base->image->pixels;
    if (!dst_px) return false;
    for (uint32_t y = 0; y < base->height; ++y) {
        memcpy(dst_px + (size_t)y * dst_stride,
               g->target.pixels + (size_t)y * g->target.stride_pixels,
               (size_t)base->width * sizeof(uint32_t));
    }
    if (base->image->hw_surface)
        base->image->hw_surface->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
    base->opaque = true;
    base->image->opaque = true;
    base->valid = true;
    return true;
}

static AsterStatus rasterize_layer_surface(AsterView *v, ViewCompLayer *layer,
                                           AsterDrawNode *const *hide_nodes, unsigned hide_cnt)
{
    AsterGraphics *g = v->graphics;
    ViewCompositor *c = &v->compositor;
    ViewLayerCompState *st = c->layer_comp;
    ViewLayerSurface *s = layer->surface;
    AsterImage *img = s->image;

    uint8_t saved_hide_op[LAYER_COMP_MAX_PROMOTED];
    for (unsigned i = 0; i < hide_cnt; ++i) {
        saved_hide_op[i] = hide_nodes[i]->opacity;
        if (hide_nodes[i]->opacity != 0u) {
            hide_nodes[i]->opacity = 0;
            aster_draw_invalidate_bounds(hide_nodes[i]);
        }
    }
    uint8_t saved_bd_op = 255;
    if (layer->hidden_backdrop) {
        saved_bd_op = layer->hidden_backdrop->opacity;
        if (layer->hidden_backdrop->opacity != 0u) {
            layer->hidden_backdrop->opacity = 0;
            aster_draw_invalidate_bounds(layer->hidden_backdrop);
        }
    }

    AsterDrawTarget saved_target = g->target;
    Aster2DSurface *saved_surface = g->target_surface;
    AsterDrawNode *saved_root = g->root;
    AsterDrawNode *render_root = layer->is_base ? saved_root : layer->draw_root;
    AsterTransform saved_matrix = render_root->transform;
    uint8_t saved_opacity = render_root->opacity;
    bool saved_active = st->active_rendering;
    st->active_rendering = true;

    aster_graphics_reset_surface(g);

    if (!layer->is_base) {
        double ratio = v->pixel_ratio;
        double acc_tx = 0.0, acc_ty = 0.0;
        ancestor_chain_clean(v, render_root, &acc_tx, &acc_ty);
        g->root = render_root;
        render_root->transform = (AsterTransform){
            (float)ratio, 0.0f, 0.0f, (float)ratio,
            (float)((acc_tx + saved_matrix.e) * ratio - (double)s->origin_x),
            (float)((acc_ty + saved_matrix.f) * ratio - (double)s->origin_y)
        };
        render_root->opacity = 255u; /* Applied during layer compositing. */
        if (saved_opacity == 0u) aster_draw_invalidate_bounds(render_root);
    }

    uint32_t *staging = NULL;
    AsterStatus status = ASTER_OK;
    if (img->hw_surface) {
        bool coherent = g->domain &&
            ((g->domain->acc2d_caps.mem_caps & ASTER_2D_MEM_CACHE_COHERENT) != 0u ||
             (img->hw_surface->surface.flags & ASTER_2D_SURFACE_CACHE_COHERENT) != 0u);
        if (!layer->is_base && !coherent && img->hw_surface->surface.vaddr &&
            img->hw_surface->surface.stride_bytes == s->width * 4u &&
            !has_hw_image_leaf(render_root)) {
            staging = aster_allocate(v->owner, (size_t)s->width * (size_t)s->height * 4u);
        }
        if (staging) {
            g->target_surface = NULL;
            status = aster_graphics_target(g, (AsterDrawTarget){ staging, s->width, s->height, s->width });
        } else {
            status = aster_graphics_target_surface(g, &img->hw_surface->surface);
        }
    } else {
        g->target_surface = NULL;
        status = aster_graphics_target(g, (AsterDrawTarget){ img->pixels, s->width, s->height, s->width });
    }

    if (status == ASTER_OK) {
        AsterColor clear = layer->is_base ? (AsterColor){ 255, 255, 255, 255 } : (AsterColor){ 0, 0, 0, 0 };
        if (layer->is_base) {
            view_aster_cache_prepare(v, (AsterPixelRect){0});
        }
        view_paint_cache_prepare(v, (AsterPixelRect){0});
        status = aster_graphics_render(g, clear);
        view_paint_cache_restore(v);
        if (layer->is_base) {
            view_aster_cache_restore(v);
        }
    }

    if (status == ASTER_OK) {
        if (layer->is_base) {
            s->opaque = true;
            img->opaque = true;
        } else if (staging) {
            s->opaque = pixels_all_opaque(staging, s->width, s->height);
            img->opaque = s->opaque;
            memcpy(img->hw_surface->surface.vaddr, staging, (size_t)s->width * (size_t)s->height * 4u);
            img->hw_surface->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
        } else if (!img->hw_surface && img->pixels) {
            s->opaque = pixels_all_opaque(img->pixels, s->width, s->height);
            img->opaque = s->opaque;
        } else {
            s->opaque = false;
            img->opaque = false;
        }
    }
    if (staging) aster_free(v->owner, staging);

    aster_graphics_reset_surface(g);
    g->root = saved_root;
    g->target = saved_target;
    g->target_surface = saved_surface;
    g->target_changed = g->topology_changed = true;
    render_root->transform = saved_matrix;
    render_root->opacity = saved_opacity;
    if (!layer->is_base && saved_opacity == 0u) aster_draw_invalidate_bounds(render_root);
    st->active_rendering = saved_active;

    if (layer->hidden_backdrop) {
        layer->hidden_backdrop->opacity = saved_bd_op;
        if (saved_bd_op != 0u) aster_draw_invalidate_bounds(layer->hidden_backdrop);
    }
    for (unsigned i = 0; i < hide_cnt; ++i) {
        hide_nodes[i]->opacity = saved_hide_op[i];
        if (saved_hide_op[i] != 0u) aster_draw_invalidate_bounds(hide_nodes[i]);
    }

    if (status == ASTER_OK) {
        s->content_hash = layer->content_hash;
        s->raw_subtree_hash = layer->raw_subtree_hash;
        s->valid = true;
        ++c->stats.group_captures;
    }
    return status;
}

static AsterStatus composite_solid_layer(AsterGraphics *g, AsterPixelRect dst_rect,
                                         AsterColor color, bool replace_src)
{
    if (g->target_surface && g->domain && g->domain->acc2d_active) {
        if (aster_acc2d_try_fill(g, g->target_surface, dst_rect, NULL, color, replace_src))
            return ASTER_OK;
        AsterStatus st = aster_graphics_sync_target_cpu(g);
        if (st != ASTER_OK) return st;
        cpu_fill_rect_parallel(g->owner, g->target, dst_rect, color, replace_src);
        g->target_surface->domain = ASTER_2D_DOMAIN_CPU_DIRTY;
        return ASTER_OK;
    }
    cpu_fill_rect_parallel(g->owner, g->target, dst_rect, color, replace_src);
    return ASTER_OK;
}

static AsterStatus composite_image_layer(AsterGraphics *g, AsterImage *img,
                                         AsterPixelRect src_rect, AsterPixelRect dst_rect,
                                         bool opaque, uint8_t opacity)
{
    if (g->target_surface && img->hw_surface && g->domain && g->domain->acc2d_active) {
        if (aster_acc2d_try_blit(g, &img->hw_surface->surface, src_rect,
                                 g->target_surface, dst_rect, NULL,
                                 opaque, opacity, ASTER_IMAGE_NEAREST, 0))
            return ASTER_OK;
    }
    if (g->target_surface) {
        AsterStatus st = aster_graphics_sync_target_cpu(g);
        if (st != ASTER_OK) return st;
    }
    if (img->hw_surface && g->domain && g->domain->acc2d_active) {
        AsterStatus st = aster_acc2d_ensure_cpu(g, &img->hw_surface->surface, &src_rect);
        if (st != ASTER_OK) return st;
    }
    uint32_t src_stride = img->hw_surface ? (img->hw_surface->surface.stride_bytes / 4u) : img->width;
    const uint32_t *src_px = img->hw_surface ? (const uint32_t *)img->hw_surface->surface.vaddr : img->pixels;
    if (!src_px) return ASTER_INVALID;
    cpu_blit_rect_parallel(g->owner, src_px, src_stride, src_rect, g->target, dst_rect, opaque, opacity);
    if (g->target_surface) g->target_surface->domain = ASTER_2D_DOMAIN_CPU_DIRTY;
    return ASTER_OK;
}

static bool is_inside_strip_card(const AsterView *v, uint32_t idx)
{
    for (unsigned k = 0; k < v->strip_count; ++k) {
        uint32_t s = v->strip_nodes[k];
        if (s < v->count && idx > s && idx < v->nodes[s].subtree_end) return true;
    }
    return false;
}

static bool is_static_docked_chrome(const AsterView *v, const ViewNode *n, uint32_t tw, uint32_t th)
{
    if (!n || !n->style || !n->z_draw) return false;
    if (n->z_draw->opacity < 255u) return false;
    if (n->style->animation_active & (1u | CSS_MOTION_TRANSFORM_MASK)) return false;
    double ratio = v->pixel_ratio > 0 ? v->pixel_ratio : 1.0;
    double x = n->x * ratio, y = n->y * ratio;
    double w = view_box_border_width(&n->box) * ratio;
    double h = view_box_border_height(&n->box) * ratio;
    bool full_w = (x <= 1.0 && x + w >= (double)tw - 1.0);
    bool docked_tb = (y <= 1.0 || y + h >= (double)th - 1.0);
    if (full_w && docked_tb && h > 0.0 && h <= (double)th * 0.25) {
        /* Static opaque full-width header/footer chrome stays in BaseLayer so
         * normal scrolling and fast_base_snapshot include it with 0 overhead. */
        AsterColor bg = view_paint_color(n->style, CSS_BACKGROUND_COLOR);
        if (bg.a == 255u) return true;
    }
    return false;
}

/* ── Standard ScrollWindowLayer (Phase 3) ─────────────────────────────────── */

static bool view_node_is_ancestor_of(const AsterView *v, uint32_t anc, uint32_t desc)
{
    for (uint32_t p = desc; p != UINT32_MAX; p = v->nodes[p].parent) {
        if (p == anc) return true;
    }
    return false;
}

static bool rect_f_overlaps(AsterRect a, AsterRect b)
{
    return a.x < b.x + b.width && a.x + a.width > b.x &&
           a.y < b.y + b.height && a.y + a.height > b.y;
}

typedef struct {
    const AsterView *v;
    uint32_t s_idx;
    uint32_t s_end;
    AsterRect vp_css;
    bool s_self_opaque;
    bool seen_s;
    bool ok;
} ScrollOrderCheck;

static void check_scroll_paint_order_walk(ScrollOrderCheck *ctx, uint32_t group_idx, unsigned depth)
{
    if (!ctx->ok || depth > 256 || group_idx >= ctx->v->count) { ctx->ok = false; return; }
    const AsterView *v = ctx->v;
    const ViewNode *gnode = &v->nodes[group_idx];
    for (uint32_t pi = gnode->paint_begin; pi < gnode->paint_end && ctx->ok; ++pi) {
        const ViewPaintItem *it = &v->paint_items[pi];
        if (!it->visible) continue;
        if (it->kind == VIEW_PAINT_GROUP) {
            if (it->node >= ctx->s_idx && it->node < ctx->s_end) {
                ctx->seen_s = true;
                continue;
            }
            check_scroll_paint_order_walk(ctx, it->node, depth + 1);
            continue;
        }
        uint32_t ni = it->node;
        if (ni >= v->count) continue;
        if (ni >= ctx->s_idx && ni < ctx->s_end) {
            ctx->seen_s = true;
            continue;
        }
        /* Non-subtree item: check if it overlaps vp_css. */
        const ViewNode *item_node = &v->nodes[ni];
        AsterRect bounds = item_node->bounds;
        uint32_t ref_idx = ni;
        if (it->kind == VIEW_PAINT_TEXT && item_node->parent != UINT32_MAX) {
            ref_idx = item_node->parent;
            bounds = v->nodes[ref_idx].bounds;
        }
        if (bounds.width <= 0.0 || bounds.height <= 0.0) continue;
        AsterRect scr = view_client_rect(v, ref_idx, bounds);
        if (!rect_f_overlaps(scr, ctx->vp_css)) continue;

        if (ctx->seen_s) {
            /* Something outside s_idx paints AFTER s_idx over vp_css. */
            ctx->ok = false;
            return;
        }
        if (!ctx->s_self_opaque && !view_node_is_ancestor_of(v, ni, ctx->s_idx)) {
            /* Non-ancestor paints behind a transparent scroll container. */
            ctx->ok = false;
            return;
        }
    }
}

static const AsterUiTheme *scroll_bar_theme(const AsterView *v, uint32_t s_idx)
{
    uint32_t si = s_idx ? s_idx : v->nodes[0].first;
    const CssComputed *st = (si != UINT32_MAX && si < v->count) ? v->nodes[si].style : NULL;
    return aster_ui_theme_for_style(v, st);
}

static bool epoch_cache_can_use(const AsterView *v)
{
    if (!v || !v->document || !v->styles) return false;
    if (v->styles->motion_active || v->styles->motion_count) return false;
    if (v->canvas_draws || v->has_sticky || v->sticky_count) return false;
    if (v->strip_count || v->has_standalone_cards || v->has_deferred_card_layout) return false;
    if (v->media_states || v->range_draws || v->document_highlight) return false;
#if SVG_ENABLE
    if (v->svg_dirty) return false;
#endif
    return true;
}

static bool epoch_cache_matches(const LayerCompEpochCache *ec, const AsterView *v, uint32_t tw, uint32_t th)
{
    return ec->valid &&
        ec->doc_rev == v->document->revision &&
        ec->style_serial == v->styles->computed_serial &&
        ec->geom_rev == v->styles->geometry_revision &&
        ec->anim_serial == v->styles->animation_serial &&
        ec->tree_builds == v->tree_builds &&
        ec->boxes_laid_out == v->boxes_laid_out &&
        ec->local_paragraphs == v->local_paragraphs &&
        ec->context_reflows == v->context_reflows &&
        ec->image_change_gen == v->image_change_gen &&
        ec->view_count == v->count &&
        ec->tw == tw && ec->th == th &&
        ec->pixel_ratio == v->pixel_ratio;
}

static void epoch_cache_init(LayerCompEpochCache *ec, const AsterView *v, uint32_t tw, uint32_t th)
{
    memset(ec, 0, sizeof(*ec));
    ec->valid = true;
    ec->doc_rev = v->document->revision;
    ec->style_serial = v->styles->computed_serial;
    ec->geom_rev = v->styles->geometry_revision;
    ec->anim_serial = v->styles->animation_serial;
    ec->tree_builds = v->tree_builds;
    ec->boxes_laid_out = v->boxes_laid_out;
    ec->local_paragraphs = v->local_paragraphs;
    ec->context_reflows = v->context_reflows;
    ec->image_change_gen = v->image_change_gen;
    ec->view_count = v->count;
    ec->tw = tw;
    ec->th = th;
    ec->pixel_ratio = v->pixel_ratio;
}

static uint64_t mix_scroll_offsets(uint64_t h, const AsterView *v, uint32_t skip_idx,
                                   uint32_t range_lo, uint32_t range_hi, bool invert_range)
{
    if (!h) return 0;
    for (const ViewScroll *sc = v->scrolls; sc; sc = sc->next) {
        uint32_t idx = (sc->node == v->document->root) ? 0u
            : (sc->node && sc->node->view_slot && sc->node->view_slot <= v->count
               ? sc->node->view_slot - 1u : UINT32_MAX);
        if (idx == UINT32_MAX || idx == skip_idx) continue;
        bool in_range = (idx >= range_lo && idx < range_hi);
        if (invert_range ? in_range : !in_range) continue;
        double sx = 0.0, sy = 0.0;
        view_scroll_offset(v, idx, &sx, &sy);
        h = fnv_mix(h, &idx, sizeof(idx));
        h = fnv_mix(h, &sx, sizeof(sx));
        h = fnv_mix(h, &sy, sizeof(sy));
    }
    return h ? h : 1u;
}

static uint64_t compute_base_fingerprint_cached(const AsterView *v, ViewLayerCompState *st,
                                                uint32_t tw, uint32_t th,
                                                const uint32_t *excl_idx, unsigned excl_cnt)
{
    uint64_t raw = 0;
    if (excl_cnt == 0 && epoch_cache_can_use(v)) {
        if (!epoch_cache_matches(&st->epoch, v, tw, th)) {
            epoch_cache_init(&st->epoch, v, tw, th);
        }
        if (st->epoch.has_base_hash) {
            raw = st->epoch.base_hash;
        } else {
            raw = compute_base_fingerprint(v, NULL, 0);
            st->epoch.base_hash = raw;
            st->epoch.has_base_hash = true;
        }
    } else {
        raw = compute_base_fingerprint(v, excl_idx, excl_cnt);
    }
    return mix_scroll_offsets(raw, v, UINT32_MAX, 0, (uint32_t)v->count, false);
}

static uint64_t compute_scroll_outside_hash(const AsterView *v, uint32_t s_idx)
{
    uint64_t h = compute_base_fingerprint(v, &s_idx, 1);
    if (!h) return 0;
    const ViewNode *n = &v->nodes[s_idx];
    if (!n->style) return 0;
    uint64_t sver = (n->node && !n->pseudo && !n->owned_style) ? css_document_style_version(n->node) : 0;
    double bw = view_box_border_width(&n->box), bh = view_box_border_height(&n->box);
    h = fnv_mix(h, &sver, sizeof(sver));
    h = fnv_mix(h, &n->x, sizeof(n->x));
    h = fnv_mix(h, &n->y, sizeof(n->y));
    h = fnv_mix(h, &bw, sizeof(bw));
    h = fnv_mix(h, &bh, sizeof(bh));
    h = fnv_mix(h, n->box.border, sizeof(n->box.border));
    h = fnv_mix(h, n->box.padding, sizeof(n->box.padding));
    return h ? h : 1u;
}

static bool scroll_bar_draws_match(const AsterView *v, uint32_t s_idx)
{
    const AsterUiTheme *sb_theme = scroll_bar_theme(v, s_idx);
    for (unsigned axis = 0; axis < 2; ++axis) {
        ViewScrollbar bar;
        if (!view_scrollbar_geometry(v, s_idx, axis, &bar)) continue;
        if (bar.travel <= 0.0) return false;
        bool found_pair = false;
        for (const ViewScrollDraw *r = v->scroll_draws; r; r = r->next) {
            if (r->node == s_idx && r->kind == (uint8_t)(3u + axis) && r->draw) {
                if (sb_theme->scrollbar_track.a == 0u) {
                    found_pair = true;
                    break;
                }
                const AsterDrawNode *tr = r->draw->prev;
                if (tr && tr->kind == ASTER_NODE_PATH && tr->style.fill.kind == ASTER_BRUSH_SOLID &&
                    tr->style.fill.color.r == sb_theme->scrollbar_track.r &&
                    tr->style.fill.color.g == sb_theme->scrollbar_track.g &&
                    tr->style.fill.color.b == sb_theme->scrollbar_track.b &&
                    tr->style.fill.color.a == sb_theme->scrollbar_track.a) {
                    found_pair = true;
                    break;
                }
            }
        }
        if (!found_pair) return false;
    }
    return true;
}

static bool scroll_window_eligible(const AsterView *v, uint32_t s_idx,
                                   uint32_t tw, uint32_t th, bool subtree_verified,
                                   bool require_int_scroll,
                                   AsterPixelRect *out_vp, int32_t *out_sx, int32_t *out_sy,
                                   AsterColor *out_bg)
{
    if (!s_idx || s_idx >= v->count) return false;
    const ViewNode *n = &v->nodes[s_idx];
    if (!n->style || !n->node || !n->laid_out || n->control) return false;
    if (n->style->aster.layer == ASTER_LAYER_NONE) return false;
    if (n->style->aster.container != ASTER_CONTAINER_NONE) return false;
    if (is_inside_strip_card(v, s_idx)) return false;

    bool sx_ok = view_user_scrollable(v, s_idx, 0);
    bool sy_ok = view_user_scrollable(v, s_idx, 1);
    if (!sx_ok && !sy_ok) return false;

    /* Must have actual scrollable overflow. */
    AsterRect port = view_padding_rect(n);
    AsterRect area = {0};
    if (!view_scroll_area(v, s_idx, &area)) return false;
    if (area.width <= port.width + 0.5 && area.height <= port.height + 0.5) return false;

    /* Require clean rectangular clip (no border-radius) and no filters/masks/opacity/transform. */
    double radii[4][2];
    view_corner_radii(n, radii);
    for (unsigned k = 0; k < 4; ++k) {
        if (radii[k][0] > 0.0 || radii[k][1] > 0.0) return false;
    }
    if (n->transform || n->sticky_slot ||
        view_has_filter(n) || view_has_backdrop(n) || view_has_mask(n->style) ||
        n->style->values[CSS_OPACITY].data.number < 1.0 ||
        (n->style->animation_active & (1u | CSS_MOTION_TRANSFORM_MASK)))
        return false;

    /* Verify integer device-pixel scroll offset first (cheap reject). */
    double ratio = v->pixel_ratio > 0.0 ? v->pixel_ratio : 1.0;
    double sx = 0.0, sy = 0.0;
    view_scroll_offset(v, s_idx, &sx, &sy);
    double dsx = sx * ratio, dsy = sy * ratio;
    if (require_int_scroll && (fabs(dsx - round(dsx)) > 1e-3 || fabs(dsy - round(dsy)) > 1e-3))
        return false;

    AsterRect vp_css = view_client_rect(v, s_idx, port);

    /* Check ancestor chain for clean translation, rectangular overflow:hidden clips, and opaque bg. */
    bool self_opaque = false;
    bool found_opaque = false;
    AsterColor resolved_bg = { 255, 255, 255, 255 };
    for (uint32_t p = s_idx; p != UINT32_MAX; p = v->nodes[p].parent) {
        const ViewNode *pn = &v->nodes[p];
        if (!pn->style) continue;
        if (p != s_idx) {
            if (pn->transform || pn->sticky_slot ||
                view_has_filter(pn) || view_has_backdrop(pn) || view_has_mask(pn->style) ||
                pn->style->values[CSS_OPACITY].data.number < 1.0 ||
                (pn->style->animation_active & (1u | CSS_MOTION_TRANSFORM_MASK)))
                return false;
            if (p != 0) {
                bool cx = view_clips(v, p, 0), cy = view_clips(v, p, 1);
                if (cx || cy) {
                    if (view_user_scrollable(v, p, 0) || view_user_scrollable(v, p, 1) || pn->scroll)
                        return false;
                    double pr[4][2];
                    view_corner_radii(pn, pr);
                    for (unsigned k = 0; k < 4; ++k) {
                        if (pr[k][0] > 0.0 || pr[k][1] > 0.0) return false;
                    }
                    AsterRect ac = view_client_rect(v, p, view_padding_rect(pn));
                    if (cx) {
                        double x0 = fmax(vp_css.x, ac.x);
                        double x1 = fmin(vp_css.x + vp_css.width, ac.x + ac.width);
                        if (x1 <= x0) return false;
                        vp_css.x = x0;
                        vp_css.width = x1 - x0;
                    }
                    if (cy) {
                        double y0 = fmax(vp_css.y, ac.y);
                        double y1 = fmin(vp_css.y + vp_css.height, ac.y + ac.height);
                        if (y1 <= y0) return false;
                        vp_css.y = y0;
                        vp_css.height = y1 - y0;
                    }
                }
            }
        }
        if (!found_opaque) {
            if (view_background_images(pn->style)) return false;
            AsterColor bg = view_paint_color(pn->style, CSS_BACKGROUND_COLOR);
            if (bg.a == 255u) {
                resolved_bg = bg;
                found_opaque = true;
                if (p == s_idx) self_opaque = true;
            } else if (bg.a > 0u) {
                return false;
            }
        }
    }

    /* Reject sticky descendants tracking s_idx or out-of-flow descendants escaping s_idx. */
    for (const ViewScrollDraw *r = v->scroll_draws; r; r = r->next) {
        if (r->kind == 1 && view_sticky_tracks(v, r->node, s_idx)) return false;
    }
    if (!subtree_verified) {
        for (uint32_t j = s_idx + 1; j < n->subtree_end; ++j) {
            const ViewNode *cn = &v->nodes[j];
            if (!cn->style) continue;
            if (css_computed_keyword(cn->style, CSS_POSITION, "fixed")) return false;
            if (cn->sticky_slot) return false;
            uint32_t ep = view_effect_parent(v, j);
            if (ep != UINT32_MAX && (ep < s_idx || ep >= n->subtree_end)) return false;
        }
    }

    double px0 = vp_css.x * ratio, py0 = vp_css.y * ratio;
    double px1 = (vp_css.x + vp_css.width) * ratio, py1 = (vp_css.y + vp_css.height) * ratio;
    if (fabs(px0 - round(px0)) > 1e-3 || fabs(py0 - round(py0)) > 1e-3 ||
        fabs(px1 - round(px1)) > 1e-3 || fabs(py1 - round(py1)) > 1e-3)
        return false;
    int32_t ix0 = (int32_t)lround(px0), iy0 = (int32_t)lround(py0);
    int32_t ix1 = (int32_t)lround(px1), iy1 = (int32_t)lround(py1);
    if (ix0 < 0 || iy0 < 0 || ix1 > (int32_t)tw || iy1 > (int32_t)th) return false;
    if (ix1 - ix0 < 32 || iy1 - iy0 < 32) return false;

    if (!scroll_bar_draws_match(v, s_idx)) return false;

    /* Check paint order: nothing outside s_idx overlaps vp_css after s_idx (or behind if transparent). */
    ScrollOrderCheck ord = {
        .v = v,
        .s_idx = s_idx,
        .s_end = n->subtree_end,
        .vp_css = vp_css,
        .s_self_opaque = self_opaque,
        .seen_s = false,
        .ok = true,
    };
    check_scroll_paint_order_walk(&ord, 0, 0);
    if (!ord.ok || !ord.seen_s) return false;

    *out_vp = (AsterPixelRect){ (uint32_t)ix0, (uint32_t)iy0, (uint32_t)(ix1 - ix0), (uint32_t)(iy1 - iy0) };
    *out_sx = (int32_t)lround(dsx);
    *out_sy = (int32_t)lround(dsy);
    *out_bg = resolved_bg;
    return true;
}

/* Analyze root viewport (s_idx == 0) ScrollWindowLayer eligibility & docked static fixed bars. */
static bool root_scroll_window_analyze_static(const AsterView *v, uint32_t tw, uint32_t th,
                                              unsigned *out_fixed_cnt, uint32_t out_fixed_idx[4],
                                              uint32_t *out_top_excl, uint32_t *out_bot_excl,
                                              AsterColor *out_bg)
{
    *out_fixed_cnt = 0;
    *out_top_excl = 0;
    *out_bot_excl = th;
    *out_bg = (AsterColor){ 255, 255, 255, 255 };
    if (!v || !v->count || !v->nodes[0].node || v->nodes[0].first == UINT32_MAX) return false;
    if (v->has_sticky || v->sticky_count || v->media_states || v->range_draws || v->document_highlight)
        return false;
    if (!view_user_scrollable(v, 0, 0) && !view_user_scrollable(v, 0, 1)) return false;

    const ViewNode *html = &v->nodes[v->nodes[0].first];
    if (html->style && (html->style->aster.layer == ASTER_LAYER_NONE ||
                        html->style->aster.container != ASTER_CONTAINER_NONE))
        return false;

    AsterRect port = view_padding_rect(&v->nodes[0]);
    AsterRect area = {0};
    if (!view_scroll_area(v, 0, &area)) return false;
    if (area.width <= port.width + 0.5 && area.height <= port.height + 0.5) return false;

    if (v->paint_canvas != UINT32_MAX && v->paint_canvas < v->count && v->nodes[v->paint_canvas].style) {
        const CssComputed *cs = v->nodes[v->paint_canvas].style;
        if (view_background_images(cs) || view_paint_color_active(cs, CSS_BACKGROUND_COLOR)) return false;
        AsterColor cbg = view_paint_color(cs, CSS_BACKGROUND_COLOR);
        if (cbg.a == 255u) *out_bg = cbg;
        else if (cbg.a > 0u) return false;
    }

    double ratio = v->pixel_ratio > 0.0 ? v->pixel_ratio : 1.0;
    uint32_t top_excl = 0, bot_excl = th;
    unsigned fixed_cnt = 0;
    bool has_scroll_pos_z = false;
    double max_scroll_z = 0.0;
    double min_fixed_z = 1e30;
    bool all_fixed_have_z = true;

    for (uint32_t j = 1; j < v->count; ) {
        const ViewNode *cn = &v->nodes[j];
        if (!cn->style) { ++j; continue; }
        if (cn->style->values[CSS_OPACITY].data.number <= 0.0 && !(cn->style->animation_active & 1u)) {
            j = cn->subtree_end;
            continue;
        }
        if (cn->control || cn->sticky_slot) return false;
        if (cn->style->values[CSS_BACKGROUND_IMAGE].kind == CSS_COMPUTED_BACKGROUND &&
            view_background_images(cn->style)) {
            const CssBackgroundList *att = view_background_list(cn->style, CSS_BACKGROUND_ATTACHMENT);
            if (att) {
                for (size_t k = 0; k < att->count; ++k) {
                    if (att->items[k].keyword == CSS_BACKGROUND_FIXED) return false;
                }
            }
        }
        if (view_viewport_fixed(v, j)) {
            if (fixed_cnt >= 4u) return false;
            if (cn->transform || view_has_filter(cn) || view_has_backdrop(cn) ||
                view_has_mask(cn->style) || cn->style->values[CSS_OPACITY].data.number < 1.0 ||
                (cn->style->animation_active & (1u | CSS_MOTION_TRANSFORM_MASK)))
                return false;
            if (view_shadow_present(cn) || view_outline_width(cn) > 0.0) return false;
            double fr[4][2];
            view_corner_radii(cn, fr);
            for (unsigned k = 0; k < 4; ++k) {
                if (fr[k][0] > 0.0 || fr[k][1] > 0.0) return false;
            }
            if (view_background_images(cn->style) ||
                view_paint_color(cn->style, CSS_BACKGROUND_COLOR).a != 255u)
                return false;
            double bw = view_box_border_width(&cn->box), bh = view_box_border_height(&cn->box);
            double bx0 = cn->x * ratio, by0 = cn->y * ratio;
            double bx1 = (cn->x + bw) * ratio, by1 = (cn->y + bh) * ratio;
            if (bx0 > 0.5 || bx1 < (double)tw - 0.5) return false;
            bool clips_y = view_clips(v, j, 1);
            for (uint32_t d = j + 1; d < cn->subtree_end; ++d) {
                const ViewNode *dn = &v->nodes[d];
                if (!dn->style) continue;
                if (dn->control || dn->sticky_slot || dn->transform ||
                    view_has_filter(dn) || view_has_backdrop(dn))
                    return false;
                if (!clips_y && dn->has_bounds &&
                    (dn->bounds.y < cn->y - 0.5 || dn->bounds.y + dn->bounds.height > cn->y + bh + 0.5))
                    return false;
            }
            if (by0 <= 0.5 && by1 > 0.0 && by1 <= (double)th * 0.4) {
                uint32_t ex = (uint32_t)ceil(by1);
                if (ex > top_excl) top_excl = ex;
            } else if (by1 >= (double)th - 0.5 && by0 < (double)th && (double)th - by0 <= (double)th * 0.4) {
                uint32_t ex = (uint32_t)floor(by0);
                if (ex < bot_excl) bot_excl = ex;
            } else {
                return false;
            }
            if (cn->stack_context == j && cn->style->values[CSS_Z_INDEX].kind == CSS_COMPUTED_NUMBER) {
                double fz = cn->style->values[CSS_Z_INDEX].data.number;
                if (fz < min_fixed_z) min_fixed_z = fz;
            } else {
                all_fixed_have_z = false;
            }
            out_fixed_idx[fixed_cnt++] = j;
            j = cn->subtree_end;
            continue;
        }
        if (cn->stack_context == j && cn->style->values[CSS_Z_INDEX].kind == CSS_COMPUTED_NUMBER) {
            double sz = cn->style->values[CSS_Z_INDEX].data.number;
            if (!has_scroll_pos_z || sz > max_scroll_z) {
                max_scroll_z = sz;
                has_scroll_pos_z = true;
            }
        }
        ++j;
    }

    if (fixed_cnt > 0) {
        if (!all_fixed_have_z && has_scroll_pos_z && max_scroll_z >= 0.0) return false;
        if (all_fixed_have_z && (min_fixed_z < 0.0 || (has_scroll_pos_z && max_scroll_z >= min_fixed_z)))
            return false;
    }
    if (bot_excl <= top_excl || bot_excl - top_excl < 64u) return false;
    *out_fixed_cnt = fixed_cnt;
    *out_top_excl = top_excl;
    *out_bot_excl = bot_excl;
    return true;
}

static uint64_t compute_fixed_bars_hash(const AsterView *v, const uint32_t *fixed_idx, unsigned fixed_cnt)
{
    uint64_t h = UINT64_C(14695981039346656037);
    double pr = v->pixel_ratio;
    h = fnv_mix(h, &v->pixel_width, sizeof(v->pixel_width));
    h = fnv_mix(h, &v->pixel_height, sizeof(v->pixel_height));
    h = fnv_mix(h, &pr, sizeof(pr));
    for (unsigned k = 0; k < fixed_cnt; ++k) {
        uint64_t sh = compute_subtree_fingerprint(v, fixed_idx[k], false);
        if (!sh) return 0;
        const ViewNode *fn = &v->nodes[fixed_idx[k]];
        h = fnv_mix(h, &sh, sizeof(sh));
        h = fnv_mix(h, &fn->x, sizeof(fn->x));
        h = fnv_mix(h, &fn->y, sizeof(fn->y));
    }
    return h ? h : 1u;
}

static void record_scroll_outside_hashes(const AsterView *v, ViewLayerCompState *st,
                                         uint32_t tw, uint32_t th)
{
    st->scroll_outside_count = 0;
    if (!v->has_user_scrollable) return;
    /* Record root viewport fixed-bar outside hash if applicable. */
    if (v->nodes[0].node && (view_user_scrollable(v, 0, 0) || view_user_scrollable(v, 0, 1))) {
        unsigned fcnt = 0;
        uint32_t fidx[4] = {0};
        uint32_t top_excl = 0, bot_excl = th;
        AsterColor cbg = { 255, 255, 255, 255 };
        bool ok = false;
        if (epoch_cache_can_use(v) && epoch_cache_matches(&st->epoch, v, tw, th) &&
            st->epoch.has_sw && st->epoch.sw_idx == 0) {
            ok = st->epoch.sw_static_ok;
            fcnt = st->epoch.sw_fixed_cnt;
            memcpy(fidx, st->epoch.sw_fixed_idx, sizeof(fidx));
            top_excl = st->epoch.sw_top_excl;
            bot_excl = st->epoch.sw_bot_excl;
            cbg = st->epoch.sw_bg;
        } else {
            ok = root_scroll_window_analyze_static(v, tw, th, &fcnt, fidx, &top_excl, &bot_excl, &cbg);
            if (epoch_cache_can_use(v)) {
                if (!epoch_cache_matches(&st->epoch, v, tw, th)) epoch_cache_init(&st->epoch, v, tw, th);
                st->epoch.has_sw = true;
                st->epoch.sw_idx = 0;
                st->epoch.sw_static_ok = ok;
                st->epoch.sw_fixed_cnt = fcnt;
                memcpy(st->epoch.sw_fixed_idx, fidx, sizeof(fidx));
                st->epoch.sw_top_excl = top_excl;
                st->epoch.sw_bot_excl = bot_excl;
                st->epoch.sw_bg = cbg;
            }
        }
        if (ok && (top_excl > 0 || bot_excl < th)) {
            uint64_t fhash = compute_fixed_bars_hash(v, fidx, fcnt);
            if (fhash && st->scroll_outside_count < LAYER_COMP_MAX_SCROLL_TRACK) {
                st->scroll_outside_node[st->scroll_outside_count] = v->nodes[0].node;
                st->scroll_outside_hash[st->scroll_outside_count] = fhash;
                ++st->scroll_outside_count;
            }
        }
    }
    for (uint32_t i = 1; i < v->count && st->scroll_outside_count < LAYER_COMP_MAX_SCROLL_TRACK; ++i) {
        const ViewNode *n = &v->nodes[i];
        if (!n->style || !n->node) continue;
        if (!view_user_scrollable(v, i, 0) && !view_user_scrollable(v, i, 1)) continue;
        AsterPixelRect vp;
        int32_t sx, sy;
        AsterColor bg;
        if (!scroll_window_eligible(v, i, tw, th, false, false, &vp, &sx, &sy, &bg)) continue;
        uint64_t oh = compute_scroll_outside_hash(v, i);
        oh = mix_scroll_offsets(oh, v, i, i, n->subtree_end, true);
        if (!oh) continue;
        st->scroll_outside_node[st->scroll_outside_count] = n->node;
        st->scroll_outside_hash[st->scroll_outside_count] = oh;
        ++st->scroll_outside_count;
    }
}

static bool lookup_scroll_outside_hash(const ViewLayerCompState *st, const AsterNode *node, uint64_t hash)
{
    if (!hash) return false;
    for (unsigned k = 0; k < st->scroll_outside_count; ++k) {
        if (st->scroll_outside_node[k] == node && st->scroll_outside_hash[k] == hash)
            return true;
    }
    return false;
}

static bool shift_surface_pixels(AsterGraphics *g, AsterImage *img,
                                 uint32_t w, uint32_t h,
                                 int32_t shift_x, int32_t shift_y)
{
    if (!img || !w || !h) return false;
    if (shift_x == 0 && shift_y == 0) return true;
    int32_t ax = shift_x < 0 ? -shift_x : shift_x;
    int32_t ay = shift_y < 0 ? -shift_y : shift_y;
    if ((uint32_t)ax >= w || (uint32_t)ay >= h) return false;

    uint32_t *px = NULL;
    uint32_t stride = 0;
    if (img->hw_surface) {
        if (g->domain && g->domain->acc2d_active) {
            if (aster_acc2d_ensure_cpu(g, &img->hw_surface->surface, NULL) != ASTER_OK)
                return false;
        }
        px = (uint32_t *)img->hw_surface->surface.vaddr;
        stride = img->hw_surface->surface.stride_bytes / 4u;
    } else {
        px = img->pixels;
        stride = img->width;
    }
    if (!px || stride < w) return false;

    uint32_t copy_w = w - (uint32_t)ax;
    uint32_t copy_h = h - (uint32_t)ay;
    uint32_t src_x = shift_x < 0 ? (uint32_t)ax : 0u;
    uint32_t dst_x = shift_x > 0 ? (uint32_t)ax : 0u;
    uint32_t src_y0 = shift_y < 0 ? (uint32_t)ay : 0u;
    uint32_t dst_y0 = shift_y > 0 ? (uint32_t)ay : 0u;
    size_t row_bytes = (size_t)copy_w * sizeof(uint32_t);

    if (shift_y <= 0) {
        for (uint32_t r = 0; r < copy_h; ++r) {
            memmove(px + (size_t)(dst_y0 + r) * stride + dst_x,
                    px + (size_t)(src_y0 + r) * stride + src_x,
                    row_bytes);
        }
    } else {
        for (uint32_t r = copy_h; r-- > 0; ) {
            memmove(px + (size_t)(dst_y0 + r) * stride + dst_x,
                    px + (size_t)(src_y0 + r) * stride + src_x,
                    row_bytes);
        }
    }
    if (img->hw_surface) {
        img->hw_surface->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
    }
    return true;
}

static AsterStatus render_scroll_window_strips(AsterView *v, uint32_t s_idx,
                                               ViewLayerSurface *sw,
                                               AsterPixelRect vp_rect,
                                               const AsterPixelRect *strips, unsigned strip_cnt)
{
    AsterGraphics *g = v->graphics;
    ViewLayerCompState *st = v->compositor.layer_comp;
    AsterImage *img = sw->image;

    /* Temporarily hide scrollbar tracks & thumbs so sw holds pure scrollable content. */
    const AsterUiTheme *sb_theme = scroll_bar_theme(v, s_idx);
    AsterDrawNode *hidden[4];
    uint8_t hidden_op[4];
    unsigned hidden_cnt = 0;
    for (const ViewScrollDraw *r = v->scroll_draws; r && hidden_cnt < 4; r = r->next) {
        if (r->node == s_idx && r->kind >= 3 && r->draw) {
            hidden[hidden_cnt] = r->draw;
            hidden_op[hidden_cnt] = r->draw->opacity;
            r->draw->opacity = 0;
            aster_draw_invalidate_bounds(r->draw);
            ++hidden_cnt;
            if (sb_theme->scrollbar_track.a != 0u && r->draw->prev && hidden_cnt < 4) {
                hidden[hidden_cnt] = r->draw->prev;
                hidden_op[hidden_cnt] = r->draw->prev->opacity;
                r->draw->prev->opacity = 0;
                aster_draw_invalidate_bounds(r->draw->prev);
                ++hidden_cnt;
            }
        }
    }

    AsterDrawTarget saved_target = g->target;
    Aster2DSurface *saved_surface = g->target_surface;
    AsterDrawNode *root = g->root;
    AsterTransform saved_tr = root->transform;
    bool saved_active = st->active_rendering;
    st->active_rendering = true;

    aster_graphics_reset_surface(g);

    root->transform.e = saved_tr.e - (float)vp_rect.x;
    root->transform.f = saved_tr.f - (float)vp_rect.y;
    aster_draw_invalidate_bounds(root);

    AsterStatus status = ASTER_OK;
    if (img->hw_surface) {
        status = aster_graphics_target_surface(g, &img->hw_surface->surface);
    } else {
        g->target_surface = NULL;
        status = aster_graphics_target(g, (AsterDrawTarget){ img->pixels, sw->width, sw->height, sw->width });
    }

    for (unsigned k = 0; k < strip_cnt && status == ASTER_OK; ++k) {
        AsterPixelRect screen_strip = {
            vp_rect.x + strips[k].x, vp_rect.y + strips[k].y,
            strips[k].width, strips[k].height
        };
        view_paint_cache_prepare(v, screen_strip);
        status = aster_graphics_render_region(g, (AsterColor){ 255, 255, 255, 255 }, strips[k]);
        view_paint_cache_restore(v);
    }

    aster_graphics_reset_surface(g);
    root->transform = saved_tr;
    aster_draw_invalidate_bounds(root);
    g->target = saved_target;
    g->target_surface = saved_surface;
    g->target_changed = g->topology_changed = true;
    st->active_rendering = saved_active;

    for (unsigned k = 0; k < hidden_cnt; ++k) {
        hidden[k]->opacity = hidden_op[k];
        aster_draw_invalidate_bounds(hidden[k]);
    }
    return status;
}

static AsterStatus try_render_scroll_window(AsterView *v, ViewLayerCompState *st,
                                            AsterPixelRect req, uint32_t tw, uint32_t th,
                                            ViewLayerCompTelemetry *tel, bool *handled)
{
    *handled = false;
    if (!v->has_user_scrollable) return ASTER_OK;
    AsterGraphics *g = v->graphics;
    ViewCompositor *c = &v->compositor;

    /* Find the eligible scrollable container (nested first, then root viewport) matching `req`. */
    bool found = false;
    uint32_t best_idx = 0;
    AsterPixelRect best_vp = {0};
    int32_t best_sx = 0, best_sy = 0;
    uint64_t best_outside = 0;
    uint64_t best_sw_hash = 0;
    bool best_outside_ok = true;
    unsigned best_fixed_cnt = 0;
    uint32_t best_fixed_idx[4] = {0};
    bool can_epoch = epoch_cache_can_use(v);
    bool epoch_hit = can_epoch && epoch_cache_matches(&st->epoch, v, tw, th);

    /* Collect active nested scroller candidates in O(#scrolls + #surfaces) instead of O(v->count). */
    uint32_t cand_idx[16];
    unsigned cand_cnt = 0;
    for (const ViewScroll *sc = v->scrolls; sc && cand_cnt < 16u; sc = sc->next) {
        if (!sc->node || sc->node == v->document->root) continue;
        if (!sc->node->view_slot || sc->node->view_slot > v->count) continue;
        uint32_t idx = sc->node->view_slot - 1u;
        if (idx == 0) continue;
        bool dup = false;
        for (unsigned k = 0; k < cand_cnt; ++k) if (cand_idx[k] == idx) { dup = true; break; }
        if (!dup) cand_idx[cand_cnt++] = idx;
    }
    for (const ViewLayerSurface *sf = st->surf_first; sf && cand_cnt < 16u; sf = sf->next) {
        if (!sf->is_scroll_window || !sf->owner || sf->owner == v->nodes[0].node) continue;
        if (!sf->owner->view_slot || sf->owner->view_slot > v->count) continue;
        uint32_t idx = sf->owner->view_slot - 1u;
        if (idx == 0) continue;
        bool dup = false;
        for (unsigned k = 0; k < cand_cnt; ++k) if (cand_idx[k] == idx) { dup = true; break; }
        if (!dup) cand_idx[cand_cnt++] = idx;
    }
    if (!epoch_hit || !st->epoch.has_overlay_scan || st->epoch.has_force_scroll) {
        for (uint32_t i = 1; i < v->count && cand_cnt < 16u; ++i) {
            const ViewNode *n = &v->nodes[i];
            if (!n->style || !n->node || n->style->aster.layer != ASTER_LAYER_FORCE) continue;
            if (!view_user_scrollable(v, i, 0) && !view_user_scrollable(v, i, 1)) continue;
            bool dup = false;
            for (unsigned k = 0; k < cand_cnt; ++k) if (cand_idx[k] == i) { dup = true; break; }
            if (!dup) cand_idx[cand_cnt++] = i;
        }
    }

    for (unsigned ci = 0; ci < cand_cnt; ++ci) {
        uint32_t i = cand_idx[ci];
        const ViewNode *n = &v->nodes[i];
        if (!n->style || !n->node) continue;
        if (!view_user_scrollable(v, i, 0) && !view_user_scrollable(v, i, 1)) continue;
        if (n->style->aster.layer == ASTER_LAYER_NONE) {
            if (n->scroll != NULL) ++tel->policy_blocked_layers;
            continue;
        }
        ViewLayerSurface *existing = find_surface(st, n->node);
        bool existing_sw = existing && existing->is_scroll_window;
        if (!n->scroll && !existing_sw && n->style->aster.layer != ASTER_LAYER_FORCE)
            continue;

        bool cached_i = epoch_hit && st->epoch.has_sw && st->epoch.sw_idx == i && st->epoch.sw_static_ok;
        AsterPixelRect vp;
        int32_t sx, sy;
        AsterColor bg;
        if (!scroll_window_eligible(v, i, tw, th, cached_i, true, &vp, &sx, &sy, &bg)) continue;

        /* Ensure req does not ask to repaint mutated pixels outside vp. */
        bool inside_only = rect_covers(vp, req);
        uint64_t oh_raw = cached_i ? st->epoch.sw_outside_hash : compute_scroll_outside_hash(v, i);
        uint64_t oh = mix_scroll_offsets(oh_raw, v, i, i, n->subtree_end, true);
        bool outside_ok = inside_only ||
            (st->last_frame_single_base &&
             st->last_target_w == tw && st->last_target_h == th &&
             st->last_pixel_ratio == v->pixel_ratio &&
             v->retained_target.pixels == g->target.pixels &&
             lookup_scroll_outside_hash(st, n->node, oh));
        if (!outside_ok) continue;

        AsterPixelRect hit;
        if (!intersect_px(vp, req, &hit)) continue;

        uint64_t sw_raw = cached_i ? st->epoch.sw_content_hash : compute_subtree_fingerprint(v, i, false);
        if (!sw_raw) continue;
        if (can_epoch && !cached_i) {
            if (!epoch_hit) { epoch_cache_init(&st->epoch, v, tw, th); epoch_hit = true; }
            st->epoch.has_sw = true;
            st->epoch.sw_idx = i;
            st->epoch.sw_static_ok = true;
            st->epoch.sw_content_hash = sw_raw;
            st->epoch.sw_outside_hash = oh_raw;
            st->epoch.sw_bg = bg;
        }
        uint64_t sw_hash = mix_scroll_offsets(sw_raw, v, i, i, n->subtree_end, false);
        sw_hash = fnv_mix(sw_hash, &bg, sizeof(bg));
        if (!sw_hash) sw_hash = 1u;

        found = true;
        best_idx = i;
        best_vp = vp;
        best_sx = sx;
        best_sy = sy;
        best_outside = oh;
        best_sw_hash = sw_hash;
        best_outside_ok = true;
        break;
    }

    /* Check root viewport ScrollWindowLayer (s_idx == 0) with docked static fixed bar exclusion. */
    if (!found && v->nodes[0].node &&
        (view_user_scrollable(v, 0, 0) || view_user_scrollable(v, 0, 1))) {
        ViewLayerSurface *existing = find_surface(st, v->nodes[0].node);
        bool existing_sw = existing && existing->is_scroll_window;
        if (v->nodes[0].scroll || existing_sw) {
            double ratio = v->pixel_ratio > 0.0 ? v->pixel_ratio : 1.0;
            double sx = 0.0, sy = 0.0;
            view_scroll_offset(v, 0, &sx, &sy);
            double dsx = sx * ratio, dsy = sy * ratio;
            if (fabs(dsx - round(dsx)) <= 1e-3 && fabs(dsy - round(dsy)) <= 1e-3 &&
                scroll_bar_draws_match(v, 0)) {
                bool cached_root = epoch_hit && st->epoch.has_sw && st->epoch.sw_idx == 0;
                bool static_ok = false;
                unsigned fcnt = 0;
                uint32_t fidx[4] = {0};
                uint32_t top_excl = 0, bot_excl = th;
                AsterColor cbg = { 255, 255, 255, 255 };
                if (cached_root) {
                    static_ok = st->epoch.sw_static_ok;
                    fcnt = st->epoch.sw_fixed_cnt;
                    memcpy(fidx, st->epoch.sw_fixed_idx, sizeof(fidx));
                    top_excl = st->epoch.sw_top_excl;
                    bot_excl = st->epoch.sw_bot_excl;
                    cbg = st->epoch.sw_bg;
                } else {
                    static_ok = root_scroll_window_analyze_static(v, tw, th, &fcnt, fidx,
                                                                  &top_excl, &bot_excl, &cbg);
                    if (can_epoch) {
                        if (!epoch_hit) { epoch_cache_init(&st->epoch, v, tw, th); epoch_hit = true; }
                        st->epoch.has_sw = true;
                        st->epoch.sw_idx = 0;
                        st->epoch.sw_static_ok = static_ok;
                        st->epoch.sw_fixed_cnt = fcnt;
                        memcpy(st->epoch.sw_fixed_idx, fidx, sizeof(fidx));
                        st->epoch.sw_top_excl = top_excl;
                        st->epoch.sw_bot_excl = bot_excl;
                        st->epoch.sw_bg = cbg;
                        st->epoch.sw_content_hash = 0;
                        st->epoch.sw_outside_hash = 0;
                    }
                }
                if (static_ok && bot_excl > top_excl) {
                    AsterPixelRect vp = { 0, top_excl, tw, bot_excl - top_excl };
                    AsterPixelRect hit;
                    if (intersect_px(vp, req, &hit)) {
                        uint64_t sw_raw = (cached_root && st->epoch.sw_content_hash)
                            ? st->epoch.sw_content_hash
                            : compute_base_fingerprint(v, fidx, fcnt);
                        uint64_t oh = 0;
                        if (fcnt > 0) {
                            oh = (cached_root && st->epoch.sw_outside_hash)
                                ? st->epoch.sw_outside_hash
                                : compute_fixed_bars_hash(v, fidx, fcnt);
                        }
                        if (sw_raw && (fcnt == 0 || oh)) {
                            if (can_epoch && st->epoch.has_sw && st->epoch.sw_idx == 0) {
                                st->epoch.sw_content_hash = sw_raw;
                                st->epoch.sw_outside_hash = oh;
                            }
                            uint64_t sw_hash = mix_scroll_offsets(sw_raw, v, 0, 1, (uint32_t)v->count, false);
                            sw_hash = fnv_mix(sw_hash, &cbg, sizeof(cbg));
                            if (!sw_hash) sw_hash = 1u;
                            bool inside_only = rect_covers(vp, req);
                            bool outside_ok = inside_only ||
                                (st->last_frame_single_base &&
                                 st->last_target_w == tw && st->last_target_h == th &&
                                 st->last_pixel_ratio == v->pixel_ratio &&
                                 v->retained_target.pixels == g->target.pixels &&
                                 lookup_scroll_outside_hash(st, v->nodes[0].node, oh));
                            found = true;
                            best_idx = 0;
                            best_vp = vp;
                            best_sx = (int32_t)lround(dsx);
                            best_sy = (int32_t)lround(dsy);
                            best_outside = oh;
                            best_sw_hash = sw_hash;
                            best_outside_ok = outside_ok;
                            best_fixed_cnt = fcnt;
                            memcpy(best_fixed_idx, fidx, sizeof(fidx));
                        }
                    }
                }
            }
        }
    }
    if (!found) return ASTER_OK;
    (void)best_fixed_cnt;
    (void)best_fixed_idx;

    const ViewNode *sn = &v->nodes[best_idx];
    uint64_t sw_hash = best_sw_hash;
    if (!sw_hash) return ASTER_OK;

    bool lprof_rec = ASTER_PROF_CUR(v->owner) != NULL;
    uint64_t t0 = (lcomp_prof_enabled() || lprof_rec) ? aster_now_ns(v->owner) : 0;

    bool prev_locked = c->locked;
    c->locked = true;
    ViewLayerSurface *sw = alloc_or_reuse_surface(v, sn->node, best_vp.width, best_vp.height,
                                                  (int32_t)best_vp.x, (int32_t)best_vp.y);
    if (!sw) { c->locked = prev_locked; return ASTER_OK; } /* Over memory budget: seamless fallback. */
    if (!sw->is_scroll_window) {
        sw->valid = false;
        sw->is_scroll_window = true;
    }

    AsterStatus status = ASTER_OK;
    bool did_hit = false, did_strip = false, did_full = false;
    int32_t dx = best_sx - sw->scroll_px_x;
    int32_t dy = best_sy - sw->scroll_px_y;

    if (sw->valid && sw->content_hash == sw_hash) {
        if (dx == 0 && dy == 0) {
            did_hit = true;
            ++tel->scroll_window_hits;
            ++tel->surface_hits;
            ++c->stats.group_reuses;
        } else if (abs(dx) < (int32_t)best_vp.width && abs(dy) < (int32_t)best_vp.height &&
                   shift_surface_pixels(g, sw->image, best_vp.width, best_vp.height, -dx, -dy)) {
            AsterPixelRect strips[2];
            unsigned strip_cnt = 0;
            if (dy != 0) {
                uint32_t sh = (uint32_t)(dy > 0 ? dy : -dy);
                uint32_t sy0 = dy > 0 ? (best_vp.height - sh) : 0u;
                strips[strip_cnt++] = (AsterPixelRect){ 0, sy0, best_vp.width, sh };
            }
            if (dx != 0) {
                uint32_t aw = (uint32_t)(dx > 0 ? dx : -dx);
                uint32_t sx0 = dx > 0 ? (best_vp.width - aw) : 0u;
                uint32_t ay = (uint32_t)(dy > 0 ? dy : -dy);
                uint32_t y_rem = dy < 0 ? ay : 0u;
                uint32_t h_rem = best_vp.height - ay;
                if (h_rem > 0) {
                    strips[strip_cnt++] = (AsterPixelRect){ sx0, y_rem, aw, h_rem };
                }
            }
            status = render_scroll_window_strips(v, best_idx, sw, best_vp, strips, strip_cnt);
            if (status == ASTER_OK) {
                sw->scroll_px_x = best_sx;
                sw->scroll_px_y = best_sy;
                sw->opaque = true;
                sw->image->opaque = true;
                did_strip = true;
                ++tel->scroll_window_strips;
                ++c->stats.group_reuses;
            }
        } else {
            AsterPixelRect full_sw = { 0, 0, best_vp.width, best_vp.height };
            status = render_scroll_window_strips(v, best_idx, sw, best_vp, &full_sw, 1);
            if (status == ASTER_OK) {
                sw->scroll_px_x = best_sx;
                sw->scroll_px_y = best_sy;
                sw->content_hash = sw_hash;
                sw->opaque = true;
                sw->image->opaque = true;
                sw->valid = true;
                did_full = true;
                ++tel->surface_renders;
                ++c->stats.group_captures;
            }
        }
    } else {
        AsterPixelRect full_sw = { 0, 0, best_vp.width, best_vp.height };
        status = render_scroll_window_strips(v, best_idx, sw, best_vp, &full_sw, 1);
        if (status == ASTER_OK) {
            sw->scroll_px_x = best_sx;
            sw->scroll_px_y = best_sy;
            sw->content_hash = sw_hash;
            sw->opaque = true;
            sw->image->opaque = true;
            sw->valid = true;
            did_full = true;
            ++tel->surface_renders;
            ++c->stats.group_captures;
        }
    }
    if (status != ASTER_OK) {
        sw->valid = false;
        c->locked = prev_locked;
        return status;
    }

    /* Blit updated viewport window onto g->target (hardware RGA blit on acc2d). */
    AsterPixelRect blit_dst = best_vp;
    if (rect_covers(best_vp, req)) blit_dst = req;
    AsterPixelRect blit_src = {
        blit_dst.x - best_vp.x, blit_dst.y - best_vp.y,
        blit_dst.width, blit_dst.height
    };
    status = composite_image_layer(g, sw->image, blit_src, blit_dst, true, 255u);
    if (status == ASTER_OK && g->domain && g->domain->acc2d_active) {
        status = aster_acc2d_finish_batch(g->domain);
    }
    c->locked = prev_locked;

    /* For root viewport with docked fixed top/bottom chrome, render outside chrome bands if mutated or target not retained. */
    if (status == ASTER_OK && best_idx == 0 && !best_outside_ok) {
        if (best_vp.y > 0) {
            AsterPixelRect top_band = { 0, 0, tw, best_vp.y };
            if (intersect_px(top_band, req, &top_band)) {
                view_paint_cache_prepare(v, top_band);
                status = aster_graphics_render_region(g, (AsterColor){ 255, 255, 255, 255 }, top_band);
                view_paint_cache_restore(v);
            }
        }
        uint32_t vp_bot = best_vp.y + best_vp.height;
        if (status == ASTER_OK && vp_bot < th) {
            AsterPixelRect bot_band = { 0, vp_bot, tw, th - vp_bot };
            if (intersect_px(bot_band, req, &bot_band)) {
                view_paint_cache_prepare(v, bot_band);
                status = aster_graphics_render_region(g, (AsterColor){ 255, 255, 255, 255 }, bot_band);
                view_paint_cache_restore(v);
            }
        }
    }

    /* Render live translucent scrollbars directly over the thin track strips on g->target. */
    double ratio = v->pixel_ratio > 0.0 ? v->pixel_ratio : 1.0;
    AsterPixelRect sb_clip = (best_idx == 0) ? req : blit_dst;
    for (unsigned axis = 0; axis < 2 && status == ASTER_OK; ++axis) {
        ViewScrollbar bar;
        if (!view_scrollbar_geometry(v, best_idx, axis, &bar)) continue;
        AsterRect tr_css = view_client_rect(v, best_idx, bar.track);
        int32_t sx0 = (int32_t)floor(tr_css.x * ratio) - 1;
        int32_t sy0 = (int32_t)floor(tr_css.y * ratio) - 1;
        int32_t sx1 = (int32_t)ceil((tr_css.x + tr_css.width) * ratio) + 1;
        int32_t sy1 = (int32_t)ceil((tr_css.y + tr_css.height) * ratio) + 1;
        if (sx0 < 0) sx0 = 0;
        if (sy0 < 0) sy0 = 0;
        if (sx1 > (int32_t)tw) sx1 = (int32_t)tw;
        if (sy1 > (int32_t)th) sy1 = (int32_t)th;
        if (sx1 <= sx0 || sy1 <= sy0) continue;
        AsterPixelRect sb_rect = { (uint32_t)sx0, (uint32_t)sy0, (uint32_t)(sx1 - sx0), (uint32_t)(sy1 - sy0) };
        if (!intersect_px(sb_rect, sb_clip, &sb_rect)) continue;
        view_paint_cache_prepare(v, sb_rect);
        status = aster_graphics_render_region(g, (AsterColor){ 255, 255, 255, 255 }, sb_rect);
        view_paint_cache_restore(v);
    }

    if (status == ASTER_OK) {
        tel->layer_count = 1;
        tel->scroll_window_layers = 1;
        if (sn->style && sn->style->aster.layer == ASTER_LAYER_FORCE) ++tel->policy_forced_layers;
        tel->live_bytes = st->surf_bytes;
        st->telemetry = *tel;
        st->last_frame_single_base = true;
        st->last_target_w = tw;
        st->last_target_h = th;
        st->last_pixel_ratio = v->pixel_ratio;
        /* Keep outside hash fresh for consecutive scroll frames. */
        if (best_outside) {
            bool updated = false;
            for (unsigned k = 0; k < st->scroll_outside_count; ++k) {
                if (st->scroll_outside_node[k] == sn->node) {
                    st->scroll_outside_hash[k] = best_outside;
                    updated = true;
                    break;
                }
            }
            if (!updated && st->scroll_outside_count < LAYER_COMP_MAX_SCROLL_TRACK) {
                st->scroll_outside_node[st->scroll_outside_count] = sn->node;
                st->scroll_outside_hash[st->scroll_outside_count] = best_outside;
                ++st->scroll_outside_count;
            }
        }
        if (lcomp_prof_enabled() || lprof_rec) {
            uint64_t dt = aster_now_ns(v->owner) - t0;
            if (lcomp_prof_enabled()) {
                const char *mode = did_hit ? "hit" : (did_strip ? "strip" : (did_full ? "full" : "none"));
                fprintf(stderr, "  [PROF:scroll_win] mode=%s vp=%ux%u d=(%d,%d) dt=%.2fms live=%.2fMB\n",
                        mode, (unsigned)best_vp.width, (unsigned)best_vp.height, (int)dx, (int)dy,
                        dt / 1e6, st->surf_bytes / (1024.0 * 1024.0));
            }
#if ASTER_INSPECTOR_ENABLE
            if (lprof_rec) lcomp_record_prof(v->owner, tel, dt, false);
#endif
        }
#if ASTER_INSPECTOR_ENABLE
        st->last_layer_count = 1;
        st->last_layers[0] = (ViewLayerSnap){
            .kind = VIEW_LAYER_SCROLL_WINDOW,
            .owner = sn->node,
            .screen_rect = best_vp,
            .origin_x = (int32_t)best_vp.x,
            .origin_y = (int32_t)best_vp.y,
            .surf_w = best_vp.width,
            .surf_h = best_vp.height,
            .bytes = st->surf_bytes,
            .opacity = 255u,
            .policy = sn->style ? sn->style->aster.layer : 0,
            .opaque = true,
            .skip_occluded = false,
            .is_base = false,
            .surface_hit = did_hit,
            .hw_backed = false,
            .content_hash = best_outside
        };
#endif
        *handled = true;
    }
    return status;
}

AsterStatus view_layer_comp_render(AsterView *v, AsterPixelRect region, bool *handled)
{
    *handled = false;
    if (!v || !v->graphics || !v->count) return ASTER_OK;
    ViewCompositor *c = &v->compositor;
    if (v->filters || v->backdrop_painted || v->ui || v->overscan_ready || v->transparent_background) return ASTER_OK;
    if (c->configured_limit == 0) return ASTER_OK;
    ViewLayerCompState *st = ensure_state(c);
    if (!st || st->active_rendering) return ASTER_OK;

    AsterGraphics *g = v->graphics;
    if (g->backend == ASTER_GPU && !g->target.pixels && !g->target_surface) return ASTER_OK;
    AsterDrawNode *root = aster_graphics_root(g);
    if (!root || !root->first) return ASTER_OK;

    uint32_t tw = g->target.width, th = g->target.height;
    if (!tw || !th) return ASTER_OK;
    AsterPixelRect req = region.width ? region : (AsterPixelRect){ 0, 0, tw, th };
    AsterPixelRect full_target = { 0, 0, tw, th };
    if (!intersect_px(req, full_target, &req)) return ASTER_OK;

    ++st->frame_serial;
    ViewLayerCompTelemetry tel = {0};

    /* 1) Collect direct compositing overlay candidates in standard CSS order. */
    AsterDrawNode *promoted_draw[LAYER_COMP_MAX_PROMOTED];
    uint32_t promoted_idx[LAYER_COMP_MAX_PROMOTED];
    unsigned promoted_cnt = 0;
    AsterDrawNode *chrome_draw[4];
    uint32_t chrome_idx[4];
    unsigned chrome_cnt = 0;
    uint64_t req_area = (uint64_t)req.width * (uint64_t)req.height;
    uint64_t screen_area_all = (uint64_t)tw * (uint64_t)th;

    bool can_ec_ov = epoch_cache_can_use(v);
    bool ec_ov_hit = can_ec_ov && epoch_cache_matches(&st->epoch, v, tw, th) && st->epoch.has_overlay_scan;
    if (!ec_ov_hit || st->epoch.has_any_overlay_candidate) {
        bool seen_any_ov = false;
        bool seen_force_scroll = false;
        for (uint32_t i = 1; i < v->count && promoted_cnt < LAYER_COMP_MAX_PROMOTED; ) {
            const ViewNode *n = &v->nodes[i];
            if (!n->style) { ++i; continue; }
            if (n->style->values[CSS_OPACITY].data.number <= 0 && !(n->style->animation_active & 1)) {
                i = n->subtree_end;
                continue;
            }
            uint8_t lpol = n->style->aster.layer;
            bool is_oof = n->style->values[CSS_POSITION].keyword >= CSS_POSITION_ABSOLUTE &&
                          n->style->values[CSS_POSITION].keyword <= CSS_POSITION_FIXED;
            bool has_z = n->stack_context == i && !css_computed_keyword(n->style, CSS_Z_INDEX, "auto");
            bool anim_layer = (n->style->animation_active & 1u) != 0;
            bool docked_chrome = is_oof && has_z && !anim_layer && is_static_docked_chrome(v, n, tw, th);
            bool std_candidate = is_oof && (has_z || anim_layer) && !docked_chrome &&
                !is_non_isolated_transform_transition(n);
            bool is_scroll_node = (lpol == ASTER_LAYER_FORCE || lpol == ASTER_LAYER_PAGE) &&
                (view_user_scrollable(v, i, 0) || view_user_scrollable(v, i, 1));
            if (lpol == ASTER_LAYER_FORCE && is_scroll_node) seen_force_scroll = true;
            bool force_candidate = (lpol == ASTER_LAYER_FORCE) && !is_scroll_node;
            bool page_candidate = (lpol == ASTER_LAYER_PAGE) && !is_scroll_node;
            if (std_candidate || force_candidate || page_candidate) seen_any_ov = true;
            if (page_candidate && n->z_draw && draw_has_leaves(n->z_draw) && !is_inside_strip_card(v, i)) {
                /* Keep in-page interactions (drag strip, dial drag, button/canvas updates)
                 * on the fast partial-rect / strip-cache path whenever a settled page mutates.
                 * Promote when fading, when a cached snapshot already matches, or on a full-screen
                 * initial capture of an uncached settled page. */
                bool is_fading = anim_layer || n->z_draw->opacity < 255u;
                if (!is_fading) {
                    ViewLayerSurface *existing_pg = find_surface(st, n->node);
                    uint64_t pg_hash = existing_pg && existing_pg->valid
                        ? compute_subtree_fingerprint(v, i, true) : 0u;
                    if (existing_pg && existing_pg->valid && pg_hash && existing_pg->raw_subtree_hash == pg_hash) {
                        /* Exact cached hit: keep promoted. */
                    } else if (existing_pg) {
                        free_surface(c, existing_pg);
                        page_candidate = false;
                    } else if (req_area < screen_area_all) {
                        page_candidate = false;
                    }
                }
            }
            if (lpol == ASTER_LAYER_NONE) {
                if (std_candidate && n->z_draw && draw_has_leaves(n->z_draw) && !is_inside_strip_card(v, i)) {
                    ++tel.policy_blocked_layers;
                }
                ++i;
                continue;
            }
            if (docked_chrome && !force_candidate && !page_candidate &&
                n->z_draw && draw_has_leaves(n->z_draw) && !is_inside_strip_card(v, i) &&
                chrome_cnt < 4u) {
                double tx = 0.0, ty = 0.0;
                if (ancestor_chain_clean(v, n->z_draw, &tx, &ty) &&
                    is_pure_translation(n->z_draw->transform)) {
                    chrome_draw[chrome_cnt] = n->z_draw;
                    chrome_idx[chrome_cnt] = i;
                    ++chrome_cnt;
                    i = n->subtree_end;
                    continue;
                }
            }
            if (n->z_draw && draw_has_leaves(n->z_draw) && (std_candidate || force_candidate || page_candidate) &&
                !is_inside_strip_card(v, i)) {
                double tx = 0.0, ty = 0.0;
                if (ancestor_chain_clean(v, n->z_draw, &tx, &ty) &&
                    is_pure_translation(n->z_draw->transform)) {
                    promoted_draw[promoted_cnt] = n->z_draw;
                    promoted_idx[promoted_cnt] = i;
                    ++promoted_cnt;
                    i = n->subtree_end;
                    continue;
                }
            }
            ++i;
        }
        if (can_ec_ov && promoted_cnt < LAYER_COMP_MAX_PROMOTED) {
            if (!epoch_cache_matches(&st->epoch, v, tw, th)) epoch_cache_init(&st->epoch, v, tw, th);
            st->epoch.has_overlay_scan = true;
            st->epoch.has_any_overlay_candidate = seen_any_ov;
            st->epoch.has_force_scroll = seen_force_scroll;
        }
    }

    if (promoted_cnt > 1) {
        sort_promoted_preorder(root, promoted_draw, promoted_idx, promoted_cnt);
    }

    /* Only include docked top/bottom chrome in the promoted set when it sits
     * AFTER a promoted layer (e.g. a z-index topbar above --aster-layer: page),
     * so normal modals above docked chrome still keep chrome inside BaseLayer. */
    if (promoted_cnt > 0 && chrome_cnt > 0 && !promoted_is_top_suffix(root, promoted_draw, promoted_cnt)) {
        for (unsigned k = 0; k < chrome_cnt && promoted_cnt < LAYER_COMP_MAX_PROMOTED; ++k) {
            promoted_draw[promoted_cnt] = chrome_draw[k];
            promoted_idx[promoted_cnt] = chrome_idx[k];
            ++promoted_cnt;
        }
        if (promoted_cnt > 1) {
            sort_promoted_preorder(root, promoted_draw, promoted_idx, promoted_cnt);
        }
    }

    /* Trim any lower promoted candidate that has non-promoted content painted after it. */
    while (promoted_cnt > 0 && !promoted_is_top_suffix(root, promoted_draw, promoted_cnt)) {
        memmove(promoted_draw, promoted_draw + 1, (promoted_cnt - 1) * sizeof(*promoted_draw));
        memmove(promoted_idx, promoted_idx + 1, (promoted_cnt - 1) * sizeof(*promoted_idx));
        --promoted_cnt;
    }

    for (unsigned k = 0; k < promoted_cnt; ++k) {
        const ViewNode *pn = &v->nodes[promoted_idx[k]];
        if (pn->style && (pn->style->aster.layer == ASTER_LAYER_FORCE ||
                          pn->style->aster.layer == ASTER_LAYER_PAGE)) {
            ++tel.policy_forced_layers;
        }
    }

    uint64_t base_hash = compute_base_fingerprint_cached(v, st, tw, th, promoted_idx, promoted_cnt);

    /* Fast path A: 0 overlays active right now.
     * - If BaseLayer is still warm from a just-closed modal/overlay and matches
     *   base_hash on a full/large restore, blit BaseLayer directly (0ms CPU)!
     * - Else try standard ScrollWindowLayer (strip-shift + HW blit for overflow:scroll/auto).
     * - Otherwise record last_base_hash & scroll_outside_hashes and let the normal
     *   single-target path run with ZERO extra memory allocation. */
    if (promoted_cnt == 0) {
        ViewLayerSurface *base = find_surface(st, NULL);
        if (base && base->valid && base->image && base_hash != 0 &&
            base->content_hash == base_hash &&
            base->width == tw && base->height == th && base->pixel_ratio == v->pixel_ratio &&
            (uint64_t)req.width * req.height >= (uint64_t)tw * th / 4u) {
            bool lprof_rb_rec = ASTER_PROF_CUR(v->owner) != NULL;
            uint64_t t0 = (lcomp_prof_enabled() || lprof_rb_rec) ? aster_now_ns(v->owner) : 0;
            AsterStatus status = composite_image_layer(g, base->image, req, req, true, 255u);
            if (status == ASTER_OK && g->domain && g->domain->acc2d_active)
                status = aster_acc2d_finish_batch(g->domain);
            if (status == ASTER_OK) {
                base->last_used_frame = st->frame_serial;
                touch_surface(st, base);
                tel.layer_count = 1;
                tel.surface_hits = 1;
                tel.live_bytes = st->surf_bytes;
                st->telemetry = tel;
                st->last_base_hash = base_hash;
                st->last_target_w = tw;
                st->last_target_h = th;
                st->last_pixel_ratio = v->pixel_ratio;
                st->last_frame_single_base = true;
                record_scroll_outside_hashes(v, st, tw, th);
                if (lcomp_prof_enabled() || lprof_rb_rec) {
                    uint64_t dt = aster_now_ns(v->owner) - t0;
                    if (lcomp_prof_enabled()) {
                        fprintf(stderr, "  [PROF:layer_comp] restore_base rect=%ux%u dt=%.2fms live=%.2fMB\n",
                                (unsigned)req.width, (unsigned)req.height, dt / 1e6,
                                st->surf_bytes / (1024.0 * 1024.0));
                    }
#if ASTER_INSPECTOR_ENABLE
                    if (lprof_rb_rec) lcomp_record_prof(v->owner, &tel, dt, true);
#endif
                }
#if ASTER_INSPECTOR_ENABLE
                st->last_layer_count = 1;
                st->last_layers[0] = (ViewLayerSnap){
                    .kind = VIEW_LAYER_CONTENT,
                    .owner = NULL,
                    .screen_rect = { 0, 0, tw, th },
                    .origin_x = base->origin_x,
                    .origin_y = base->origin_y,
                    .surf_w = base->width,
                    .surf_h = base->height,
                    .bytes = base->bytes,
                    .opacity = 255u,
                    .policy = 0,
                    .opaque = base->opaque,
                    .skip_occluded = false,
                    .is_base = true,
                    .surface_hit = true,
                    .hw_backed = base->image && base->image->hw_surface != NULL,
                    .content_hash = base->content_hash
                };
#endif
                *handled = true;
                return ASTER_OK;
            }
        }
        /* Base UI changed while no overlay is open: drop stale BaseLayer to free RAM. */
        if (base && (!base_hash || base->content_hash != base_hash)) {
            free_surface(c, base);
        }
        /* Try standard ScrollWindowLayer for overflow: auto/scroll containers. */
        bool sw_handled = false;
        AsterStatus sw_st = try_render_scroll_window(v, st, req, tw, th, &tel, &sw_handled);
        if (sw_handled) {
            *handled = true;
            return sw_st;
        }
        if (sw_st != ASTER_OK) return sw_st;

        st->last_base_hash = base_hash;
        st->last_target_w = tw;
        st->last_target_h = th;
        st->last_pixel_ratio = v->pixel_ratio;
        st->last_frame_single_base = (base_hash != 0);
        record_scroll_outside_hashes(v, st, tw, th);
        tel.live_bytes = st->surf_bytes;
        st->telemetry = tel;
#if ASTER_INSPECTOR_ENABLE
        st->last_layer_count = 0;
#endif
        return ASTER_OK;
    }

    if (!base_hash) return ASTER_OK;

    bool lprof_ml_rec = ASTER_PROF_CUR(v->owner) != NULL;
    uint64_t t0 = (lcomp_prof_enabled() || lprof_ml_rec) ? aster_now_ns(v->owner) : 0;

    /* 2) Build ordered ViewLayerList: Layer 0 = Base UI, followed by promoted layers. */
    ViewCompLayer layers[LAYER_COMP_MAX_LAYERS];
#if ASTER_INSPECTOR_ENABLE
    bool layer_hits[LAYER_COMP_MAX_LAYERS] = {0};
#endif
    unsigned layer_cnt = 0;

    layers[layer_cnt++] = (ViewCompLayer){
        .kind = VIEW_LAYER_CONTENT,
        .owner = NULL,
        .matrix = matrix_2d_translate(0.0f, 0.0f),
        .screen_rect = full_target,
        .origin_x = 0,
        .origin_y = 0,
        .surf_w = tw,
        .surf_h = th,
        .opacity = 255u,
        .opaque = true,
        .is_base = true,
        .content_hash = base_hash,
    };

    double ratio = v->pixel_ratio > 0 ? v->pixel_ratio : 1.0;
    for (unsigned k = 0; k < promoted_cnt && layer_cnt < LAYER_COMP_MAX_LAYERS; ++k) {
        AsterDrawNode *zd = promoted_draw[k];
        uint32_t idx = promoted_idx[k];
        const ViewNode *n = &v->nodes[idx];
        double acc_tx = 0.0, acc_ty = 0.0;
        if (!ancestor_chain_clean(v, zd, &acc_tx, &acc_ty)) return ASTER_OK;
        double base_tx = acc_tx + zd->transform.e;
        double base_ty = acc_ty + zd->transform.f;
        uint8_t plane_op = zd->opacity;
        bool prewarm_page = (plane_op == 0u) && n->style &&
            n->style->aster.layer == ASTER_LAYER_PAGE &&
            ((n->style->animation_active & 1u) != 0);
        if (plane_op == 0u && !prewarm_page) continue;

        /* Check DirectTextureLayer first (zero-copy standalone image/canvas). */
        AsterImage *dimg = NULL;
        AsterRect drect = {0};
        uint8_t dop = 255u;
        if (find_direct_image_leaf(zd, base_tx, base_ty, &dimg, &drect, &dop) &&
            fabs(ratio - 1.0) < 1e-4) {
            int32_t ox = (int32_t)lround(drect.x);
            int32_t oy = (int32_t)lround(drect.y);
            int32_t x0 = ox < 0 ? 0 : ox, y0 = oy < 0 ? 0 : oy;
            int32_t x1 = ox + (int32_t)dimg->width;
            int32_t y1 = oy + (int32_t)dimg->height;
            if (x1 > (int32_t)tw) x1 = (int32_t)tw;
            if (y1 > (int32_t)th) y1 = (int32_t)th;
            if (x1 > x0 && y1 > y0) {
                layers[layer_cnt++] = (ViewCompLayer){
                    .kind = VIEW_LAYER_DIRECT_TEXTURE,
                    .owner = n->node,
                    .view_index = idx,
                    .draw_root = zd,
                    .matrix = matrix_2d_translate((float)ox, (float)oy),
                    .screen_rect = { (uint32_t)x0, (uint32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0) },
                    .opacity = dop,
                    .opaque = dimg->opaque && dop == 255u,
                    .direct_image = dimg,
                    .direct_ox = ox,
                    .direct_oy = oy,
                };
                ++tel.direct_layers;
            }
            continue;
        }

        /* Check leading solid-color backdrop (peels 0-byte SolidColorLayer from mask or modal-backdrop). */
        AsterDrawNode *fill_node = NULL;
        AsterRect fill_rect = {0};
        AsterColor fill_col = {0};
        bool only_leaf = false;
        AsterDrawNode *peeled_backdrop = NULL;
        if (find_leading_solid_backdrop(zd, base_tx, base_ty, &fill_node, &fill_rect, &fill_col, &only_leaf)) {
            int32_t fx0 = (int32_t)floor(fill_rect.x * ratio);
            int32_t fy0 = (int32_t)floor(fill_rect.y * ratio);
            int32_t fx1 = (int32_t)ceil((fill_rect.x + fill_rect.width) * ratio);
            int32_t fy1 = (int32_t)ceil((fill_rect.y + fill_rect.height) * ratio);
            if (fx0 < 0) fx0 = 0;
            if (fy0 < 0) fy0 = 0;
            if (fx1 > (int32_t)tw) fx1 = (int32_t)tw;
            if (fy1 > (int32_t)th) fy1 = (int32_t)th;
            uint64_t fill_area = (fx1 > fx0 && fy1 > fy0) ? (uint64_t)(fx1 - fx0) * (uint64_t)(fy1 - fy0) : 0;
            bool worth_peeling = only_leaf || fill_area >= ((uint64_t)tw * th) / 3u;
            if (worth_peeling && fill_area > 0 && layer_cnt < LAYER_COMP_MAX_LAYERS) {
                AsterColor eff = fill_col;
                if (plane_op < 255u) eff.a = (uint8_t)(((unsigned)eff.a * plane_op + 127u) / 255u);
                layers[layer_cnt++] = (ViewCompLayer){
                    .kind = VIEW_LAYER_SOLID_COLOR,
                    .owner = only_leaf ? n->node : NULL,
                    .view_index = idx,
                    .matrix = matrix_2d_translate((float)fx0, (float)fy0),
                    .screen_rect = { (uint32_t)fx0, (uint32_t)fy0, (uint32_t)(fx1 - fx0), (uint32_t)(fy1 - fy0) },
                    .opacity = plane_op == 0u ? 0u : 255u,
                    .solid_color = eff,
                    .opaque = eff.a == 255u && plane_op > 0u,
                };
                ++tel.solid_layers;
                if (only_leaf) continue;
                peeled_backdrop = fill_node;
            }
        }

        if (layer_cnt >= LAYER_COMP_MAX_LAYERS) return ASTER_OK;

        /* Compute tight screen bounding box of remaining content in zd. */
        uint8_t saved_peel_op = 255;
        if (peeled_backdrop) {
            saved_peel_op = peeled_backdrop->opacity;
            peeled_backdrop->opacity = 0;
            aster_draw_invalidate_bounds(peeled_backdrop);
        }
        AsterBounds lb = aster_node_local_bounds(zd);
        if (peeled_backdrop) {
            peeled_backdrop->opacity = saved_peel_op;
            aster_draw_invalidate_bounds(peeled_backdrop);
        }
        if (!lb.valid) continue;

        double bx0 = floor((lb.x1 + base_tx) * ratio) - 2.0;
        double by0 = floor((lb.y1 + base_ty) * ratio) - 2.0;
        double bx1 = ceil((lb.x2 + base_tx) * ratio) + 2.0;
        double by1 = ceil((lb.y2 + base_ty) * ratio) + 2.0;
        if (bx0 < 0.0) bx0 = 0.0;
        if (by0 < 0.0) by0 = 0.0;
        if (bx1 > (double)tw) bx1 = (double)tw;
        if (by1 > (double)th) by1 = (double)th;
        if (!(bx1 > bx0 && by1 > by0)) continue;

        uint32_t sw = (uint32_t)(bx1 - bx0), sh = (uint32_t)(by1 - by0);
        int32_t sox = (int32_t)bx0, soy = (int32_t)by0;
        uint64_t raw_shash = compute_subtree_fingerprint(v, idx, true);
        if (!raw_shash) return ASTER_OK;
        uint64_t shash = raw_shash;
        int32_t phase_x = (int32_t)lround(((n->x + base_tx) * ratio - (double)sox) * 256.0);
        int32_t phase_y = (int32_t)lround(((n->y + base_ty) * ratio - (double)soy) * 256.0);
        shash = fnv_mix(shash, &phase_x, sizeof(phase_x));
        shash = fnv_mix(shash, &phase_y, sizeof(phase_y));
        if (peeled_backdrop) {
            uint8_t tag = 0x5Au;
            shash = fnv_mix(shash, &tag, 1);
        }

        layers[layer_cnt++] = (ViewCompLayer){
            .kind = VIEW_LAYER_CONTENT,
            .owner = n->node,
            .view_index = idx,
            .draw_root = zd,
            .hidden_backdrop = peeled_backdrop,
            .matrix = matrix_2d_translate((float)sox, (float)soy),
            .screen_rect = { (uint32_t)sox, (uint32_t)soy, sw, sh },
            .origin_x = sox,
            .origin_y = soy,
            .surf_w = sw,
            .surf_h = sh,
            .opacity = plane_op,
            .opaque = false,
            .content_hash = shash,
            .raw_subtree_hash = raw_shash,
        };
    }

    if (layer_cnt <= 1) return ASTER_OK;
    tel.layer_count = layer_cnt;

    /* 3) Top-to-bottom Occlusion Culling for requested region `req`. */
    bool occluded = false;
    for (int i = (int)layer_cnt - 1; i >= 0; --i) {
        if (occluded) {
            layers[i].skip_occluded = true;
            ++tel.occluded_skips;
            continue;
        }
        if (layers[i].opaque && layers[i].opacity == 255u && rect_covers(layers[i].screen_rect, req)) {
            occluded = true;
        }
    }

    /* 3b) Dirty-base cost guard: when BaseLayer is neither occluded, nor cached,
     * nor snapshottable, avoid rasterizing a brand-new full-screen BaseLayer if:
     *  - the requested dirty rect is small (< 50% screen), OR
     *  - only tiny static non-backdrop overlays exist (< 10% screen, e.g. a toast
     *    appearing on the same frame Base UI itself mutated). */
    if (!layers[0].skip_occluded) {
        ViewLayerSurface *existing_base = find_surface(st, NULL);
        bool base_warm = existing_base && existing_base->valid &&
            existing_base->content_hash == base_hash &&
            existing_base->width == tw && existing_base->height == th &&
            existing_base->pixel_ratio == v->pixel_ratio;
        bool base_snap = st->last_frame_single_base &&
            st->last_base_hash == base_hash &&
            st->last_target_w == tw && st->last_target_h == th &&
            st->last_pixel_ratio == v->pixel_ratio &&
            v->retained_target.pixels == g->target.pixels;
        if (!base_warm && !base_snap) {
            uint64_t screen_area = (uint64_t)tw * th;
            uint64_t max_ov_area = 0;
            bool any_anim = false;
            for (unsigned i = 1; i < layer_cnt; ++i) {
                uint64_t a = (uint64_t)layers[i].screen_rect.width * layers[i].screen_rect.height;
                if (a > max_ov_area) max_ov_area = a;
                const ViewNode *ln = &v->nodes[layers[i].view_index];
                if (ln->style && (ln->style->animation_active & 1u))
                    any_anim = true;
            }
            bool tiny_solid_only = (tel.policy_forced_layers == 0 &&
                tel.solid_layers == layer_cnt - 1u && max_ov_area < screen_area / 10u);
            if ((uint64_t)req.width * req.height < screen_area / 2u ||
                tiny_solid_only ||
                (tel.solid_layers == 0 && !any_anim && tel.policy_forced_layers == 0 && max_ov_area < screen_area / 10u)) {
                /* Retain existing_base (keyed by content_hash) to avoid odd/even
                 * free+realloc+re-raster thrashing on oscillating base hashes;
                 * stale BaseLayers are reclaimed when overlays close or under pressure. */
                st->last_frame_single_base = false;
                return ASTER_OK;
            }
        }
    }

    /* 4) Ensure every visible ContentLayer backing surface is allocated & up to date. */
    bool prev_locked = c->locked;
    c->locked = true;
    AsterStatus status = ASTER_OK;
    for (unsigned i = 0; i < layer_cnt; ++i) {
        ViewCompLayer *L = &layers[i];
        if (L->skip_occluded || L->kind != VIEW_LAYER_CONTENT) continue;
        AsterPixelRect dummy;
        if (!intersect_px(L->screen_rect, req, &dummy)) continue;

        ViewLayerSurface *s = alloc_or_reuse_surface(v, L->owner, L->surf_w, L->surf_h, L->origin_x, L->origin_y);
        if (!s) {
            if (L->opacity == 0u) continue;
            /* Over memory budget: gracefully degrade to single-target path. */
            c->locked = prev_locked;
            return ASTER_OK;
        }
        L->surface = s;
        if (s->valid && s->content_hash == L->content_hash) {
            L->opaque = s->opaque;
            ++tel.surface_hits;
            ++c->stats.group_reuses;
#if ASTER_INSPECTOR_ENABLE
            layer_hits[i] = true;
#endif
            continue;
        }
        if (L->is_base && st->last_frame_single_base &&
            !aster_media_has_hole_punch_video(v->owner) &&
            st->last_base_hash == L->content_hash &&
            st->last_target_w == tw && st->last_target_h == th &&
            st->last_pixel_ratio == v->pixel_ratio &&
            v->retained_target.pixels == g->target.pixels &&
            fast_snapshot_base_from_target(v, s)) {
            s->content_hash = L->content_hash;
            L->opaque = true;
            ++tel.fast_base_snapshots;
            ++c->stats.group_reuses;
#if ASTER_INSPECTOR_ENABLE
            layer_hits[i] = true;
#endif
            continue;
        }
        status = rasterize_layer_surface(v, L, L->is_base ? promoted_draw : NULL,
                                         L->is_base ? promoted_cnt : 0);
        if (status != ASTER_OK) {
            /* Free uncommitted layer surface and gracefully degrade to single-target path. */
            free_surface(c, s);
            L->surface = NULL;
            c->locked = prev_locked;
            return ASTER_OK;
        }
        L->opaque = s->opaque;
        ++tel.surface_renders;
    }

    /* 5) Composite non-occluded layers bottom-to-top onto g->target_surface / g->target. */
    bool first_drawn = true;
    for (unsigned i = 0; i < layer_cnt && status == ASTER_OK; ++i) {
        const ViewCompLayer *L = &layers[i];
        if (L->skip_occluded || L->opacity == 0u) continue;
        AsterPixelRect dst;
        if (!intersect_px(L->screen_rect, req, &dst)) continue;
        if (L->kind == VIEW_LAYER_SOLID_COLOR) {
            status = composite_solid_layer(g, dst, L->solid_color, first_drawn && L->solid_color.a == 255u);
            first_drawn = false;
        } else if (L->kind == VIEW_LAYER_CONTENT && L->surface && L->surface->image) {
            AsterPixelRect src = {
                (uint32_t)((int32_t)dst.x - L->surface->origin_x),
                (uint32_t)((int32_t)dst.y - L->surface->origin_y),
                dst.width, dst.height
            };
            status = composite_image_layer(g, L->surface->image, src, dst, L->opaque, L->opacity);
            first_drawn = false;
        } else if (L->kind == VIEW_LAYER_DIRECT_TEXTURE && L->direct_image) {
            AsterPixelRect src = {
                (uint32_t)((int32_t)dst.x - L->direct_ox),
                (uint32_t)((int32_t)dst.y - L->direct_oy),
                dst.width, dst.height
            };
            status = composite_image_layer(g, L->direct_image, src, dst, L->opaque, L->opacity);
            first_drawn = false;
        }
    }

    if (status == ASTER_OK && g->domain && g->domain->acc2d_active) {
        status = aster_acc2d_finish_batch(g->domain);
    }
    c->locked = prev_locked;

    if (status == ASTER_OK) {
        tel.live_bytes = st->surf_bytes;
        st->telemetry = tel;
        st->last_frame_single_base = false;
        st->scroll_outside_count = 0;
        st->last_base_hash = base_hash;
        st->last_target_w = tw;
        st->last_target_h = th;
        st->last_pixel_ratio = v->pixel_ratio;
        if (lcomp_prof_enabled() || lprof_ml_rec) {
            uint64_t dt = aster_now_ns(v->owner) - t0;
            if (lcomp_prof_enabled()) {
                fprintf(stderr, "  [PROF:layer_comp] rect=%ux%u layers=%u solid=%u direct=%u hit=%u ren=%u snap=%u occ=%u f=%u b=%u dt=%.2fms live=%.2fMB\n",
                        (unsigned)req.width, (unsigned)req.height, (unsigned)tel.layer_count, (unsigned)tel.solid_layers, (unsigned)tel.direct_layers,
                        (unsigned)tel.surface_hits, (unsigned)tel.surface_renders, (unsigned)tel.fast_base_snapshots, (unsigned)tel.occluded_skips,
                        (unsigned)tel.policy_forced_layers, (unsigned)tel.policy_blocked_layers,
                        dt / 1e6, st->surf_bytes / (1024.0 * 1024.0));
            }
#if ASTER_INSPECTOR_ENABLE
            if (lprof_ml_rec) lcomp_record_prof(v->owner, &tel, dt, false);
#endif
        }
#if ASTER_INSPECTOR_ENABLE
        st->last_layer_count = layer_cnt <= LAYER_COMP_MAX_LAYERS ? layer_cnt : LAYER_COMP_MAX_LAYERS;
        for (unsigned i = 0; i < st->last_layer_count; ++i) {
            const ViewCompLayer *L = &layers[i];
            const ViewNode *vn = (L->view_index < v->count) ? &v->nodes[L->view_index] : NULL;
            uint8_t pol = (vn && vn->style) ? vn->style->aster.layer : 0;
            bool hw_backed = (L->surface && L->surface->image && L->surface->image->hw_surface != NULL) ||
                             (L->direct_image && L->direct_image->hw_surface != NULL);
            st->last_layers[i] = (ViewLayerSnap){
                .kind = L->kind,
                .owner = L->owner,
                .screen_rect = L->screen_rect,
                .origin_x = L->surface ? L->surface->origin_x : L->origin_x,
                .origin_y = L->surface ? L->surface->origin_y : L->origin_y,
                .surf_w = L->surface ? L->surface->width : L->surf_w,
                .surf_h = L->surface ? L->surface->height : L->surf_h,
                .bytes = L->surface ? L->surface->bytes : 0,
                .opacity = L->opacity,
                .policy = pol,
                .opaque = L->opaque,
                .skip_occluded = L->skip_occluded,
                .is_base = L->is_base,
                .surface_hit = layer_hits[i],
                .hw_backed = hw_backed,
                .content_hash = L->content_hash
            };
        }
#endif
        *handled = true;
    }
    return status;
}

static bool layer_node_in_subtree(const AsterNode *node, const AsterNode *root)
{
    for (const AsterNode *p = node; p; p = p->parent ? p->parent : dom_shadow_host(p)) {
        if (p == root) return true;
    }
    return false;
}

static bool layer_node_connected(const AsterDocument *doc, const AsterNode *node)
{
    if (!doc || !node) return false;
    for (const AsterNode *p = node; p; p = p->parent ? p->parent : dom_shadow_host(p)) {
        if (p == doc->root) return true;
    }
    return false;
}

void view_layer_comp_detach_node(ViewCompositor *c, const AsterNode *root)
{
    if (!c || !c->layer_comp || !root) return;
    ViewLayerCompState *st = c->layer_comp;
    if (st->active_rendering || !st->surf_first) return;
    bool locked = c->locked;
    c->locked = true;
    for (ViewLayerSurface *s = st->surf_first; s; ) {
        ViewLayerSurface *next = s->next;
        if (s->owner && layer_node_in_subtree(s->owner, root)) free_surface(c, s);
        s = next;
    }
    c->locked = locked;
}

void view_layer_comp_scene_cleared(ViewCompositor *c)
{
    if (!c || !c->layer_comp) return;
    ViewLayerCompState *st = c->layer_comp;
    if (st->active_rendering || !st->surf_first) return;
    /* Persistent AsterImage surfaces survive aster_graphics_clear_scene so BaseLayer
     * and unchanged modal/overlay surfaces hit in 0ms across DOM/paint rebuilds,
     * while surfaces owned by detached DOM nodes are reclaimed immediately. */
    bool locked = c->locked;
    c->locked = true;
    for (ViewLayerSurface *s = st->surf_first; s; ) {
        ViewLayerSurface *next = s->next;
        if (s->owner && !layer_node_connected(c->document, s->owner)) free_surface(c, s);
        s = next;
    }
    c->locked = locked;
}

void view_layer_comp_trim(ViewCompositor *c)
{
    if (!c || !c->layer_comp) return;
    ViewLayerCompState *st = c->layer_comp;
    if (st->active_rendering) return;
    bool locked = c->locked;
    c->locked = true;
    while (st->surf_first) free_surface(c, st->surf_first);
    st->surf_bytes = 0;
    st->last_frame_single_base = false;
    st->scroll_outside_count = 0;
    st->epoch.valid = false;
    c->locked = locked;
}

void view_layer_comp_clear(ViewCompositor *c)
{
    if (!c || !c->layer_comp) return;
    view_layer_comp_trim(c);
    aster_free(c->owner, c->layer_comp);
    c->layer_comp = NULL;
}

size_t view_layer_comp_bytes(const ViewCompositor *c)
{
    return (c && c->layer_comp) ? c->layer_comp->surf_bytes : 0;
}

ViewLayerCompTelemetry view_layer_comp_telemetry(const AsterView *v)
{
    if (!v || !v->compositor.layer_comp) return (ViewLayerCompTelemetry){0};
    return v->compositor.layer_comp->telemetry;
}

#if ASTER_INSPECTOR_ENABLE
size_t view_layer_comp_snapshot(const AsterView *v, ViewLayerSnap *out, size_t capacity)
{
    if (!v || !v->compositor.layer_comp) return 0;
    const ViewLayerCompState *st = v->compositor.layer_comp;
    size_t n = st->last_layer_count;
    if (out && capacity) {
        size_t copy = n < capacity ? n : capacity;
        memcpy(out, st->last_layers, copy * sizeof(*out));
    }
    return n;
}

size_t view_layer_comp_budget(const ViewCompositor *c)
{
    return c ? layer_budget_bytes(c) : 0;
}
#endif
