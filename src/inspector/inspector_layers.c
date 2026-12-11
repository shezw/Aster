/* Aster | A S T E R | Remote Inspector Compositor Layers domain | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include <string.h>

static const char *layer_kind_str(ViewLayerKind kind)
{
    switch (kind) {
    case VIEW_LAYER_CONTENT:        return "content";
    case VIEW_LAYER_SOLID_COLOR:    return "solid_color";
    case VIEW_LAYER_DIRECT_TEXTURE: return "direct_texture";
    case VIEW_LAYER_SCROLL_WINDOW:  return "scroll_window";
    default: return "unknown";
    }
}

static const char *policy_str(uint8_t p)
{
    switch (p) {
    case ASTER_LAYER_FORCE: return "force";
    case ASTER_LAYER_NONE:  return "none";
    case ASTER_LAYER_PAGE:  return "page";
    default: return "auto";
    }
}

static void write_px_rect(InsJsonWriter *w, AsterPixelRect r)
{
    ins_jw_obj_begin(w);
    ins_jw_key(w, "x"); ins_jw_u64(w, r.x);
    ins_jw_key(w, "y"); ins_jw_u64(w, r.y);
    ins_jw_key(w, "width"); ins_jw_u64(w, r.width);
    ins_jw_key(w, "height"); ins_jw_u64(w, r.height);
    ins_jw_obj_end(w);
}

void ins_write_layers_tree(AsterInspector *ins, InsJsonWriter *w)
{
    AsterView *v = ins->view;
    ViewLayerCompTelemetry tel = view_layer_comp_telemetry(v);
    AsterCompositorStats cs = aster_view_compositor_stats(v);

    ViewLayerSnap snaps[16];
    size_t layer_cnt = view_layer_comp_snapshot(v, snaps, 16u);

    ins_jw_obj_begin(w);

    ins_jw_key(w, "telemetry");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "layerCount"); ins_jw_u64(w, tel.layer_count);
    ins_jw_key(w, "solidLayers"); ins_jw_u64(w, tel.solid_layers);
    ins_jw_key(w, "directLayers"); ins_jw_u64(w, tel.direct_layers);
    ins_jw_key(w, "scrollWindowLayers"); ins_jw_u64(w, tel.scroll_window_layers);
    ins_jw_key(w, "scrollWindowHits"); ins_jw_u64(w, tel.scroll_window_hits);
    ins_jw_key(w, "scrollWindowStrips"); ins_jw_u64(w, tel.scroll_window_strips);
    ins_jw_key(w, "policyForced"); ins_jw_u64(w, tel.policy_forced_layers);
    ins_jw_key(w, "policyBlocked"); ins_jw_u64(w, tel.policy_blocked_layers);
    ins_jw_key(w, "surfaceHits"); ins_jw_u64(w, tel.surface_hits);
    ins_jw_key(w, "surfaceRenders"); ins_jw_u64(w, tel.surface_renders);
    ins_jw_key(w, "fastBaseSnapshots"); ins_jw_u64(w, tel.fast_base_snapshots);
    ins_jw_key(w, "occludedSkips"); ins_jw_u64(w, tel.occluded_skips);
    ins_jw_key(w, "liveBytes"); ins_jw_u64(w, tel.live_bytes);
    ins_jw_key(w, "budgetBytes"); ins_jw_u64(w, view_layer_comp_budget(&v->compositor));
    ins_jw_obj_end(w);

    ins_jw_key(w, "compositorStats");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "liveBytes"); ins_jw_u64(w, cs.live_bytes);
    ins_jw_key(w, "peakBytes"); ins_jw_u64(w, cs.peak_bytes);
    ins_jw_key(w, "layerBytes"); ins_jw_u64(w, cs.layer_bytes);
    ins_jw_key(w, "resourceBytes"); ins_jw_u64(w, cs.resource_bytes);
    ins_jw_key(w, "evictions"); ins_jw_u64(w, cs.evictions);
    ins_jw_key(w, "groupCaptures"); ins_jw_u64(w, cs.group_captures);
    ins_jw_key(w, "groupReuses"); ins_jw_u64(w, cs.group_reuses);
    ins_jw_key(w, "layerCaptures"); ins_jw_u64(w, cs.layer_captures);
    ins_jw_key(w, "layerReuses"); ins_jw_u64(w, cs.layer_reuses);
    ins_jw_obj_end(w);

    ins_jw_key(w, "layers");
    ins_jw_arr_begin(w);
    for (size_t i = 0; i < layer_cnt && i < 16u; ++i) {
        const ViewLayerSnap *L = &snaps[i];
        ins_jw_obj_begin(w);
        ins_jw_key(w, "index"); ins_jw_u64(w, i);
        ins_jw_key(w, "kind"); ins_jw_str(w, layer_kind_str(L->kind));
        ins_jw_key(w, "isBase"); ins_jw_bool(w, L->is_base);
        ins_jw_key(w, "ownerNodeId");
        if (L->owner) ins_jw_u64(w, ins_node_id(ins, L->owner)); else ins_jw_null(w);
        ins_jw_key(w, "ownerHint"); ins_write_node_hint(w, L->owner);
        ins_jw_key(w, "screenRect"); write_px_rect(w, L->screen_rect);
        ins_jw_key(w, "originX"); ins_jw_i64(w, L->origin_x);
        ins_jw_key(w, "originY"); ins_jw_i64(w, L->origin_y);
        ins_jw_key(w, "surfaceWidth"); ins_jw_u64(w, L->surf_w);
        ins_jw_key(w, "surfaceHeight"); ins_jw_u64(w, L->surf_h);
        ins_jw_key(w, "bytes"); ins_jw_u64(w, L->bytes);
        ins_jw_key(w, "opacity"); ins_jw_u64(w, L->opacity);
        ins_jw_key(w, "opaque"); ins_jw_bool(w, L->opaque);
        ins_jw_key(w, "skipOccluded"); ins_jw_bool(w, L->skip_occluded);
        ins_jw_key(w, "surfaceHit"); ins_jw_bool(w, L->surface_hit);
        ins_jw_key(w, "hwBacked"); ins_jw_bool(w, L->hw_backed);
        ins_jw_key(w, "policy"); ins_jw_str(w, policy_str(L->policy));
        ins_jw_key(w, "contentHash"); ins_jw_u64(w, L->content_hash);
        ins_jw_obj_end(w);
    }
    ins_jw_arr_end(w);

    /* --aster-item: card/static texture cache entries */
    ViewAsterCacheSnap csnaps[32];
    size_t ctotal = view_aster_cache_snapshot(&v->compositor, csnaps, 32u);
    size_t cshown = ctotal < 32u ? ctotal : 32u;
    ins_jw_key(w, "asterCache");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "totalEntries"); ins_jw_u64(w, ctotal);
    ins_jw_key(w, "liveBytes"); ins_jw_u64(w, v->compositor.aster_bytes);
    ins_jw_key(w, "entries");
    ins_jw_arr_begin(w);
    for (size_t i = 0; i < cshown; ++i) {
        const ViewAsterCacheSnap *e = &csnaps[i];
        ins_jw_obj_begin(w);
        ins_jw_key(w, "ownerNodeId");
        if (e->owner) ins_jw_u64(w, ins_node_id(ins, e->owner)); else ins_jw_null(w);
        ins_jw_key(w, "ownerHint"); ins_write_node_hint(w, e->owner);
        ins_jw_key(w, "kind"); ins_jw_str(w, e->kind == ASTER_ITEM_CARD ? "card" : (e->kind == ASTER_ITEM_STATIC ? "static" : "other"));
        ins_jw_key(w, "surfaceMode"); ins_jw_str(w, e->surface_mode == ASTER_SURFACE_HW ? "hw" : (e->surface_mode == ASTER_SURFACE_CPU ? "cpu" : "auto"));
        ins_jw_key(w, "hwBacked"); ins_jw_bool(w, e->hw_backed);
        ins_jw_key(w, "spliced"); ins_jw_bool(w, e->spliced);
        ins_jw_key(w, "directInScene"); ins_jw_bool(w, e->direct_in_scene);
        ins_jw_key(w, "bytes"); ins_jw_u64(w, e->bytes);
        ins_jw_key(w, "box");
        ins_jw_obj_begin(w);
        ins_jw_key(w, "x"); ins_jw_f64(w, e->box_x);
        ins_jw_key(w, "y"); ins_jw_f64(w, e->box_y);
        ins_jw_key(w, "width"); ins_jw_f64(w, e->box_w);
        ins_jw_key(w, "height"); ins_jw_f64(w, e->box_h);
        ins_jw_obj_end(w);
        ins_jw_obj_end(w);
    }
    ins_jw_arr_end(w);
    ins_jw_obj_end(w);

    /* Last frame damage / present reasons */
    ins_jw_key(w, "damage");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "buildReason"); ins_jw_str(w, v->build_reason ? v->build_reason : "-");
    ins_jw_key(w, "renderReason"); ins_jw_str(w, v->render_reason ? v->render_reason : "-");
    ins_jw_key(w, "presentRegions");
    ins_jw_arr_begin(w);
    const AsterPixelRect *areas = NULL;
    size_t acnt = aster_view_present_regions(v, &areas);
    for (size_t i = 0; i < acnt; ++i) write_px_rect(w, areas[i]);
    ins_jw_arr_end(w);
    ins_jw_obj_end(w);

    ins_jw_obj_end(w);
}

bool ins_handle_layers(AsterInspector *ins, const char *method, const InsJsonVal *params,
                       InsJsonWriter *w, int *err_code, const char **err_msg)
{
    (void)params;
    (void)err_code;
    (void)err_msg;
    if (strcmp(method, "Layers.getTree") == 0) {
        ins_write_layers_tree(ins, w);
        return true;
    }
    return false;
}
