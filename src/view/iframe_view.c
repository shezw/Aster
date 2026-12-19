/* Aster | A S T E R | Hot-plug offscreen iframe view, paint & input routing | 2026-12-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#if ENABLE_IFRAME
#include "../dom/iframe.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Conservative physical pixel cap per offscreen iframe surface (max 2048x2048 / 16 MiB). */
enum {
    VIEW_IFRAME_MAX_DIM_PX   = 2048,
    VIEW_IFRAME_MAX_BYTES    = 16u * 1024u * 1024u
};

typedef struct ViewIframe {
    AsterView *parent_view;
    DomIframe *iframe;
    AsterView *child_view;
    uint32_t *pixels;
    uint32_t css_w, css_h;
    uint32_t pw, ph;
    double dpr;
    bool surface_lost;
    bool dirty;
} ViewIframe;

static void child_ime_forward(void *context, AsterView *child_view, const AsterImeState *state)
{
    (void)child_view;
    ViewIframe *vi = context;
    if (!vi || !vi->parent_view || !vi->parent_view->ime_changed || !vi->iframe || !vi->iframe->element) return;
    AsterView *pv = vi->parent_view;
    if (pv->focus != vi->iframe->element) return;
    AsterImeState translated = *state;
    if (translated.active && vi->iframe->element->view_slot && vi->iframe->element->view_slot <= pv->count) {
        const ViewNode *n = &pv->nodes[vi->iframe->element->view_slot - 1];
        double ox = n->x + n->box.border[VIEW_LEFT] + n->box.padding[VIEW_LEFT];
        double oy = n->y + n->box.border[VIEW_TOP] + n->box.padding[VIEW_TOP];
        /* Translate from iframe content box into parent viewport coordinates via client matrix. */
        AsterRect cr = view_client_rect(pv, vi->iframe->element->view_slot - 1,
                                        (AsterRect){ox, oy, n->box.content_width, n->box.content_height});
        translated.caret.x += cr.x;
        translated.caret.y += cr.y;
        translated.control.x += cr.x;
        translated.control.y += cr.y;
    }
    pv->ime_changed(pv->ime_context, pv, &translated);
}

static void release_surface_pixels(ViewIframe *vi)
{
    if (!vi || !vi->pixels) return;
    Aster *alloc_owner = (vi->iframe && vi->iframe->child_aster) ? vi->iframe->child_aster : vi->parent_view->owner;
    aster_free(alloc_owner, vi->pixels);
    vi->pixels = NULL;
    vi->pw = vi->ph = 0;
    vi->surface_lost = true;
}

static void destroy_view_iframe(ViewIframe *vi)
{
    if (!vi) return;
    release_surface_pixels(vi);
    if (vi->child_view) {
        AsterView *cv = vi->child_view;
        vi->child_view = NULL;
        (void)aster_view_destroy(cv);
    }
    if (vi->iframe && vi->iframe->view_state == vi) vi->iframe->view_state = NULL;
    aster_free(vi->parent_view->owner, vi);
}

void view_iframe_detach_hook(void *parent_view_opaque, struct DomIframe *iframe)
{
    AsterView *pv = parent_view_opaque;
    if (!pv || !iframe) return;
    if (iframe->element && pv->focused_iframe == iframe->element) {
        pv->focused_iframe = NULL;
    }
    if (iframe->view_state) {
        destroy_view_iframe((ViewIframe *)iframe->view_state);
        iframe->view_state = NULL;
    }
}

void view_iframe_dirty_hook(void *parent_view_opaque, AsterNode *iframe_node)
{
    AsterView *pv = parent_view_opaque;
    if (!pv || !iframe_node || iframe_node->document != pv->document) return;
    if (iframe_node->iframe && iframe_node->iframe->view_state) {
        ((ViewIframe *)iframe_node->iframe->view_state)->dirty = true;
    }
    view_damage_node(pv, iframe_node);
    pv->paint_dirty = true;
}

void view_iframe_release_surface(AsterView *pv, AsterNode *iframe_node)
{
    (void)pv;
    if (!iframe_node || !iframe_node->iframe || !iframe_node->iframe->view_state) return;
    ViewIframe *vi = (ViewIframe *)iframe_node->iframe->view_state;
    release_surface_pixels(vi);
}

static AsterStatus ensure_child_view(AsterView *pv, DomIframe *f, uint32_t css_w, uint32_t css_h, ViewIframe **out)
{
    *out = NULL;
    if (!pv || !f || f->detaching || !f->child_doc || !f->child_aster || f->child_aster->closed)
        return ASTER_OK;
    if (css_w < 1u) css_w = 1u;
    if (css_h < 1u) css_h = 1u;

    ViewIframe *vi = (ViewIframe *)f->view_state;
    if (!vi) {
        vi = aster_allocate(pv->owner, sizeof(*vi));
        if (!vi) return ASTER_NOMEM;
        *vi = (ViewIframe){
            .parent_view = pv,
            .iframe = f,
            .surface_lost = true,
            .dirty = true
        };
        f->view_state = vi;
    }

    double dpr = pv->pixel_ratio > 0 ? pv->pixel_ratio : 1.0;
    if (!vi->child_view) {
        AsterViewConfig cfg;
        aster_view_config_init(&cfg);
        cfg.backend = pv->configured_backend;
        cfg.width = css_w;
        cfg.height = css_h;
        cfg.device_pixel_ratio = dpr;
        /* Crucial for modal/captcha iframes (e.g. xiaoyunque.com) floating over dark masks! */
        cfg.transparent_background = true;
        /* Conservative compositor cache: at most 1/4 of parent or 2 MiB. */
        size_t cap = (size_t)2u * 1024u * 1024u;
        if (pv->compositor.configured_limit && pv->compositor.configured_limit != ASTER_VIEW_CACHE_AUTO &&
            pv->compositor.configured_limit != ASTER_VIEW_CACHE_UNLIMITED) {
            size_t q = pv->compositor.configured_limit / 4u;
            if (q < cap) cap = q;
        }
        cfg.compositor_cache_bytes = cap;
        cfg.raster_resource_bytes = cap;
        cfg.register_host_fonts = pv->iframe_register_host_fonts;
        cfg.host_fonts_context = pv->iframe_host_fonts_context;
        cfg.fonts = pv->iframe_fonts_count ? pv->iframe_fonts : NULL;
        cfg.font_count = pv->iframe_fonts_count;
        cfg.ime_changed = pv->ime_changed ? child_ime_forward : NULL;
        cfg.ime_context = vi;

        AsterStatus st = aster_view_create(f->child_doc, &cfg, &vi->child_view);
        if (st != ASTER_OK) return st;
        vi->css_w = css_w;
        vi->css_h = css_h;
        vi->dpr = dpr;
        vi->surface_lost = true;
        vi->dirty = true;
    } else if (vi->css_w != css_w || vi->css_h != css_h || fabs(vi->dpr - dpr) > 1e-6) {
        AsterStatus st = aster_view_set_display(vi->child_view, css_w, css_h, dpr);
        if (st != ASTER_OK) return st;
        vi->css_w = css_w;
        vi->css_h = css_h;
        vi->dpr = dpr;
        vi->surface_lost = true;
        vi->dirty = true;
    }

    uint32_t pw = (uint32_t)lround((double)css_w * dpr);
    uint32_t ph = (uint32_t)lround((double)css_h * dpr);
    if (pw < 1u) pw = 1u;
    if (ph < 1u) ph = 1u;
    if (pw > VIEW_IFRAME_MAX_DIM_PX) pw = VIEW_IFRAME_MAX_DIM_PX;
    if (ph > VIEW_IFRAME_MAX_DIM_PX) ph = VIEW_IFRAME_MAX_DIM_PX;
    uint64_t bytes = (uint64_t)pw * (uint64_t)ph * sizeof(uint32_t);
    if (bytes > VIEW_IFRAME_MAX_BYTES) {
        double scale = sqrt((double)VIEW_IFRAME_MAX_BYTES / (double)bytes);
        pw = (uint32_t)fmax(1.0, floor((double)pw * scale));
        ph = (uint32_t)fmax(1.0, floor((double)ph * scale));
        bytes = (uint64_t)pw * (uint64_t)ph * sizeof(uint32_t);
    }

    if (!vi->pixels || vi->pw != pw || vi->ph != ph) {
        release_surface_pixels(vi);
        vi->pixels = aster_allocate(f->child_aster, (size_t)bytes);
        if (!vi->pixels) return ASTER_NOMEM;
        memset(vi->pixels, 0, (size_t)bytes);
        vi->pw = pw;
        vi->ph = ph;
        vi->surface_lost = true;
        vi->dirty = true;
    }

    *out = vi;
    return ASTER_OK;
}

AsterStatus view_iframe_paint(AsterView *v, ViewNode *n, AsterDrawNode *parent)
{
    if (!v || !n || !n->node || !dom_is(n->node, "iframe")) return ASTER_OK;
    double cw = n->box.content_width, ch = n->box.content_height;
    if (!(cw >= 1.0 && ch >= 1.0)) {
        view_iframe_release_surface(v, n->node);
        return ASTER_OK;
    }
    DomIframe *f = n->node->iframe;
    if (!f || f->detaching || !f->child_doc) return ASTER_OK;

    uint32_t css_w = (uint32_t)lround(cw);
    uint32_t css_h = (uint32_t)lround(ch);
    ViewIframe *vi = NULL;
    AsterStatus status = ensure_child_view(v, f, css_w, css_h, &vi);
    if (status != ASTER_OK || !vi || !vi->child_view || !vi->pixels) return status;

    AsterDrawTarget target = {
        .pixels = vi->pixels,
        .width = vi->pw,
        .height = vi->ph,
        .stride_pixels = vi->pw
    };
    AsterPixelRect out_dirty = {0};
    status = aster_view_render_changes(vi->child_view, target, vi->surface_lost, &out_dirty);
    if (status != ASTER_OK) return status;
    if (out_dirty.width > 0 && out_dirty.height > 0) {
        aster_view_presented(vi->child_view);
    }
    vi->surface_lost = false;
    vi->dirty = false;

    double x = n->x + n->box.border[VIEW_LEFT] + n->box.padding[VIEW_LEFT];
    double y = n->y + n->box.border[VIEW_TOP] + n->box.padding[VIEW_TOP];
    double radii[4][2];
    view_corner_radii(n, radii);
    const unsigned h_edge[] = {VIEW_LEFT, VIEW_RIGHT, VIEW_RIGHT, VIEW_LEFT};
    const unsigned v_edge[] = {VIEW_TOP, VIEW_TOP, VIEW_BOTTOM, VIEW_BOTTOM};
    bool rounded = false;
    for (unsigned i = 0; i < 4; ++i) {
        radii[i][0] = fmax(0.0, radii[i][0] - n->box.border[h_edge[i]] - n->box.padding[h_edge[i]]);
        radii[i][1] = fmax(0.0, radii[i][1] - n->box.border[v_edge[i]] - n->box.padding[v_edge[i]]);
        if (radii[i][0] > 0.0 || radii[i][1] > 0.0) rounded = true;
    }

    AsterDrawNode *group = parent;
    if (rounded) {
        AsterPathCommand cmds[10];
        size_t cnt = view_round_rect(cmds, x, y, cw, ch, radii);
        AsterPath *cp = NULL;
        status = aster_path_create(v->graphics, &cp);
        if (status == ASTER_OK) status = aster_path_set(cp, cmds, cnt);
        if (status == ASTER_OK) status = aster_draw_group(v->graphics, &group);
        if (status == ASTER_OK) status = aster_draw_append(parent, group);
        if (status == ASTER_OK) status = aster_draw_clip(group, cp, ASTER_FILL_NONZERO);
        if (status != ASTER_OK) return status;
    }

    AsterImage *img = NULL;
    AsterDrawNode *draw = NULL;
    status = aster_image_create(v->graphics, vi->pw, vi->ph, &img);
    if (status == ASTER_OK) status = aster_image_update(img, vi->pixels, vi->pw);
    if (status == ASTER_OK) status = aster_draw_image(v->graphics, img, &draw);
    if (status == ASTER_OK) {
        AsterTransform xf = {
            (float)(cw / (double)vi->pw), 0.0f,
            0.0f, (float)(ch / (double)vi->ph),
            (float)x, (float)y
        };
        status = aster_draw_transform(draw, xf);
    }
    if (status == ASTER_OK) status = aster_draw_append(group, draw);
    return status;
}

/* ---------------- Input, drag capture, wheel, keyboard & IME routing ---------------- */

static AsterView *iframe_child_view(AsterNode *node)
{
    if (!node || !dom_is(node, "iframe") || !node->iframe || node->iframe->detaching) return NULL;
    ViewIframe *vi = (ViewIframe *)node->iframe->view_state;
    return vi ? vi->child_view : NULL;
}

bool view_iframe_to_local(AsterView *v, AsterNode *iframe_node, double vx, double vy, double *lx, double *ly)
{
    if (!v || !iframe_node || !iframe_node->view_slot || iframe_node->view_slot > v->count) return false;
    uint32_t idx = iframe_node->view_slot - 1;
    const ViewNode *n = &v->nodes[idx];
    if (!view_node_real(n) || n->node != iframe_node) return false;
    double px = vx, py = vy;
    if (!view_local_point(v, idx, &px, &py)) return false;
    *lx = px - (n->x + n->box.border[VIEW_LEFT] + n->box.padding[VIEW_LEFT]);
    *ly = py - (n->y + n->box.border[VIEW_TOP] + n->box.padding[VIEW_TOP]);
    return true;
}

AsterStatus view_iframe_forward_pointer(AsterView *v, AsterNode *iframe_node, const AsterInput *e)
{
    AsterView *cv = iframe_child_view(iframe_node);
    if (!cv) return ASTER_OK;
    AsterInput local = *e;
    if (e->type != ASTER_POINTER_LEAVE_VIEW && e->type != ASTER_POINTER_ENTER_VIEW) {
        double lx = 0, ly = 0;
        if (view_iframe_to_local(v, iframe_node, e->x, e->y, &lx, &ly)) {
            local.x = (float)lx;
            local.y = (float)ly;
        }
    }
    AsterStatus st = view_input(cv, &local);
    if (iframe_node->iframe) dom_iframe_notify_view_dirty(iframe_node->iframe);
    return st;
}

AsterStatus view_iframe_forward_wheel(AsterView *v, AsterNode *iframe_node, const AsterInput *e)
{
    AsterView *cv = iframe_child_view(iframe_node);
    if (!cv) return ASTER_OK;
    AsterInput local = *e;
    double lx = 0, ly = 0;
    if (view_iframe_to_local(v, iframe_node, e->x, e->y, &lx, &ly)) {
        local.x = (float)lx;
        local.y = (float)ly;
    }
    AsterStatus st = view_input(cv, &local);
    if (iframe_node->iframe) dom_iframe_notify_view_dirty(iframe_node->iframe);
    return st;
}

AsterStatus view_iframe_forward_key_or_text(AsterView *v, const AsterInput *e, bool *handled)
{
    *handled = false;
    if (!v || !v->focused_iframe || v->focus != v->focused_iframe) return ASTER_OK;
    AsterView *cv = iframe_child_view(v->focused_iframe);
    if (!cv) return ASTER_OK;
    *handled = true;
    AsterStatus st = view_input(cv, e);
    if (v->focused_iframe && v->focused_iframe->iframe)
        dom_iframe_notify_view_dirty(v->focused_iframe->iframe);
    return st;
}

void view_iframe_install_hooks(AsterView *v, const AsterViewConfig *config)
{
    if (!v || !v->document || !config) return;
    v->configured_backend = config->backend;
    v->iframe_register_host_fonts = config->register_host_fonts;
    v->iframe_host_fonts_context = config->host_fonts_context;
    v->iframe_fonts_count = 0;
    if (config->font_count && config->fonts) {
        size_t n = config->font_count > 32 ? 32 : config->font_count;
        for (size_t i = 0; i < n; ++i) {
            const AsterViewFont *src = &config->fonts[i];
            AsterViewFont *dst = &v->iframe_fonts[i];
            *dst = *src;
            if (src->path) {
                size_t l = strlen(src->path) + 1;
                char *copy = aster_allocate(v->owner, l);
                if (copy) { memcpy(copy, src->path, l); dst->path = copy; }
                else dst->path = NULL;
            }
            if (src->family) {
                size_t l = strlen(src->family) + 1;
                char *copy = aster_allocate(v->owner, l);
                if (copy) { memcpy(copy, src->family, l); dst->family = copy; }
                else dst->family = NULL;
            }
            ++v->iframe_fonts_count;
        }
    }
    v->document->view_detach_iframe = view_iframe_detach_hook;
    v->document->view_iframe_dirty = view_iframe_dirty_hook;
}

void view_iframe_destroy_all(AsterView *v)
{
    if (!v || !v->document) return;
    v->focused_iframe = NULL;
    for (DomIframe *f = v->document->iframes; f; f = f->next) {
        if (f->view_state) {
            destroy_view_iframe((ViewIframe *)f->view_state);
            f->view_state = NULL;
        }
    }
    v->document->view_detach_iframe = NULL;
    v->document->view_iframe_dirty = NULL;
    for (size_t i = 0; i < v->iframe_fonts_count; ++i) {
        aster_free(v->owner, (void *)v->iframe_fonts[i].path);
        aster_free(v->owner, (void *)v->iframe_fonts[i].family);
    }
    v->iframe_fonts_count = 0;
}

#endif
