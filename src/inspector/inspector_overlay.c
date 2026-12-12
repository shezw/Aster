/* Aster | A S T E R | Remote Inspector native Overlay, Pick & Local DevTools JS Bridge | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include "script_internal.h"
#include "layer_compositor.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- In-memory ARGB8888 software overlay primitives (drawn on main window, zero PNG) ---- */

static inline uint32_t blend_argb(uint32_t dst, uint32_t src)
{
    uint32_t sa = (src >> 24) & 0xFFu;
    if (sa == 0u) return dst;
    if (sa == 255u) return src;
    uint32_t ia = 255u - sa;
    uint32_t dr = (dst >> 16) & 0xFFu, dg = (dst >> 8) & 0xFFu, db = dst & 0xFFu;
    uint32_t sr = (src >> 16) & 0xFFu, sg = (src >> 8) & 0xFFu, sb = src & 0xFFu;
    uint32_t r = (sr * sa + dr * ia + 127u) / 255u;
    uint32_t g = (sg * sa + dg * ia + 127u) / 255u;
    uint32_t b = (sb * sa + db * ia + 127u) / 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static void fill_rect(AsterDrawTarget t, int x0, int y0, int x1, int y1, uint32_t argb)
{
    if (!t.pixels || !t.width || !t.height) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)t.width) x1 = (int)t.width;
    if (y1 > (int)t.height) y1 = (int)t.height;
    if (x0 >= x1 || y0 >= y1) return;
    for (int y = y0; y < y1; ++y) {
        uint32_t *row = t.pixels + (size_t)y * t.stride_pixels;
        for (int x = x0; x < x1; ++x) {
            row[x] = blend_argb(row[x], argb);
        }
    }
}

static void stroke_rect(AsterDrawTarget t, int x0, int y0, int x1, int y1, int thick, uint32_t argb)
{
    if (x1 <= x0 || y1 <= y0 || thick <= 0) return;
    fill_rect(t, x0, y0, x1, y0 + thick, argb);
    fill_rect(t, x0, y1 - thick, x1, y1, argb);
    fill_rect(t, x0, y0 + thick, x0 + thick, y1 - thick, argb);
    fill_rect(t, x1 - thick, y0 + thick, x1, y1 - thick, argb);
}

static void draw_node_box(AsterInspector *ins, AsterDrawTarget t, uint32_t node_id, bool is_hover)
{
    AsterView *v = ins->view;
    if (!v || !node_id) return;
    AsterNode *node = ins_resolve_node(ins, node_id);
    if (!node) return;
    AsterRect r = {0};
    if (aster_view_node_rect(v, node, &r) != ASTER_OK) return;
    if (r.width <= 0.0 && r.height <= 0.0) return;

    double dpr = v->pixel_ratio > 0.0 ? v->pixel_ratio : 1.0;
    double m[4] = {0}, b[4] = {0}, p[4] = {0};
    if (node->view_slot > 0 && node->view_slot <= v->count) {
        const ViewNode *vn = &v->nodes[node->view_slot - 1u];
        for (int i = 0; i < 4; ++i) {
            m[i] = vn->box.margin[i];
            b[i] = vn->box.border[i];
            p[i] = vn->box.padding[i];
        }
    }

    int bx0 = (int)floor(r.x * dpr + 0.5);
    int by0 = (int)floor(r.y * dpr + 0.5);
    int bx1 = (int)floor((r.x + r.width) * dpr + 0.5);
    int by1 = (int)floor((r.y + r.height) * dpr + 0.5);

    /* Margin (orange) */
    int mx0 = bx0 - (int)floor(m[VIEW_LEFT] * dpr + 0.5);
    int my0 = by0 - (int)floor(m[VIEW_TOP] * dpr + 0.5);
    int mx1 = bx1 + (int)floor(m[VIEW_RIGHT] * dpr + 0.5);
    int my1 = by1 + (int)floor(m[VIEW_BOTTOM] * dpr + 0.5);
    if (mx0 < bx0 || my0 < by0 || mx1 > bx1 || my1 > by1) {
        uint32_t mc = 0x50F6B26Bu;
        fill_rect(t, mx0, my0, mx1, by0, mc);
        fill_rect(t, mx0, by1, mx1, my1, mc);
        fill_rect(t, mx0, by0, bx0, by1, mc);
        fill_rect(t, bx1, by0, mx1, by1, mc);
    }

    /* Border (amber) */
    int px0 = bx0 + (int)floor(b[VIEW_LEFT] * dpr + 0.5);
    int py0 = by0 + (int)floor(b[VIEW_TOP] * dpr + 0.5);
    int px1 = bx1 - (int)floor(b[VIEW_RIGHT] * dpr + 0.5);
    int py1 = by1 - (int)floor(b[VIEW_BOTTOM] * dpr + 0.5);
    if (px0 > bx0 || py0 > by0 || px1 < bx1 || py1 < by1) {
        uint32_t bc = 0x60FFE599u;
        fill_rect(t, bx0, by0, bx1, py0, bc);
        fill_rect(t, bx0, py1, bx1, by1, bc);
        fill_rect(t, bx0, py0, px0, py1, bc);
        fill_rect(t, px1, py0, bx1, py1, bc);
    }

    /* Padding (green) */
    int cx0 = px0 + (int)floor(p[VIEW_LEFT] * dpr + 0.5);
    int cy0 = py0 + (int)floor(p[VIEW_TOP] * dpr + 0.5);
    int cx1 = px1 - (int)floor(p[VIEW_RIGHT] * dpr + 0.5);
    int cy1 = py1 - (int)floor(p[VIEW_BOTTOM] * dpr + 0.5);
    if (cx0 > px0 || cy0 > py0 || cx1 < px1 || cy1 < py1) {
        uint32_t pc = 0x6093C47Du;
        fill_rect(t, px0, py0, px1, cy0, pc);
        fill_rect(t, px0, cy1, px1, py1, pc);
        fill_rect(t, px0, cy0, cx0, cy1, pc);
        fill_rect(t, cx1, cy0, px1, cy1, pc);
    }

    /* Content (blue) + crisp outline */
    fill_rect(t, cx0, cy0, cx1, cy1, is_hover ? 0x666FA8DCu : 0x558AB4F8u);
    int lw = dpr >= 1.5 ? 2 : 1;
    stroke_rect(t, bx0, by0, bx1, by1, lw, is_hover ? 0xFF8AB4F8u : 0xFFC58AF9u);
}

bool aster_inspector_overlay_active(const AsterInspector *ins)
{
    if (!ins) return false;
    if (ins->ov_show_layers || ins->ov_show_damage) return true;
    if (ins->ov_show_box && (ins->ov_selected_node || ins->ov_hover_node)) return true;
    return false;
}

void aster_inspector_draw_overlay(AsterInspector *ins, AsterDrawTarget target)
{
    if (!ins || !ins->view || !target.pixels) return;
    AsterView *v = ins->view;
    int lw = v->pixel_ratio >= 1.5 ? 2 : 1;

    if (ins->ov_show_layers) {
        ViewLayerSnap snaps[16];
        size_t n = view_layer_comp_snapshot(v, snaps, 16u);
        for (size_t i = 0; i < n; ++i) {
            AsterPixelRect r = snaps[i].screen_rect;
            if (!r.width || !r.height) continue;
            uint32_t col = snaps[i].is_base ? 0xE08AB4F8u
                         : (snaps[i].hw_backed ? 0xE078D9ECu
                         : (snaps[i].surface_hit ? 0xE081C995u : 0xE0F28B82u));
            stroke_rect(target, (int)r.x, (int)r.y, (int)(r.x + r.width), (int)(r.y + r.height), lw, col);
        }
    }

    if (ins->ov_show_damage) {
        const AsterPixelRect *areas = NULL;
        size_t count = aster_view_present_regions(v, &areas);
        for (size_t i = 0; i < count; ++i) {
            AsterPixelRect r = areas[i];
            if (!r.width || !r.height) continue;
            stroke_rect(target, (int)r.x, (int)r.y, (int)(r.x + r.width), (int)(r.y + r.height), lw, 0xE0C58AF9u);
        }
    }

    if (ins->ov_show_box) {
        if (ins->ov_selected_node) draw_node_box(ins, target, ins->ov_selected_node, false);
        if (ins->ov_hover_node && ins->ov_hover_node != ins->ov_selected_node) {
            draw_node_box(ins, target, ins->ov_hover_node, true);
        }
    }
    ins->ov_dirty = false;
}

/* ---- Pick Element directly on the real desktop window ---- */

typedef struct {
    AsterNode *first;
} PickOneCtx;

static bool pick_one_visitor(void *ctx, AsterNode *node)
{
    PickOneCtx *pc = ctx;
    pc->first = node;
    return false;
}

static void write_pick_mode_event(AsterInspector *ins, InsJsonWriter *w, const void *user)
{
    (void)user;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "enabled"); ins_jw_bool(w, ins->ov_pick_mode);
    ins_jw_obj_end(w);
}

typedef struct {
    uint32_t node_id;
    const AsterNode *node;
} NodePickedInfo;

static void write_node_picked_event(AsterInspector *ins, InsJsonWriter *w, const void *user)
{
    (void)ins;
    const NodePickedInfo *info = user;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "nodeId"); ins_jw_u64(w, info->node_id);
    ins_jw_key(w, "hint"); ins_write_node_hint(w, info->node);
    ins_jw_obj_end(w);
}

bool aster_inspector_pick_mode(const AsterInspector *ins)
{
    return ins && ins->ov_pick_mode;
}

void aster_inspector_set_pick_mode(AsterInspector *ins, bool enabled)
{
    if (!ins || ins->ov_pick_mode == enabled) return;
    ins->ov_pick_mode = enabled;
    if (!enabled) ins->ov_hover_node = 0u;
    ins->ov_dirty = true;
    ins_send_event(ins, INS_SUB_OVERLAY, "Overlay.pickModeChanged", write_pick_mode_event, NULL);
}

bool aster_inspector_pick_hover(AsterInspector *ins, double css_x, double css_y)
{
    if (!ins || !ins->ov_pick_mode || !ins->view) return false;
    PickOneCtx pc = {0};
    (void)aster_view_hit_nodes(ins->view, css_x, css_y, pick_one_visitor, &pc);
    uint32_t nid = pc.first ? ins_node_id(ins, pc.first) : 0u;
    if (nid != ins->ov_hover_node) {
        ins->ov_hover_node = nid;
        ins->ov_dirty = true;
        return true;
    }
    return false;
}

bool aster_inspector_pick_click(AsterInspector *ins, double css_x, double css_y)
{
    if (!ins || !ins->ov_pick_mode || !ins->view) return false;
    PickOneCtx pc = {0};
    (void)aster_view_hit_nodes(ins->view, css_x, css_y, pick_one_visitor, &pc);
    ins->ov_pick_mode = false;
    ins->ov_hover_node = 0u;
    ins->ov_dirty = true;
    ins_send_event(ins, INS_SUB_OVERLAY, "Overlay.pickModeChanged", write_pick_mode_event, NULL);
    if (pc.first) {
        uint32_t nid = ins_node_id(ins, pc.first);
        ins->ov_selected_node = nid;
        NodePickedInfo info = { .node_id = nid, .node = pc.first };
        ins_send_event(ins, INS_SUB_OVERLAY, "Overlay.nodePicked", write_node_picked_event, &info);
    }
    return true;
}

bool ins_handle_overlay(AsterInspector *ins, const char *method, const InsJsonVal *params,
                        InsJsonWriter *w, int *err_code, const char **err_msg)
{
    (void)err_code;
    (void)err_msg;
    if (strcmp(method, "Overlay.setHighlight") == 0) {
        int64_t nid = 0;
        const char *kind = "selected";
        size_t klen = 8;
        (void)ins_jp_i64(ins_jp_get(params, "nodeId"), &nid);
        (void)ins_jp_str(ins_jp_get(params, "kind"), &kind, &klen);
        uint32_t id = nid > 0 ? (uint32_t)nid : 0u;
        if (klen == 5 && memcmp(kind, "hover", 5) == 0) ins->ov_hover_node = id;
        else ins->ov_selected_node = id;
        ins->ov_dirty = true;
        ins_jw_obj_begin(w);
        ins_jw_key(w, "selectedNodeId"); ins_jw_u64(w, ins->ov_selected_node);
        ins_jw_key(w, "hoverNodeId"); ins_jw_u64(w, ins->ov_hover_node);
        ins_jw_obj_end(w);
        return true;
    }
    if (strcmp(method, "Overlay.setConfig") == 0) {
        bool b = false;
        if (ins_jp_bool(ins_jp_get(params, "showBox"), &b)) ins->ov_show_box = b;
        if (ins_jp_bool(ins_jp_get(params, "showLayers"), &b)) ins->ov_show_layers = b;
        if (ins_jp_bool(ins_jp_get(params, "showDamage"), &b)) ins->ov_show_damage = b;
        ins->ov_dirty = true;
        ins_jw_obj_begin(w);
        ins_jw_key(w, "showBox"); ins_jw_bool(w, ins->ov_show_box);
        ins_jw_key(w, "showLayers"); ins_jw_bool(w, ins->ov_show_layers);
        ins_jw_key(w, "showDamage"); ins_jw_bool(w, ins->ov_show_damage);
        ins_jw_obj_end(w);
        return true;
    }
    if (strcmp(method, "Overlay.setPickMode") == 0) {
        bool enabled = false;
        (void)ins_jp_bool(ins_jp_get(params, "enabled"), &enabled);
        aster_inspector_set_pick_mode(ins, enabled);
        ins_jw_obj_begin(w);
        ins_jw_key(w, "enabled"); ins_jw_bool(w, ins->ov_pick_mode);
        ins_jw_obj_end(w);
        return true;
    }
    return false;
}

/* ---- Direct in-process QuickJS bridge for Aster-hosted Local DevTools window ---- */

typedef struct {
    AsterDevToolsOutboxFn on_send;
    void *ctx;
} DevToolsBridgeCtx;

static JSClassID devtools_bridge_class = 0;

static void devtools_bridge_finalizer(JSRuntime *rt, JSValue val)
{
    DevToolsBridgeCtx *b = JS_GetOpaque(val, devtools_bridge_class);
    js_free_rt(rt, b);
}

static JSValue js_devtools_send(JSContext *ctx, JSValueConst this_val, int argc,
                                JSValueConst *argv, int magic, JSValue *func_data)
{
    (void)this_val;
    (void)magic;
    if (argc < 1) return JS_UNDEFINED;
    DevToolsBridgeCtx *b = JS_GetOpaque(func_data[0], devtools_bridge_class);
    if (!b || !b->on_send) return JS_UNDEFINED;
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!s) return JS_EXCEPTION;
    b->on_send(b->ctx, s, len);
    JS_FreeCString(ctx, s);
    return JS_UNDEFINED;
}

AsterStatus aster_inspector_bind_devtools_script(AsterScript *devtools_script,
                                                 AsterDevToolsOutboxFn on_send, void *context)
{
    if (!devtools_script || !devtools_script->context || !on_send) return ASTER_INVALID;
    JSContext *ctx = devtools_script->context;
    JSRuntime *rt = devtools_script->runtime;
    if (!devtools_bridge_class) JS_NewClassID(&devtools_bridge_class);
    if (!JS_IsRegisteredClass(rt, devtools_bridge_class)) {
        JSClassDef def = { .class_name = "AsterDevToolsBridge", .finalizer = devtools_bridge_finalizer };
        if (JS_NewClass(rt, devtools_bridge_class, &def) < 0) return ASTER_NOMEM;
    }
    JSValue holder = JS_NewObjectClass(ctx, devtools_bridge_class);
    if (JS_IsException(holder)) return ASTER_NOMEM;
    DevToolsBridgeCtx *b = js_mallocz(ctx, sizeof(*b));
    if (!b) { JS_FreeValue(ctx, holder); return ASTER_NOMEM; }
    b->on_send = on_send;
    b->ctx = context;
    JS_SetOpaque(holder, b);

    JSValue fn = JS_NewCFunctionData(ctx, js_devtools_send, 1, 0, 1, &holder);
    JS_FreeValue(ctx, holder);
    if (JS_IsException(fn)) return ASTER_NOMEM;

    JSValue global = JS_GetGlobalObject(ctx);
    int r = JS_SetPropertyStr(ctx, global, "__asterDevToolsSend", fn);
    JS_FreeValue(ctx, global);
    return r >= 0 ? ASTER_OK : ASTER_NOMEM;
}

AsterStatus aster_inspector_deliver_devtools_script(AsterScript *devtools_script,
                                                    const char *json, size_t length)
{
    if (!devtools_script || !devtools_script->context || !json) return ASTER_INVALID;
    JSContext *ctx = devtools_script->context;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue recv = JS_GetPropertyStr(ctx, global, "__asterDevToolsRecv");
    if (JS_IsFunction(ctx, recv)) {
        JSValue arg = JS_NewStringLen(ctx, json, length);
        if (!JS_IsException(arg)) {
            JSValue res = JS_Call(ctx, recv, global, 1, &arg);
            if (JS_IsException(res)) {
                JSValue ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            }
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, arg);
        }
    }
    JS_FreeValue(ctx, recv);
    JS_FreeValue(ctx, global);
    (void)aster_script_checkpoint(devtools_script);
    return ASTER_OK;
}
