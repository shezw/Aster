/* Aster | A S T E R | Remote Inspector native Overlay, Pick & Local DevTools JS Bridge | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include "script_internal.h"
#include "layer_compositor.h"
#include <math.h>
#include <stdio.h>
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

static void draw_dashed_hline(AsterDrawTarget t, int y, int x0, int x1, int thick, uint32_t argb)
{
    if (y < 0 || y >= (int)t.height) return;
    if (x0 < 0) x0 = 0;
    if (x1 > (int)t.width) x1 = (int)t.width;
    int dash = thick * 4;
    for (int x = x0; x < x1; x += dash * 2) {
        int e = x + dash;
        if (e > x1) e = x1;
        fill_rect(t, x, y, e, y + thick, argb);
    }
}

static void draw_dashed_vline(AsterDrawTarget t, int x, int y0, int y1, int thick, uint32_t argb)
{
    if (x < 0 || x >= (int)t.width) return;
    if (y0 < 0) y0 = 0;
    if (y1 > (int)t.height) y1 = (int)t.height;
    int dash = thick * 4;
    for (int y = y0; y < y1; y += dash * 2) {
        int e = y + dash;
        if (e > y1) e = y1;
        fill_rect(t, x, y, x + thick, e, argb);
    }
}

/* Minimal 3x5 / 5x7 ASCII glyph rows for crisp Chrome-style inspection tooltip on the live SDL window */
static void glyph_5x7(char ch, uint8_t rows[7])
{
    static const struct { char c; uint8_t r[7]; } tbl[] = {
        {'0',{0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}}, {'1',{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
        {'2',{0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}}, {'3',{0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}},
        {'4',{0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}}, {'5',{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}},
        {'6',{0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}}, {'7',{0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
        {'8',{0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}}, {'9',{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}},
        {'a',{0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}}, {'b',{0x10,0x10,0x16,0x19,0x11,0x11,0x1E}},
        {'c',{0x00,0x00,0x0E,0x10,0x10,0x11,0x0E}}, {'d',{0x01,0x01,0x0D,0x13,0x11,0x11,0x0F}},
        {'e',{0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}}, {'f',{0x06,0x09,0x08,0x1C,0x08,0x08,0x08}},
        {'g',{0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E}}, {'h',{0x10,0x10,0x16,0x19,0x11,0x11,0x11}},
        {'i',{0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}}, {'j',{0x02,0x00,0x06,0x02,0x02,0x12,0x0C}},
        {'k',{0x10,0x10,0x12,0x14,0x18,0x14,0x12}}, {'l',{0x0C,0x04,0x04,0x04,0x04,0x04,0x0E}},
        {'m',{0x00,0x00,0x1A,0x15,0x15,0x11,0x11}}, {'n',{0x00,0x00,0x16,0x19,0x11,0x11,0x11}},
        {'o',{0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}}, {'p',{0x00,0x00,0x1E,0x11,0x1E,0x10,0x10}},
        {'q',{0x00,0x00,0x0D,0x13,0x0F,0x01,0x01}}, {'r',{0x00,0x00,0x16,0x19,0x10,0x10,0x10}},
        {'s',{0x00,0x00,0x0E,0x10,0x0E,0x01,0x1E}}, {'t',{0x08,0x08,0x1C,0x08,0x08,0x09,0x06}},
        {'u',{0x00,0x00,0x11,0x11,0x11,0x13,0x0D}}, {'v',{0x00,0x00,0x11,0x11,0x11,0x0A,0x04}},
        {'w',{0x00,0x00,0x11,0x11,0x15,0x15,0x0A}}, {'x',{0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}},
        {'y',{0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}}, {'z',{0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}},
        {'#',{0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A}}, {'.',{0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}},
        {'-',{0x00,0x00,0x00,0x1F,0x00,0x00,0x00}}, {'_',{0x00,0x00,0x00,0x00,0x00,0x00,0x1F}},
        {':',{0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}}, {' ',{0x00,0x00,0x00,0x00,0x00,0x00,0x00}},
    };
    if (ch >= 'A' && ch <= 'Z') ch = (char)(ch + ('a' - 'A'));
    memset(rows, 0, 7);
    for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); ++i) {
        if (tbl[i].c == ch) { memcpy(rows, tbl[i].r, 7); return; }
    }
    rows[2] = rows[4] = 0x0E;
}

static void draw_tooltip_pill(AsterDrawTarget t, int anchor_x, int anchor_y, int box_y1,
                              int scale, const char *text)
{
    if (!text || !text[0]) return;
    if (scale < 1) scale = 1;
    size_t len = strlen(text);
    if (len > 44u) len = 44u;
    int pad_x = 6 * scale, pad_y = 4 * scale;
    int char_w = 6 * scale, char_h = 7 * scale;
    int pw = (int)len * char_w + pad_x * 2;
    int ph = char_h + pad_y * 2;
    int tx = anchor_x;
    int ty = anchor_y - ph - 4 * scale;
    if (ty < 2) ty = box_y1 + 4 * scale;
    if (ty + ph > (int)t.height - 2) ty = (int)t.height - ph - 2;
    if (tx + pw > (int)t.width - 2) tx = (int)t.width - pw - 2;
    if (tx < 2) tx = 2;
    if (ty < 2) ty = 2;

    fill_rect(t, tx, ty, tx + pw, ty + ph, 0xEE1A1C20u);
    stroke_rect(t, tx, ty, tx + pw, ty + ph, scale, 0xFF38BDF8u);
    int gx = tx + pad_x;
    int gy = ty + pad_y;
    for (size_t i = 0; i < len; ++i) {
        uint8_t rows[7];
        glyph_5x7(text[i], rows);
        uint32_t col = (text[i] == '#' || text[i] == '.') ? 0xFF7DD3FCu : 0xFFF1F5F9u;
        for (int r = 0; r < 7; ++r) {
            for (int c = 0; c < 5; ++c) {
                if (rows[r] & (1u << (4 - c))) {
                    fill_rect(t, gx + c * scale, gy + r * scale,
                              gx + (c + 1) * scale, gy + (r + 1) * scale, col);
                }
            }
        }
        gx += char_w;
    }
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

    /* Content (blue) + crisp outline + Chrome-style dashed guide lines & label pill */
    fill_rect(t, cx0, cy0, cx1, cy1, is_hover ? 0x6638BDF8u : 0x558AB4F8u);
    int scale = dpr >= 1.5 ? 2 : 1;
    int lw = scale * 2;
    uint32_t border_col = is_hover ? 0xFF0EA5E9u : 0xFFA855F7u;
    stroke_rect(t, bx0, by0, bx1, by1, lw, border_col);
    if (is_hover) {
        uint32_t guide_col = 0xAA0EA5E9u;
        draw_dashed_hline(t, by0, 0, (int)t.width, scale, guide_col);
        draw_dashed_hline(t, by1 - scale, 0, (int)t.width, scale, guide_col);
        draw_dashed_vline(t, bx0, 0, (int)t.height, scale, guide_col);
        draw_dashed_vline(t, bx1 - scale, 0, (int)t.height, scale, guide_col);
    }
    char label[96];
    const char *tag = aster_node_type(node) == ASTER_NODE_ELEMENT && aster_node_name(node)
        ? aster_node_name(node) : "node";
    bool has_id = false, has_cls = false;
    AsterStringView idv = aster_node_attribute(node, "id", &has_id);
    AsterStringView clsv = aster_node_attribute(node, "class", &has_cls);
    if (has_id && idv.length) {
        snprintf(label, sizeof(label), "%s#%.*s %dx%d", tag,
                 (int)(idv.length > 16 ? 16 : idv.length), idv.data,
                 (int)floor(r.width + 0.5), (int)floor(r.height + 0.5));
    } else if (has_cls && clsv.length) {
        size_t clen = 0;
        while (clen < clsv.length && clsv.data[clen] != ' ' && clen < 16u) ++clen;
        snprintf(label, sizeof(label), "%s.%.*s %dx%d", tag, (int)clen, clsv.data,
                 (int)floor(r.width + 0.5), (int)floor(r.height + 0.5));
    } else {
        snprintf(label, sizeof(label), "%s %dx%d", tag,
                 (int)floor(r.width + 0.5), (int)floor(r.height + 0.5));
    }
    draw_tooltip_pill(t, bx0, by0, by1, scale, label);
}

bool aster_inspector_overlay_active(const AsterInspector *ins)
{
    if (!ins) return false;
    if (ins->ov_show_layers || ins->ov_show_damage) return true;
    if (ins->ov_pick_mode && ins->ov_hover_node) return true;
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

    if (ins->ov_show_box && ins->ov_selected_node &&
        (!ins->ov_pick_mode || ins->ov_hover_node != ins->ov_selected_node)) {
        draw_node_box(ins, target, ins->ov_selected_node, false);
    }
    if ((ins->ov_show_box || ins->ov_pick_mode) && ins->ov_hover_node) {
        draw_node_box(ins, target, ins->ov_hover_node, true);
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
