/* Aster | A S T E R | Remote Inspector Page, Runtime & Input domains | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include "script_internal.h"
#include "base64.h"
#include "inspect.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
    bool oom;
} RawBuf;

static bool png_sink_write(void *ctx, const void *bytes, size_t count)
{
    RawBuf *b = ctx;
    if (b->oom) return false;
    if (count > SIZE_MAX - b->len) { b->oom = true; return false; }
    size_t need = b->len + count;
    if (need > b->cap) {
        size_t ncap = b->cap ? b->cap * 2u : 16384u;
        while (ncap < need) {
            if (ncap > SIZE_MAX / 2u) { ncap = need; break; }
            ncap *= 2u;
        }
        uint8_t *p = realloc(b->data, ncap);
        if (!p) { b->oom = true; return false; }
        b->data = p;
        b->cap = ncap;
    }
    memcpy(b->data + b->len, bytes, count);
    b->len += count;
    return true;
}

static const char *doc_mode_str(AsterDocumentMode m)
{
    switch (m) {
    case ASTER_LIMITED_QUIRKS: return "limited-quirks";
    case ASTER_QUIRKS: return "quirks";
    default: return "no-quirks";
    }
}

static bool handle_page_info(AsterInspector *ins, InsJsonWriter *w)
{
    AsterView *v = ins->view;
    AsterDocument *doc = v ? v->document : NULL;
    ins_jw_obj_begin(w);
    char *url = NULL;
    if (doc && aster_document_current_url(doc, &url) == ASTER_OK && url) {
        ins_jw_key(w, "url"); ins_jw_str(w, url);
        aster_free(v->owner, url);
    } else {
        ins_jw_key(w, "url"); ins_jw_str(w, "");
    }
    /* Extract <title> text if present */
    const char *title_ptr = "";
    size_t title_len = 0;
    if (doc && doc->root) {
        for (AsterNode *n = doc->nodes; n; n = n->all_next) {
            if (aster_node_type(n) == ASTER_NODE_ELEMENT && aster_node_name(n) &&
                strcmp(aster_node_name(n), "title") == 0) {
                AsterNode *t = aster_node_first_child(n);
                if (t && aster_node_type(t) == ASTER_NODE_TEXT) {
                    AsterStringView sv = aster_node_data(t);
                    title_ptr = sv.data ? sv.data : "";
                    title_len = sv.length;
                }
                break;
            }
        }
    }
    ins_jw_key(w, "title"); ins_jw_strn(w, title_ptr, title_len);
    ins_jw_key(w, "mode"); ins_jw_str(w, doc ? doc_mode_str(aster_document_mode(doc)) : "unknown");
    ins_jw_key(w, "visible"); ins_jw_bool(w, doc ? aster_document_visible(doc) : false);
    ins_jw_key(w, "loading"); ins_jw_bool(w, doc ? aster_document_loading(doc) : false);
    ins_jw_key(w, "viewport");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "width"); ins_jw_u64(w, v ? v->width : 0u);
    ins_jw_key(w, "height"); ins_jw_u64(w, v ? v->height : 0u);
    ins_jw_key(w, "pixelWidth"); ins_jw_u64(w, v ? v->pixel_width : 0u);
    ins_jw_key(w, "pixelHeight"); ins_jw_u64(w, v ? v->pixel_height : 0u);
    ins_jw_key(w, "dpr"); ins_jw_f64(w, v ? v->pixel_ratio : 1.0);
    ins_jw_obj_end(w);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_page_resize(AsterInspector *ins, const InsJsonVal *params,
                               InsJsonWriter *w, int *err_code, const char **err_msg)
{
    int64_t width = 0, height = 0;
    double dpr = ins->view ? ins->view->pixel_ratio : 1.0;
    if (!ins_jp_i64(ins_jp_get(params, "width"), &width) ||
        !ins_jp_i64(ins_jp_get(params, "height"), &height) ||
        width <= 0 || height <= 0 || width > 8192 || height > 8192) {
        *err_code = -32602; *err_msg = "valid width and height (1..8192) required"; return true;
    }
    double req_dpr = 0.0;
    if (ins_jp_f64(ins_jp_get(params, "dpr"), &req_dpr) && req_dpr > 0.0 && req_dpr <= 8.0) {
        dpr = req_dpr;
    }
    AsterStatus st = ASTER_OK;
    if (ins->transport.resize_target) {
        st = ins->transport.resize_target(ins->transport.context, (uint32_t)width, (uint32_t)height, dpr);
    } else if (ins->view) {
        st = aster_view_set_display(ins->view, (uint32_t)width, (uint32_t)height, dpr);
    }
    if (st != ASTER_OK) {
        *err_code = -32000; *err_msg = aster_status_string(st); return true;
    }
    ins_jw_obj_begin(w);
    ins_jw_key(w, "width"); ins_jw_u64(w, ins->view->width);
    ins_jw_key(w, "height"); ins_jw_u64(w, ins->view->height);
    ins_jw_key(w, "pixelWidth"); ins_jw_u64(w, ins->view->pixel_width);
    ins_jw_key(w, "pixelHeight"); ins_jw_u64(w, ins->view->pixel_height);
    ins_jw_key(w, "dpr"); ins_jw_f64(w, ins->view->pixel_ratio);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_page_capture(AsterInspector *ins, const InsJsonVal *params,
                                InsJsonWriter *w, int *err_code, const char **err_msg)
{
    if (!ins->target || !ins->target->pixels || !ins->target->width || !ins->target->height) {
        *err_code = -32005; *err_msg = "no Meditation/framebuffer target available"; return true;
    }
    bool flush = true;
    (void)ins_jp_bool(ins_jp_get(params, "flush"), &flush);
    if (flush && ins->view) {
        AsterPixelRect reg = {0};
        (void)aster_view_render_changes(ins->view, *ins->target, false, &reg);
        aster_view_presented(ins->view);
    }
    if (ins->view) (void)aster_view_sync_target_cpu(ins->view);

    AsterDrawTarget sub = *ins->target;
    const InsJsonVal *reg_v = ins_jp_get(params, "region");
    if (reg_v && reg_v->kind == INS_JV_OBJECT) {
        int64_t rx = 0, ry = 0, rw = 0, rh = 0;
        if (!ins_jp_i64(ins_jp_get(reg_v, "x"), &rx) || !ins_jp_i64(ins_jp_get(reg_v, "y"), &ry) ||
            !ins_jp_i64(ins_jp_get(reg_v, "width"), &rw) || !ins_jp_i64(ins_jp_get(reg_v, "height"), &rh) ||
            rx < 0 || ry < 0 || rw <= 0 || rh <= 0 ||
            (uint64_t)rx + (uint64_t)rw > sub.width || (uint64_t)ry + (uint64_t)rh > sub.height) {
            *err_code = -32602; *err_msg = "capture region out of target bounds"; return true;
        }
        sub.pixels = sub.pixels + (size_t)ry * sub.stride_pixels + (size_t)rx;
        sub.width = (uint32_t)rw;
        sub.height = (uint32_t)rh;
    }

    RawBuf png = {0};
    AsterStatus st = aster_meditation_png(sub, png_sink_write, &png);
    if (st != ASTER_OK || png.oom || !png.len) {
        free(png.data);
        *err_code = -32000; *err_msg = "PNG capture failed"; return true;
    }

    size_t b64_len = ((png.len + 2u) / 3u) * 4u;
    char *b64 = malloc(b64_len + 1u);
    if (!b64) {
        free(png.data);
        *err_code = -32002; *err_msg = "out of memory"; return true;
    }
    aster_base64_encode(png.data, png.len, (uint8_t *)b64);
    b64[b64_len] = '\0';

    ins_jw_obj_begin(w);
    ins_jw_key(w, "format"); ins_jw_str(w, "png");
    ins_jw_key(w, "width"); ins_jw_u64(w, sub.width);
    ins_jw_key(w, "height"); ins_jw_u64(w, sub.height);
    ins_jw_key(w, "byteLength"); ins_jw_u64(w, png.len);
    ins_jw_key(w, "dataBase64"); ins_jw_strn(w, b64, b64_len);
    ins_jw_obj_end(w);

    free(b64);
    free(png.data);
    return true;
}

void ins_screencast_on_frame(AsterInspector *ins)
{
    if (!ins || !ins->transport.send_message || !ins->target || !ins->target->pixels || !ins->view) return;
    uint64_t now = ins->view->owner ? aster_now_ns(ins->view->owner) : 0u;
    uint64_t pgen = ins->view->paint_generation;
    uint64_t drev = ins->view->document ? ins->view->document->revision : 0u;
    bool frame_painted = ins->view->render_reason && strcmp(ins->view->render_reason, "clean") != 0;
    bool changed = frame_painted || (pgen != ins->last_sc_paint_gen) || (drev != ins->last_sc_doc_rev) ||
                   (ins->target->width != ins->last_sc_w) || (ins->target->height != ins->last_sc_h);

    bool any_due = false;
    for (size_t i = 0; i < INS_MAX_CLIENTS; ++i) {
        InsClient *cl = &ins->clients[i];
        if (!cl->active || !(cl->subs & INS_SUB_SCREENCAST)) continue;
        if (!cl->sc_force_next && cl->sc_only_dirty && !changed) continue;
        if (!cl->sc_force_next && cl->sc_last_sent_ns && now >= cl->sc_last_sent_ns &&
            (now - cl->sc_last_sent_ns) < cl->sc_min_interval_ns) continue;
        any_due = true;
        break;
    }
    if (!any_due) return;

    (void)aster_view_sync_target_cpu(ins->view);
    RawBuf png = {0};
    if (aster_meditation_png(*ins->target, png_sink_write, &png) != ASTER_OK || png.oom || !png.len) {
        free(png.data);
        return;
    }
    size_t b64_len = ((png.len + 2u) / 3u) * 4u;
    char *b64 = malloc(b64_len + 1u);
    if (!b64) { free(png.data); return; }
    aster_base64_encode(png.data, png.len, (uint8_t *)b64);
    b64[b64_len] = '\0';

    ins_jw_reset(&ins->out);
    ins_jw_obj_begin(&ins->out);
    ins_jw_key(&ins->out, "jsonrpc"); ins_jw_str(&ins->out, "2.0");
    ins_jw_key(&ins->out, "method");  ins_jw_str(&ins->out, "Page.screencastFrame");
    ins_jw_key(&ins->out, "params");
    ins_jw_obj_begin(&ins->out);
    ins_jw_key(&ins->out, "format"); ins_jw_str(&ins->out, "png");
    ins_jw_key(&ins->out, "width"); ins_jw_u64(&ins->out, ins->target->width);
    ins_jw_key(&ins->out, "height"); ins_jw_u64(&ins->out, ins->target->height);
    ins_jw_key(&ins->out, "viewportWidth"); ins_jw_u64(&ins->out, ins->view->width);
    ins_jw_key(&ins->out, "viewportHeight"); ins_jw_u64(&ins->out, ins->view->height);
    ins_jw_key(&ins->out, "dpr"); ins_jw_f64(&ins->out, ins->view->pixel_ratio);
    ins_jw_key(&ins->out, "timestampNs"); ins_jw_u64(&ins->out, now);
    ins_jw_key(&ins->out, "frameSeq"); ins_jw_u64(&ins->out, ins->frame_counter);
    ins_jw_key(&ins->out, "byteLength"); ins_jw_u64(&ins->out, png.len);
    ins_jw_key(&ins->out, "dataBase64"); ins_jw_strn(&ins->out, b64, b64_len);
    ins_jw_obj_end(&ins->out);
    ins_jw_obj_end(&ins->out);

    if (!ins->out.oom) {
        for (size_t i = 0; i < INS_MAX_CLIENTS; ++i) {
            InsClient *cl = &ins->clients[i];
            if (!cl->active || !(cl->subs & INS_SUB_SCREENCAST)) continue;
            if (!cl->sc_force_next && cl->sc_only_dirty && !changed) continue;
            if (!cl->sc_force_next && cl->sc_last_sent_ns && now >= cl->sc_last_sent_ns &&
                (now - cl->sc_last_sent_ns) < cl->sc_min_interval_ns) continue;
            (void)ins->transport.send_message(ins->transport.context, cl->client_id,
                                              ins->out.data, ins->out.len);
            cl->sc_last_sent_ns = now;
            cl->sc_force_next = false;
        }
        ins->last_sc_paint_gen = pgen;
        ins->last_sc_doc_rev = drev;
        ins->last_sc_w = ins->target->width;
        ins->last_sc_h = ins->target->height;
    }

    free(b64);
    free(png.data);
}

static bool handle_page_start_screencast(AsterInspector *ins, uint32_t client_id, const InsJsonVal *params,
                                         InsJsonWriter *w, int *err_code, const char **err_msg)
{
    if (!ins->target || !ins->target->pixels) {
        *err_code = -32005; *err_msg = "no Meditation/framebuffer target available"; return true;
    }
    InsClient *cl = ins_find_or_add_client(ins, client_id);
    if (!cl) { *err_code = -32000; *err_msg = "client table full"; return true; }
    int64_t max_fps = 10;
    bool only_dirty = true;
    (void)ins_jp_i64(ins_jp_get(params, "maxFps"), &max_fps);
    (void)ins_jp_bool(ins_jp_get(params, "onlyWhenDirty"), &only_dirty);
    if (max_fps < 1) max_fps = 1;
    if (max_fps > 60) max_fps = 60;
    cl->subs |= INS_SUB_SCREENCAST;
    cl->sc_only_dirty = only_dirty;
    cl->sc_min_interval_ns = UINT64_C(1000000000) / (uint64_t)max_fps;
    cl->sc_force_next = true;
    cl->sc_last_sent_ns = 0;

    ins_jw_obj_begin(w);
    ins_jw_key(w, "streaming"); ins_jw_bool(w, true);
    ins_jw_key(w, "maxFps"); ins_jw_i64(w, max_fps);
    ins_jw_key(w, "onlyWhenDirty"); ins_jw_bool(w, only_dirty);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_page_stop_screencast(AsterInspector *ins, uint32_t client_id, InsJsonWriter *w)
{
    InsClient *cl = ins_find_or_add_client(ins, client_id);
    if (cl) cl->subs &= ~INS_SUB_SCREENCAST;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "streaming"); ins_jw_bool(w, false);
    ins_jw_obj_end(w);
    return true;
}

/* ---- Runtime.evaluate (reuses safe RT-only preview without invoking getters) ---- */

typedef struct {
    RawBuf preview;
    bool threw;
    const AsterNode *node;
} EvalCapture;

static void eval_preview_write(void *opaque, const char *s, size_t n)
{
    EvalCapture *ec = opaque;
    if (ec->preview.len + n > 32768u) {
        n = ec->preview.len < 32768u ? (32768u - ec->preview.len) : 0u;
    }
    if (n) (void)png_sink_write(&ec->preview, s, n);
}

static void eval_inspect_cb(JSContext *ctx, JSValueConst value, bool threw,
                            const AsterNode *node, void *opaque)
{
    EvalCapture *ec = opaque;
    ec->threw = threw;
    ec->node = node;
    JSPrintValueOptions options;
    JS_PrintValueSetDefaultOptions(&options);
    options.max_depth = 3;
    options.max_item_count = 24;
    options.max_string_length = 1024;
    if (threw && JS_IsError(ctx, value)) {
        JS_PrintValue(ctx, eval_preview_write, ec, value, &options);
    } else {
        /* Store last result as $_ like Chrome/Safari DevTools Console */
        JSValue g = JS_GetGlobalObject(ctx);
        (void)JS_SetPropertyStr(ctx, g, "$_", JS_DupValue(ctx, value));
        JS_FreeValue(ctx, g);
        /* RT-only inspection never executes application getters. */
        JS_PrintValueRT(JS_GetRuntime(ctx), eval_preview_write, ec, value, &options);
    }
    if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));
}

static bool handle_runtime_evaluate(AsterInspector *ins, const InsJsonVal *params,
                                    InsJsonWriter *w, int *err_code, const char **err_msg)
{
    if (!ins->script) { *err_code = -32005; *err_msg = "script runtime unavailable"; return true; }
    const char *expr = NULL;
    size_t expr_len = 0;
    if (!ins_jp_str(ins_jp_get(params, "expression"), &expr, &expr_len)) {
        *err_code = -32602; *err_msg = "expression string required"; return true;
    }
    int64_t sel_nid = 0;
    (void)ins_jp_i64(ins_jp_get(params, "selectedNodeId"), &sel_nid);
    uint32_t bind_nid = sel_nid > 0 ? (uint32_t)sel_nid : ins->ov_selected_node;
    if (bind_nid && ins->script->context) {
        AsterNode *sn = ins_resolve_node(ins, bind_nid);
        if (sn) {
            JSContext *ctx = ins->script->context;
            JSValue wrapped = script_wrap(ins->script, sn);
            if (!JS_IsException(wrapped)) {
                JSValue g = JS_GetGlobalObject(ctx);
                (void)JS_SetPropertyStr(ctx, g, "$0", wrapped);
                JS_FreeValue(ctx, g);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
    }
    EvalCapture ec = {0};
    AsterStatus st = script_run_classic(ins->script, expr, expr_len, "<inspector>",
                                        (AsterScriptBytecode){0}, false, 0, 0,
                                        eval_inspect_cb, &ec);
    if (st != ASTER_OK && st != ASTER_INVALID) {
        free(ec.preview.data);
        *err_code = -32000; *err_msg = aster_status_string(st); return true;
    }
    ins_jw_obj_begin(w);
    ins_jw_key(w, "threw"); ins_jw_bool(w, ec.threw);
    ins_jw_key(w, "value"); ins_jw_strn(w, (const char *)ec.preview.data, ec.preview.len);
    if (ec.node) {
        ins_jw_key(w, "nodeId"); ins_jw_u64(w, ins_node_id(ins, ec.node));
        ins_jw_key(w, "nodeHint"); ins_write_node_hint(w, ec.node);
    }
    ins_jw_obj_end(w);
    free(ec.preview.data);
    return true;
}

static uint32_t parse_input_modifiers(const InsJsonVal *params)
{
    uint32_t mods = 0u;
    int64_t mask = 0;
    if (ins_jp_i64(ins_jp_get(params, "modifiers"), &mask) && mask >= 0) {
        mods = (uint32_t)mask;
    }
    bool b = false;
    if (ins_jp_bool(ins_jp_get(params, "shift"), &b) && b) mods |= ASTER_MOD_SHIFT;
    if (ins_jp_bool(ins_jp_get(params, "ctrl"), &b) && b) mods |= ASTER_MOD_CONTROL;
    if (ins_jp_bool(ins_jp_get(params, "alt"), &b) && b) mods |= ASTER_MOD_ALT;
    if (ins_jp_bool(ins_jp_get(params, "meta"), &b) && b) mods |= ASTER_MOD_META;
    return mods;
}

static AsterPointerType parse_pointer_type(const InsJsonVal *params)
{
    const char *pt = NULL;
    size_t pt_len = 0;
    if (ins_jp_str(ins_jp_get(params, "pointerType"), &pt, &pt_len) && pt_len == 5 &&
        memcmp(pt, "touch", 5) == 0) {
        return ASTER_POINTER_TOUCH;
    }
    return ASTER_POINTER_MOUSE;
}

static bool handle_input_dispatch(AsterInspector *ins, const InsJsonVal *params,
                                  InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    const char *kind = NULL;
    size_t kind_len = 0;
    if (!ins_jp_str(ins_jp_get(params, "type"), &kind, &kind_len) || !kind_len) {
        *err_code = -32602; *err_msg = "type required (click|pointer|wheel|key|text|composition|focus)"; return true;
    }

    uint32_t mods = parse_input_modifiers(params);
    AsterStatus st = ASTER_OK;
    if (strcmp(kind, "click") == 0) {
        double x = 0, y = 0;
        int64_t button = 0;
        if (!ins_jp_f64(ins_jp_get(params, "x"), &x) || !ins_jp_f64(ins_jp_get(params, "y"), &y)) {
            *err_code = -32602; *err_msg = "x and y required"; return true;
        }
        (void)ins_jp_i64(ins_jp_get(params, "button"), &button);
        AsterPointerType ptype = parse_pointer_type(params);
        uint32_t bmask = button == 2 ? 2u : (button == 1 ? 4u : 1u);
        uint64_t pid = ptype == ASTER_POINTER_TOUCH ? 2u : 1u;
        AsterInput move = { .type = ASTER_POINTER_MOVE, .pointer_id = pid, .pointer_type = ptype, .modifiers = mods, .button = -1, .x = (float)x, .y = (float)y };
        AsterInput down = { .type = ASTER_POINTER_DOWN, .pointer_id = pid, .pointer_type = ptype, .modifiers = mods, .button = (int32_t)button, .buttons = bmask, .x = (float)x, .y = (float)y, .pressure = 0.5f };
        AsterInput up   = { .type = ASTER_POINTER_UP,   .pointer_id = pid, .pointer_type = ptype, .modifiers = mods, .button = (int32_t)button, .buttons = 0, .x = (float)x, .y = (float)y, .pressure = 0.0f };
        st = (ptype == ASTER_POINTER_MOUSE) ? aster_input_post(v->owner, &move) : ASTER_OK;
        if (st == ASTER_OK) st = aster_input_post(v->owner, &down);
        if (st == ASTER_OK) st = aster_input_post(v->owner, &up);
    } else if (strcmp(kind, "pointer") == 0) {
        const char *action = NULL;
        size_t alen = 0;
        double x = 0, y = 0, pressure = -1.0;
        int64_t button = -1, buttons = 0, pointer_id = 0;
        if (!ins_jp_str(ins_jp_get(params, "action"), &action, &alen) ||
            !ins_jp_f64(ins_jp_get(params, "x"), &x) || !ins_jp_f64(ins_jp_get(params, "y"), &y)) {
            *err_code = -32602; *err_msg = "action (move|down|up|cancel|enter|leave), x, y required"; return true;
        }
        (void)ins_jp_i64(ins_jp_get(params, "button"), &button);
        (void)ins_jp_i64(ins_jp_get(params, "buttons"), &buttons);
        (void)ins_jp_i64(ins_jp_get(params, "pointerId"), &pointer_id);
        (void)ins_jp_f64(ins_jp_get(params, "pressure"), &pressure);
        AsterPointerType ptype = parse_pointer_type(params);
        uint64_t pid = pointer_id > 0 ? (uint64_t)pointer_id : (ptype == ASTER_POINTER_TOUCH ? 2u : 1u);
        AsterInput inp = {
            .pointer_id = pid,
            .pointer_type = ptype,
            .modifiers = mods,
            .x = (float)x,
            .y = (float)y,
            .button = (int32_t)button,
            .buttons = buttons >= 0 ? (uint32_t)buttons : 0u,
            .pressure = pressure >= 0.0 ? (float)pressure : 0.0f
        };
        bool coalesce = false;
        if (strcmp(action, "move") == 0) {
            inp.type = ASTER_POINTER_MOVE;
            inp.button = -1;
            if (pressure < 0.0 && inp.buttons) inp.pressure = 0.5f;
            coalesce = true;
        } else if (strcmp(action, "down") == 0) {
            inp.type = ASTER_POINTER_DOWN;
            if (inp.button < 0) inp.button = 0;
            if (inp.buttons == 0) inp.buttons = inp.button == 2 ? 2u : (inp.button == 1 ? 4u : 1u);
            if (pressure < 0.0) inp.pressure = 0.5f;
        } else if (strcmp(action, "up") == 0) {
            inp.type = ASTER_POINTER_UP;
            if (inp.button < 0) inp.button = 0;
        } else if (strcmp(action, "cancel") == 0) {
            inp.type = ASTER_POINTER_CANCEL;
            inp.buttons = 0;
        } else if (strcmp(action, "enter") == 0) {
            inp.type = ASTER_POINTER_ENTER_VIEW;
            inp.button = -1;
        } else if (strcmp(action, "leave") == 0) {
            inp.type = ASTER_POINTER_LEAVE_VIEW;
            inp.button = -1;
        } else {
            *err_code = -32602; *err_msg = "unknown pointer action"; return true;
        }
        st = coalesce ? aster_input_post_coalesced(v->owner, &inp) : aster_input_post(v->owner, &inp);
    } else if (strcmp(kind, "wheel") == 0) {
        double x = 0, y = 0, dx = 0, dy = 0;
        (void)ins_jp_f64(ins_jp_get(params, "x"), &x);
        (void)ins_jp_f64(ins_jp_get(params, "y"), &y);
        (void)ins_jp_f64(ins_jp_get(params, "deltaX"), &dx);
        (void)ins_jp_f64(ins_jp_get(params, "deltaY"), &dy);
        AsterInput inp = { .type = ASTER_WHEEL, .modifiers = mods, .x = (float)x, .y = (float)y, .delta_x = (float)dx, .delta_y = (float)dy };
        st = aster_input_post(v->owner, &inp);
    } else if (strcmp(kind, "key") == 0) {
        const char *action = NULL, *key = NULL, *code = NULL;
        size_t alen = 0, klen = 0, clen = 0;
        bool repeat = false;
        int64_t location = 0;
        if (!ins_jp_str(ins_jp_get(params, "action"), &action, &alen) ||
            !ins_jp_str(ins_jp_get(params, "key"), &key, &klen) || !klen) {
            *err_code = -32602; *err_msg = "action (down|up|press) and key required"; return true;
        }
        (void)ins_jp_str(ins_jp_get(params, "code"), &code, &clen);
        (void)ins_jp_bool(ins_jp_get(params, "repeat"), &repeat);
        (void)ins_jp_i64(ins_jp_get(params, "location"), &location);
        AsterInput inp = { .modifiers = mods, .repeat = repeat, .key_location = location > 0 ? (uint32_t)location : 0u };
        aster_prof_copy_str(inp.key, sizeof(inp.key), key);
        aster_prof_copy_str(inp.code, sizeof(inp.code), code ? code : key);
        if (strcmp(action, "down") == 0) {
            inp.type = ASTER_KEY_DOWN;
            st = aster_input_post(v->owner, &inp);
        } else if (strcmp(action, "up") == 0) {
            inp.type = ASTER_KEY_UP;
            st = aster_input_post(v->owner, &inp);
        } else if (strcmp(action, "press") == 0) {
            inp.type = ASTER_KEY_DOWN;
            st = aster_input_post(v->owner, &inp);
            if (st == ASTER_OK) { inp.type = ASTER_KEY_UP; inp.repeat = false; st = aster_input_post(v->owner, &inp); }
        } else {
            *err_code = -32602; *err_msg = "unknown key action"; return true;
        }
    } else if (strcmp(kind, "text") == 0) {
        const char *txt = NULL;
        size_t tlen = 0;
        if (!ins_jp_str(ins_jp_get(params, "text"), &txt, &tlen)) {
            *err_code = -32602; *err_msg = "text string required"; return true;
        }
        AsterInput inp = { .type = ASTER_TEXT_INPUT, .modifiers = mods, .text = txt, .text_length = tlen };
        st = aster_input_post(v->owner, &inp);
    } else if (strcmp(kind, "composition") == 0) {
        const char *action = NULL, *txt = "";
        size_t alen = 0, tlen = 0;
        if (!ins_jp_str(ins_jp_get(params, "action"), &action, &alen)) {
            *err_code = -32602; *err_msg = "action (start|update|end) required"; return true;
        }
        (void)ins_jp_str(ins_jp_get(params, "text"), &txt, &tlen);
        AsterInput inp = { .modifiers = mods, .text = txt, .text_length = tlen };
        if (strcmp(action, "start") == 0) inp.type = ASTER_COMPOSITION_START;
        else if (strcmp(action, "update") == 0) inp.type = ASTER_COMPOSITION_UPDATE;
        else if (strcmp(action, "end") == 0) inp.type = ASTER_COMPOSITION_END;
        else { *err_code = -32602; *err_msg = "unknown composition action"; return true; }
        st = aster_input_post(v->owner, &inp);
    } else if (strcmp(kind, "focus") == 0) {
        bool win_focus = false;
        if (ins_jp_bool(ins_jp_get(params, "window"), &win_focus)) {
            AsterInput inp = { .type = win_focus ? ASTER_FOCUS_IN : ASTER_FOCUS_OUT };
            st = aster_input_post(v->owner, &inp);
        } else {
            int64_t nid = 0;
            AsterNode *node = NULL;
            if (ins_jp_i64(ins_jp_get(params, "nodeId"), &nid) && nid > 0) {
                node = ins_resolve_node(ins, (uint32_t)nid);
                if (!node) { *err_code = -32004; *err_msg = "nodeId not found"; return true; }
            }
            st = aster_view_focus(v, node, false);
        }
    } else {
        *err_code = -32602; *err_msg = "unsupported input type"; return true;
    }

    if (st != ASTER_OK) {
        *err_code = -32000; *err_msg = aster_status_string(st); return true;
    }
    ins_jw_obj_begin(w);
    ins_jw_key(w, "dispatched"); ins_jw_bool(w, true);
    ins_jw_obj_end(w);
    return true;
}

static bool handle_page_reload(AsterInspector *ins, const InsJsonVal *params,
                               InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    if (!v || !v->document) { *err_code = -32001; *err_msg = "no document"; return true; }
    bool clear_net = false;
    (void)ins_jp_bool(ins_jp_get(params, "clearNetwork"), &clear_net);
    if (clear_net) {
        ins->prof.net_head = 0u;
        ins->prof.net_count = 0u;
    }
    AsterStatus st = dom_location_write(v->document, LOC_RELOAD, "");
    if (st != ASTER_OK && st != ASTER_UNSUPPORTED) {
        *err_code = -32000; *err_msg = aster_status_string(st); return true;
    }
    char *url = NULL;
    (void)aster_document_current_url(v->document, &url);
    ins_jw_obj_begin(w);
    ins_jw_key(w, "reloading"); ins_jw_bool(w, true);
    ins_jw_key(w, "url"); ins_jw_str(w, url ? url : "");
    ins_jw_obj_end(w);
    if (url) aster_free(v->owner, url);
    return true;
}

static bool handle_page_navigate(AsterInspector *ins, const InsJsonVal *params,
                                 InsJsonWriter *w, int *err_code, const char **err_msg)
{
    AsterView *v = ins->view;
    if (!v || !v->document) { *err_code = -32001; *err_msg = "no document"; return true; }
    const char *url = NULL;
    size_t ulen = 0;
    if (!ins_jp_str(ins_jp_get(params, "url"), &url, &ulen) || !ulen) {
        *err_code = -32602; *err_msg = "url string required"; return true;
    }
    char *url_z = malloc(ulen + 1u);
    if (!url_z) { *err_code = -32002; *err_msg = "out of memory"; return true; }
    memcpy(url_z, url, ulen);
    url_z[ulen] = '\0';
    bool clear_net = false;
    (void)ins_jp_bool(ins_jp_get(params, "clearNetwork"), &clear_net);
    if (clear_net) {
        ins->prof.net_head = 0u;
        ins->prof.net_count = 0u;
    }
    AsterStatus st = dom_location_write(v->document, LOC_HREF, url_z);
    if (st != ASTER_OK && st != ASTER_UNSUPPORTED) {
        free(url_z);
        *err_code = (st == ASTER_DENIED) ? -32003 : -32000;
        *err_msg = aster_status_string(st);
        return true;
    }
    ins_jw_obj_begin(w);
    ins_jw_key(w, "navigating"); ins_jw_bool(w, true);
    ins_jw_key(w, "url"); ins_jw_strn(w, url_z, ulen);
    ins_jw_obj_end(w);
    free(url_z);
    return true;
}

bool ins_handle_page_runtime(AsterInspector *ins, uint32_t client_id, const char *method,
                             const InsJsonVal *params, InsJsonWriter *w,
                             int *err_code, const char **err_msg)
{
    if (strcmp(method, "Page.getInfo") == 0) return handle_page_info(ins, w);
    if (strcmp(method, "Page.reload") == 0) return handle_page_reload(ins, params, w, err_code, err_msg);
    if (strcmp(method, "Page.navigate") == 0) return handle_page_navigate(ins, params, w, err_code, err_msg);
    if (strcmp(method, "Page.resize") == 0) return handle_page_resize(ins, params, w, err_code, err_msg);
    if (strcmp(method, "Page.capture") == 0) return handle_page_capture(ins, params, w, err_code, err_msg);
    if (strcmp(method, "Page.startScreencast") == 0) return handle_page_start_screencast(ins, client_id, params, w, err_code, err_msg);
    if (strcmp(method, "Page.stopScreencast") == 0) return handle_page_stop_screencast(ins, client_id, w);
    if (strcmp(method, "Runtime.evaluate") == 0) return handle_runtime_evaluate(ins, params, w, err_code, err_msg);
    if (strcmp(method, "Runtime.resume") == 0) {
        ins->paused = false;
        ins_jw_obj_begin(w);
        ins_jw_key(w, "paused"); ins_jw_bool(w, false);
        ins_jw_obj_end(w);
        return true;
    }
    if (strcmp(method, "Runtime.quit") == 0) {
        ins->paused = false;
        ins->quit_requested = true;
        ins_jw_obj_begin(w);
        ins_jw_key(w, "quitting"); ins_jw_bool(w, true);
        ins_jw_obj_end(w);
        return true;
    }
    if (strcmp(method, "Input.dispatch") == 0) return handle_input_dispatch(ins, params, w, err_code, err_msg);
    return false;
}
