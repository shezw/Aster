/* Aster | Explicit --aster-* Item Texture Cache | 2026-12-02
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "prof_internal.h"
#include "../dom/image.h"
#include "../graphics/gfx_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct ViewAsterCacheEntry {
    ViewAsterCacheEntry *prev, *next;
    AsterNode *owner;
    AsterNode *pool_key;
    AsterDrawNode *draw;
    AsterDrawNode *picture;
    AsterDrawNode *saved_first, *saved_last;
    AsterImage *image;
    uint64_t paint_generation;
    uint64_t content_rev;
    uint64_t path_epoch;
    uint64_t style_version;
    uint64_t dom_fingerprint;
    uint32_t subtree_count;
    AsterTransform pic_transform;
    double pixel_ratio;
    double box_x, box_y, box_w, box_h;
    size_t bytes;
    uint8_t kind;
    uint8_t surface_mode;
    bool has_clip_region;
    bool spliced;
    bool direct_in_scene;
};

static int aster_prof_enabled(void)
{
    static int env = -1;
    if (env < 0) env = getenv("ASTER_ACC2D_PROF") != NULL ? 1 : 0;
    return env;
}

static void unlink_entry(ViewCompositor *c, ViewAsterCacheEntry *e)
{
    if (e->prev) e->prev->next = e->next; else c->aster_first = e->next;
    if (e->next) e->next->prev = e->prev; else c->aster_last = e->prev;
    e->prev = e->next = NULL;
}

static void touch_entry(ViewCompositor *c, ViewAsterCacheEntry *e)
{
    if (c->aster_first == e) return;
    if (e->prev || e->next || c->aster_last == e) unlink_entry(c, e);
    e->prev = NULL;
    e->next = c->aster_first;
    if (c->aster_first) c->aster_first->prev = e; else c->aster_last = e;
    c->aster_first = e;
}

static void free_entry(ViewCompositor *c, ViewAsterCacheEntry *e)
{
    unlink_entry(c, e);
    if (c->aster_bytes >= e->bytes) c->aster_bytes -= e->bytes;
    else c->aster_bytes = 0;
    if (e->spliced && e->draw) {
        e->draw->first = e->saved_first;
        e->draw->last = e->saved_last;
        if (e->picture) e->picture->parent = NULL;
        aster_draw_invalidate_bounds(e->draw);
        e->spliced = false;
    }
    if (e->picture) {
        aster_draw_destroy_detached(e->picture);
        e->picture = NULL;
    }
    e->direct_in_scene = false;
    if (e->image) {
        e->image->persistent = false;
        aster_image_destroy(e->image);
        e->image = NULL;
    }
    aster_node_release(e->owner);
    aster_node_release(e->pool_key);
    aster_free(c->owner, e);
}

static ViewAsterCacheEntry *find_entry(const ViewCompositor *c, const AsterNode *owner, uint8_t kind)
{
    for (ViewAsterCacheEntry *e = c->aster_first; e; e = e->next) {
        if (e->owner == owner && e->kind == kind) return e;
    }
    return NULL;
}

bool view_aster_cache_has_card(const ViewCompositor *c, const AsterNode *owner)
{
    return c && owner && find_entry(c, owner, ASTER_ITEM_CARD) != NULL;
}

static bool aster_node_in_subtree(const AsterNode *node, const AsterNode *root)
{
    for (const AsterNode *p = node; p; p = p->parent ? p->parent : dom_shadow_host(p)) {
        if (p == root) return true;
    }
    return false;
}

static bool aster_node_connected(const AsterDocument *doc, const AsterNode *node)
{
    if (!doc || !node) return false;
    for (const AsterNode *p = node; p; p = p->parent ? p->parent : dom_shadow_host(p)) {
        if (p == doc->root) return true;
    }
    return false;
}

void view_aster_cache_detach_node(ViewCompositor *c, const AsterNode *root)
{
    if (!c || !root || !c->aster_first) return;
    bool locked = c->locked;
    c->locked = true;
    for (ViewAsterCacheEntry *e = c->aster_first; e; ) {
        ViewAsterCacheEntry *next = e->next;
        if ((e->owner && aster_node_in_subtree(e->owner, root)) ||
            (e->pool_key && aster_node_in_subtree(e->pool_key, root))) {
            free_entry(c, e);
        }
        e = next;
    }
    c->locked = locked;
}

void view_aster_cache_invalidate_node(ViewCompositor *c, const AsterNode *owner)
{
    if (!c || !owner) return;
    bool locked = c->locked;
    c->locked = true;
    for (ViewAsterCacheEntry *e = c->aster_first; e; ) {
        ViewAsterCacheEntry *next = e->next;
        if (e->owner == owner) free_entry(c, e);
        e = next;
    }
    c->locked = locked;
}

void view_aster_cache_detach_range(AsterView *v, uint32_t first, uint32_t end, bool invalidate)
{
    if (!v || first >= end) return;
    ViewCompositor *c = &v->compositor;
    if (!c->aster_first) return;
    bool locked = c->locked;
    c->locked = true;
    for (ViewAsterCacheEntry *e = c->aster_first; e; ) {
        ViewAsterCacheEntry *next = e->next;
        uint32_t slot = e->owner ? e->owner->view_slot : 0;
        if (slot > first && slot <= end) {
            if (invalidate || !e->image || !e->image->persistent || !e->dom_fingerprint) {
                free_entry(c, e);
            } else {
                if (e->spliced && e->draw) {
                    e->draw->first = e->saved_first;
                    e->draw->last = e->saved_last;
                    if (e->picture) e->picture->parent = NULL;
                    aster_draw_invalidate_bounds(e->draw);
                    e->spliced = false;
                }
                if (e->picture) {
                    aster_draw_destroy_detached(e->picture);
                    e->picture = NULL;
                }
                e->draw = NULL;
                e->saved_first = e->saved_last = NULL;
                e->direct_in_scene = false;
            }
        }
        e = next;
    }
    c->locked = locked;
}

static inline uint64_t fnv_mix(uint64_t h, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    while (len--) { h ^= *p++; h *= UINT64_C(1099511628211); }
    return h;
}

static uint64_t card_dom_fingerprint(const AsterView *v, uint32_t card_idx)
{
    if (!v || card_idx >= v->count) return 0;
    const ViewNode *card = &v->nodes[card_idx];
    if (!card->style || !card->laid_out || card->deferred_card_layout) return 0;
    uint64_t h = UINT64_C(14695981039346656037);
    double pr = v->pixel_ratio;
    double cw = view_box_border_width(&card->box), ch = view_box_border_height(&card->box);
    uint32_t sub_cnt = card->subtree_end - card_idx;
    h = fnv_mix(h, &pr, sizeof(pr));
    h = fnv_mix(h, &cw, sizeof(cw));
    h = fnv_mix(h, &ch, sizeof(ch));
    h = fnv_mix(h, &sub_cnt, sizeof(sub_cnt));
    for (uint32_t j = card_idx; j < card->subtree_end; ++j) {
        const ViewNode *n = &v->nodes[j];
        if (!n->style) return 0;
        if (n->style->animation_active) return 0;
        if (n->control || (n->node && (dom_is(n->node, "canvas") || dom_is(n->node, "video")))) return 0;
        uintptr_t ptr = (uintptr_t)n->node;
        uint8_t kind = (uint8_t)n->kind, pseudo = (uint8_t)n->pseudo;
        uint64_t sver = (n->node && !n->pseudo && !n->owned_style) ? css_document_style_version(n->node) : 0;
        h = fnv_mix(h, &ptr, sizeof(ptr));
        h = fnv_mix(h, &kind, sizeof(kind));
        h = fnv_mix(h, &pseudo, sizeof(pseudo));
        h = fnv_mix(h, &sver, sizeof(sver));
        double rx = n->x - card->x, ry = n->y - card->y;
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
        double op = n->style->values[CSS_OPACITY].data.number;
        h = fnv_mix(h, &op, sizeof(op));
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
    }
    return h ? h : 1u;
}

void view_aster_cache_scene_cleared(ViewCompositor *c)
{
    if (!c || !c->aster_first) return;
    bool locked = c->locked;
    c->locked = true;
    for (ViewAsterCacheEntry *e = c->aster_first; e; ) {
        ViewAsterCacheEntry *next = e->next;
        if (!e->image || !e->image->persistent || !e->dom_fingerprint ||
            (e->owner && !aster_node_connected(c->document, e->owner))) {
            free_entry(c, e);
        } else {
            /* Detached pictures are not in g->nodes; direct_in_scene pictures
             * live in g->nodes and will be freed by aster_graphics_clear_scene. */
            if (e->picture && !e->direct_in_scene) {
                aster_draw_destroy_detached(e->picture);
            }
            e->picture = NULL;
            e->draw = NULL;
            e->saved_first = e->saved_last = NULL;
            e->spliced = false;
            e->direct_in_scene = false;
        }
        e = next;
    }
    c->locked = locked;
}

void view_aster_cache_clear(ViewCompositor *c)
{
    if (!c || !c->aster_first) return;
    bool locked = c->locked;
    c->locked = true;
    while (c->aster_first) free_entry(c, c->aster_first);
    c->aster_bytes = 0;
    c->locked = locked;
}

static uint64_t subtree_revision(AsterDrawNode *group, unsigned *leaves, bool *has_clip_region)
{
    uint64_t sum = 0;
    *leaves = 0;
    *has_clip_region = false;
    for (AsterDrawNode *n = group->first; n; ) {
        sum += n->revision;
        if (n->image) sum += n->image->revision;
        if (n->path) sum += n->path->revision;
        if (n->clip) sum += n->clip->revision;
        if (n->clip_region) *has_clip_region = true;
        if (n->kind != ASTER_NODE_GROUP) ++(*leaves);
        if (n->first) { n = n->first; continue; }
        while (n != group && !n->next) n = n->parent;
        if (n == group) break;
        n = n->next;
    }
    return sum;
}

static bool has_hw_image_leaf(AsterDrawNode *group)
{
    for (AsterDrawNode *n = group->first; n; ) {
        if (n->kind == ASTER_NODE_IMAGE && n->image &&
            (n->image->hw_surface || (n->image->bitmap && !n->image->hw_import_failed))) {
            return true;
        }
        if (n->first) { n = n->first; continue; }
        while (n != group && !n->next) n = n->parent;
        if (n == group) break;
        n = n->next;
    }
    return false;
}

static bool translation_chain_ok(const AsterView *v, const AsterDrawNode *group)
{
    if (!group || group->graphics != v->graphics || group->clip || group->clip_region) return false;
    for (const AsterDrawNode *p = group; p; p = p->parent) {
        if (p == aster_graphics_root(v->graphics)) {
            AsterTransform t = p->transform;
            if (fabs(t.a - (float)v->pixel_ratio) > 1e-4f || fabs(t.d - t.a) > 1e-4f ||
                fabs(t.b) > 1e-5f || fabs(t.c) > 1e-5f)
                return false;
        } else {
            AsterTransform t = p->transform;
            if (fabs(t.a - 1.0f) > 1e-4f || fabs(t.d - 1.0f) > 1e-4f ||
                fabs(t.b) > 1e-5f || fabs(t.c) > 1e-5f)
                return false;
        }
    }
    return true;
}

static bool pixels_all_opaque(const uint32_t *pixels, uint32_t w, uint32_t h)
{
    if (!pixels || !w || !h) return false;
    size_t count = (size_t)w * (size_t)h;
    /* Fast corner reject for rounded cards. */
    if ((pixels[0] >> 24) != 0xFFu || (pixels[w - 1] >> 24) != 0xFFu ||
        (pixels[count - 1] >> 24) != 0xFFu || (pixels[count - w] >> 24) != 0xFFu)
        return false;
    for (size_t i = 0; i < count; ++i) {
        if ((pixels[i] >> 24) != 0xFFu) return false;
    }
    return true;
}

static void enforce_pool_budget(ViewCompositor *c, const AsterNode *pool_key,
                                uint32_t max_items, size_t max_bytes, size_t incoming_bytes)
{
    for (;;) {
        uint32_t count = 0;
        size_t bytes = 0;
        ViewAsterCacheEntry *victim = NULL;
        for (ViewAsterCacheEntry *e = c->aster_last; e; e = e->prev) {
            if (e->kind != ASTER_ITEM_CARD || e->pool_key != pool_key) continue;
            ++count;
            bytes += e->bytes;
            if (!e->spliced && !e->direct_in_scene && !victim) victim = e;
        }
        bool over_items = max_items > 0 && (count + 1 > max_items);
        bool over_bytes = max_bytes > 0 && (bytes + incoming_bytes > max_bytes);
        if (!over_items && !over_bytes) break;
        if (!victim) break;
        free_entry(c, victim);
        ++c->stats.evictions;
    }
}

static bool capture_entry(AsterView *v, uint32_t node_idx, AsterDrawNode *draw,
                          uint8_t kind, AsterNode *pool_key, uint8_t surface_mode,
                          uint32_t max_items, size_t max_bytes,
                          uint64_t rev, bool has_clip_region,
                          ViewAsterCacheEntry **out_entry)
{
    *out_entry = NULL;
    ViewCompositor *c = &v->compositor;
    AsterGraphics *g = v->graphics;
    const ViewNode *n = &v->nodes[node_idx];
    AsterBounds bounds = aster_node_local_bounds(draw);
    if (!bounds.valid) return false;

    double ratio = v->pixel_ratio;
    double x1, y1, x2, y2;
    if (kind == ASTER_ITEM_STATIC) {
        x1 = floor(bounds.x1 * ratio);
        y1 = floor(bounds.y1 * ratio);
        x2 = ceil(bounds.x2 * ratio);
        y2 = ceil(bounds.y2 * ratio);
        if (x2 - x1 > (double)v->pixel_width) {
            x1 = fmax(x1, 0.0);
            x2 = fmin(x2, (double)v->pixel_width);
        }
        if (y2 - y1 > (double)v->pixel_height) {
            y1 = fmax(y1, 0.0);
            y2 = fmin(y2, (double)v->pixel_height);
        }
    } else {
        x1 = floor(bounds.x1 * ratio) - 2.0;
        y1 = floor(bounds.y1 * ratio) - 2.0;
        x2 = ceil(bounds.x2 * ratio) + 2.0;
        y2 = ceil(bounds.y2 * ratio) + 2.0;
    }
    double w = x2 - x1, h = y2 - y1;
    if (!(w >= 1.0 && h >= 1.0 && w <= 4096.0 && h <= 4096.0) ||
        fabs(x1) > 0x1p20 || fabs(y1) > 0x1p20)
        return false;

    uint32_t iw = (uint32_t)w, ih = (uint32_t)h;
    size_t overhead = sizeof(ViewAsterCacheEntry) + sizeof(AsterDrawNode) + sizeof(AsterImage);
    size_t required = (size_t)iw * (size_t)ih * 4u + overhead;

    if (kind == ASTER_ITEM_CARD) {
        enforce_pool_budget(c, pool_key, max_items, max_bytes, required);
    }

    AsterImage *img = NULL;
    AsterStatus status;
    if (surface_mode == ASTER_SURFACE_CPU) {
        status = aster_image_create_cpu(g, iw, ih, &img);
    } else {
        status = aster_image_create(g, iw, ih, &img);
        if (status == ASTER_OK && surface_mode == ASTER_SURFACE_HW &&
            g->domain && g->domain->acc2d_active && !img->hw_surface) {
            if (aster_prof_enabled())
                fprintf(stderr, "  [ASTER_HINT:fallback surface=hw unavailable for %ux%u]\n", (unsigned)iw, (unsigned)ih);
#if ASTER_INSPECTOR_ENABLE
            AsterFrameProf *fp = ASTER_PROF_CUR(v->owner);
            if (fp) ++fp->cache_hw_fallbacks;
#endif
            aster_image_destroy(img);
            return false;
        }
    }
    if (status != ASTER_OK) return false;

    AsterDrawNode *pic = NULL;
    status = aster_draw_image(g, img, &pic);
    if (status != ASTER_OK) {
        aster_image_destroy(img);
        return false;
    }

    ViewAsterCacheEntry *e = aster_allocate(v->owner, sizeof(*e));
    if (!e) {
        aster_draw_destroy_detached(pic);
        aster_image_destroy(img);
        return false;
    }
    if (aster_node_retain(n->node) != ASTER_OK) {
        aster_free(v->owner, e);
        aster_draw_destroy_detached(pic);
        aster_image_destroy(img);
        return false;
    }
    if (pool_key && aster_node_retain(pool_key) != ASTER_OK) {
        aster_node_release(n->node);
        aster_free(v->owner, e);
        aster_draw_destroy_detached(pic);
        aster_image_destroy(img);
        return false;
    }

    *e = (ViewAsterCacheEntry){
        .owner = n->node,
        .pool_key = pool_key,
        .draw = draw,
        .picture = pic,
        .image = img,
        .paint_generation = v->paint_generation,
        .content_rev = rev,
        .path_epoch = g->path_epoch,
        .style_version = css_document_style_version(n->node),
        .dom_fingerprint = (kind == ASTER_ITEM_CARD) ? card_dom_fingerprint(v, node_idx) : 1u,
        .subtree_count = (kind == ASTER_ITEM_CARD) ? (n->subtree_end - node_idx) : 0u,
        .pixel_ratio = ratio,
        .box_x = n->x,
        .box_y = n->y,
        .box_w = view_box_border_width(&n->box),
        .box_h = view_box_border_height(&n->box),
        .bytes = required,
        .kind = kind,
        .surface_mode = surface_mode,
        .has_clip_region = has_clip_region,
    };

    /* Render subtree into the entry's surface. */
    AsterDrawTarget saved_target = g->target;
    Aster2DSurface *saved_surface = g->target_surface;
    AsterDrawNode *saved_root = g->root;
    AsterTransform saved_matrix = draw->transform;
    uint8_t saved_opacity = draw->opacity;
    bool saved_capturing = c->aster_capturing;
    c->aster_capturing = true;

    aster_graphics_reset_surface(g);
    g->root = draw;
    draw->transform = (AsterTransform){(float)ratio, 0, 0, (float)ratio, (float)-x1, (float)-y1};
    draw->opacity = 255;
    if (saved_opacity == 0u) aster_draw_invalidate_bounds(draw);

    uint32_t *staging = NULL;
    if (img->hw_surface) {
        bool coherent = g->domain &&
            ((g->domain->acc2d_caps.mem_caps & ASTER_2D_MEM_CACHE_COHERENT) != 0u ||
             (img->hw_surface->surface.flags & ASTER_2D_SURFACE_CACHE_COHERENT) != 0u);
        if (!coherent && img->hw_surface->surface.vaddr &&
            img->hw_surface->surface.stride_bytes == iw * 4u &&
            !has_hw_image_leaf(draw)) {
            staging = aster_allocate(v->owner, (size_t)iw * (size_t)ih * 4u);
        }
        if (staging) {
            g->target_surface = NULL;
            status = aster_graphics_target(g, (AsterDrawTarget){staging, iw, ih, iw});
        } else {
            status = aster_graphics_target_surface(g, &img->hw_surface->surface);
        }
    } else {
        g->target_surface = NULL;
        status = aster_graphics_target(g, (AsterDrawTarget){img->pixels, iw, ih, iw});
    }

    if (status == ASTER_OK) {
        view_paint_cache_prepare(v, (AsterPixelRect){0});
        status = aster_graphics_render(g, (AsterColor){0});
        view_paint_cache_restore(v);
    }

    if (status == ASTER_OK) {
        if (staging) {
            img->opaque = pixels_all_opaque(staging, iw, ih);
            memcpy(img->hw_surface->surface.vaddr, staging, (size_t)iw * (size_t)ih * 4u);
            img->hw_surface->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
        } else if (!img->hw_surface && img->pixels) {
            img->opaque = pixels_all_opaque(img->pixels, iw, ih);
        }
    }
    if (staging) aster_free(v->owner, staging);

    aster_graphics_reset_surface(g);
    g->root = saved_root;
    g->target = saved_target;
    g->target_surface = saved_surface;
    g->target_changed = g->topology_changed = true;
    draw->transform = saved_matrix;
    draw->opacity = saved_opacity;
    if (saved_opacity == 0u) aster_draw_invalidate_bounds(draw);
    c->aster_capturing = saved_capturing;

    if (status != ASTER_OK) {
        aster_draw_destroy_detached(e->picture);
        aster_image_destroy(e->image);
        aster_node_release(e->owner);
        aster_node_release(e->pool_key);
        aster_free(v->owner, e);
        return false;
    }

    pic->transform = (AsterTransform){(float)(1.0 / ratio), 0, 0, (float)(1.0 / ratio), (float)(x1 / ratio), (float)(y1 / ratio)};
    pic->image_sampling = ASTER_IMAGE_NEAREST;
    e->pic_transform = pic->transform;
    if (e->dom_fingerprint != 0) img->persistent = true;

    c->aster_bytes += required;
    touch_entry(c, e);
    size_t used = c->tiles_bytes + c->group_bytes + c->layer_bytes + c->aster_bytes + c->document->idle_image_bytes;
    if (c->stats.peak_bytes < used) c->stats.peak_bytes = used;
    ++c->stats.group_captures;
    *out_entry = e;
    return true;
}

static bool chain_integer_translation(const AsterView *v, const AsterDrawNode *draw)
{
    double tx = 0.0, ty = 0.0;
    for (const AsterDrawNode *p = draw; p && p != aster_graphics_root(v->graphics); p = p->parent) {
        tx += p->transform.e;
        ty += p->transform.f;
    }
    double dx = tx * v->pixel_ratio, dy = ty * v->pixel_ratio;
    return fabs(dx - round(dx)) < 1e-4 && fabs(dy - round(dy)) < 1e-4;
}

static void splice_entry(AsterView *v, ViewAsterCacheEntry *e, AsterDrawNode *draw)
{
    ViewCompositor *c = &v->compositor;
    if (e->spliced) return;
    e->picture->image_sampling = chain_integer_translation(v, draw) ? ASTER_IMAGE_NEAREST : ASTER_IMAGE_BILINEAR;
    e->draw = draw;
    e->saved_first = draw->first;
    e->saved_last = draw->last;
    draw->first = draw->last = e->picture;
    e->picture->parent = draw;
    aster_draw_invalidate_bounds(draw);
    e->spliced = true;
    touch_entry(c, e);
}

static bool rect_intersects_region(AsterRect r, AsterRect region)
{
    return r.x + r.width + 2.0 >= region.x && r.x - 2.0 <= region.x + region.width &&
           r.y + r.height + 2.0 >= region.y && r.y - 2.0 <= region.y + region.height;
}

static uint8_t card_active_scroll_policy(const AsterView *v, uint32_t card_idx)
{
    for (unsigned k = 0; k < v->strip_count; ++k) {
        uint32_t s = v->strip_nodes[k];
        if (s >= v->count || card_idx <= s || card_idx >= v->nodes[s].subtree_end) continue;
        const ViewNode *sn = &v->nodes[s];
        if (!sn->style || !view_aster_skip_effects(sn->style)) return ASTER_SCROLL_POLICY_AUTO;
        bool active = (sn->style->animation_active & CSS_MOTION_TRANSFORM_MASK) != 0 ||
                      (sn->scroll && sn->scroll->motion) ||
                      view_input_pointer_dragging(v, sn->node);
        return active ? sn->style->aster.scroll_policy : ASTER_SCROLL_POLICY_AUTO;
    }
    return ASTER_SCROLL_POLICY_AUTO;
}

bool view_aster_cache_try_paint_card(AsterView *v, uint32_t card_idx, AsterDrawNode *z_draw)
{
    if (!v || !v->graphics || !z_draw || card_idx >= v->count) return false;
    ViewCompositor *c = &v->compositor;
    if (c->aster_capturing) return false;
    const ViewNode *n = &v->nodes[card_idx];
    if (!n->style || n->style->aster.item != ASTER_ITEM_CARD) return false;
    if (!translation_chain_ok(v, z_draw)) return false;

    uint8_t active_pol = card_active_scroll_policy(v, card_idx);
    ViewAsterCacheEntry *e = find_entry(c, n->node, ASTER_ITEM_CARD);
    if (!e || !e->image || e->spliced || e->direct_in_scene) return false;
    double bw = view_box_border_width(&n->box), bh = view_box_border_height(&n->box);
    bool freeze_hit = (active_pol == ASTER_SCROLL_POLICY_FREEZE_CHILDREN &&
                       e->subtree_count == n->subtree_end - card_idx &&
                       e->pixel_ratio == v->pixel_ratio &&
                       e->surface_mode == n->style->aster.surface &&
                       fabs(e->box_w - bw) <= 1e-4 && fabs(e->box_h - bh) <= 1e-4);
    if (!freeze_hit) {
        uint64_t fp = card_dom_fingerprint(v, card_idx);
        if (!fp) return false;
        if (e->dom_fingerprint != fp || e->pixel_ratio != v->pixel_ratio ||
            e->surface_mode != n->style->aster.surface ||
            fabs(e->box_w - bw) > 1e-4 || fabs(e->box_h - bh) > 1e-4) {
            free_entry(c, e);
            return false;
        }
    }

    AsterDrawNode *pic = NULL;
    if (aster_draw_image(v->graphics, e->image, &pic) != ASTER_OK) return false;
    AsterTransform tr = e->pic_transform;
    tr.e += (float)(n->x - e->box_x);
    tr.f += (float)(n->y - e->box_y);
    pic->transform = tr;
    pic->image_sampling = chain_integer_translation(v, z_draw) ? ASTER_IMAGE_NEAREST : ASTER_IMAGE_BILINEAR;
    if (aster_draw_append(z_draw, pic) != ASTER_OK) {
        aster_draw_destroy_detached(pic);
        return false;
    }
    if (e->picture) {
        aster_draw_destroy_detached(e->picture);
        e->picture = NULL;
    }
    e->draw = z_draw;
    e->picture = pic;
    e->pic_transform = tr;
    e->box_x = n->x;
    e->box_y = n->y;
    e->paint_generation = v->paint_generation;
    e->direct_in_scene = true;
    touch_entry(c, e);
    ++c->stats.group_reuses;
    return true;
}

static void prepare_card(AsterView *v, uint32_t card_idx, AsterNode *pool_key,
                         uint32_t max_items, size_t max_bytes, uint8_t prefetch_limit,
                         uint8_t active_scroll_policy,
                         AsterRect region_css, unsigned *captures, unsigned *hits,
                         unsigned *policy_fast_hits)
{
    ViewCompositor *c = &v->compositor;
    AsterGraphics *g = v->graphics;
    ViewNode *n = &v->nodes[card_idx];
    AsterDrawNode *draw = n->z_draw;
    if (!draw || !draw->first || !n->style) return;
    if (n->style->values[CSS_OPACITY].data.number <= 0 && !(n->style->animation_active & 1)) return;
    if (!translation_chain_ok(v, draw)) return;

    AsterRect box = {n->x, n->y, view_box_border_width(&n->box), view_box_border_height(&n->box)};
    AsterRect screen = view_client_rect(v, card_idx, box);
    bool in_region = rect_intersects_region(screen, region_css);

    ViewAsterCacheEntry *e = find_entry(c, n->node, ASTER_ITEM_CARD);
    if (e && e->direct_in_scene && e->paint_generation == v->paint_generation && e->draw == draw) {
        if (e->picture) {
            e->picture->image_sampling = chain_integer_translation(v, draw) ? ASTER_IMAGE_NEAREST : ASTER_IMAGE_BILINEAR;
        }
        touch_entry(c, e);
        if (in_region) {
            ++(*hits);
            ++c->stats.group_reuses;
        }
        return;
    }

    /* Policy-enforced fast path (--aster-scroll-policy: skip-effects / freeze-children):
     * During active scroll motion, composite warm cached element surfaces directly in O(1)
     * without walking internal draw subtrees for effect/revision re-validation. */
    if (active_scroll_policy >= ASTER_SCROLL_POLICY_SKIP_EFFECTS && e &&
        !e->direct_in_scene && e->picture &&
        e->paint_generation == v->paint_generation && e->draw == draw &&
        e->surface_mode == n->style->aster.surface &&
        (!e->has_clip_region || e->path_epoch == g->path_epoch)) {
        splice_entry(v, e, draw);
        if (in_region) {
            ++(*hits);
            ++(*policy_fast_hits);
            ++c->stats.group_reuses;
        }
        return;
    }

    unsigned leaves = 0;
    bool hcr = false;
    uint64_t rev = subtree_revision(draw, &leaves, &hcr);
    if (!leaves) return;

    if (e) {
        bool valid = !e->direct_in_scene && e->picture &&
                     e->paint_generation == v->paint_generation && e->draw == draw &&
                     e->content_rev == rev && (!e->has_clip_region || e->path_epoch == g->path_epoch) &&
                     e->surface_mode == n->style->aster.surface;
        if (valid) {
            e->has_clip_region = hcr;
            splice_entry(v, e, draw);
            if (in_region) {
                ++(*hits);
                ++c->stats.group_reuses;
            }
            return;
        }
        free_entry(c, e);
    }

    if (!in_region) return;
    if (prefetch_limit > 0 && *captures >= prefetch_limit) return;

    ViewAsterCacheEntry *created = NULL;
    if (capture_entry(v, card_idx, draw, ASTER_ITEM_CARD, pool_key, n->style->aster.surface,
                      max_items, max_bytes, rev, hcr, &created)) {
        splice_entry(v, created, draw);
        ++(*captures);
    }
}

void view_aster_cache_prepare(AsterView *v, AsterPixelRect region)
{
    if (!v || !v->graphics) return;
    ViewCompositor *c = &v->compositor;
    if (c->aster_capturing || v->filters || v->backdrop_painted || v->ui) return;
    if (!v->static_count && !v->strip_count && !v->has_standalone_cards) return;

    bool prev_locked = c->locked;
    c->locked = true;
    double ratio = v->pixel_ratio > 0 ? v->pixel_ratio : 1.0;
    AsterRect region_css = region.width
        ? (AsterRect){region.x / ratio, region.y / ratio, region.width / ratio, region.height / ratio}
        : (AsterRect){0, 0, (double)v->width, (double)v->height};

    unsigned captures = 0, hits = 0, static_hits = 0, policy_fast_hits = 0;
    AsterGraphics *g = v->graphics;

    /* 1) --aster-item: static (own box cache, survives scene rebuilds when unchanged) */
    for (unsigned k = 0; k < v->static_count; ++k) {
        uint32_t idx = v->static_nodes[k];
        if (!idx || idx >= v->count) continue;
        ViewNode *n = &v->nodes[idx];
        AsterDrawNode *draw = n->static_draw;
        if (!draw || !draw->first || !n->style || !translation_chain_ok(v, draw)) continue;

        unsigned leaves = 0;
        bool hcr = false;
        uint64_t rev = subtree_revision(draw, &leaves, &hcr);
        if (!leaves) continue;

        double bw = view_box_border_width(&n->box), bh = view_box_border_height(&n->box);
        uint64_t sver = css_document_style_version(n->node);
        ViewAsterCacheEntry *e = find_entry(c, n->node, ASTER_ITEM_STATIC);
        if (e) {
            bool same_scene = e->picture && e->paint_generation == v->paint_generation && e->draw == draw &&
                              e->content_rev == rev && (!e->has_clip_region || e->path_epoch == g->path_epoch);
            bool survived_rebuild = e->image && e->paint_generation != v->paint_generation &&
                                    e->style_version == sver && e->style_version != 0 &&
                                    e->pixel_ratio == ratio &&
                                    e->box_x == n->x && e->box_y == n->y && e->box_w == bw && e->box_h == bh;
            if ((same_scene || survived_rebuild) && e->surface_mode == n->style->aster.surface) {
                if (!e->picture) {
                    if (aster_draw_image(g, e->image, &e->picture) != ASTER_OK) {
                        free_entry(c, e);
                        e = NULL;
                    } else {
                        e->picture->transform = e->pic_transform;
                        e->picture->image_sampling = ASTER_IMAGE_NEAREST;
                    }
                }
            } else {
                free_entry(c, e);
                e = NULL;
            }
            if (e) {
                e->draw = draw;
                e->paint_generation = v->paint_generation;
                e->content_rev = rev;
                e->path_epoch = g->path_epoch;
                e->has_clip_region = hcr;
                splice_entry(v, e, draw);
                ++static_hits;
                ++c->stats.group_reuses;
                continue;
            }
        }

        ViewAsterCacheEntry *created = NULL;
        if (capture_entry(v, idx, draw, ASTER_ITEM_STATIC, NULL, n->style->aster.surface,
                          0, 0, rev, hcr, &created)) {
            splice_entry(v, created, draw);
            ++captures;
        }
    }

    /* 2) --aster-item: card inside active --aster-container: strip-x / strip-y */
    for (unsigned k = 0; k < v->strip_count; ++k) {
        uint32_t s = v->strip_nodes[k];
        if (!s || s >= v->count) continue;
        ViewNode *sn = &v->nodes[s];
        if (!sn->style) continue;
        if (sn->style->values[CSS_OPACITY].data.number <= 0 && !(sn->style->animation_active & 1)) continue;

        /* Count currently visible cards in this strip for AUTO budget. */
        uint32_t visible_cards = 0;
        for (uint32_t pi = sn->paint_begin; pi < sn->paint_end; ++pi) {
            const ViewPaintItem *it = &v->paint_items[pi];
            if (it->kind != VIEW_PAINT_GROUP || !it->visible) continue;
            const ViewNode *cn = &v->nodes[it->node];
            if (!cn->style || cn->style->aster.item != ASTER_ITEM_CARD || !cn->z_draw || !cn->z_draw->first) continue;
            AsterRect box = {cn->x, cn->y, view_box_border_width(&cn->box), view_box_border_height(&cn->box)};
            if (rect_intersects_region(view_client_rect(v, it->node, box), region_css)) ++visible_cards;
        }

        uint32_t max_items = 0;
        size_t max_bytes = 0;
        if (sn->style->aster.budget_mode == ASTER_BUDGET_ITEMS) {
            max_items = sn->style->aster.cache_budget;
        } else if (sn->style->aster.budget_mode == ASTER_BUDGET_BYTES) {
            max_bytes = sn->style->aster.cache_budget;
        } else {
            max_items = visible_cards + 2;
            if (max_items < 4) max_items = 4;
        }

        unsigned strip_captures = 0;
        uint8_t prefetch = sn->style->aster.prefetch;
        bool strip_active = view_aster_skip_effects(sn->style) &&
            ((sn->style->animation_active & CSS_MOTION_TRANSFORM_MASK) != 0 ||
             (sn->scroll && sn->scroll->motion) ||
             view_input_pointer_dragging(v, sn->node));
        uint8_t active_pol = strip_active ? sn->style->aster.scroll_policy : ASTER_SCROLL_POLICY_AUTO;
        for (uint32_t pi = sn->paint_begin; pi < sn->paint_end; ++pi) {
            const ViewPaintItem *it = &v->paint_items[pi];
            if (it->kind != VIEW_PAINT_GROUP) continue;
            const ViewNode *cn = &v->nodes[it->node];
            if (!cn->style || cn->style->aster.item != ASTER_ITEM_CARD || !cn->z_draw || !cn->z_draw->first) continue;
            prepare_card(v, it->node, sn->node, max_items, max_bytes, prefetch, active_pol,
                         region_css, &strip_captures, &hits, &policy_fast_hits);
        }
        captures += strip_captures;
    }

    /* 3) Standalone --aster-item: card outside any strip */
    if (v->has_standalone_cards) {
        unsigned standalone_captures = 0;
        for (uint32_t i = 1; i < v->count; ++i) {
            const ViewNode *n = &v->nodes[i];
            if (!n->style || n->style->aster.item != ASTER_ITEM_CARD || !n->z_draw || !n->z_draw->first) continue;
            bool in_strip = false;
            for (unsigned k = 0; k < v->strip_count; ++k) {
                uint32_t s = v->strip_nodes[k];
                if (s < v->count && i > s && i < v->nodes[s].subtree_end) { in_strip = true; break; }
            }
            if (in_strip) continue;
            uint32_t max_items = n->style->aster.budget_mode == ASTER_BUDGET_ITEMS ? n->style->aster.cache_budget : 8;
            size_t max_bytes = n->style->aster.budget_mode == ASTER_BUDGET_BYTES ? n->style->aster.cache_budget : 0;
            if (max_bytes > 0 && n->style->aster.budget_mode == ASTER_BUDGET_BYTES) max_items = 0;
            prepare_card(v, i, NULL, max_items, max_bytes, n->style->aster.prefetch, ASTER_SCROLL_POLICY_AUTO,
                         region_css, &standalone_captures, &hits, &policy_fast_hits);
        }
        captures += standalone_captures;
    }

    if (aster_prof_enabled() && (captures > 0 || policy_fast_hits > 0)) {
        fprintf(stderr, "  [PROF:aster_cache] cap=%u card_hit=%u fast_pol=%u static_hit=%u live=%.2fMB\n",
                captures, hits, policy_fast_hits, static_hits, c->aster_bytes / (1024.0 * 1024.0));
    }
#if ASTER_INSPECTOR_ENABLE
    AsterFrameProf *fp = ASTER_PROF_CUR(v->owner);
    if (fp) {
        fp->cache_captures += captures;
        fp->cache_card_hits += hits;
        fp->cache_policy_fast_hits += policy_fast_hits;
        fp->cache_static_hits += static_hits;
        fp->cache_live_bytes = c->aster_bytes;
    }
#endif
    c->locked = prev_locked;
}

#if ASTER_INSPECTOR_ENABLE
size_t view_aster_cache_snapshot(const ViewCompositor *c, ViewAsterCacheSnap *out, size_t capacity)
{
    if (!c) return 0;
    size_t n = 0;
    for (const ViewAsterCacheEntry *e = c->aster_first; e; e = e->next) {
        if (out && n < capacity) {
            out[n] = (ViewAsterCacheSnap){
                .owner = e->owner,
                .kind = e->kind,
                .surface_mode = e->surface_mode,
                .hw_backed = e->image != NULL && e->image->hw_surface != NULL,
                .spliced = e->spliced,
                .direct_in_scene = e->direct_in_scene,
                .box_x = e->box_x,
                .box_y = e->box_y,
                .box_w = e->box_w,
                .box_h = e->box_h,
                .bytes = e->bytes
            };
        }
        ++n;
    }
    return n;
}
#endif

void view_aster_cache_restore(AsterView *v)
{
    if (!v) return;
    ViewCompositor *c = &v->compositor;
    for (ViewAsterCacheEntry *e = c->aster_first; e; e = e->next) {
        if (!e->spliced) continue;
        if (e->draw) {
            e->draw->first = e->saved_first;
            e->draw->last = e->saved_last;
            e->picture->parent = NULL;
            aster_draw_invalidate_bounds(e->draw);
        }
        e->spliced = false;
    }
}
