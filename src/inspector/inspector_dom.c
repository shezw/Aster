/* Aster | A S T E R | Remote Inspector DOM & CSS domain | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include "computed_value.h"
#include <stdlib.h>
#include <string.h>

static const char *aster_container_name(uint8_t v)
{
    switch (v) {
    case ASTER_CONTAINER_VIEWPORT: return "viewport";
    case ASTER_CONTAINER_STRIP_X:  return "strip-x";
    case ASTER_CONTAINER_STRIP_Y:  return "strip-y";
    case ASTER_CONTAINER_BOUNDARY: return "boundary";
    default: return "none";
    }
}

static const char *aster_item_name(uint8_t v)
{
    switch (v) {
    case ASTER_ITEM_CARD:   return "card";
    case ASTER_ITEM_STATIC: return "static";
    default: return "none";
    }
}

static const char *aster_layer_name(uint8_t v)
{
    switch (v) {
    case ASTER_LAYER_FORCE: return "force";
    case ASTER_LAYER_NONE:  return "none";
    case ASTER_LAYER_PAGE:  return "page";
    default: return "auto";
    }
}

static const char *aster_surface_name(uint8_t v)
{
    switch (v) {
    case ASTER_SURFACE_HW:  return "hw";
    case ASTER_SURFACE_CPU: return "cpu";
    default: return "auto";
    }
}

static const char *aster_isolation_name(uint8_t v)
{
    switch (v) {
    case ASTER_ISOLATION_LAYOUT: return "layout";
    case ASTER_ISOLATION_PAINT:  return "paint";
    case ASTER_ISOLATION_STRICT: return "strict";
    default: return "none";
    }
}

static void write_aster_hints(InsJsonWriter *w, const CssAsterHints *h)
{
    ins_jw_obj_begin(w);
    ins_jw_key(w, "container"); ins_jw_str(w, aster_container_name(h->container));
    ins_jw_key(w, "item"); ins_jw_str(w, aster_item_name(h->item));
    ins_jw_key(w, "layer"); ins_jw_str(w, aster_layer_name(h->layer));
    ins_jw_key(w, "surface"); ins_jw_str(w, aster_surface_name(h->surface));
    ins_jw_key(w, "isolation"); ins_jw_str(w, aster_isolation_name(h->isolation));
    ins_jw_key(w, "scrollPolicy"); ins_jw_u64(w, h->scroll_policy);
    ins_jw_key(w, "prefetch"); ins_jw_u64(w, h->prefetch);
    ins_jw_key(w, "cacheBudget"); ins_jw_u64(w, h->cache_budget);
    ins_jw_obj_end(w);
}

static bool has_any_aster_hint(const CssAsterHints *h)
{
    return h && (h->container || h->item || h->layer || h->surface || h->isolation ||
                 h->scroll_policy || h->prefetch || h->cache_budget);
}

static void write_rect(InsJsonWriter *w, AsterRect r)
{
    ins_jw_obj_begin(w);
    ins_jw_key(w, "x"); ins_jw_f64(w, r.x);
    ins_jw_key(w, "y"); ins_jw_f64(w, r.y);
    ins_jw_key(w, "width"); ins_jw_f64(w, r.width);
    ins_jw_key(w, "height"); ins_jw_f64(w, r.height);
    ins_jw_obj_end(w);
}

typedef struct {
    AsterInspector *ins;
    uint32_t max_depth;
    uint32_t max_nodes;
    uint32_t emitted;
    bool include_text;
    bool include_box;
    bool include_hints;
    bool truncated;
} DomWalkOpt;

static void write_dom_node(DomWalkOpt *opt, AsterNode *node, uint32_t depth, InsJsonWriter *w)
{
    ++opt->emitted;
    AsterView *v = opt->ins->view;
    AsterNodeType nt = aster_node_type(node);
    uint32_t nid = ins_node_id(opt->ins, node);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, nid);
    ins_jw_key(w, "nodeType"); ins_jw_u64(w, (uint64_t)nt);

    if (nt == ASTER_NODE_ELEMENT) {
        ins_jw_key(w, "tag"); ins_jw_str(w, aster_node_name(node));
        size_t ac = aster_node_attribute_count(node);
        if (ac > 0) {
            ins_jw_key(w, "attributes");
            ins_jw_obj_begin(w);
            for (size_t i = 0; i < ac && i < 32u; ++i) {
                AsterAttributeView av = aster_node_attribute_at(node, i);
                if (!av.name) continue;
                ins_jw_key(w, av.name);
                size_t len = av.value.length > 256u ? 256u : av.value.length;
                ins_jw_strn(w, av.value.data, len);
            }
            ins_jw_obj_end(w);
        }
    } else if (nt == ASTER_NODE_TEXT || nt == ASTER_NODE_COMMENT) {
        AsterStringView sv = aster_node_data(node);
        size_t len = sv.length > 160u ? 160u : sv.length;
        ins_jw_key(w, "text"); ins_jw_strn(w, sv.data, len);
    } else if (nt == ASTER_NODE_DOCUMENT) {
        ins_jw_key(w, "tag"); ins_jw_str(w, "#document");
    }

    if (node->view_slot > 0 && node->view_slot <= v->count) {
        const ViewNode *vn = &v->nodes[node->view_slot - 1u];
        ins_jw_key(w, "viewSlot"); ins_jw_u64(w, node->view_slot - 1u);
        if (opt->include_box && vn->laid_out) {
            AsterRect r = {
                vn->x, vn->y,
                view_box_border_width(&vn->box),
                view_box_border_height(&vn->box)
            };
            ins_jw_key(w, "box");
            write_rect(w, r);
        }
        if (opt->include_hints && vn->style && has_any_aster_hint(&vn->style->aster)) {
            ins_jw_key(w, "asterHints");
            write_aster_hints(w, &vn->style->aster);
        }
    }

    size_t child_total = 0;
    for (AsterNode *ch = aster_node_first_child(node); ch; ch = aster_node_next_sibling(ch)) {
        if (!opt->include_text && aster_node_type(ch) == ASTER_NODE_TEXT) continue;
        ++child_total;
    }
    ins_jw_key(w, "childCount"); ins_jw_u64(w, child_total);

    if (depth < opt->max_depth && child_total > 0) {
        ins_jw_key(w, "children");
        ins_jw_arr_begin(w);
        for (AsterNode *ch = aster_node_first_child(node); ch; ch = aster_node_next_sibling(ch)) {
            if (!opt->include_text && aster_node_type(ch) == ASTER_NODE_TEXT) continue;
            if (opt->emitted >= opt->max_nodes) { opt->truncated = true; break; }
            write_dom_node(opt, ch, depth + 1u, w);
        }
        ins_jw_arr_end(w);
    }
    ins_jw_obj_end(w);
}

static bool handle_dom_get_document(AsterInspector *ins, const InsJsonVal *params,
                                    InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    if (!v || !v->document) { *err_code = -32001; *err_msg = "no document"; return true; }
    (void)aster_view_update(v);

    AsterNode *root = aster_document_node(v->document);
    int64_t req_id = 0;
    if (ins_jp_i64(ins_jp_get(params, "rootNodeId"), &req_id) && req_id > 0) {
        root = ins_resolve_node(ins, (uint32_t)req_id);
        if (!root) { *err_code = -32004; *err_msg = "nodeId not found"; return true; }
    }

    int64_t depth = 4, max_nodes = 512;
    bool include_text = false, include_box = true, include_hints = true;
    (void)ins_jp_i64(ins_jp_get(params, "depth"), &depth);
    (void)ins_jp_i64(ins_jp_get(params, "maxNodes"), &max_nodes);
    (void)ins_jp_bool(ins_jp_get(params, "includeText"), &include_text);
    (void)ins_jp_bool(ins_jp_get(params, "includeBox"), &include_box);
    (void)ins_jp_bool(ins_jp_get(params, "includeAsterHints"), &include_hints);
    if (depth < 0) depth = 0;
    if (depth > 32) depth = 32;
    if (max_nodes < 1) max_nodes = 1;
    if (max_nodes > 4096) max_nodes = 4096;

    DomWalkOpt opt = {
        .ins = ins,
        .max_depth = (uint32_t)depth,
        .max_nodes = (uint32_t)max_nodes,
        .emitted = 0,
        .include_text = include_text,
        .include_box = include_box,
        .include_hints = include_hints,
        .truncated = false
    };

    ins_jw_obj_begin(w);
    ins_jw_key(w, "root");
    write_dom_node(&opt, root, 0, w);
    ins_jw_key(w, "emitted"); ins_jw_u64(w, opt.emitted);
    ins_jw_key(w, "truncated"); ins_jw_bool(w, opt.truncated);
    ins_jw_key(w, "totalNodes"); ins_jw_u64(w, aster_document_node_count(v->document));
    ins_jw_obj_end(w);
    return true;
}

static bool handle_dom_query(AsterInspector *ins, bool all, const InsJsonVal *params,
                             InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    if (!v || !v->document) { *err_code = -32001; *err_msg = "no document"; return true; }
    const char *sel_str = NULL;
    size_t sel_len = 0;
    if (!ins_jp_str(ins_jp_get(params, "selector"), &sel_str, &sel_len) || !sel_len) {
        *err_code = -32602; *err_msg = "selector required"; return true;
    }
    AsterNode *root = aster_document_node(v->document);
    int64_t req_id = 0;
    if (ins_jp_i64(ins_jp_get(params, "rootNodeId"), &req_id) && req_id > 0) {
        root = ins_resolve_node(ins, (uint32_t)req_id);
        if (!root) { *err_code = -32004; *err_msg = "rootNodeId not found"; return true; }
    }
    int64_t limit = 64;
    (void)ins_jp_i64(ins_jp_get(params, "limit"), &limit);
    if (limit < 1) limit = 1;
    if (limit > 512) limit = 512;

    AsterSelector *sel = NULL;
    AsterStatus st = aster_selector_compile(v->owner, sel_str, sel_len, &sel);
    if (st != ASTER_OK || !sel) {
        *err_code = -32602; *err_msg = "invalid CSS selector"; return true;
    }

    AsterSelectorContext sctx = { .scope = root };
    ins_jw_obj_begin(w);
    if (all) {
        ins_jw_key(w, "nodeIds");
        ins_jw_arr_begin(w);
    }
    uint32_t found = 0;
    uint32_t first_id = 0;
    AsterNode *first_node = NULL;
    for (AsterNode *n = root->first; n; ) {
        if (aster_node_type(n) == ASTER_NODE_ELEMENT && aster_selector_matches(sel, n, &sctx)) {
            uint32_t nid = ins_node_id(ins, n);
            if (!first_node) { first_node = n; first_id = nid; }
            ++found;
            if (all) {
                ins_jw_u64(w, nid);
                if (found >= (uint32_t)limit) break;
            } else {
                break;
            }
        }
        if (n->first) { n = n->first; continue; }
        while (n != root && !n->next) n = n->parent;
        if (n == root) break;
        n = n->next;
    }
    aster_selector_destroy(sel);

    if (all) {
        ins_jw_arr_end(w);
        ins_jw_key(w, "count"); ins_jw_u64(w, found);
    } else {
        ins_jw_key(w, "nodeId");
        if (first_id) ins_jw_u64(w, first_id); else ins_jw_null(w);
        ins_jw_key(w, "hint");
        ins_write_node_hint(w, first_node);
    }
    ins_jw_obj_end(w);
    return true;
}

static bool handle_dom_box_model(AsterInspector *ins, const InsJsonVal *params,
                                 InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    int64_t nid = 0;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0) {
        *err_code = -32602; *err_msg = "nodeId required"; return true;
    }
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node) { *err_code = -32004; *err_msg = "nodeId not found"; return true; }
    (void)aster_view_update(v);

    AsterRect rect = {0};
    (void)aster_view_node_rect(v, node, &rect);
    AsterScrollMetrics sm = {0};
    (void)aster_view_scroll_metrics(v, node, &sm);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, (uint64_t)nid);
    ins_jw_key(w, "hint"); ins_write_node_hint(w, node);
    ins_jw_key(w, "viewportRect"); write_rect(w, rect);
    ins_jw_key(w, "scroll");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "x"); ins_jw_f64(w, sm.x);
    ins_jw_key(w, "y"); ins_jw_f64(w, sm.y);
    ins_jw_key(w, "width"); ins_jw_f64(w, sm.width);
    ins_jw_key(w, "height"); ins_jw_f64(w, sm.height);
    ins_jw_obj_end(w);

    if (node->view_slot > 0 && node->view_slot <= v->count) {
        const ViewNode *vn = &v->nodes[node->view_slot - 1u];
        ins_jw_key(w, "laidOut"); ins_jw_bool(w, vn->laid_out);
        ins_jw_key(w, "deferredCardLayout"); ins_jw_bool(w, vn->deferred_card_layout);
        ins_jw_key(w, "paintOrder"); ins_jw_u64(w, vn->paint_order);
        ins_jw_key(w, "stackContext"); ins_jw_u64(w, vn->stack_context);
        ins_jw_key(w, "documentPos");
        ins_jw_obj_begin(w);
        ins_jw_key(w, "x"); ins_jw_f64(w, vn->x);
        ins_jw_key(w, "y"); ins_jw_f64(w, vn->y);
        ins_jw_obj_end(w);
        ins_jw_key(w, "content");
        ins_jw_obj_begin(w);
        ins_jw_key(w, "width"); ins_jw_f64(w, vn->box.content_width);
        ins_jw_key(w, "height"); ins_jw_f64(w, vn->box.content_height);
        ins_jw_obj_end(w);
        ins_jw_key(w, "padding");
        ins_jw_arr_begin(w);
        ins_jw_f64(w, vn->box.padding[VIEW_TOP]); ins_jw_f64(w, vn->box.padding[VIEW_RIGHT]);
        ins_jw_f64(w, vn->box.padding[VIEW_BOTTOM]); ins_jw_f64(w, vn->box.padding[VIEW_LEFT]);
        ins_jw_arr_end(w);
        ins_jw_key(w, "border");
        ins_jw_arr_begin(w);
        ins_jw_f64(w, vn->box.border[VIEW_TOP]); ins_jw_f64(w, vn->box.border[VIEW_RIGHT]);
        ins_jw_f64(w, vn->box.border[VIEW_BOTTOM]); ins_jw_f64(w, vn->box.border[VIEW_LEFT]);
        ins_jw_arr_end(w);
        ins_jw_key(w, "margin");
        ins_jw_arr_begin(w);
        ins_jw_f64(w, vn->box.margin[VIEW_TOP]); ins_jw_f64(w, vn->box.margin[VIEW_RIGHT]);
        ins_jw_f64(w, vn->box.margin[VIEW_BOTTOM]); ins_jw_f64(w, vn->box.margin[VIEW_LEFT]);
        ins_jw_arr_end(w);
        if (vn->transform) {
            ins_jw_key(w, "transform");
            ins_jw_arr_begin(w);
            ins_jw_f64(w, vn->transform->a); ins_jw_f64(w, vn->transform->b);
            ins_jw_f64(w, vn->transform->c); ins_jw_f64(w, vn->transform->d);
            ins_jw_f64(w, vn->transform->e); ins_jw_f64(w, vn->transform->f);
            ins_jw_arr_end(w);
        }
    } else {
        ins_jw_key(w, "laidOut"); ins_jw_bool(w, false);
    }
    ins_jw_obj_end(w);
    return true;
}

typedef struct {
    AsterInspector *ins;
    InsJsonWriter *w;
    uint32_t count;
} HitVisitCtx;

static bool hit_visitor(void *ctx, AsterNode *node)
{
    HitVisitCtx *hc = ctx;
    if (hc->count >= 32u) return false;
    ins_jw_obj_begin(hc->w);
    ins_jw_key(hc->w, "nodeId"); ins_jw_u64(hc->w, ins_node_id(hc->ins, node));
    ins_jw_key(hc->w, "hint"); ins_write_node_hint(hc->w, node);
    ins_jw_obj_end(hc->w);
    ++hc->count;
    return true;
}

static bool handle_dom_hit_test(AsterInspector *ins, const InsJsonVal *params,
                                InsJsonWriter *w, int *err_code, const char **err_msg)
{
    double x = 0, y = 0;
    if (!ins_jp_f64(ins_jp_get(params, "x"), &x) || !ins_jp_f64(ins_jp_get(params, "y"), &y)) {
        *err_code = -32602; *err_msg = "x and y required"; return true;
    }
    HitVisitCtx hc = { .ins = ins, .w = w, .count = 0 };
    ins_jw_obj_begin(w);
    ins_jw_key(w, "hits");
    ins_jw_arr_begin(w);
    (void)aster_view_hit_nodes(ins->view, x, y, hit_visitor, &hc);
    ins_jw_arr_end(w);
    ins_jw_key(w, "count"); ins_jw_u64(w, hc.count);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_css_get_computed(AsterInspector *ins, const InsJsonVal *params,
                                    InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    int64_t nid = 0;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0) {
        *err_code = -32602; *err_msg = "nodeId required"; return true;
    }
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node) { *err_code = -32004; *err_msg = "nodeId not found"; return true; }
    (void)aster_view_update(v);

    const CssComputed *style = NULL;
    AsterStatus st = css_document_style_get(v->styles, node, &style);
    if (st != ASTER_OK || !style) {
        *err_code = -32004; *err_msg = "computed style unavailable"; return true;
    }

    const InsJsonVal *req_props = ins_jp_get(params, "properties");
    bool non_default_only = false;
    (void)ins_jp_bool(ins_jp_get(params, "nonDefaultOnly"), &non_default_only);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, (uint64_t)nid);
    ins_jw_key(w, "hint"); ins_write_node_hint(w, node);
    ins_jw_key(w, "styleVersion"); ins_jw_u64(w, css_document_style_version(node));
    ins_jw_key(w, "visualStyleVersion"); ins_jw_u64(w, css_document_visual_style_version(node));
    ins_jw_key(w, "asterHints"); write_aster_hints(w, &style->aster);

    /* Inline style attribute text if present */
    bool has_inline = false;
    AsterStringView inline_attr = aster_node_attribute(node, "style", &has_inline);
    ins_jw_key(w, "inlineStyle");
    if (has_inline) ins_jw_strn(w, inline_attr.data, inline_attr.length);
    else ins_jw_str(w, "");

    ins_jw_key(w, "properties");
    ins_jw_obj_begin(w);
    if (req_props && req_props->kind == INS_JV_ARRAY && req_props->count > 0) {
        for (size_t i = 0; i < req_props->count; ++i) {
            const char *pname = NULL;
            size_t plen = 0;
            if (!ins_jp_str(req_props->items[i], &pname, &plen) || !plen) continue;
            HtmlBuffer hb = {0};
            if (css_computed_serialize(style, (AsterStringView){ pname, plen }, NULL, NULL, &hb) == ASTER_OK) {
                ins_jw_key(w, pname);
                ins_jw_strn(w, hb.data ? hb.data : "", hb.length);
            }
            html_buffer_free(v->owner, &hb);
        }
    } else {
        static const char *const default_subset[] = {
            "display", "position", "visibility", "opacity", "z-index",
            "width", "height", "box-sizing", "overflow-x", "overflow-y",
            "flex-direction", "justify-content", "align-items",
            "color", "background-color", "font-family", "font-size", "font-weight",
            "line-height", "margin-top", "margin-right", "margin-bottom", "margin-left",
            "padding-top", "padding-right", "padding-bottom", "padding-left",
            "border-radius", "transform", "will-change", "contain", "filter", "backdrop-filter"
        };
        if (non_default_only) {
            for (CssProperty p = 0; p < CSS_LONGHAND_COUNT; ++p) {
                const char *pname = css_property_name(p);
                if (!pname || !pname[0]) continue;
                HtmlBuffer hb = {0};
                if (css_computed_serialize(style, (AsterStringView){ pname, strlen(pname) }, NULL, NULL, &hb) == ASTER_OK) {
                    const char *init = css_property_initial(p);
                    const char *val = hb.data ? hb.data : "";
                    if (!init || strcmp(val, init) != 0) {
                        ins_jw_key(w, pname);
                        ins_jw_strn(w, val, hb.length);
                    }
                }
                html_buffer_free(v->owner, &hb);
            }
        } else {
            for (size_t i = 0; i < sizeof(default_subset) / sizeof(default_subset[0]); ++i) {
                const char *pname = default_subset[i];
                HtmlBuffer hb = {0};
                if (css_computed_serialize(style, (AsterStringView){ pname, strlen(pname) }, NULL, NULL, &hb) == ASTER_OK) {
                    ins_jw_key(w, pname);
                    ins_jw_strn(w, hb.data ? hb.data : "", hb.length);
                }
                html_buffer_free(v->owner, &hb);
            }
        }
    }
    ins_jw_obj_end(w);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_css_set_inline(AsterInspector *ins, const InsJsonVal *params,
                                  InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    int64_t nid = 0;
    const char *prop = NULL, *val = NULL;
    size_t prop_len = 0, val_len = 0;
    bool important = false;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0 ||
        !ins_jp_str(ins_jp_get(params, "property"), &prop, &prop_len) || !prop_len ||
        !ins_jp_str(ins_jp_get(params, "value"), &val, &val_len)) {
        *err_code = -32602; *err_msg = "nodeId, property, and value required"; return true;
    }
    (void)ins_jp_bool(ins_jp_get(params, "important"), &important);
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node || aster_node_type(node) != ASTER_NODE_ELEMENT) {
        *err_code = -32004; *err_msg = "element nodeId not found"; return true;
    }
    bool used = false;
    AsterStatus st = css_document_inline_set(v->styles, node,
                                             (AsterStringView){ prop, prop_len },
                                             (AsterStringView){ val, val_len },
                                             important, &used);
    if (st != ASTER_OK) {
        *err_code = -32000; *err_msg = aster_status_string(st); return true;
    }
    (void)aster_view_update(v);
    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, (uint64_t)nid);
    ins_jw_key(w, "applied"); ins_jw_bool(w, used);
    ins_jw_key(w, "styleVersion"); ins_jw_u64(w, css_document_style_version(node));
    ins_jw_obj_end(w);
    return true;
}

static bool handle_dom_set_attribute(AsterInspector *ins, const InsJsonVal *params,
                                     InsJsonWriter *w, int *err_code, const char **err_msg)
{
    int64_t nid = 0;
    const char *name = NULL, *val = NULL;
    size_t nlen = 0, vlen = 0;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0 ||
        !ins_jp_str(ins_jp_get(params, "name"), &name, &nlen) || !nlen) {
        *err_code = -32602; *err_msg = "nodeId and name required"; return true;
    }
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node || aster_node_type(node) != ASTER_NODE_ELEMENT) {
        *err_code = -32004; *err_msg = "element nodeId not found"; return true;
    }
    const InsJsonVal *vv = ins_jp_get(params, "value");
    AsterStatus st;
    if (!vv || vv->kind == INS_JV_NULL) {
        st = aster_node_remove_attribute(node, name);
    } else if (ins_jp_str(vv, &val, &vlen)) {
        st = aster_node_set_attribute(node, name, val, vlen);
    } else {
        *err_code = -32602; *err_msg = "value must be string or null"; return true;
    }
    if (st != ASTER_OK) { *err_code = -32000; *err_msg = aster_status_string(st); return true; }
    (void)aster_view_update(ins->view);
    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, (uint64_t)nid);
    ins_jw_key(w, "updated"); ins_jw_bool(w, true);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_dom_set_text(AsterInspector *ins, const InsJsonVal *params,
                                InsJsonWriter *w, int *err_code, const char **err_msg)
{
    int64_t nid = 0;
    const char *txt = NULL;
    size_t tlen = 0;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0 ||
        !ins_jp_str(ins_jp_get(params, "text"), &txt, &tlen)) {
        *err_code = -32602; *err_msg = "nodeId and text required"; return true;
    }
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node) { *err_code = -32004; *err_msg = "nodeId not found"; return true; }
    AsterNodeType nt = aster_node_type(node);
    AsterStatus st = ASTER_INVALID;
    if (nt == ASTER_NODE_TEXT || nt == ASTER_NODE_COMMENT) {
        st = aster_node_set_data(node, txt, tlen);
    } else if (nt == ASTER_NODE_ELEMENT) {
        /* Convenience: replace single/first text child or create one. */
        AsterNode *ch = aster_node_first_child(node);
        if (ch && aster_node_type(ch) == ASTER_NODE_TEXT && !aster_node_next_sibling(ch)) {
            st = aster_node_set_data(ch, txt, tlen);
        } else {
            while ((ch = aster_node_first_child(node)) != NULL) (void)aster_node_remove(ch);
            AsterNode *tn = NULL;
            st = aster_node_create(ins->view->document, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, txt, tlen, &tn);
            if (st == ASTER_OK && tn) {
                st = aster_node_insert(node, tn, NULL);
                aster_node_release(tn);
            }
        }
    }
    if (st != ASTER_OK) { *err_code = -32000; *err_msg = aster_status_string(st); return true; }
    (void)aster_view_update(ins->view);
    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, (uint64_t)nid);
    ins_jw_key(w, "updated"); ins_jw_bool(w, true);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_dom_get_outer_html(AsterInspector *ins, const InsJsonVal *params,
                                      InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    int64_t nid = 0;
    bool include_self = true;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0) {
        *err_code = -32602; *err_msg = "nodeId required"; return true;
    }
    (void)ins_jp_bool(ins_jp_get(params, "includeSelf"), &include_self);
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node) { *err_code = -32004; *err_msg = "nodeId not found"; return true; }

    char *html = NULL;
    size_t len = 0;
    AsterStatus st = aster_node_serialize(node, include_self, &html, &len);
    if (st != ASTER_OK) { *err_code = -32000; *err_msg = aster_status_string(st); return true; }
    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, (uint64_t)nid);
    ins_jw_key(w, "byteLength"); ins_jw_u64(w, len);
    ins_jw_key(w, "html"); ins_jw_strn(w, html ? html : "", len);
    ins_jw_obj_end(w);
    if (html) aster_free(v->owner, html);
    return true;
}

static AsterStatus parse_html_fragment(AsterDocument *doc, AsterNode *context,
                                       const char *html, size_t len, AsterNode **out_frag)
{
    *out_frag = NULL;
    AsterHTMLParser *parser = NULL;
    AsterHTMLOptions opts = { .scripting = false };
    AsterStatus st = aster_html_parser_create(doc, context, &opts, &parser);
    if (st != ASTER_OK) return st;
    st = aster_html_parser_feed(parser, html ? html : "", len, true);
    if (st == ASTER_OK) {
        AsterNode *frag = aster_html_parser_result(parser);
        if (frag) {
            st = aster_node_retain(frag);
            if (st == ASTER_OK) *out_frag = frag;
        }
    }
    (void)aster_html_parser_destroy(parser);
    return st;
}

static bool handle_dom_set_outer_html(AsterInspector *ins, const InsJsonVal *params,
                                      InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    int64_t nid = 0;
    const char *html = NULL;
    size_t html_len = 0;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0 ||
        !ins_jp_str(ins_jp_get(params, "html"), &html, &html_len)) {
        *err_code = -32602; *err_msg = "nodeId and html required"; return true;
    }
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node) { *err_code = -32004; *err_msg = "nodeId not found"; return true; }
    AsterNode *parent = aster_node_parent(node);
    if (!parent || aster_node_type(parent) == ASTER_NODE_DOCUMENT) {
        *err_code = -32602; *err_msg = "cannot replace document root or detached node via outerHTML"; return true;
    }
    AsterNode *ctx = aster_node_type(parent) == ASTER_NODE_ELEMENT ? parent : NULL;
    AsterNode *tmp_body = NULL;
    if (!ctx) {
        if (aster_node_create(v->document, ASTER_NODE_ELEMENT, ASTER_NS_HTML, "body", NULL, 0, &tmp_body) != ASTER_OK) {
            *err_code = -32002; *err_msg = "out of memory"; return true;
        }
        ctx = tmp_body;
    }
    AsterNode *frag = NULL;
    AsterStatus st = parse_html_fragment(v->document, ctx, html, html_len, &frag);
    if (tmp_body) aster_node_release(tmp_body);
    if (st != ASTER_OK || !frag) {
        if (frag) aster_node_release(frag);
        *err_code = -32000; *err_msg = aster_status_string(st != ASTER_OK ? st : ASTER_INVALID); return true;
    }
    AsterNode *first_new = aster_node_first_child(frag);
    st = aster_node_insert(parent, frag, node);
    aster_node_release(frag);
    if (st == ASTER_OK) st = aster_node_remove(node);
    if (st != ASTER_OK) { *err_code = -32000; *err_msg = aster_status_string(st); return true; }

    (void)css_document_resources_update(v->document);
    css_document_style_invalidate(v->styles);
    v->dirty = true;
    (void)aster_view_update(v);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "replaced"); ins_jw_bool(w, true);
    ins_jw_key(w, "newNodeId");
    if (first_new) ins_jw_u64(w, ins_node_id(ins, first_new));
    else ins_jw_null(w);
    ins_jw_key(w, "parentNodeId"); ins_jw_u64(w, ins_node_id(ins, parent));
    ins_jw_obj_end(w);
    return true;
}

static bool handle_dom_set_inner_html(AsterInspector *ins, const InsJsonVal *params,
                                      InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    int64_t nid = 0;
    const char *html = NULL;
    size_t html_len = 0;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0 ||
        !ins_jp_str(ins_jp_get(params, "html"), &html, &html_len)) {
        *err_code = -32602; *err_msg = "nodeId and html required"; return true;
    }
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node || aster_node_type(node) != ASTER_NODE_ELEMENT) {
        *err_code = -32004; *err_msg = "element nodeId not found"; return true;
    }
    AsterNode *frag = NULL;
    AsterStatus st = parse_html_fragment(v->document, node, html, html_len, &frag);
    if (st != ASTER_OK || !frag) {
        if (frag) aster_node_release(frag);
        *err_code = -32000; *err_msg = aster_status_string(st != ASTER_OK ? st : ASTER_INVALID); return true;
    }
    AsterNode *ch = NULL;
    while ((ch = aster_node_first_child(node)) != NULL) {
        (void)aster_node_remove(ch);
    }
    st = aster_node_insert(node, frag, NULL);
    aster_node_release(frag);
    if (st != ASTER_OK) { *err_code = -32000; *err_msg = aster_status_string(st); return true; }

    (void)css_document_resources_update(v->document);
    css_document_style_invalidate(v->styles);
    v->dirty = true;
    (void)aster_view_update(v);

    size_t child_count = 0;
    for (ch = aster_node_first_child(node); ch; ch = aster_node_next_sibling(ch)) ++child_count;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, (uint64_t)nid);
    ins_jw_key(w, "updated"); ins_jw_bool(w, true);
    ins_jw_key(w, "childCount"); ins_jw_u64(w, child_count);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_dom_remove_node(AsterInspector *ins, const InsJsonVal *params,
                                   InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    int64_t nid = 0;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0) {
        *err_code = -32602; *err_msg = "nodeId required"; return true;
    }
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node) { *err_code = -32004; *err_msg = "nodeId not found"; return true; }
    AsterNode *parent = aster_node_parent(node);
    if (!parent || aster_node_type(parent) == ASTER_NODE_DOCUMENT) {
        *err_code = -32602; *err_msg = "cannot remove document root element"; return true;
    }
    AsterStatus st = aster_node_remove(node);
    if (st != ASTER_OK) { *err_code = -32000; *err_msg = aster_status_string(st); return true; }
    (void)css_document_resources_update(v->document);
    css_document_style_invalidate(v->styles);
    v->dirty = true;
    (void)aster_view_update(v);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "removed"); ins_jw_bool(w, true);
    ins_jw_key(w, "parentNodeId"); ins_jw_u64(w, ins_node_id(ins, parent));
    ins_jw_obj_end(w);
    return true;
}

static bool handle_css_set_inline_text(AsterInspector *ins, const InsJsonVal *params,
                                       InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    int64_t nid = 0;
    const char *css_text = NULL;
    size_t css_len = 0;
    if (!ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) || nid <= 0 ||
        !ins_jp_str(ins_jp_get(params, "cssText"), &css_text, &css_len)) {
        *err_code = -32602; *err_msg = "nodeId and cssText required"; return true;
    }
    AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
    if (!node || aster_node_type(node) != ASTER_NODE_ELEMENT) {
        *err_code = -32004; *err_msg = "element nodeId not found"; return true;
    }
    AsterStatus st = css_len
        ? aster_node_set_attribute(node, "style", css_text, css_len)
        : aster_node_remove_attribute(node, "style");
    if (st != ASTER_OK) { *err_code = -32000; *err_msg = aster_status_string(st); return true; }
    v->dirty = true;
    (void)aster_view_update(v);
    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, (uint64_t)nid);
    ins_jw_key(w, "updated"); ins_jw_bool(w, true);
    ins_jw_key(w, "styleVersion"); ins_jw_u64(w, css_document_style_version(node));
    ins_jw_obj_end(w);
    return true;
}

static bool attr_contains_ci_word(AsterStringView sv, const char *word)
{
    if (!sv.data || !sv.length || !word) return false;
    size_t wlen = strlen(word);
    size_t i = 0;
    while (i < sv.length) {
        while (i < sv.length && (sv.data[i] == ' ' || sv.data[i] == '\t' || sv.data[i] == '\n' || sv.data[i] == '\r')) ++i;
        size_t s = i;
        while (i < sv.length && sv.data[i] != ' ' && sv.data[i] != '\t' && sv.data[i] != '\n' && sv.data[i] != '\r') ++i;
        if (i - s == wlen) {
            bool match = true;
            for (size_t k = 0; k < wlen; ++k) {
                unsigned char c = (unsigned char)sv.data[s + k];
                if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
                if (c != (unsigned char)word[k]) { match = false; break; }
            }
            if (match) return true;
        }
    }
    return false;
}

static void collect_style_text(AsterNode *style_node, char **out_buf, size_t *out_len)
{
    size_t total = 0;
    for (AsterNode *ch = aster_node_first_child(style_node); ch; ch = aster_node_next_sibling(ch)) {
        if (aster_node_type(ch) == ASTER_NODE_TEXT) total += aster_node_data(ch).length;
    }
    if (total > 131072u) total = 131072u;
    char *buf = malloc(total + 1u);
    if (!buf) { *out_buf = NULL; *out_len = 0; return; }
    size_t pos = 0;
    for (AsterNode *ch = aster_node_first_child(style_node); ch && pos < total; ch = aster_node_next_sibling(ch)) {
        if (aster_node_type(ch) != ASTER_NODE_TEXT) continue;
        AsterStringView sv = aster_node_data(ch);
        size_t take = sv.length;
        if (take > total - pos) take = total - pos;
        if (take) memcpy(buf + pos, sv.data, take);
        pos += take;
    }
    buf[pos] = '\0';
    *out_buf = buf;
    *out_len = pos;
}

static void write_stylesheets_walk(AsterInspector *ins, AsterNode *node, InsJsonWriter *w, uint32_t *count)
{
    if (!node || *count >= 64u) return;
    AsterView *v = ins->view;
    if (aster_node_type(node) == ASTER_NODE_ELEMENT && aster_node_name(node)) {
        const char *tag = aster_node_name(node);
        if (strcmp(tag, "style") == 0) {
            bool disabled = false, live = false;
            (void)aster_node_attribute(node, "disabled", &disabled);
            AsterStringView ov = aster_node_attribute(node, "data-aster-devtools", &live);
            char *txt = NULL;
            size_t tlen = 0;
            collect_style_text(node, &txt, &tlen);
            ins_jw_obj_begin(w);
            ins_jw_key(w, "nodeId"); ins_jw_u64(w, ins_node_id(ins, node));
            ins_jw_key(w, "kind"); ins_jw_str(w, "style");
            ins_jw_key(w, "disabled"); ins_jw_bool(w, disabled);
            ins_jw_key(w, "liveOverride"); ins_jw_bool(w, live);
            if (live && ov.length) { ins_jw_key(w, "label"); ins_jw_strn(w, ov.data, ov.length); }
            ins_jw_key(w, "length"); ins_jw_u64(w, tlen);
            ins_jw_key(w, "text"); ins_jw_strn(w, txt ? txt : "", tlen);
            ins_jw_obj_end(w);
            free(txt);
            ++(*count);
        } else if (strcmp(tag, "link") == 0) {
            bool has_rel = false, has_href = false, disabled = false;
            AsterStringView rel = aster_node_attribute(node, "rel", &has_rel);
            AsterStringView href = aster_node_attribute(node, "href", &has_href);
            (void)aster_node_attribute(node, "disabled", &disabled);
            if (has_rel && attr_contains_ci_word(rel, "stylesheet")) {
                ins_jw_obj_begin(w);
                ins_jw_key(w, "nodeId"); ins_jw_u64(w, ins_node_id(ins, node));
                ins_jw_key(w, "kind"); ins_jw_str(w, "link");
                ins_jw_key(w, "href"); ins_jw_strn(w, has_href ? href.data : "", has_href ? href.length : 0u);
                ins_jw_key(w, "disabled"); ins_jw_bool(w, disabled);
                /* Try reading local stylesheet text for live inspection & editing. */
                unsigned char *data = NULL;
                size_t dlen = 0;
                bool loaded = false;
                if (has_href && href.length && href.length < 512u && !strstr(href.data, "://")) {
                    char rel_path[512];
                    size_t s = 0;
                    while (s < href.length && (href.data[s] == '/' || (href.data[s] == '.' && s + 1 < href.length && href.data[s + 1] == '/'))) {
                        s += (href.data[s] == '.') ? 2u : 1u;
                    }
                    size_t e = s;
                    while (e < href.length && href.data[e] != '?' && href.data[e] != '#') ++e;
                    if (e > s && (e - s) < sizeof(rel_path)) {
                        memcpy(rel_path, href.data + s, e - s);
                        rel_path[e - s] = '\0';
                        ins->prof.suppress_net = true;
                        if (aster_resource_read_all(v->owner, rel_path, 131072u, &data, &dlen) == ASTER_OK && data) {
                            loaded = true;
                        }
                        ins->prof.suppress_net = false;
                    }
                }
                ins_jw_key(w, "readable"); ins_jw_bool(w, loaded);
                ins_jw_key(w, "length"); ins_jw_u64(w, dlen);
                ins_jw_key(w, "text"); ins_jw_strn(w, loaded ? (const char *)data : "", loaded ? dlen : 0u);
                if (data) aster_free(v->owner, data);
                ins_jw_obj_end(w);
                ++(*count);
            }
        }
    }
    for (AsterNode *ch = aster_node_first_child(node); ch; ch = aster_node_next_sibling(ch)) {
        write_stylesheets_walk(ins, ch, w, count);
    }
}

static bool handle_css_get_stylesheets(AsterInspector *ins, InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    if (!v || !v->document) { *err_code = -32001; *err_msg = "no document"; return true; }
    uint32_t count = 0;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "styleSheets");
    ins_jw_arr_begin(w);
    write_stylesheets_walk(ins, aster_document_node(v->document), w, &count);
    ins_jw_arr_end(w);
    ins_jw_key(w, "count"); ins_jw_u64(w, count);
    ins_jw_obj_end(w);
    return true;
}

static AsterNode *find_head_or_html(AsterDocument *doc)
{
    AsterNode *html_el = NULL;
    for (AsterNode *n = doc->nodes; n; n = n->all_next) {
        if (aster_node_type(n) != ASTER_NODE_ELEMENT || !aster_node_name(n)) continue;
        if (strcmp(aster_node_name(n), "head") == 0) return n;
        if (!html_el && strcmp(aster_node_name(n), "html") == 0) html_el = n;
    }
    return html_el ? html_el : aster_document_node(doc);
}

static bool handle_css_set_stylesheet_text(AsterInspector *ins, const InsJsonVal *params,
                                           InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    if (!v || !v->document) { *err_code = -32001; *err_msg = "no document"; return true; }
    const char *text = NULL;
    size_t text_len = 0;
    if (!ins_jp_str(ins_jp_get(params, "text"), &text, &text_len)) {
        *err_code = -32602; *err_msg = "text string required"; return true;
    }
    int64_t nid = 0;
    bool create_live = false;
    (void)ins_jp_i64(ins_jp_get(params, "nodeId"), &nid);
    (void)ins_jp_bool(ins_jp_get(params, "createLive"), &create_live);

    AsterNode *target_style = NULL;
    AsterStatus st = ASTER_OK;
    if (nid > 0 && !create_live) {
        AsterNode *node = ins_resolve_node(ins, (uint32_t)nid);
        if (!node || aster_node_type(node) != ASTER_NODE_ELEMENT || !aster_node_name(node)) {
            *err_code = -32004; *err_msg = "stylesheet nodeId not found"; return true;
        }
        const char *tag = aster_node_name(node);
        if (strcmp(tag, "style") == 0) {
            target_style = node;
        } else if (strcmp(tag, "link") == 0) {
            /* Disable original <link> and insert/reuse an adjacent live override <style>. */
            bool has_href = false;
            AsterStringView href = aster_node_attribute(node, "href", &has_href);
            (void)aster_node_set_attribute(node, "disabled", "", 0);
            AsterNode *next = aster_node_next_sibling(node);
            if (next && aster_node_type(next) == ASTER_NODE_ELEMENT && aster_node_name(next) &&
                strcmp(aster_node_name(next), "style") == 0) {
                bool is_ov = false;
                (void)aster_node_attribute(next, "data-aster-devtools", &is_ov);
                if (is_ov) target_style = next;
            }
            if (!target_style) {
                st = aster_node_create(v->document, ASTER_NODE_ELEMENT, ASTER_NS_HTML, "style", NULL, 0, &target_style);
                if (st == ASTER_OK && target_style) {
                    const char *lbl = (has_href && href.length) ? href.data : "link-override";
                    size_t lbl_len = (has_href && href.length) ? href.length : strlen(lbl);
                    (void)aster_node_set_attribute(target_style, "data-aster-devtools", lbl, lbl_len);
                    AsterNode *parent = aster_node_parent(node);
                    st = aster_node_insert(parent ? parent : find_head_or_html(v->document), target_style, aster_node_next_sibling(node));
                    aster_node_release(target_style);
                }
            }
        } else {
            *err_code = -32602; *err_msg = "nodeId must be a <style> or <link> element"; return true;
        }
    } else {
        /* Find or create <style data-aster-devtools="live"> */
        for (AsterNode *n = v->document->nodes; n; n = n->all_next) {
            if (aster_node_type(n) == ASTER_NODE_ELEMENT && aster_node_name(n) &&
                strcmp(aster_node_name(n), "style") == 0) {
                bool has_attr = false;
                AsterStringView av = aster_node_attribute(n, "data-aster-devtools", &has_attr);
                if (has_attr && av.length == 4u && memcmp(av.data, "live", 4u) == 0) {
                    target_style = n;
                    break;
                }
            }
        }
        if (!target_style) {
            st = aster_node_create(v->document, ASTER_NODE_ELEMENT, ASTER_NS_HTML, "style", NULL, 0, &target_style);
            if (st == ASTER_OK && target_style) {
                (void)aster_node_set_attribute(target_style, "data-aster-devtools", "live", 4u);
                st = aster_node_insert(find_head_or_html(v->document), target_style, NULL);
                aster_node_release(target_style);
            }
        }
    }

    if (st != ASTER_OK || !target_style) {
        *err_code = -32000; *err_msg = aster_status_string(st != ASTER_OK ? st : ASTER_NOMEM); return true;
    }

    AsterNode *ch = aster_node_first_child(target_style);
    if (ch && aster_node_type(ch) == ASTER_NODE_TEXT && !aster_node_next_sibling(ch)) {
        st = aster_node_set_data(ch, text, text_len);
    } else {
        while ((ch = aster_node_first_child(target_style)) != NULL) (void)aster_node_remove(ch);
        AsterNode *tn = NULL;
        st = aster_node_create(v->document, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, text, text_len, &tn);
        if (st == ASTER_OK && tn) {
            st = aster_node_insert(target_style, tn, NULL);
            aster_node_release(tn);
        }
    }
    if (st != ASTER_OK) { *err_code = -32000; *err_msg = aster_status_string(st); return true; }

    (void)css_document_resources_update(v->document);
    css_document_style_invalidate(v->styles);
    v->dirty = true;
    (void)aster_view_update(v);

    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, ins_node_id(ins, target_style));
    ins_jw_key(w, "updated"); ins_jw_bool(w, true);
    ins_jw_key(w, "length"); ins_jw_u64(w, text_len);
    ins_jw_obj_end(w);
    return true;
}

bool ins_handle_dom_css(AsterInspector *ins, const char *method, const InsJsonVal *params,
                        InsJsonWriter *w, int *err_code, const char **err_msg)
{
    if (strcmp(method, "DOM.getDocument") == 0) return handle_dom_get_document(ins, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.querySelector") == 0) return handle_dom_query(ins, false, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.querySelectorAll") == 0) return handle_dom_query(ins, true, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.getBoxModel") == 0) return handle_dom_box_model(ins, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.hitTest") == 0) return handle_dom_hit_test(ins, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.setAttribute") == 0) return handle_dom_set_attribute(ins, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.setText") == 0) return handle_dom_set_text(ins, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.getOuterHTML") == 0) return handle_dom_get_outer_html(ins, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.setOuterHTML") == 0) return handle_dom_set_outer_html(ins, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.setInnerHTML") == 0) return handle_dom_set_inner_html(ins, params, w, err_code, err_msg);
    if (strcmp(method, "DOM.removeNode") == 0) return handle_dom_remove_node(ins, params, w, err_code, err_msg);
    if (strcmp(method, "CSS.getComputedStyle") == 0) return handle_css_get_computed(ins, params, w, err_code, err_msg);
    if (strcmp(method, "CSS.setInlineStyle") == 0) return handle_css_set_inline(ins, params, w, err_code, err_msg);
    if (strcmp(method, "CSS.setInlineCssText") == 0) return handle_css_set_inline_text(ins, params, w, err_code, err_msg);
    if (strcmp(method, "CSS.getStyleSheets") == 0) return handle_css_get_stylesheets(ins, w, err_code, err_msg);
    if (strcmp(method, "CSS.setStyleSheetText") == 0) return handle_css_set_stylesheet_text(ins, params, w, err_code, err_msg);
    return false;
}
