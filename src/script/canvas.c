/* Aster | Native C11 HTMLCanvasElement, CanvasRenderingContext2D, ImageData & TextMetrics | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include <inttypes.h>
#include "script_internal.h"
#include "qjs_modules.h"
#include "canvas.h"
#include "../canvas/dash.h"
#include "../canvas/text.h"
#include "../core/base64.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct Canvas2DSaved {
    JSValue fill, stroke;
    struct Canvas2DSaved *next;
} Canvas2DSaved;

typedef struct {
    JSValue canvas;
    JSValue fill, stroke;
    Canvas2DSaved *saved;
    uint64_t epoch;
    AsterScript *script;
} Canvas2DContext;

typedef struct {
    double values[CANVAS_TEXT_METRIC_COUNT];
} ScriptTextMetrics;

typedef struct {
    uint32_t width, height;
    JSValue data;
} ScriptImageData;

static JSClassID canvas2d_class, text_metrics_class, image_data_class;

static JSValue illegal_ctx_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static AsterNode *receiver(JSContext *ctx, JSValueConst value)
{
    AsterNode *n = script_node(ctx, value);
    if (n && dom_is(n, "canvas")) return n;
    if (n) JS_ThrowTypeError(ctx, "Illegal HTMLCanvasElement receiver");
    return NULL;
}

static void ctx2d_clear_saved(JSRuntime *rt, Canvas2DContext *c)
{
    Canvas2DSaved *cur = c->saved;
    c->saved = NULL;
    while (cur) {
        Canvas2DSaved *next = cur->next;
        aster_qjs_free_traced(rt, cur->fill);
        aster_qjs_free_traced(rt, cur->stroke);
        js_free_rt(rt, cur);
        cur = next;
    }
}

static void ctx2d_reset_styles_rt(JSRuntime *rt, Canvas2DContext *c)
{
    aster_qjs_free_traced(rt, c->fill); c->fill = JS_NULL;
    aster_qjs_free_traced(rt, c->stroke); c->stroke = JS_NULL;
    ctx2d_clear_saved(rt, c);
}

static void ctx2d_observe_reset(void *opaque)
{
    Canvas2DContext *c = opaque;
    ctx2d_reset_styles_rt(c->script->runtime, c);
}

static void ctx2d_sync_epoch(JSContext *ctx, Canvas2DContext *c, CanvasPaint *p)
{
    uint64_t ep = canvas_paint_state_epoch(p);
    if (ep != c->epoch) {
        ctx2d_reset_styles_rt(JS_GetRuntime(ctx), c);
        c->epoch = ep;
    }
}

static void ctx2d_finalize(JSRuntime *rt, JSValue val)
{
    Canvas2DContext *c = JS_GetOpaque(val, canvas2d_class);
    if (!c) return;
    ctx2d_reset_styles_rt(rt, c);
    aster_qjs_free_traced(rt, c->canvas);
    js_free_rt(rt, c);
}

static void ctx2d_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    Canvas2DContext *c = JS_GetOpaque(val, canvas2d_class);
    if (!c) return;
    JS_MarkValue(rt, c->canvas, mark);
    JS_MarkValue(rt, c->fill, mark);
    JS_MarkValue(rt, c->stroke, mark);
    for (Canvas2DSaved *s = c->saved; s; s = s->next) {
        JS_MarkValue(rt, s->fill, mark);
        JS_MarkValue(rt, s->stroke, mark);
    }
}

static Canvas2DContext *ctx2d_get(JSContext *ctx, JSValueConst self, AsterNode **node_out, CanvasPaint **paint_out)
{
    Canvas2DContext *c = JS_GetOpaque2(ctx, self, canvas2d_class);
    if (!c) return NULL;
    AsterNode *n = script_node(ctx, c->canvas);
    if (!n || (!n->canvas && !dom_is(n, "canvas"))) {
        JS_ThrowTypeError(ctx, "Illegal CanvasRenderingContext2D receiver");
        return NULL;
    }
    if (node_out) *node_out = n;
    if (paint_out) {
        if (!n->canvas) { script_dom_error(ctx, "InvalidStateError", "No Canvas context"); return NULL; }
        *paint_out = n->canvas;
    }
    return c;
}

static JSValue size_get(JSContext *ctx, JSValueConst self, int height)
{
    AsterNode *n = receiver(ctx, self);
    return n ? JS_NewUint32(ctx, dom_canvas_dimension(n, height != 0)) : JS_EXCEPTION;
}

static JSValue size_set(JSContext *ctx, JSValueConst self, JSValueConst value, int height)
{
    AsterNode *n = receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    uint32_t size;
    if (JS_ToUint32(ctx, &size, value) < 0) return JS_EXCEPTION;
    char text[16];
    int length = snprintf(text, sizeof(text), "%" PRIu32, size);
    AsterStatus status = aster_node_set_attribute(n, height ? "height" : "width", text, (size_t)length);
    if (status == ASTER_OK) status = script_sync(script_context(ctx));
    return script_status(ctx, status);
}

static JSValue numbers(JSContext *ctx, const double *values, unsigned count)
{
    JSValue result = JS_NewArray(ctx);
    if (JS_IsException(result)) return result;
    for (unsigned i = 0; i < count; ++i)
        if (JS_DefinePropertyValueUint32(ctx, result, i, JS_NewFloat64(ctx, values[i]), JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, result);
            return JS_EXCEPTION;
        }
    return result;
}

static CanvasMatrix matrix_mul(CanvasMatrix a, CanvasMatrix b)
{
    return (CanvasMatrix){
        a.a * b.a + a.c * b.b,
        a.b * b.a + a.d * b.b,
        a.a * b.c + a.c * b.d,
        a.b * b.c + a.d * b.d,
        a.a * b.e + a.c * b.f + a.e,
        a.b * b.e + a.d * b.f + a.f
    };
}

/* TextMetrics */
static void tm_finalize(JSRuntime *rt, JSValue val)
{
    js_free_rt(rt, JS_GetOpaque(val, text_metrics_class));
}

static JSValue tm_get(JSContext *ctx, JSValueConst self, int idx)
{
    ScriptTextMetrics *m = JS_GetOpaque(self, text_metrics_class);
    if (!m) return JS_ThrowTypeError(ctx, "Illegal TextMetrics receiver");
    return JS_NewFloat64(ctx, m->values[idx]);
}

/* ImageData */
static void imgdata_finalize(JSRuntime *rt, JSValue val)
{
    ScriptImageData *d = JS_GetOpaque(val, image_data_class);
    if (d) { aster_qjs_free_traced(rt, d->data); js_free_rt(rt, d); }
}

static void imgdata_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    ScriptImageData *d = JS_GetOpaque(val, image_data_class);
    if (d) JS_MarkValue(rt, d->data, mark);
}

static ScriptImageData *imgdata_state(JSContext *ctx, JSValueConst self)
{
    ScriptImageData *d = JS_GetOpaque(self, image_data_class);
    if (!d) JS_ThrowTypeError(ctx, "Illegal ImageData receiver");
    return d;
}

static JSValue new_clamped_array(JSContext *ctx, uint32_t byte_len)
{
    JSValue len_v = JS_NewUint32(ctx, byte_len);
    JSValue ta = JS_NewTypedArray(ctx, 1, &len_v, JS_TYPED_ARRAY_UINT8C);
    JS_FreeValue(ctx, len_v);
    return ta;
}

static JSValue new_image_data_wh(JSContext *ctx, JSValueConst new_target, uint32_t w, uint32_t h)
{
    if (!w || !h) return script_dom_error(ctx, "IndexSizeError", "Zero image dimension");
    if ((uint64_t)w * (uint64_t)h > 0x1fffffffULL)
        return JS_ThrowRangeError(ctx, "ImageData exceeds addressable storage");
    JSValue obj = JS_IsUndefined(new_target) ? JS_NewObjectClass(ctx, image_data_class) :
        aster_qjs_object_from_constructor(ctx, new_target, image_data_class);
    if (JS_IsException(obj)) return obj;
    JSValue ta = new_clamped_array(ctx, w * h * 4u);
    if (JS_IsException(ta)) { JS_FreeValue(ctx, obj); return ta; }
    ScriptImageData *d = js_malloc(ctx, sizeof(*d));
    if (!d) { JS_FreeValue(ctx, ta); JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *d = (ScriptImageData){.width = w, .height = h, .data = JS_UNDEFINED};
    JS_SetOpaque(obj, d);
    d->data = aster_qjs_own_traced(ctx, ta);
    return obj;
}

static JSValue imgdata_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue u8c_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Uint8ClampedArray");
    JS_FreeValue(ctx, global);
    if (JS_IsException(u8c_ctor)) return JS_EXCEPTION;
    int is_u8c = JS_IsInstanceOf(ctx, argv[0], u8c_ctor);
    JS_FreeValue(ctx, u8c_ctor);
    if (is_u8c < 0) return JS_EXCEPTION;

    if (is_u8c) {
        uint32_t w = 0;
        if (JS_ToUint32(ctx, &w, argv[1]) < 0) return JS_EXCEPTION;
        size_t boff = 0, blen = 0, bpe = 0;
        JSValue ab = JS_GetTypedArrayBuffer(ctx, argv[0], &boff, &blen, &bpe);
        if (JS_IsException(ab)) return ab;
        JS_FreeValue(ctx, ab);
        if (!blen || (blen % 4u) != 0 || !w || (blen % ((size_t)w * 4u)) != 0)
            return script_dom_error(ctx, "IndexSizeError", "Invalid pixel dimensions");
        size_t h_sz = blen / ((size_t)w * 4u);
        if (h_sz > UINT32_MAX) return script_dom_error(ctx, "IndexSizeError", "Invalid pixel dimensions");
        uint32_t h = (uint32_t)h_sz;
        if (argc > 2 && !JS_IsUndefined(argv[2])) {
            uint32_t given_h = 0;
            if (JS_ToUint32(ctx, &given_h, argv[2]) < 0) return JS_EXCEPTION;
            if (given_h != h) return script_dom_error(ctx, "IndexSizeError", "Invalid pixel dimensions");
        }
        JSValue obj = aster_qjs_object_from_constructor(ctx, new_target, image_data_class);
        if (JS_IsException(obj)) return obj;
        ScriptImageData *d = js_malloc(ctx, sizeof(*d));
        if (!d) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
        *d = (ScriptImageData){.width = w, .height = h, .data = JS_UNDEFINED};
        JS_SetOpaque(obj, d);
        d->data = aster_qjs_dup_traced(ctx, argv[0]);
        return obj;
    }

    uint32_t w = 0, h = 0;
    if (JS_ToUint32(ctx, &w, argv[0]) < 0 || JS_ToUint32(ctx, &h, argv[1]) < 0)
        return JS_EXCEPTION;
    return new_image_data_wh(ctx, new_target, w, h);
}

static JSValue imgdata_get(JSContext *ctx, JSValueConst self, int field)
{
    ScriptImageData *d = imgdata_state(ctx, self);
    if (!d) return JS_EXCEPTION;
    if (field == 0) return JS_NewUint32(ctx, d->width);
    if (field == 1) return JS_NewUint32(ctx, d->height);
    if (field == 2) return JS_DupValue(ctx, d->data);
    return JS_NewString(ctx, "srgb");
}

/* CanvasRenderingContext2D methods */
static JSValue ctx2d_canvas_get(JSContext *ctx, JSValueConst self)
{
    Canvas2DContext *c = JS_GetOpaque2(ctx, self, canvas2d_class);
    return c ? JS_DupValue(ctx, c->canvas) : JS_EXCEPTION;
}

static JSValue ctx2d_is_lost(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    return JS_NewBool(ctx, canvas_paint_info(p).lost);
}

static JSValue ctx2d_reset(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    Canvas2DContext *c = ctx2d_get(ctx, self, &n, &p);
    if (!c) return JS_EXCEPTION;
    AsterStatus st = canvas_paint_reset(p, dom_canvas_dimension(n, false), dom_canvas_dimension(n, true));
    dom_canvas_changed(n);
    ctx2d_sync_epoch(ctx, c, p);
    return script_status(ctx, st);
}

static JSValue ctx2d_save(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    CanvasPaint *p = NULL;
    Canvas2DContext *c = ctx2d_get(ctx, self, NULL, &p);
    if (!c) return JS_EXCEPTION;
    ctx2d_sync_epoch(ctx, c, p);
    if (canvas_paint_info(p).lost) return JS_UNDEFINED;
    AsterStatus st = canvas_paint_save(p);
    if (st != ASTER_OK) return script_status(ctx, st);
    Canvas2DSaved *frame = js_malloc(ctx, sizeof(*frame));
    if (!frame) return JS_EXCEPTION;
    frame->fill = aster_qjs_dup_traced(ctx, c->fill);
    frame->stroke = aster_qjs_dup_traced(ctx, c->stroke);
    frame->next = c->saved;
    c->saved = frame;
    return JS_UNDEFINED;
}

static JSValue ctx2d_restore(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    CanvasPaint *p = NULL;
    Canvas2DContext *c = ctx2d_get(ctx, self, NULL, &p);
    if (!c) return JS_EXCEPTION;
    ctx2d_sync_epoch(ctx, c, p);
    if (canvas_paint_info(p).lost) return JS_UNDEFINED;
    AsterStatus st = canvas_paint_restore(p);
    if (st != ASTER_OK) return script_status(ctx, st);
    if (c->saved) {
        Canvas2DSaved *top = c->saved;
        c->saved = top->next;
        aster_qjs_free_traced_ctx(ctx, c->fill);
        aster_qjs_free_traced_ctx(ctx, c->stroke);
        c->fill = top->fill;
        c->stroke = top->stroke;
        js_free(ctx, top);
    }
    return JS_UNDEFINED;
}

static JSValue ctx2d_rect_op(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int op)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    if (argc < 4) return JS_ThrowTypeError(ctx, "Not enough arguments");
    if (op == 6 &&
        JS_VALUE_GET_TAG(argv[0]) == JS_TAG_INT &&
        JS_VALUE_GET_TAG(argv[1]) == JS_TAG_INT &&
        JS_VALUE_GET_TAG(argv[2]) == JS_TAG_INT &&
        JS_VALUE_GET_TAG(argv[3]) == JS_TAG_INT) {
        AsterStatus fst = ASTER_OK;
        if (canvas_paint_try_fill_rect_i32(p,
                JS_VALUE_GET_INT(argv[0]), JS_VALUE_GET_INT(argv[1]),
                JS_VALUE_GET_INT(argv[2]), JS_VALUE_GET_INT(argv[3]), &fst)) {
            if (canvas_paint_note_change(p)) dom_canvas_changed(n);
            return script_status(ctx, fst);
        }
    }
    double v[4]; bool finite = true;
    for (unsigned i = 0; i < 4; ++i) {
        if (JS_ToFloat64(ctx, &v[i], argv[i]) < 0) return JS_EXCEPTION;
        finite = finite && isfinite(v[i]);
    }
    if (canvas_paint_is_lost(p) || !finite) return JS_UNDEFINED;
    AsterStatus st = op == 8 ? canvas_paint_clear_rect(p, v[0], v[1], v[2], v[3]) :
        canvas_paint_rect(p, (float)v[0], (float)v[1], (float)v[2], (float)v[3], op == 7);
    if (canvas_paint_note_change(p)) dom_canvas_changed(n);
    return script_status(ctx, st);
}

static JSValue ctx2d_path_op(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int action)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    static const int req[] = {0, 0, 2, 2, 4, 6, 4, 7, 5, 5};
    if (argc < req[action]) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double v[8] = {0};
    bool finite = true;
    CanvasPathOperation op = (CanvasPathOperation)action;
    if (action == 9) {
        op = CANVAS_PATH_ELLIPSE;
        double x, y, r, s, e;
        if (JS_ToFloat64(ctx, &x, argv[0]) < 0 || JS_ToFloat64(ctx, &y, argv[1]) < 0 ||
            JS_ToFloat64(ctx, &r, argv[2]) < 0 || JS_ToFloat64(ctx, &s, argv[3]) < 0 ||
            JS_ToFloat64(ctx, &e, argv[4]) < 0) return JS_EXCEPTION;
        bool ccw = argc > 5 && JS_ToBool(ctx, argv[5]) != 0;
        finite = isfinite(x) && isfinite(y) && isfinite(r) && isfinite(s) && isfinite(e);
        v[0] = x; v[1] = y; v[2] = r; v[3] = r; v[4] = 0; v[5] = s; v[6] = e; v[7] = ccw ? 1.0 : 0.0;
    } else if (action == 7) {
        for (int i = 0; i < 7; ++i) {
            if (JS_ToFloat64(ctx, &v[i], argv[i]) < 0) return JS_EXCEPTION;
            finite = finite && isfinite(v[i]);
        }
        v[7] = (argc > 7 && JS_ToBool(ctx, argv[7]) != 0) ? 1.0 : 0.0;
    } else {
        for (int i = 0; i < req[action]; ++i) {
            if (JS_ToFloat64(ctx, &v[i], argv[i]) < 0) return JS_EXCEPTION;
            finite = finite && isfinite(v[i]);
        }
    }
    if (canvas_paint_info(p).lost || !finite) return JS_UNDEFINED;
    AsterStatus st = canvas_paint_build(p, op, v);
    if (st == ASTER_INVALID && (op == CANVAS_PATH_ELLIPSE || op == CANVAS_PATH_ARC_TO))
        return script_dom_error(ctx, "IndexSizeError", "Negative radius");
    return script_status(ctx, st);
}

static JSValue ctx2d_round_rect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    return script_canvas_round_rect(ctx, NULL, p, argc, argv) < 0 ? JS_EXCEPTION : JS_UNDEFINED;
}

static JSValue ctx2d_translate(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double x, y;
    if (JS_ToFloat64(ctx, &x, argv[0]) < 0 || JS_ToFloat64(ctx, &y, argv[1]) < 0) return JS_EXCEPTION;
    if (canvas_paint_info(p).lost || !isfinite(x) || !isfinite(y)) return JS_UNDEFINED;
    CanvasPaintState st = canvas_paint_state(p);
    st.transform.e += st.transform.a * x + st.transform.c * y;
    st.transform.f += st.transform.b * x + st.transform.d * y;
    return script_status(ctx, canvas_paint_set_state(p, &st));
}

static JSValue ctx2d_scale(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double x, y;
    if (JS_ToFloat64(ctx, &x, argv[0]) < 0 || JS_ToFloat64(ctx, &y, argv[1]) < 0) return JS_EXCEPTION;
    if (canvas_paint_info(p).lost || !isfinite(x) || !isfinite(y)) return JS_UNDEFINED;
    CanvasPaintState st = canvas_paint_state(p);
    st.transform.a *= x; st.transform.b *= x;
    st.transform.c *= y; st.transform.d *= y;
    return script_status(ctx, canvas_paint_set_state(p, &st));
}

static JSValue ctx2d_rotate(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double angle;
    if (JS_ToFloat64(ctx, &angle, argv[0]) < 0) return JS_EXCEPTION;
    if (canvas_paint_info(p).lost || !isfinite(angle)) return JS_UNDEFINED;
    double ca = cos(angle), sa = sin(angle);
    CanvasPaintState st = canvas_paint_state(p);
    st.transform = matrix_mul(st.transform, (CanvasMatrix){ca, sa, -sa, ca, 0, 0});
    return script_status(ctx, canvas_paint_set_state(p, &st));
}

static JSValue ctx2d_transform(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    if (argc < 6) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double v[6]; bool finite = true;
    for (int i = 0; i < 6; ++i) {
        if (JS_ToFloat64(ctx, &v[i], argv[i]) < 0) return JS_EXCEPTION;
        finite = finite && isfinite(v[i]);
    }
    if (canvas_paint_info(p).lost || !finite) return JS_UNDEFINED;
    CanvasPaintState st = canvas_paint_state(p);
    st.transform = matrix_mul(st.transform, (CanvasMatrix){v[0], v[1], v[2], v[3], v[4], v[5]});
    return script_status(ctx, canvas_paint_set_state(p, &st));
}

static JSValue ctx2d_get_transform(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    CanvasMatrix m = canvas_paint_state(p).transform;
    double values[6] = {m.a, m.b, m.c, m.d, m.e, m.f};
    JSValue arr = numbers(ctx, values, 6);
    if (JS_IsException(arr)) return arr;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue dm_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "DOMMatrix");
    JS_FreeValue(ctx, global);
    JSValue res = JS_IsException(dm_ctor) ? JS_EXCEPTION : JS_CallConstructor(ctx, dm_ctor, 1, &arr);
    JS_FreeValue(ctx, dm_ctor);
    JS_FreeValue(ctx, arr);
    return res;
}

static JSValue ctx2d_set_transform(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    double v[6];
    if (argc <= 1) {
        if (script_matrix_dictionary(ctx, argc ? argv[0] : JS_UNDEFINED, true, v) < 0)
            return JS_EXCEPTION;
    } else {
        if (argc < 6) return JS_ThrowTypeError(ctx, "Not enough arguments");
        for (int i = 0; i < 6; ++i) {
            if (JS_ToFloat64(ctx, &v[i], argv[i]) < 0) return JS_EXCEPTION;
        }
    }
    for (int i = 0; i < 6; ++i) {
        if (!isfinite(v[i])) return JS_UNDEFINED;
    }
    if (canvas_paint_info(p).lost) return JS_UNDEFINED;
    CanvasPaintState st = canvas_paint_state(p);
    st.transform = (CanvasMatrix){v[0], v[1], v[2], v[3], v[4], v[5]};
    return script_status(ctx, canvas_paint_set_state(p, &st));
}

static JSValue ctx2d_reset_transform(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    if (canvas_paint_info(p).lost) return JS_UNDEFINED;
    CanvasPaintState st = canvas_paint_state(p);
    st.transform = CANVAS_MATRIX_IDENTITY;
    return script_status(ctx, canvas_paint_set_state(p, &st));
}

static JSValue ctx2d_draw_image(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    int len = argc > 9 ? 9 : argc;
    if (len != 3 && len != 5 && len != 9) return JS_ThrowTypeError(ctx, "Expected 3, 5 or 9 arguments");
    return script_canvas_draw_image(ctx, n, len, argv);
}

static JSValue ctx2d_get_line_dash(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    CanvasDash *dash = canvas_paint_state(p).dash;
    return numbers(ctx, dash ? dash->lengths : NULL, dash ? (unsigned)dash->count : 0);
}

static JSValue ctx2d_set_line_dash(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    JSValueConst segs = argv[0];
    if (JS_IsNull(segs) || (!JS_IsObject(segs) && !JS_IsFunction(ctx, segs)))
        return JS_ThrowTypeError(ctx, "Dash sequence required");

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue sym = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Symbol");
    JSValue it_s = JS_IsException(sym) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, sym, "iterator");
    JSAtom it_atom = JS_IsException(it_s) ? JS_ATOM_NULL : JS_ValueToAtom(ctx, it_s);
    JS_FreeValue(ctx, it_s);
    JS_FreeValue(ctx, sym);
    JS_FreeValue(ctx, global);
    if (it_atom == JS_ATOM_NULL) return JS_EXCEPTION;

    JSValue method = JS_GetProperty(ctx, segs, it_atom);
    JS_FreeAtom(ctx, it_atom);
    if (JS_IsException(method)) return JS_EXCEPTION;
    if (!JS_IsFunction(ctx, method)) {
        JS_FreeValue(ctx, method);
        return JS_ThrowTypeError(ctx, "Dash sequence required");
    }
    JSValue iter = JS_Call(ctx, method, segs, 0, NULL);
    JS_FreeValue(ctx, method);
    if (JS_IsException(iter)) return JS_EXCEPTION;
    if (!JS_IsObject(iter) && !JS_IsFunction(ctx, iter)) {
        JS_FreeValue(ctx, iter);
        return JS_ThrowTypeError(ctx, "Iterator required");
    }
    JSValue next = JS_GetPropertyStr(ctx, iter, "next");
    if (JS_IsException(next)) { JS_FreeValue(ctx, iter); return JS_EXCEPTION; }

    Aster *a = n->document->owner;
    double *vals = NULL;
    uint32_t count = 0, cap = 0;
    bool invalid = false;
    for (;;) {
        JSValue step = JS_Call(ctx, next, iter, 0, NULL);
        if (JS_IsException(step)) goto iter_fail_no_close;
        if (!JS_IsObject(step) && !JS_IsFunction(ctx, step)) {
            JS_FreeValue(ctx, step);
            JS_ThrowTypeError(ctx, "Iterator result required");
            goto iter_fail_no_close;
        }
        JSValue done_v = JS_GetPropertyStr(ctx, step, "done");
        if (JS_IsException(done_v)) { JS_FreeValue(ctx, step); goto iter_fail_no_close; }
        int done = JS_ToBool(ctx, done_v);
        JS_FreeValue(ctx, done_v);
        if (done) { JS_FreeValue(ctx, step); break; }
        JSValue item = JS_GetPropertyStr(ctx, step, "value");
        JS_FreeValue(ctx, step);
        if (JS_IsException(item)) goto iter_fail_no_close;
        double d = 0;
        int rc = JS_ToFloat64(ctx, &d, item);
        JS_FreeValue(ctx, item);
        if (rc < 0) goto iter_fail_close;
        if (!isfinite(d) || d < 0) invalid = true;
        if (count == 4096u) {
            JS_ThrowRangeError(ctx, "Dash list limit");
            goto iter_fail_close;
        }
        if (count == cap) {
            uint32_t ncap = cap ? cap * 2u : 8u;
            double *nv = aster_reallocate(a, vals, ncap * sizeof(*nv));
            if (!nv) { JS_ThrowOutOfMemory(ctx); goto iter_fail_close; }
            vals = nv;
            cap = ncap;
        }
        vals[count++] = d;
    }
    JS_FreeValue(ctx, next);
    JS_FreeValue(ctx, iter);

    if (invalid || canvas_paint_info(p).lost) {
        aster_free(a, vals);
        return JS_UNDEFINED;
    }
    if (count > CANVAS_DASH_LIMIT) {
        aster_free(a, vals);
        return script_status(ctx, ASTER_LIMIT);
    }
    CanvasDash *dash = NULL;
    AsterStatus st = canvas_dash_create(a, vals, count, &dash);
    aster_free(a, vals);
    if (st == ASTER_INVALID) return JS_UNDEFINED;
    if (st == ASTER_OK) {
        CanvasPaintState state = canvas_paint_state(p);
        state.dash = dash;
        st = canvas_paint_set_state(p, &state);
    }
    canvas_dash_release(dash);
    return script_status(ctx, st);

iter_fail_close:
    script_iterator_close_on_exception(ctx, iter);
iter_fail_no_close:
    aster_free(a, vals);
    JS_FreeValue(ctx, next);
    JS_FreeValue(ctx, iter);
    return JS_EXCEPTION;
}

static JSValue ctx2d_get_context_attributes(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    CanvasContextOptions opt = canvas_paint_options(p);
    JSValue o = JS_NewObject(ctx);
    JSValue tone = JS_NewObject(ctx);
    if (JS_IsException(o) || JS_IsException(tone) ||
        JS_DefinePropertyValueStr(ctx, tone, "mode", JS_NewString(ctx, "standard"), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, o, "alpha", JS_NewBool(ctx, opt.alpha), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, o, "desynchronized", JS_FALSE, JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, o, "colorSpace", JS_NewString(ctx, "srgb"), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, o, "toneMapping", tone, JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, o, "colorType", JS_NewString(ctx, "unorm8"), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, o, "willReadFrequently", JS_NewBool(ctx, opt.will_read_frequently), JS_PROP_C_W_E) < 0) {
        if (JS_IsException(o)) JS_FreeValue(ctx, tone);
        JS_FreeValue(ctx, o);
        return JS_EXCEPTION;
    }
    return o;
}

static JSValue ctx2d_create_gradient(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int radial)
{
    if (!ctx2d_get(ctx, self, NULL, NULL)) return JS_EXCEPTION;
    int need = radial ? 6 : 4;
    if (argc < need) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double coords[6] = {0};
    for (int i = 0; i < need; ++i) {
        if (JS_ToFloat64(ctx, &coords[i], argv[i]) < 0) return JS_EXCEPTION;
        if (!isfinite(coords[i])) return JS_ThrowTypeError(ctx, "Non-finite gradient value");
    }
    return script_canvas_gradient_new(ctx, radial != 0, coords);
}

static JSValue ctx2d_create_pattern(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    return script_canvas_pattern_new(ctx, n, argv[0], argv[1]);
}

static JSValue to_usv_js_string(JSContext *ctx, JSValueConst val)
{
    size_t len = 0;
    const char *raw = JS_ToCStringLen(ctx, &len, val);
    if (!raw) return JS_EXCEPTION;
    Aster *a = script_context(ctx)->owner;
    AsterStringView view = {raw, len};
    HtmlBuffer clean = {0};
    AsterStatus st = script_scalar_string(a, &view, &clean);
    JSValue res = st == ASTER_OK ? JS_NewStringLen(ctx, view.data, view.length) : script_status(ctx, st);
    html_buffer_free(a, &clean);
    JS_FreeCString(ctx, raw);
    return res;
}

static JSValue ctx2d_draw_text(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int stroke)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    JSValue text = to_usv_js_string(ctx, argv[0]);
    if (JS_IsException(text)) return text;
    double x, y, mw = 0;
    bool has_mw = argc > 3 && !JS_IsUndefined(argv[3]);
    if (JS_ToFloat64(ctx, &x, argv[1]) < 0 || JS_ToFloat64(ctx, &y, argv[2]) < 0 ||
        (has_mw && JS_ToFloat64(ctx, &mw, argv[3]) < 0)) {
        JS_FreeValue(ctx, text);
        return JS_EXCEPTION;
    }
    JSValueConst targs[4] = {text, JS_NewFloat64(ctx, x), JS_NewFloat64(ctx, y), JS_NewFloat64(ctx, mw)};
    JSValue res = script_canvas_text(ctx, n, stroke ? 24 : 23, has_mw ? 4 : 3, targs);
    JS_FreeValue(ctx, text);
    return res;
}

static JSValue ctx2d_measure_text(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    JSValue text = to_usv_js_string(ctx, argv[0]);
    if (JS_IsException(text)) return text;
    JSValue arr = script_canvas_text(ctx, n, 22, 1, &text);
    JS_FreeValue(ctx, text);
    if (JS_IsException(arr)) return arr;

    JSValue obj = JS_NewObjectClass(ctx, text_metrics_class);
    if (JS_IsException(obj)) { JS_FreeValue(ctx, arr); return obj; }
    ScriptTextMetrics *m = js_malloc(ctx, sizeof(*m));
    if (!m) { JS_FreeValue(ctx, obj); JS_FreeValue(ctx, arr); return JS_EXCEPTION; }
    for (unsigned i = 0; i < CANVAS_TEXT_METRIC_COUNT; ++i) {
        JSValue v = JS_GetPropertyUint32(ctx, arr, i);
        m->values[i] = 0;
        if (!JS_IsException(v)) (void)JS_ToFloat64(ctx, &m->values[i], v);
        JS_FreeValue(ctx, v);
    }
    JS_FreeValue(ctx, arr);
    JS_SetOpaque(obj, m);
    return obj;
}

static int parse_fill_rule(JSContext *ctx, JSValueConst val, AsterFillRule *out)
{
    *out = ASTER_FILL_NONZERO;
    if (JS_IsUndefined(val)) return 0;
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, val);
    if (!s) return -1;
    int rc = 0;
    if (len == 7 && !memcmp(s, "nonzero", 7)) *out = ASTER_FILL_NONZERO;
    else if (len == 7 && !memcmp(s, "evenodd", 7)) *out = ASTER_FILL_EVENODD;
    else { JS_ThrowTypeError(ctx, "Invalid fill rule"); rc = -1; }
    JS_FreeCString(ctx, s);
    return rc;
}

/* mode: 0 = fill, 1 = stroke, 2 = clip */
static JSValue ctx2d_paint_path_op(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int mode)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;

    CanvasPath *path = NULL;
    AsterFillRule rule = ASTER_FILL_NONZERO;
    if (mode == 1) {
        if (argc >= 1) {
            path = script_canvas_path(ctx, argv[0]);
            if (!path) return JS_EXCEPTION;
        }
    } else {
        bool has_path = argc >= 2 || (argc >= 1 && script_canvas_path_opt(argv[0]) != NULL);
        if (has_path) {
            path = script_canvas_path(ctx, argv[0]);
            if (!path) return JS_EXCEPTION;
        }
        JSValueConst rule_val = has_path ? (argc > 1 ? argv[1] : JS_UNDEFINED) : (argc > 0 ? argv[0] : JS_UNDEFINED);
        if (parse_fill_rule(ctx, rule_val, &rule) < 0) return JS_EXCEPTION;
    }

    if (canvas_paint_info(p).lost) return JS_UNDEFINED;
    AsterStatus st;
    if (mode == 2) {
        st = path ? canvas_paint_clip_object(p, path, rule) : canvas_paint_clip(p, rule);
    } else {
        st = path ? canvas_paint_object(p, path, mode == 1, rule) : canvas_paint_current(p, mode == 1, rule);
        dom_canvas_changed(n);
    }
    return script_status(ctx, st);
}

static JSValue ctx2d_is_point_in(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int stroke)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    int max_len = stroke ? 3 : 4;
    int len = argc > max_len ? max_len : argc;
    if (len < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");

    bool has_path = stroke ? (len == 3) : (len == 4 || (len == 3 && script_canvas_path_opt(argv[0]) != NULL));
    int at = has_path ? 1 : 0;
    CanvasPath *path = NULL;
    if (has_path) {
        path = script_canvas_path(ctx, argv[0]);
        if (!path) return JS_EXCEPTION;
    }
    AsterFillRule rule = ASTER_FILL_NONZERO;
    if (!stroke && len > at + 2) {
        if (parse_fill_rule(ctx, argv[at + 2], &rule) < 0) return JS_EXCEPTION;
    }
    double px, py;
    if (JS_ToFloat64(ctx, &px, argv[at]) < 0 || JS_ToFloat64(ctx, &py, argv[at + 1]) < 0)
        return JS_EXCEPTION;
    if (canvas_paint_info(p).lost) return JS_FALSE;
    bool hit = false;
    AsterStatus st = canvas_paint_hit(p, path, stroke != 0, rule, px, py, &hit);
    return st == ASTER_OK ? JS_NewBool(ctx, hit) : script_status(ctx, st);
}

static JSValue ctx2d_create_image_data(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    if (!ctx2d_get(ctx, self, NULL, NULL)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    if (argc == 1) {
        ScriptImageData *d = imgdata_state(ctx, argv[0]);
        return d ? new_image_data_wh(ctx, JS_UNDEFINED, d->width, d->height) : JS_EXCEPTION;
    }
    int32_t iw = 0, ih = 0;
    if (JS_ToInt32(ctx, &iw, argv[0]) < 0 || JS_ToInt32(ctx, &ih, argv[1]) < 0)
        return JS_EXCEPTION;
    uint32_t uw = iw < 0 ? (uint32_t)(-(int64_t)iw) : (uint32_t)iw;
    uint32_t uh = ih < 0 ? (uint32_t)(-(int64_t)ih) : (uint32_t)ih;
    return new_image_data_wh(ctx, JS_UNDEFINED, uw, uh);
}

static JSValue ctx2d_get_image_data(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    if (argc < 4) return JS_ThrowTypeError(ctx, "Not enough arguments");
    int32_t ix, iy, iw, ih;
    if (JS_ToInt32(ctx, &ix, argv[0]) < 0 || JS_ToInt32(ctx, &iy, argv[1]) < 0 ||
        JS_ToInt32(ctx, &iw, argv[2]) < 0 || JS_ToInt32(ctx, &ih, argv[3]) < 0)
        return JS_EXCEPTION;
    int64_t x = ix, y = iy, w = iw, h = ih;
    if (w < 0) { x += w; w = -w; }
    if (h < 0) { y += h; h = -h; }
    JSValue res = new_image_data_wh(ctx, JS_UNDEFINED, (uint32_t)w, (uint32_t)h);
    if (JS_IsException(res)) return res;
    ScriptImageData *d = JS_GetOpaque(res, image_data_class);
    size_t off = 0, len = 0, unit = 0, total = 0;
    JSValue ab = JS_GetTypedArrayBuffer(ctx, d->data, &off, &len, &unit);
    if (JS_IsException(ab)) { JS_FreeValue(ctx, res); return ab; }
    uint8_t *bytes = JS_GetArrayBuffer(ctx, &total, ab);
    AsterStatus st = canvas_paint_read_rgba(p, (int32_t)x, (int32_t)y, d->width, d->height,
                                            bytes + off, (size_t)d->width * 4u, len);
    JS_FreeValue(ctx, ab);
    if (st != ASTER_OK) { JS_FreeValue(ctx, res); return script_status(ctx, st); }
    return res;
}

static JSValue ctx2d_put_image_data(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    ScriptImageData *d = imgdata_state(ctx, argv[0]);
    if (!d) return JS_EXCEPTION;
    int32_t ix, iy;
    if (JS_ToInt32(ctx, &ix, argv[1]) < 0 || JS_ToInt32(ctx, &iy, argv[2]) < 0)
        return JS_EXCEPTION;

    size_t off = 0, len = 0, unit = 0, total = 0;
    JSValue ab = JS_GetTypedArrayBuffer(ctx, d->data, &off, &len, &unit);
    if (JS_IsException(ab)) return ab;
    uint8_t *bytes = JS_GetArrayBuffer(ctx, &total, ab);
    if (!bytes || !len || unit != 1 || off > total || len > total - off) {
        JS_FreeValue(ctx, ab);
        return script_dom_error(ctx, "InvalidStateError", "Detached pixel buffer");
    }

    int64_t dx = 0, dy = 0, w = d->width, h = d->height;
    if (argc > 3) {
        if (argc < 7) { JS_FreeValue(ctx, ab); return JS_ThrowTypeError(ctx, "Not enough arguments"); }
        int32_t idx, idy, iw, ih;
        if (JS_ToInt32(ctx, &idx, argv[3]) < 0 || JS_ToInt32(ctx, &idy, argv[4]) < 0 ||
            JS_ToInt32(ctx, &iw, argv[5]) < 0 || JS_ToInt32(ctx, &ih, argv[6]) < 0) {
            JS_FreeValue(ctx, ab);
            return JS_EXCEPTION;
        }
        dx = idx; dy = idy; w = iw; h = ih;
    }
    if (w < 0) { dx += w; w = -w; }
    if (h < 0) { dy += h; h = -h; }
    int64_t right = dx + w < (int64_t)d->width ? dx + w : (int64_t)d->width;
    int64_t bottom = dy + h < (int64_t)d->height ? dy + h : (int64_t)d->height;
    if (dx < 0) dx = 0;
    if (dy < 0) dy = 0;
    w = right - dx;
    h = bottom - dy;
    if (w <= 0 || h <= 0) {
        JS_FreeValue(ctx, ab);
        return JS_UNDEFINED;
    }
    size_t sub_off = ((size_t)dy * d->width + (size_t)dx) * 4u;
    AsterStatus st = canvas_paint_put_rgba(p, (int32_t)(ix + dx), (int32_t)(iy + dy),
                                           (uint32_t)w, (uint32_t)h,
                                           bytes + off + sub_off, (size_t)d->width * 4u,
                                           len - sub_off);
    JS_FreeValue(ctx, ab);
    dom_canvas_changed(n);
    return script_status(ctx, st);
}

static const char *const composites_list[] = {
    "source-over", "source-in", "source-out", "source-atop",
    "destination-over", "destination-in", "destination-out", "destination-atop",
    "lighter", "copy", "xor", "multiply", "screen", NULL
};
static const char *const caps_list[] = {"butt", "round", "square", NULL};
static const char *const joins_list[] = {"miter", "round", "bevel", NULL};
static const char *const quality_list[] = {"low", "medium", "high", NULL};
static const char *const align_list[] = {"start", "end", "left", "right", "center", NULL};
static const char *const baseline_list[] = {"alphabetic", "top", "hanging", "middle", "ideographic", "bottom", NULL};
static const char *const direction_list[] = {"inherit", "ltr", "rtl", NULL};

static int find_enum_str(const char *const *list, const char *s, size_t len)
{
    for (int i = 0; list[i]; ++i)
        if (strlen(list[i]) == len && !memcmp(list[i], s, len)) return i;
    return -1;
}

static JSValue ctx2d_num_get(JSContext *ctx, JSValueConst self, int key)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    CanvasPaintState st = canvas_paint_state(p);
    if (key == 2) return JS_NewFloat64(ctx, st.alpha);
    if (key == 3) return JS_NewFloat64(ctx, st.line_width);
    if (key == 4) return JS_NewFloat64(ctx, st.miter_limit);
    if (key == 7) return JS_NewBool(ctx, st.image_smoothing);
    return JS_NewFloat64(ctx, st.dash_offset);
}

static JSValue ctx2d_num_set(JSContext *ctx, JSValueConst self, JSValueConst val, int key)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    if (key == 7) {
        int b = JS_ToBool(ctx, val);
        if (b < 0) return JS_EXCEPTION;
        if (canvas_paint_info(p).lost) return JS_UNDEFINED;
        CanvasPaintState st = canvas_paint_state(p);
        st.image_smoothing = b != 0;
        return script_status(ctx, canvas_paint_set_state(p, &st));
    }
    double v;
    if (JS_ToFloat64(ctx, &v, val) < 0) return JS_EXCEPTION;
    if (canvas_paint_info(p).lost || !isfinite(v)) return JS_UNDEFINED;
    CanvasPaintState st = canvas_paint_state(p);
    if (key == 2) { if (v < 0 || v > 1) return JS_UNDEFINED; st.alpha = v; }
    else if (key == 3) { if (v <= 0) return JS_UNDEFINED; st.line_width = v; }
    else if (key == 4) { if (v <= 0) return JS_UNDEFINED; st.miter_limit = v; }
    else st.dash_offset = v;
    return script_status(ctx, canvas_paint_set_state(p, &st));
}

enum { ENUM_CAP = 0, ENUM_JOIN, ENUM_QUALITY, ENUM_COMPOSITE, ENUM_ALIGN, ENUM_BASELINE, ENUM_DIRECTION };

static JSValue ctx2d_enum_get(JSContext *ctx, JSValueConst self, int which)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    CanvasPaintState st = canvas_paint_state(p);
    switch (which) {
    case ENUM_CAP: return JS_NewString(ctx, caps_list[st.cap]);
    case ENUM_JOIN: return JS_NewString(ctx, joins_list[st.join]);
    case ENUM_QUALITY: return JS_NewString(ctx, quality_list[st.image_quality]);
    case ENUM_COMPOSITE: return JS_NewString(ctx, composites_list[st.composite]);
    case ENUM_ALIGN: return JS_NewString(ctx, align_list[st.text_align]);
    case ENUM_BASELINE: return JS_NewString(ctx, baseline_list[st.text_baseline]);
    default: return JS_NewString(ctx, direction_list[st.text_direction]);
    }
}

static JSValue ctx2d_enum_set(JSContext *ctx, JSValueConst self, JSValueConst val, int which)
{
    CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, NULL, &p)) return JS_EXCEPTION;
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, val);
    if (!s) return JS_EXCEPTION;
    const char *const *list = which == ENUM_CAP ? caps_list :
                              which == ENUM_JOIN ? joins_list :
                              which == ENUM_QUALITY ? quality_list :
                              which == ENUM_COMPOSITE ? composites_list :
                              which == ENUM_ALIGN ? align_list :
                              which == ENUM_BASELINE ? baseline_list : direction_list;
    int idx = find_enum_str(list, s, len);
    JS_FreeCString(ctx, s);
    if (idx < 0 || canvas_paint_info(p).lost) return JS_UNDEFINED;
    CanvasPaintState st = canvas_paint_state(p);
    switch (which) {
    case ENUM_CAP: st.cap = (AsterLineCap)idx; break;
    case ENUM_JOIN: st.join = (AsterLineJoin)idx; break;
    case ENUM_QUALITY: st.image_quality = (uint8_t)idx; break;
    case ENUM_COMPOSITE: st.composite = (uint8_t)idx; break;
    case ENUM_ALIGN: st.text_align = (CanvasTextAlign)idx; break;
    case ENUM_BASELINE: st.text_baseline = (CanvasTextBaseline)idx; break;
    default: st.text_direction = (CanvasTextDirection)idx; break;
    }
    return script_status(ctx, canvas_paint_set_state(p, &st));
}

static JSValue ctx2d_font_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    JSValue k = JS_NewInt32(ctx, 0);
    return script_canvas_text_state(ctx, n, 1, &k);
}

static JSValue ctx2d_font_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    JSValue args[2] = {JS_NewInt32(ctx, 0), val};
    return script_canvas_text_state(ctx, n, 2, args);
}

static JSValue serialize_color(JSContext *ctx, CanvasColor c)
{
    int r = (int)floor(c.r + 0.5), g = (int)floor(c.g + 0.5), b = (int)floor(c.b + 0.5);
    double a = c.a / 255.0;
    char buf[64];
    int len;
    if (a == 1.0) {
        len = snprintf(buf, sizeof(buf), "#%02x%02x%02x", r & 0xff, g & 0xff, b & 0xff);
    } else {
        double ra = floor(a * 1000.0 + 0.5) / 1000.0;
        len = snprintf(buf, sizeof(buf), "rgba(%d, %d, %d, %.10g)", r, g, b, ra);
    }
    return JS_NewStringLen(ctx, buf, (size_t)len);
}

static bool is_currentcolor(const char *s, size_t len)
{
    size_t i = 0, j = len;
    while (i < j && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\f' || s[i] == '\r')) ++i;
    while (j > i && (s[j - 1] == ' ' || s[j - 1] == '\t' || s[j - 1] == '\n' || s[j - 1] == '\f' || s[j - 1] == '\r')) --j;
    if (j - i != 12) return false;
    static const char ref[] = "currentcolor";
    for (size_t k = 0; k < 12; ++k) {
        unsigned char c = (unsigned char)s[i + k];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (c != (unsigned char)ref[k]) return false;
    }
    return true;
}

static JSValue ctx2d_style_get(JSContext *ctx, JSValueConst self, int stroke)
{
    CanvasPaint *p = NULL;
    Canvas2DContext *c = ctx2d_get(ctx, self, NULL, &p);
    if (!c) return JS_EXCEPTION;
    ctx2d_sync_epoch(ctx, c, p);
    JSValue cached = stroke ? c->stroke : c->fill;
    if (!JS_IsNull(cached)) return JS_DupValue(ctx, cached);
    CanvasPaintState st = canvas_paint_state(p);
    return serialize_color(ctx, stroke ? st.stroke : st.fill);
}

static int ctx2d_hex_digit(unsigned char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static bool ctx2d_parse_hex_fast(const char *s, size_t len, uint8_t rgba[4])
{
    if (len == 7 && s[0] == '#') {
        int r0 = ctx2d_hex_digit((unsigned char)s[1]), r1 = ctx2d_hex_digit((unsigned char)s[2]);
        int g0 = ctx2d_hex_digit((unsigned char)s[3]), g1 = ctx2d_hex_digit((unsigned char)s[4]);
        int b0 = ctx2d_hex_digit((unsigned char)s[5]), b1 = ctx2d_hex_digit((unsigned char)s[6]);
        if ((r0 | r1 | g0 | g1 | b0 | b1) < 0) return false;
        rgba[0] = (uint8_t)((r0 << 4) | r1);
        rgba[1] = (uint8_t)((g0 << 4) | g1);
        rgba[2] = (uint8_t)((b0 << 4) | b1);
        rgba[3] = 255u;
        return true;
    }
    if (len == 4 && s[0] == '#') {
        int r = ctx2d_hex_digit((unsigned char)s[1]);
        int g = ctx2d_hex_digit((unsigned char)s[2]);
        int b = ctx2d_hex_digit((unsigned char)s[3]);
        if ((r | g | b) < 0) return false;
        rgba[0] = (uint8_t)(r * 17);
        rgba[1] = (uint8_t)(g * 17);
        rgba[2] = (uint8_t)(b * 17);
        rgba[3] = 255u;
        return true;
    }
    return false;
}

static JSValue ctx2d_style_set(JSContext *ctx, JSValueConst self, JSValueConst val, int stroke)
{
    CanvasPaint *p = NULL;
    Canvas2DContext *c = ctx2d_get(ctx, self, NULL, &p);
    if (!c) return JS_EXCEPTION;

    CanvasGradient *g = script_canvas_gradient(val);
    CanvasPattern *pat = g ? NULL : script_canvas_pattern(val);
    if (g || pat) {
        ctx2d_sync_epoch(ctx, c, p);
        if (canvas_paint_info(p).lost) return JS_UNDEFINED;
        CanvasPaintState state = canvas_paint_state(p);
        if (stroke) { state.stroke_gradient = g; state.stroke_pattern = pat; }
        else { state.fill_gradient = g; state.fill_pattern = pat; }
        AsterStatus st = canvas_paint_set_state(p, &state);
        if (st != ASTER_OK) return script_status(ctx, st);
        JSValue *slot = stroke ? &c->stroke : &c->fill;
        aster_qjs_free_traced_ctx(ctx, *slot);
        *slot = aster_qjs_dup_traced(ctx, val);
        return JS_UNDEFINED;
    }

    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, val);
    if (!text) return JS_EXCEPTION;
    uint8_t rgba[4];
    if (ctx2d_parse_hex_fast(text, len, rgba)) {
        JS_FreeCString(ctx, text);
        ctx2d_sync_epoch(ctx, c, p);
        if (canvas_paint_is_lost(p)) return JS_UNDEFINED;
        AsterStatus st = canvas_paint_set_solid_rgba8(p, stroke != 0, rgba[0], rgba[1], rgba[2], rgba[3]);
        if (st == ASTER_OK) {
            JSValue *slot = stroke ? &c->stroke : &c->fill;
            if (!JS_IsNull(*slot)) { JS_FreeValue(ctx, *slot); *slot = JS_NULL; }
        }
        return script_status(ctx, st);
    }

    CanvasColor color;
    JSValue resolved = JS_UNDEFINED;
    if (is_currentcolor(text, len)) {
        JS_FreeCString(ctx, text);
        text = NULL;
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
        JS_FreeValue(ctx, global);
        JSValue cs = JS_IsException(gcs) ? JS_EXCEPTION : JS_Call(ctx, gcs, JS_UNDEFINED, 1, &c->canvas);
        JS_FreeValue(ctx, gcs);
        if (JS_IsException(cs)) return cs;
        resolved = JS_GetPropertyStr(ctx, cs, "color");
        JS_FreeValue(ctx, cs);
        if (JS_IsException(resolved)) return resolved;
        val = resolved;
    }
    ctx2d_sync_epoch(ctx, c, p);
    if (canvas_paint_is_lost(p)) {
        if (text) JS_FreeCString(ctx, text);
        JS_FreeValue(ctx, resolved);
        return JS_UNDEFINED;
    }
    bool valid = false;
    AsterStatus st = text ?
        script_canvas_color_str(script_context(ctx)->owner, text, len, &color, &valid) :
        script_canvas_color(ctx, val, &color, &valid);
    if (text) JS_FreeCString(ctx, text);
    JS_FreeValue(ctx, resolved);
    if (st != ASTER_OK) return script_status(ctx, st);
    if (!valid) return JS_UNDEFINED;
    st = canvas_paint_set_solid_color(p, stroke != 0, color);
    if (st == ASTER_OK) {
        JSValue *slot = stroke ? &c->stroke : &c->fill;
        if (!JS_IsNull(*slot)) { JS_FreeValue(ctx, *slot); *slot = JS_NULL; }
    }
    return script_status(ctx, st);
}

/* HTMLCanvasElement.prototype.getContext, toDataURL, toBlob */
static int check_ctx_enum(JSContext *ctx, JSValueConst dict, const char *prop,
                          const char *a, const char *b)
{
    JSValue v = JS_GetPropertyStr(ctx, dict, prop);
    if (JS_IsException(v)) return -1;
    if (JS_IsUndefined(v)) return 0;
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, v);
    JS_FreeValue(ctx, v);
    if (!s) return -1;
    bool ok = (strlen(a) == len && !memcmp(s, a, len)) || (strlen(b) == len && !memcmp(s, b, len));
    JS_FreeCString(ctx, s);
    if (!ok) { JS_ThrowTypeError(ctx, "Invalid context setting"); return -1; }
    return 0;
}

static int parse_context_options(JSContext *ctx, JSValueConst arg, CanvasContextOptions *out)
{
    *out = (CanvasContextOptions){.alpha = true, .will_read_frequently = false};
    if (JS_IsUndefined(arg) || JS_IsNull(arg)) return 0;
    if (!JS_IsObject(arg) && !JS_IsFunction(ctx, arg)) {
        JS_ThrowTypeError(ctx, "Expected a settings dictionary");
        return -1;
    }
    JSValue alpha_v = JS_GetPropertyStr(ctx, arg, "alpha");
    if (JS_IsException(alpha_v)) return -1;
    if (!JS_IsUndefined(alpha_v)) out->alpha = JS_ToBool(ctx, alpha_v) != 0;
    JS_FreeValue(ctx, alpha_v);

    if (check_ctx_enum(ctx, arg, "colorSpace", "srgb", "display-p3") < 0 ||
        check_ctx_enum(ctx, arg, "colorType", "unorm8", "float16") < 0)
        return -1;

    JSValue desync_v = JS_GetPropertyStr(ctx, arg, "desynchronized");
    if (JS_IsException(desync_v)) return -1;
    JS_FreeValue(ctx, desync_v);

    JSValue tone_v = JS_GetPropertyStr(ctx, arg, "toneMapping");
    if (JS_IsException(tone_v)) return -1;
    if (!JS_IsUndefined(tone_v) && !JS_IsNull(tone_v)) {
        if (!JS_IsObject(tone_v) && !JS_IsFunction(ctx, tone_v)) {
            JS_FreeValue(ctx, tone_v);
            JS_ThrowTypeError(ctx, "Expected a settings dictionary");
            return -1;
        }
        int trc = check_ctx_enum(ctx, tone_v, "mode", "standard", "extended");
        JS_FreeValue(ctx, tone_v);
        if (trc < 0) return -1;
    }

    JSValue wrf_v = JS_GetPropertyStr(ctx, arg, "willReadFrequently");
    if (JS_IsException(wrf_v)) return -1;
    out->will_read_frequently = JS_ToBool(ctx, wrf_v) != 0;
    JS_FreeValue(ctx, wrf_v);
    return 0;
}

static JSValue canvas_get_context(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    size_t id_len = 0;
    const char *id = JS_ToCStringLen(ctx, &id_len, argv[0]);
    if (!id) return JS_EXCEPTION;
    bool is_2d = (id_len == 2 && id[0] == '2' && id[1] == 'd');
    JS_FreeCString(ctx, id);
    if (!is_2d) return JS_NULL;

    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return JS_EXCEPTION;
    if (JS_IsUndefined(b->state)) {
        JSValue arr = JS_NewArray(ctx);
        if (JS_IsException(arr)) return JS_EXCEPTION;
        b->state = aster_qjs_own_traced(ctx, arr);
    }
    JSValue cached = JS_GetPropertyStr(ctx, b->state, "_ctx2d");
    if (!JS_IsUndefined(cached)) return cached;

    CanvasContextOptions opts;
    if (parse_context_options(ctx, argc > 1 ? argv[1] : JS_UNDEFINED, &opts) < 0)
        return JS_EXCEPTION;

    cached = JS_GetPropertyStr(ctx, b->state, "_ctx2d");
    if (!JS_IsUndefined(cached)) return cached;

    CanvasPaint *p = n->canvas;
    AsterStatus st = dom_canvas_context_options(n, opts, &p);
    if (st == ASTER_UNSUPPORTED || st == ASTER_LIMIT) return JS_NULL;
    if (st != ASTER_OK) return script_status(ctx, st);
    if (!opts.alpha) dom_canvas_changed(n);

    JSValue obj = JS_NewObjectClass(ctx, canvas2d_class);
    if (JS_IsException(obj)) return obj;
    Canvas2DContext *c = js_mallocz(ctx, sizeof(*c));
    if (!c) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    c->canvas = JS_NULL;
    c->fill = JS_NULL;
    c->stroke = JS_NULL;
    c->epoch = canvas_paint_info(n->canvas).state_epoch;
    c->script = script_context(ctx);
    JS_SetOpaque(obj, c);
    c->canvas = aster_qjs_dup_traced(ctx, self);
    canvas_paint_observe(n->canvas, (CanvasStateObserver){c, ctx2d_observe_reset, NULL});

    if (JS_SetPropertyStr(ctx, b->state, "_ctx2d", JS_DupValue(ctx, obj)) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static uint32_t png_crc32(const uint8_t *bytes, size_t len)
{
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < len; ++i) {
        c ^= bytes[i];
        for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
    }
    return c ^ 0xffffffffu;
}

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint8_t *encode_canvas_png(JSContext *ctx, AsterNode *n, size_t *out_len, bool *out_empty)
{
    *out_len = 0;
    *out_empty = false;
    uint32_t w = dom_canvas_dimension(n, false);
    uint32_t h = dom_canvas_dimension(n, true);
    if (!w || !h) { *out_empty = true; return NULL; }
    if ((uint64_t)w > (SIZE_MAX - 1u) / 4u) { JS_ThrowOutOfMemory(ctx); return NULL; }
    size_t row_bytes = (size_t)w * 4u;
    size_t row_len = row_bytes + 1u;
    if ((uint64_t)h > SIZE_MAX / row_len) { JS_ThrowOutOfMemory(ctx); return NULL; }
    size_t raw_len = row_len * (size_t)h;
    size_t rgba_len = row_bytes * (size_t)h;

    Aster *a = script_context(ctx)->owner;
    uint8_t *rgba = aster_allocate(a, rgba_len);
    if (!rgba) { JS_ThrowOutOfMemory(ctx); return NULL; }
    memset(rgba, 0, rgba_len);
    if (!n->canvas) {
        CanvasPaint *p = NULL;
        (void)dom_canvas_context_options(n, (CanvasContextOptions){true, false}, &p);
    }
    if (n->canvas) {
        AsterStatus st = canvas_paint_read_rgba(n->canvas, 0, 0, w, h, rgba, row_bytes, rgba_len);
        if (st != ASTER_OK) {
            aster_free(a, rgba);
            (void)script_status(ctx, st);
            return NULL;
        }
    }

    size_t blocks = (raw_len + 65534u) / 65535u;
    if (!blocks) blocks = 1u;
    size_t zlib_len = 2u + raw_len + blocks * 5u + 4u;
    size_t total = 8u + (12u + 13u) + (12u + zlib_len) + 12u;
    uint8_t *out = aster_allocate(a, total);
    if (!out) {
        aster_free(a, rgba);
        JS_ThrowOutOfMemory(ctx);
        return NULL;
    }

    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    memcpy(out, sig, 8);
    size_t pos = 8;

    /* IHDR */
    put_be32(out + pos, 13u); pos += 4;
    memcpy(out + pos, "IHDR", 4);
    put_be32(out + pos + 4, w);
    put_be32(out + pos + 8, h);
    out[pos + 12] = 8; out[pos + 13] = 6;
    out[pos + 14] = 0; out[pos + 15] = 0; out[pos + 16] = 0;
    put_be32(out + pos + 17, png_crc32(out + pos, 17u));
    pos += 21;

    /* IDAT */
    put_be32(out + pos, (uint32_t)zlib_len); pos += 4;
    size_t idat_type_pos = pos;
    memcpy(out + pos, "IDAT", 4); pos += 4;
    out[pos++] = 0x78;
    out[pos++] = 0x01;
    uint32_t s1 = 1, s2 = 0;
    size_t row = 0, col = 0, rem = raw_len;
    while (rem > 0) {
        size_t chunk = rem > 65535u ? 65535u : rem;
        rem -= chunk;
        out[pos++] = rem == 0 ? 1u : 0u;
        out[pos++] = (uint8_t)(chunk & 0xffu);
        out[pos++] = (uint8_t)((chunk >> 8) & 0xffu);
        uint16_t nlen = (uint16_t)~(uint16_t)chunk;
        out[pos++] = (uint8_t)(nlen & 0xffu);
        out[pos++] = (uint8_t)((nlen >> 8) & 0xffu);
        for (size_t i = 0; i < chunk; ++i) {
            uint8_t b = (col == 0) ? 0u : rgba[row * row_bytes + (col - 1u)];
            if (++col == row_len) { col = 0; ++row; }
            s1 = (s1 + b) % 65521u;
            s2 = (s2 + s1) % 65521u;
            out[pos++] = b;
        }
    }
    put_be32(out + pos, (s2 << 16) | s1); pos += 4;
    put_be32(out + pos, png_crc32(out + idat_type_pos, 4u + zlib_len));
    pos += 4;

    /* IEND */
    put_be32(out + pos, 0u); pos += 4;
    memcpy(out + pos, "IEND", 4);
    put_be32(out + pos + 4, png_crc32(out + pos, 4u));
    pos += 8;

    aster_free(a, rgba);
    *out_len = total;
    return out;
}

static JSValue canvas_to_data_url(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterNode *n = receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    size_t png_len = 0;
    bool empty = false;
    uint8_t *png = encode_canvas_png(ctx, n, &png_len, &empty);
    if (empty) return JS_NewString(ctx, "data:,");
    if (!png) return JS_EXCEPTION;

    static const char prefix[] = "data:image/png;base64,";
    size_t plen = sizeof(prefix) - 1u;
    size_t b64_len = 4u * ((png_len + 2u) / 3u);
    uint8_t *dst = NULL;
    JSValue res = aster_qjs_new_latin1(ctx, plen + b64_len, &dst);
    if (dst) {
        memcpy(dst, prefix, plen);
        aster_base64_encode(png, png_len, dst + plen);
    }
    aster_free(script_context(ctx)->owner, png);
    return res;
}

static JSValue to_blob_timer_cb(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv,
                                int magic, JSValue *data)
{
    (void)self; (void)argc; (void)argv; (void)magic;
    return JS_Call(ctx, data[0], JS_UNDEFINED, 1, &data[1]);
}

static JSValue canvas_to_blob(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (argc < 1 || !JS_IsFunction(ctx, argv[0]))
        return JS_ThrowTypeError(ctx, "Callback function required");

    size_t png_len = 0;
    bool empty = false;
    uint8_t *png = encode_canvas_png(ctx, n, &png_len, &empty);
    if (!png && !empty) return JS_EXCEPTION;

    JSValue blob = JS_NULL;
    JSValue global = JS_GetGlobalObject(ctx);
    if (png) {
        JSValue blob_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Blob");
        if (!JS_IsException(blob_ctor) && JS_IsFunction(ctx, blob_ctor)) {
            JSValue ab = JS_NewArrayBufferCopy(ctx, png, png_len);
            JSValue parts = JS_NewArray(ctx);
            JSValue opts = JS_NewObject(ctx);
            if (!JS_IsException(ab) && !JS_IsException(parts) && !JS_IsException(opts) &&
                JS_DefinePropertyValueUint32(ctx, parts, 0, JS_DupValue(ctx, ab), JS_PROP_C_W_E) >= 0 &&
                JS_DefinePropertyValueStr(ctx, opts, "type", JS_NewString(ctx, "image/png"), JS_PROP_C_W_E) >= 0) {
                JSValueConst cargs[2] = {parts, opts};
                blob = JS_CallConstructor(ctx, blob_ctor, 2, cargs);
            } else {
                blob = JS_EXCEPTION;
            }
            JS_FreeValue(ctx, opts);
            JS_FreeValue(ctx, parts);
            JS_FreeValue(ctx, ab);
        } else if (JS_IsException(blob_ctor)) {
            blob = JS_EXCEPTION;
        }
        JS_FreeValue(ctx, blob_ctor);
        aster_free(script_context(ctx)->owner, png);
    }
    if (JS_IsException(blob)) { JS_FreeValue(ctx, global); return JS_EXCEPTION; }

    JSValue set_timeout = JS_GetPropertyStr(ctx, global, "setTimeout");
    JSValue data[2] = {argv[0], blob};
    JSValue thunk = JS_NewCFunctionData(ctx, to_blob_timer_cb, 0, 0, 2, data);
    JS_FreeValue(ctx, blob);
    JSValueConst targs[2] = {thunk, JS_NewInt32(ctx, 0)};
    JSValue tid = (JS_IsException(set_timeout) || JS_IsException(thunk)) ? JS_EXCEPTION :
        JS_Call(ctx, set_timeout, global, 2, targs);
    int rc = JS_IsException(tid) ? -1 : 0;
    JS_FreeValue(ctx, tid);
    JS_FreeValue(ctx, thunk);
    JS_FreeValue(ctx, set_timeout);
    JS_FreeValue(ctx, global);
    return rc < 0 ? JS_EXCEPTION : JS_UNDEFINED;
}

int script_canvas_init(AsterScript *s, JSValueConst node_state)
{
    (void)node_state;
    JSContext *ctx = s->context;
    static const JSCFunctionListEntry canvas_el_props[] = {
        SCRIPT_IDL_GETSET_MAGIC("width", size_get, size_set, 0),
        SCRIPT_IDL_GETSET_MAGIC("height", size_get, size_set, 1),
        SCRIPT_IDL_METHOD("getContext", 1, canvas_get_context),
        SCRIPT_IDL_METHOD("toDataURL", 0, canvas_to_data_url),
        SCRIPT_IDL_METHOD("toBlob", 1, canvas_to_blob),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLCanvasElement", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_CANVAS], canvas_el_props,
                                   sizeof(canvas_el_props) / sizeof(*canvas_el_props)) < 0)
        return -1;

    JS_NewClassID(&canvas2d_class);
    JS_NewClassID(&text_metrics_class);
    JS_NewClassID(&image_data_class);
    JSClassDef ctx_cls = {.class_name = "CanvasRenderingContext2D", .finalizer = ctx2d_finalize, .gc_mark = ctx2d_mark};
    JSClassDef tm_cls = {.class_name = "TextMetrics", .finalizer = tm_finalize};
    JSClassDef id_cls = {.class_name = "ImageData", .finalizer = imgdata_finalize, .gc_mark = imgdata_mark};
    if (script_ensure_class(s->runtime, canvas2d_class, &ctx_cls) < 0 ||
        script_ensure_class(s->runtime, text_metrics_class, &tm_cls) < 0 ||
        script_ensure_class(s->runtime, image_data_class, &id_cls) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, illegal_ctx_ctor, "CanvasRenderingContext2D", 0, JS_CFUNC_constructor, 0);
    JSValue tm_proto = JS_NewObject(ctx);
    JSValue tm_ctor = JS_NewCFunction2(ctx, illegal_ctx_ctor, "TextMetrics", 0, JS_CFUNC_constructor, 0);
    JSValue id_proto = JS_NewObject(ctx);
    JSValue id_ctor = JS_NewCFunction2(ctx, imgdata_ctor, "ImageData", 2, JS_CFUNC_constructor, 0);
    int error = -1;

    if (JS_IsException(global) || JS_IsException(proto) || JS_IsException(ctor) ||
        JS_IsException(tm_proto) || JS_IsException(tm_ctor) ||
        JS_IsException(id_proto) || JS_IsException(id_ctor))
        goto done;

    if (script_canvas_paths_register(s, global) < 0 ||
        script_canvas_gradients_register(s, global) < 0 ||
        script_canvas_patterns_register(s, global) < 0)
        goto done;

    static const JSCFunctionListEntry ctx_members[] = {
        SCRIPT_IDL_GETTER("canvas", ctx2d_canvas_get),
        SCRIPT_IDL_METHOD("isContextLost", 0, ctx2d_is_lost),
        SCRIPT_IDL_METHOD("reset", 0, ctx2d_reset),
        SCRIPT_IDL_METHOD("save", 0, ctx2d_save),
        SCRIPT_IDL_METHOD("restore", 0, ctx2d_restore),
        SCRIPT_IDL_METHOD_MAGIC("fillRect", 4, ctx2d_rect_op, 6),
        SCRIPT_IDL_METHOD_MAGIC("strokeRect", 4, ctx2d_rect_op, 7),
        SCRIPT_IDL_METHOD_MAGIC("clearRect", 4, ctx2d_rect_op, 8),
        SCRIPT_IDL_METHOD_MAGIC("beginPath", 0, ctx2d_path_op, 0),
        SCRIPT_IDL_METHOD_MAGIC("closePath", 0, ctx2d_path_op, 1),
        SCRIPT_IDL_METHOD_MAGIC("moveTo", 2, ctx2d_path_op, 2),
        SCRIPT_IDL_METHOD_MAGIC("lineTo", 2, ctx2d_path_op, 3),
        SCRIPT_IDL_METHOD_MAGIC("quadraticCurveTo", 4, ctx2d_path_op, 4),
        SCRIPT_IDL_METHOD_MAGIC("bezierCurveTo", 6, ctx2d_path_op, 5),
        SCRIPT_IDL_METHOD_MAGIC("rect", 4, ctx2d_path_op, 6),
        SCRIPT_IDL_METHOD_MAGIC("ellipse", 7, ctx2d_path_op, 7),
        SCRIPT_IDL_METHOD_MAGIC("arcTo", 5, ctx2d_path_op, 8),
        SCRIPT_IDL_METHOD_MAGIC("arc", 5, ctx2d_path_op, 9),
        SCRIPT_IDL_METHOD("roundRect", 4, ctx2d_round_rect),
        SCRIPT_IDL_METHOD("translate", 2, ctx2d_translate),
        SCRIPT_IDL_METHOD("scale", 2, ctx2d_scale),
        SCRIPT_IDL_METHOD("rotate", 1, ctx2d_rotate),
        SCRIPT_IDL_METHOD("transform", 6, ctx2d_transform),
        SCRIPT_IDL_METHOD("getTransform", 0, ctx2d_get_transform),
        SCRIPT_IDL_METHOD("setTransform", 0, ctx2d_set_transform),
        SCRIPT_IDL_METHOD("resetTransform", 0, ctx2d_reset_transform),
        SCRIPT_IDL_METHOD("drawImage", 3, ctx2d_draw_image),
        SCRIPT_IDL_METHOD("getLineDash", 0, ctx2d_get_line_dash),
        SCRIPT_IDL_METHOD("setLineDash", 1, ctx2d_set_line_dash),
        SCRIPT_IDL_METHOD("getContextAttributes", 0, ctx2d_get_context_attributes),
        SCRIPT_IDL_METHOD_MAGIC("createLinearGradient", 4, ctx2d_create_gradient, 0),
        SCRIPT_IDL_METHOD_MAGIC("createRadialGradient", 6, ctx2d_create_gradient, 1),
        SCRIPT_IDL_METHOD("createPattern", 2, ctx2d_create_pattern),
        SCRIPT_IDL_METHOD_MAGIC("fillText", 3, ctx2d_draw_text, 0),
        SCRIPT_IDL_METHOD_MAGIC("strokeText", 3, ctx2d_draw_text, 1),
        SCRIPT_IDL_METHOD("measureText", 1, ctx2d_measure_text),
        SCRIPT_IDL_METHOD_MAGIC("fill", 0, ctx2d_paint_path_op, 0),
        SCRIPT_IDL_METHOD_MAGIC("stroke", 0, ctx2d_paint_path_op, 1),
        SCRIPT_IDL_METHOD_MAGIC("clip", 0, ctx2d_paint_path_op, 2),
        SCRIPT_IDL_METHOD_MAGIC("isPointInPath", 2, ctx2d_is_point_in, 0),
        SCRIPT_IDL_METHOD_MAGIC("isPointInStroke", 2, ctx2d_is_point_in, 1),
        SCRIPT_IDL_METHOD("createImageData", 1, ctx2d_create_image_data),
        SCRIPT_IDL_METHOD("getImageData", 4, ctx2d_get_image_data),
        SCRIPT_IDL_METHOD("putImageData", 3, ctx2d_put_image_data),
        SCRIPT_IDL_GETSET_MAGIC("fillStyle", ctx2d_style_get, ctx2d_style_set, 0),
        SCRIPT_IDL_GETSET_MAGIC("strokeStyle", ctx2d_style_get, ctx2d_style_set, 1),
        SCRIPT_IDL_GETSET_MAGIC("globalAlpha", ctx2d_num_get, ctx2d_num_set, 2),
        SCRIPT_IDL_GETSET_MAGIC("lineWidth", ctx2d_num_get, ctx2d_num_set, 3),
        SCRIPT_IDL_GETSET_MAGIC("miterLimit", ctx2d_num_get, ctx2d_num_set, 4),
        SCRIPT_IDL_GETSET_MAGIC("imageSmoothingEnabled", ctx2d_num_get, ctx2d_num_set, 7),
        SCRIPT_IDL_GETSET_MAGIC("lineDashOffset", ctx2d_num_get, ctx2d_num_set, 9),
        SCRIPT_IDL_GETSET_MAGIC("lineCap", ctx2d_enum_get, ctx2d_enum_set, ENUM_CAP),
        SCRIPT_IDL_GETSET_MAGIC("lineJoin", ctx2d_enum_get, ctx2d_enum_set, ENUM_JOIN),
        SCRIPT_IDL_GETSET_MAGIC("imageSmoothingQuality", ctx2d_enum_get, ctx2d_enum_set, ENUM_QUALITY),
        SCRIPT_IDL_GETSET_MAGIC("globalCompositeOperation", ctx2d_enum_get, ctx2d_enum_set, ENUM_COMPOSITE),
        SCRIPT_IDL_GETSET("font", ctx2d_font_get, ctx2d_font_set),
        SCRIPT_IDL_GETSET_MAGIC("textAlign", ctx2d_enum_get, ctx2d_enum_set, ENUM_ALIGN),
        SCRIPT_IDL_GETSET_MAGIC("textBaseline", ctx2d_enum_get, ctx2d_enum_set, ENUM_BASELINE),
        SCRIPT_IDL_GETSET_MAGIC("direction", ctx2d_enum_get, ctx2d_enum_set, ENUM_DIRECTION),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "CanvasRenderingContext2D", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry tm_members[] = {
        SCRIPT_IDL_GETTER_MAGIC("width", tm_get, 0),
        SCRIPT_IDL_GETTER_MAGIC("actualBoundingBoxLeft", tm_get, 1),
        SCRIPT_IDL_GETTER_MAGIC("actualBoundingBoxRight", tm_get, 2),
        SCRIPT_IDL_GETTER_MAGIC("fontBoundingBoxAscent", tm_get, 3),
        SCRIPT_IDL_GETTER_MAGIC("fontBoundingBoxDescent", tm_get, 4),
        SCRIPT_IDL_GETTER_MAGIC("actualBoundingBoxAscent", tm_get, 5),
        SCRIPT_IDL_GETTER_MAGIC("actualBoundingBoxDescent", tm_get, 6),
        SCRIPT_IDL_GETTER_MAGIC("emHeightAscent", tm_get, 7),
        SCRIPT_IDL_GETTER_MAGIC("emHeightDescent", tm_get, 8),
        SCRIPT_IDL_GETTER_MAGIC("hangingBaseline", tm_get, 9),
        SCRIPT_IDL_GETTER_MAGIC("alphabeticBaseline", tm_get, 10),
        SCRIPT_IDL_GETTER_MAGIC("ideographicBaseline", tm_get, 11),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "TextMetrics", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry id_members[] = {
        SCRIPT_IDL_GETTER_MAGIC("width", imgdata_get, 0),
        SCRIPT_IDL_GETTER_MAGIC("height", imgdata_get, 1),
        SCRIPT_IDL_GETTER_MAGIC("data", imgdata_get, 2),
        SCRIPT_IDL_GETTER_MAGIC("colorSpace", imgdata_get, 3),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "ImageData", JS_PROP_CONFIGURABLE)
    };

    if (JS_SetPropertyFunctionList(ctx, proto, ctx_members, sizeof(ctx_members) / sizeof(*ctx_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, tm_proto, tm_members, sizeof(tm_members) / sizeof(*tm_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, id_proto, id_members, sizeof(id_members) / sizeof(*id_members)) < 0 ||
        JS_SetConstructor(ctx, ctor, proto) < 0 ||
        JS_SetConstructor(ctx, tm_ctor, tm_proto) < 0 ||
        JS_SetConstructor(ctx, id_ctor, id_proto) < 0)
        goto done;

    JS_SetClassProto(ctx, canvas2d_class, JS_DupValue(ctx, proto));
    JS_SetClassProto(ctx, text_metrics_class, JS_DupValue(ctx, tm_proto));
    JS_SetClassProto(ctx, image_data_class, JS_DupValue(ctx, id_proto));

    if (JS_DefinePropertyValueStr(ctx, global, "CanvasRenderingContext2D", JS_DupValue(ctx, ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "TextMetrics", JS_DupValue(ctx, tm_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "ImageData", JS_DupValue(ctx, id_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;

    error = 0;

done:
    JS_FreeValue(ctx, id_ctor);
    JS_FreeValue(ctx, id_proto);
    JS_FreeValue(ctx, tm_ctor);
    JS_FreeValue(ctx, tm_proto);
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
    JS_FreeValue(ctx, global);
    return error;
}
