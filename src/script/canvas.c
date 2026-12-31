/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include <inttypes.h>
#include "script_internal.h"
#include "qjs_modules.h"
#include "canvas.h"
#include "../canvas/dash.h"
#include "transform.h"
#include "canvas_bytecode.inc"
#include "matrix_bytecode.inc"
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

static JSClassID canvas2d_class;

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
        JS_FreeValueRT(rt, cur->fill);
        JS_FreeValueRT(rt, cur->stroke);
        js_free_rt(rt, cur);
        cur = next;
    }
}

static void ctx2d_reset_styles_rt(JSRuntime *rt, Canvas2DContext *c)
{
    JS_FreeValueRT(rt, c->fill); c->fill = JS_NULL;
    JS_FreeValueRT(rt, c->stroke); c->stroke = JS_NULL;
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
    JS_FreeValueRT(rt, c->canvas);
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
    if (!n || (!n->canvas && !dom_is(n, "canvas"))) { JS_ThrowTypeError(ctx, "Illegal CanvasRenderingContext2D receiver"); return NULL; }
    if (node_out) *node_out = n;
    if (paint_out) {
        if (!n->canvas) { script_dom_error(ctx, "InvalidStateError", "No Canvas context"); return NULL; }
        *paint_out = n->canvas;
    }
    return c;
}

static JSValue size_get(JSContext *ctx, JSValueConst self, int height)
{ AsterNode *n = receiver(ctx, self); return n ? JS_NewUint32(ctx, dom_canvas_dimension(n, height != 0)) : JS_EXCEPTION; }

static JSValue size_set(JSContext *ctx, JSValueConst self, JSValueConst value, int height)
{
    AsterNode *n = receiver(ctx, self); if (!n) return JS_EXCEPTION;
    uint32_t size; if (JS_ToUint32(ctx, &size, value) < 0) return JS_EXCEPTION;
    char text[16]; int length = snprintf(text, sizeof(text), "%" PRIu32, size);
    AsterStatus status = aster_node_set_attribute(n, height ? "height" : "width", text, (size_t)length);
    if (status == ASTER_OK) status = script_sync(script_context(ctx));
    return script_status(ctx, status);
}

static JSValue numbers(JSContext *ctx, const double *values, unsigned count)
{
    JSValue result = JS_NewArray(ctx); if (JS_IsException(result)) return result;
    for (unsigned i = 0; i < count; ++i)
        if (JS_DefinePropertyValueUint32(ctx, result, i, JS_NewFloat64(ctx, values[i]), JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, result); return JS_EXCEPTION;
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

/* Native hot methods on CanvasRenderingContext2D.prototype */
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
    frame->fill = JS_DupValue(ctx, c->fill);
    frame->stroke = JS_DupValue(ctx, c->stroke);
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
        JS_FreeValue(ctx, c->fill);
        JS_FreeValue(ctx, c->stroke);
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
    /* action: 0=beginPath, 1=closePath, 2=moveTo, 3=lineTo, 4=quad, 5=bezier, 6=rect, 7=ellipse, 8=arcTo, 9=arc */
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

static const char *const composites_list[] = {
    "source-over","source-in","source-out","source-atop",
    "destination-over","destination-in","destination-out","destination-atop",
    "lighter","copy","xor","multiply","screen",NULL
};
static const char *const caps_list[] = {"butt","round","square",NULL};
static const char *const joins_list[] = {"miter","round","bevel",NULL};
static const char *const quality_list[] = {"low","medium","high",NULL};
static const char *const align_list[] = {"start","end","left","right","center",NULL};
static const char *const baseline_list[] = {"alphabetic","top","hanging","middle","ideographic","bottom",NULL};
static const char *const direction_list[] = {"inherit","ltr","rtl",NULL};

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
    while (j > i && (s[j-1] == ' ' || s[j-1] == '\t' || s[j-1] == '\n' || s[j-1] == '\f' || s[j-1] == '\r')) --j;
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

static JSValue ctx2d_style_set_color(JSContext *ctx, Canvas2DContext *c, CanvasPaint *p, int stroke, JSValueConst val)
{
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
            if (!JS_IsNull(*slot)) {
                JS_FreeValue(ctx, *slot);
                *slot = JS_NULL;
            }
        }
        return script_status(ctx, st);
    }
    CanvasColor color;
    JSValue resolved = JS_UNDEFINED;
    bool cur = is_currentcolor(text, len);
    if (cur) {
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
        if (!JS_IsNull(*slot)) {
            JS_FreeValue(ctx, *slot);
            *slot = JS_NULL;
        }
    }
    return script_status(ctx, st);
}

static JSValue ctx2d_style_set_fast(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv,
                                    int stroke, JSValue *data)
{
    /* data[0] = JS fallback for Gradient/Pattern objects; strings stay 100% pure C! */
    CanvasPaint *p = NULL;
    Canvas2DContext *c = ctx2d_get(ctx, self, NULL, &p);
    if (!c) return JS_EXCEPTION;
    JSValueConst val = argc ? argv[0] : JS_UNDEFINED;
    if (JS_IsObject(val)) {
        JSValue args[2] = { JS_NewInt32(ctx, stroke), val };
        return JS_Call(ctx, data[0], self, 2, args);
    }
    return ctx2d_style_set_color(ctx, c, p, stroke, val);
}

static JSValue ctx2d_fill_rule_op(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv,
                                  int mode, JSValue *data)
{
    /* mode: 0=fill, 1=stroke, 2=clip. Fast path when 0 args or string rule (no Path2D)! */
    AsterNode *n = NULL; CanvasPaint *p = NULL;
    if (!ctx2d_get(ctx, self, &n, &p)) return JS_EXCEPTION;
    if (argc >= 1 && (mode == 1 ? true : (argc >= 2 || JS_IsObject(argv[0])))) {
        return JS_Call(ctx, data[0], self, argc, argv);
    }
    AsterFillRule rule = ASTER_FILL_NONZERO;
    if (mode != 1 && argc >= 1 && !JS_IsUndefined(argv[0])) {
        size_t len = 0;
        const char *s = JS_ToCStringLen(ctx, &len, argv[0]);
        if (!s) return JS_EXCEPTION;
        if (len == 7 && !memcmp(s, "nonzero", 7)) rule = ASTER_FILL_NONZERO;
        else if (len == 7 && !memcmp(s, "evenodd", 7)) rule = ASTER_FILL_EVENODD;
        else { JS_FreeCString(ctx, s); return JS_ThrowTypeError(ctx, "Invalid fill rule"); }
        JS_FreeCString(ctx, s);
    }
    if (canvas_paint_info(p).lost) return JS_UNDEFINED;
    AsterStatus st;
    if (mode == 2) {
        st = canvas_paint_clip(p, rule);
    } else {
        st = canvas_paint_current(p, mode == 1, rule);
        dom_canvas_changed(n);
    }
    return script_status(ctx, st);
}

/* Helpers exposed to canvas.js for cold/WebIDL-dictionary operations */
static JSValue create_ctx2d_helper(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (!argc) return JS_ThrowTypeError(ctx, "Canvas required");
    AsterNode *n = receiver(ctx, argv[0]);
    if (!n || !n->canvas) return JS_EXCEPTION;
    JSValue obj = JS_NewObjectClass(ctx, canvas2d_class);
    if (JS_IsException(obj)) return obj;
    Canvas2DContext *c = js_mallocz(ctx, sizeof(*c));
    if (!c) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    c->canvas = JS_DupValue(ctx, argv[0]);
    c->fill = JS_NULL;
    c->stroke = JS_NULL;
    c->epoch = canvas_paint_info(n->canvas).state_epoch;
    c->script = script_context(ctx);
    JS_SetOpaque(obj, c);
    canvas_paint_observe(n->canvas, (CanvasStateObserver){c, ctx2d_observe_reset, NULL});
    return obj;
}

static JSValue ctx2d_node_helper(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    Canvas2DContext *c = argc ? JS_GetOpaque2(ctx, argv[0], canvas2d_class) : NULL;
    return c ? JS_DupValue(ctx, c->canvas) : JS_EXCEPTION;
}

static JSValue ctx2d_set_obj_style(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 4) return JS_ThrowTypeError(ctx, "Arguments required");
    CanvasPaint *p = NULL;
    Canvas2DContext *c = ctx2d_get(ctx, argv[0], NULL, &p);
    if (!c) return JS_EXCEPTION;
    int32_t stroke = 0;
    if (JS_ToInt32(ctx, &stroke, argv[1]) < 0) return JS_EXCEPTION;
    ctx2d_sync_epoch(ctx, c, p);
    if (canvas_paint_info(p).lost) return JS_FALSE;
    if (JS_IsNull(argv[2]) && JS_IsNull(argv[3])) {
        JSValue *slot = stroke ? &c->stroke : &c->fill;
        JS_FreeValue(ctx, *slot);
        *slot = JS_NULL;
        return JS_TRUE;
    }
    CanvasGradient *g = script_canvas_gradient(argv[2]);
    CanvasPattern *pat = script_canvas_pattern(argv[2]);
    CanvasPaintState state = canvas_paint_state(p);
    if (stroke) { state.stroke_gradient = g; state.stroke_pattern = pat; }
    else { state.fill_gradient = g; state.fill_pattern = pat; }
    AsterStatus st = canvas_paint_set_state(p, &state);
    if (st != ASTER_OK) return script_status(ctx, st);
    JSValue *slot = stroke ? &c->stroke : &c->fill;
    JS_FreeValue(ctx, *slot);
    *slot = JS_DupValue(ctx, argv[3]);
    return JS_TRUE;
}

static JSValue ctx2d_install_fallbacks(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    /* argv: [proto, styleFallback, fillFallback, strokeFallback, clipFallback] */
    (void)self;
    if (argc < 5) return JS_ThrowTypeError(ctx, "Fallbacks required");
    JSValueConst proto = argv[0];
    const char *snames[2] = {"fillStyle", "strokeStyle"};
    for (int i = 0; i < 2; ++i) {
        JSAtom atom = JS_NewAtom(ctx, snames[i]);
        JSCFunctionListEntry ge = {
            snames[i], JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, (int16_t)i,
            .u.getset = {.get.getter_magic = ctx2d_style_get}
        };
        if (JS_SetPropertyFunctionList(ctx, proto, &ge, 1) < 0) { JS_FreeAtom(ctx, atom); return JS_EXCEPTION; }
        JSPropertyDescriptor desc;
        if (JS_GetOwnProperty(ctx, &desc, proto, atom) > 0) {
            JSValue setter = JS_NewCFunctionData(ctx, ctx2d_style_set_fast, 1, i, 1, &argv[1]);
            int ok = JS_IsException(setter) ? -1 :
                JS_DefinePropertyGetSet(ctx, proto, atom, desc.getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
            JS_FreeValue(ctx, desc.setter);
            JS_FreeAtom(ctx, atom);
            if (ok < 0) return JS_EXCEPTION;
        } else {
            JS_FreeAtom(ctx, atom);
        }
    }
    const char *fnames[3] = {"fill", "stroke", "clip"};
    for (int i = 0; i < 3; ++i) {
        JSValue fn = JS_NewCFunctionData(ctx, ctx2d_fill_rule_op, 0, i, 1, &argv[2 + i]);
        if (JS_IsException(fn) ||
            JS_DefinePropertyValueStr(ctx, proto, fnames[i], fn, JS_PROP_C_W_E) < 0)
            return JS_EXCEPTION;
    }
    return JS_UNDEFINED;
}

static JSValue property(JSContext *ctx, CanvasPaint *p, int argc, JSValueConst *argv)
{
    int32_t key; if (argc < 3 || JS_ToInt32(ctx, &key, argv[2]) < 0) return JS_EXCEPTION;
    CanvasPaintState state = canvas_paint_state(p);
    if (argc == 3) {
        if (key < 2) { CanvasColor c = key ? state.stroke : state.fill; double values[] = {c.r, c.g, c.b, c.a / 255}; return numbers(ctx, values, 4); }
        if (key == 2) return JS_NewFloat64(ctx, state.alpha);
        if (key == 3) return JS_NewFloat64(ctx, state.line_width);
        if (key == 4) return JS_NewFloat64(ctx, state.miter_limit);
        if (key == 5) return JS_NewInt32(ctx, state.cap);
        if (key == 6) return JS_NewInt32(ctx, state.join);
        if (key == 7) return JS_NewBool(ctx, state.image_smoothing);
        if (key == 8) return JS_NewInt32(ctx, state.image_quality);
        if (key == 9) return JS_NewFloat64(ctx, state.dash_offset);
        if (key == 10) return JS_NewInt32(ctx, state.composite);
        return JS_ThrowTypeError(ctx, "Invalid Canvas state key");
    }
    if (key < 2) {
        CanvasGradient *gradient = script_canvas_gradient(argv[3]);
        CanvasPattern *pattern = script_canvas_pattern(argv[3]);
        if (!gradient && !pattern) {
            CanvasColor value; bool valid; AsterStatus status = script_canvas_color(ctx, argv[3], &value, &valid);
            if (status != ASTER_OK) return script_status(ctx, status);
            if (!valid) return JS_FALSE;
            if (key) state.stroke = value; else state.fill = value;
        }
        if (key) { state.stroke_gradient = gradient; state.stroke_pattern = pattern; }
        else { state.fill_gradient = gradient; state.fill_pattern = pattern; }
    } else {
        double value; if (JS_ToFloat64(ctx, &value, argv[3]) < 0) return JS_EXCEPTION;
        if (!isfinite(value)) return JS_UNDEFINED;
        if (key == 2) { if (value < 0 || value > 1) return JS_UNDEFINED; state.alpha = value; }
        else if (key == 3) { if (value <= 0) return JS_UNDEFINED; state.line_width = value; }
        else if (key == 4) { if (value <= 0) return JS_UNDEFINED; state.miter_limit = value; }
        else if (key == 5) { if (value < 0 || value > 2) return JS_UNDEFINED; state.cap = (AsterLineCap)value; }
        else if (key == 6) { if (value < 0 || value > 2) return JS_UNDEFINED; state.join = (AsterLineJoin)value; }
        else if (key == 7) state.image_smoothing = value != 0;
        else if (key == 8) { if (value < 0 || value > 2) return JS_UNDEFINED; state.image_quality = (uint8_t)value; }
        else if (key == 9) state.dash_offset = value;
        else if (key == 10) { if (value < 0 || value > CANVAS_SCREEN) return JS_UNDEFINED; state.composite = (uint8_t)value; }
        else return JS_ThrowTypeError(ctx, "Invalid Canvas state key");
    }
    AsterStatus status = canvas_paint_set_state(p, &state);
    return status == ASTER_OK ? JS_TRUE : script_status(ctx, status);
}

static JSValue pixels(JSContext *ctx, AsterNode *n, int argc, JSValueConst *argv, bool write)
{
    if (argc < 7) return JS_ThrowTypeError(ctx, "Canvas pixel arguments required");
    int32_t x, y; uint32_t w, h;
    if (JS_ToInt32(ctx, &x, argv[2]) < 0 || JS_ToInt32(ctx, &y, argv[3]) < 0 || JS_ToUint32(ctx, &w, argv[4]) < 0 || JS_ToUint32(ctx, &h, argv[5]) < 0) return JS_EXCEPTION;
    size_t offset, length, unit, total; JSValue buffer = JS_GetTypedArrayBuffer(ctx, argv[6], &offset, &length, &unit);
    if (JS_IsException(buffer)) return buffer;
    uint8_t *bytes = JS_GetArrayBuffer(ctx, &total, buffer);
    if (!bytes || unit != 1 || offset > total || length > total - offset) { JS_FreeValue(ctx, buffer); return script_dom_error(ctx, "InvalidStateError", "Detached pixel buffer"); }
    uint32_t stride = w; if (argc > 7 && JS_ToUint32(ctx, &stride, argv[7]) < 0) { JS_FreeValue(ctx, buffer); return JS_EXCEPTION; }
    AsterStatus status = write ? canvas_paint_put_rgba(n->canvas, x, y, w, h, bytes + offset, (size_t)stride * 4, length) :
        canvas_paint_read_rgba(n->canvas, x, y, w, h, bytes + offset, (size_t)stride * 4, length);
    JS_FreeValue(ctx, buffer); if (write) dom_canvas_changed(n); return script_status(ctx, status);
}

static JSValue access(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; if (argc < 2) return JS_ThrowTypeError(ctx, "Canvas receiver required");
    AsterNode *n = receiver(ctx, argv[0]); if (!n) return JS_EXCEPTION;
    int32_t op; if (JS_ToInt32(ctx, &op, argv[1]) < 0) return JS_EXCEPTION;
    if (op == 0) return JS_TRUE;
    CanvasPaint *p = n->canvas;
    if (op == 1) {
        int alpha = argc > 2 ? JS_ToBool(ctx, argv[2]) : 1, read = argc > 3 ? JS_ToBool(ctx, argv[3]) : 0;
        if (alpha < 0 || read < 0) return JS_EXCEPTION;
        AsterStatus status = dom_canvas_context_options(n, (CanvasContextOptions){alpha != 0, read != 0}, &p);
        if (status == ASTER_OK && !alpha) dom_canvas_changed(n);
        return status == ASTER_UNSUPPORTED || status == ASTER_LIMIT ? JS_FALSE : status == ASTER_OK ? JS_TRUE : script_status(ctx, status);
    }
    if (!p) return script_dom_error(ctx, "InvalidStateError", "No Canvas context");
    if (op == 2) return JS_NewBool(ctx, canvas_paint_info(p).lost);
    if (op == 25) { CanvasContextOptions options = canvas_paint_options(p); return JS_NewInt32(ctx, options.alpha | (options.will_read_frequently << 1)); }
    if (op == 26) { CanvasDash *dash = canvas_paint_state(p).dash; return numbers(ctx, dash ? dash->lengths : NULL, dash ? (unsigned)dash->count : 0); }
    if (op == 27) {
        if (argc < 3) return JS_ThrowTypeError(ctx, "Dash list required");
        if (canvas_paint_info(p).lost) return JS_UNDEFINED;
        uint32_t count; JSValue length = JS_GetPropertyStr(ctx, argv[2], "length");
        if (JS_IsException(length)) return length; int converted = JS_ToUint32(ctx, &count, length); JS_FreeValue(ctx, length); if (converted < 0) return JS_EXCEPTION;
        if (count > CANVAS_DASH_LIMIT) return script_status(ctx, ASTER_LIMIT);
        Aster *a = n->document->owner; double *values = count ? aster_allocate(a, count * sizeof(double)) : NULL;
        if (count && !values) return script_status(ctx, ASTER_NOMEM);
        for (uint32_t i = 0; i < count; ++i) {
            JSValue value = JS_GetPropertyUint32(ctx, argv[2], i);
            int result = JS_IsException(value) ? -1 : JS_ToFloat64(ctx, &values[i], value); JS_FreeValue(ctx, value);
            if (result < 0) { aster_free(a, values); return JS_EXCEPTION; }
        }
        CanvasDash *dash = NULL; AsterStatus status = canvas_dash_create(a, values, count, &dash); aster_free(a, values);
        if (status == ASTER_INVALID) return JS_UNDEFINED;
        if (status == ASTER_OK) { CanvasPaintState state = canvas_paint_state(p); state.dash = dash; status = canvas_paint_set_state(p, &state); }
        canvas_dash_release(dash); return script_status(ctx, status);
    }
    if (op == 19) return JS_NewFloat64(ctx, (double)canvas_paint_info(p).state_epoch);
    if (op == 20 && argc >= 3) return script_canvas_identity(ctx, n, argv[2]);
    if (op == 3) { AsterStatus status = canvas_paint_reset(p, dom_canvas_dimension(n, false), dom_canvas_dimension(n, true)); dom_canvas_changed(n); return script_status(ctx, status); }
    if (op == 9 && argc == 3) return property(ctx, p, argc, argv);
    if (op == 10 && argc == 2) { CanvasMatrix m = canvas_paint_state(p).transform; double values[] = {m.a, m.b, m.c, m.d, m.e, m.f}; return numbers(ctx, values, 6); }
    if (op == 18) return script_canvas_draw_image(ctx, n, argc - 2, argv + 2);
    if (op == 21) return script_canvas_text_state(ctx, n, argc - 2, argv + 2);
    if (op >= 22 && op <= 24) return script_canvas_text(ctx, n, op, argc - 2, argv + 2);
    if (canvas_paint_info(p).lost) return op == 17 ? JS_FALSE : JS_UNDEFINED;
    if (op == 4 || op == 5) { AsterStatus status = op == 4 ? canvas_paint_save(p) : canvas_paint_restore(p); return status == ASTER_OK ? JS_TRUE : script_status(ctx, status); }
    if (op >= 6 && op <= 8) {
        if (argc < 6) return JS_ThrowTypeError(ctx, "Four coordinates required");
        double v[4]; bool finite = true;
        for (unsigned i = 0; i < 4; ++i) { if (JS_ToFloat64(ctx, &v[i], argv[2 + i]) < 0) return JS_EXCEPTION; finite = finite && isfinite(v[i]); }
        if (!finite) return JS_UNDEFINED;
        AsterStatus status = op == 8 ? canvas_paint_clear_rect(p, v[0], v[1], v[2], v[3]) : canvas_paint_rect(p, (float)v[0], (float)v[1], (float)v[2], (float)v[3], op == 7);
        dom_canvas_changed(n); return script_status(ctx, status);
    }
    if (op == 9) return property(ctx, p, argc, argv);
    if (op == 10) {
        if (argc < 8) return JS_ThrowTypeError(ctx, "Six matrix values required");
        double v[6]; bool finite = true; for (unsigned i = 0; i < 6; ++i) { if (JS_ToFloat64(ctx, &v[i], argv[2 + i]) < 0) return JS_EXCEPTION; finite = finite && isfinite(v[i]); }
        if (!finite) return JS_UNDEFINED;
        CanvasPaintState state = canvas_paint_state(p); state.transform = (CanvasMatrix){v[0], v[1], v[2], v[3], v[4], v[5]}; return script_status(ctx, canvas_paint_set_state(p, &state));
    }
    if (op == 11 || op == 12) return pixels(ctx, n, argc, argv, op == 12);
    if (op == 13) return script_canvas_path_build(ctx, NULL, p, argc - 2, argv + 2);
    if (op == 14) {
        int32_t stroke, rule; if (argc < 4 || JS_ToInt32(ctx, &stroke, argv[2]) < 0 || JS_ToInt32(ctx, &rule, argv[3]) < 0) return JS_EXCEPTION;
        CanvasPath *path = NULL; if (argc > 4 && !JS_IsUndefined(argv[4])) { path = script_canvas_path(ctx, argv[4]); if (!path) return JS_EXCEPTION; }
        AsterStatus status = path ? canvas_paint_object(p, path, stroke != 0, rule ? ASTER_FILL_EVENODD : ASTER_FILL_NONZERO) : canvas_paint_current(p, stroke != 0, rule ? ASTER_FILL_EVENODD : ASTER_FILL_NONZERO);
        dom_canvas_changed(n); return script_status(ctx, status);
    }
    if (op == 15) {
        int32_t rule; if (argc < 3 || JS_ToInt32(ctx, &rule, argv[2]) < 0) return JS_EXCEPTION;
        CanvasPath *path = NULL; if (argc > 3 && !JS_IsUndefined(argv[3])) { path = script_canvas_path(ctx, argv[3]); if (!path) return JS_EXCEPTION; }
        return script_status(ctx, path ? canvas_paint_clip_object(p, path, rule ? ASTER_FILL_EVENODD : ASTER_FILL_NONZERO) : canvas_paint_clip(p, rule ? ASTER_FILL_EVENODD : ASTER_FILL_NONZERO));
    }
    if (op == 17) {
        int32_t stroke, rule; double x, y; CanvasPath *path = NULL;
        if (argc < 6) return JS_ThrowTypeError(ctx, "Query point required");
        if (JS_ToInt32(ctx, &stroke, argv[2]) < 0 || JS_ToInt32(ctx, &rule, argv[3]) < 0 || JS_ToFloat64(ctx, &x, argv[4]) < 0 || JS_ToFloat64(ctx, &y, argv[5]) < 0) return JS_EXCEPTION;
        if (argc > 6 && !JS_IsUndefined(argv[6])) { path = script_canvas_path(ctx, argv[6]); if (!path) return JS_EXCEPTION; }
        bool hit = false; AsterStatus status = canvas_paint_hit(p, path, stroke != 0, rule ? ASTER_FILL_EVENODD : ASTER_FILL_NONZERO, x, y, &hit);
        return status == ASTER_OK ? JS_NewBool(ctx, hit) : script_status(ctx, status);
    }
    return JS_ThrowTypeError(ctx, "Unknown Canvas operation");
}

static JSValue parse_matrix(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 1 || !JS_IsString(argv[0])) return JS_ThrowTypeError(ctx, "Transform string required");
    size_t length; const char *text = JS_ToCStringLen(ctx, &length, argv[0]);
    if (!text) return JS_EXCEPTION;
#if ASTER_CSS3D_ENABLE
    CssMatrix4 m4; bool is_2d = true;
    AsterStatus status = css_transform_parse_matrix4(script_context(ctx)->owner, (AsterStringView){text, length}, &m4, &is_2d);
    JS_FreeCString(ctx, text);
    if (status == ASTER_INVALID) return script_dom_error(ctx, "SyntaxError", "Invalid standalone CSS transform");
    if (status != ASTER_OK) return script_status(ctx, status);
    if (is_2d) {
        const double values[] = {m4.m[0], m4.m[1], m4.m[4], m4.m[5], m4.m[12], m4.m[13]};
        return numbers(ctx, values, 6);
    }
    return numbers(ctx, m4.m, 16);
#else
    CssAffine matrix;
    AsterStatus status = css_transform_parse_matrix(script_context(ctx)->owner, (AsterStringView){text, length}, &matrix);
    JS_FreeCString(ctx, text);
    if (status == ASTER_INVALID) return script_dom_error(ctx, "SyntaxError", "Invalid standalone CSS transform");
    if (status != ASTER_OK) return script_status(ctx, status);
    const double values[] = {matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f};
    return numbers(ctx, values, 6);
#endif
}

static JSValue install_matrix(JSContext *ctx)
{
    JSValue install = script_eval_builtin(ctx, matrix_bytecode, sizeof(matrix_bytecode));
    if (JS_IsException(install)) return install;
    JSValue parse = JS_NewCFunction(ctx, parse_matrix, "parseMatrix", 1);
    JSValue args[2] = {parse, JS_NewBool(ctx, ASTER_CSS3D_ENABLE != 0)};
    JSValue result = JS_IsException(parse) ? JS_EXCEPTION : JS_Call(ctx, install, JS_UNDEFINED, 2, args);
    JS_FreeValue(ctx, parse); JS_FreeValue(ctx, install);
    return result;
}

static JSValue illegal_ctx_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

int script_canvas_init(AsterScript *s, JSValueConst node_state)
{
    JSContext *ctx = s->context;
    static const JSCFunctionListEntry properties[] = {
        JS_CGETSET_MAGIC_DEF("width", size_get, size_set, 0),
        JS_CGETSET_MAGIC_DEF("height", size_get, size_set, 1)
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_CANVAS], properties, 2) < 0) return -1;

    JS_NewClassID(&canvas2d_class);
    JSClassDef cls = {.class_name = "CanvasRenderingContext2D", .finalizer = ctx2d_finalize, .gc_mark = ctx2d_mark};
    if (script_ensure_class(s->runtime, canvas2d_class, &cls) < 0) return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, illegal_ctx_ctor, "CanvasRenderingContext2D", 0, JS_CFUNC_constructor, 0);
    int error = -1;
    if (JS_IsException(global) || JS_IsException(proto) || JS_IsException(ctor)) goto done;

    static const JSCFunctionListEntry hot_members[] = {
        {"canvas", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = {.get.getter = ctx2d_canvas_get}},
        {"isContextLost", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = ctx2d_is_lost}}},
        {"reset", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = ctx2d_reset}}},
        {"save", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = ctx2d_save}}},
        {"restore", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = ctx2d_restore}}},
        {"fillRect", JS_PROP_C_W_E, JS_DEF_CFUNC, 6, .u.func = {4, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_rect_op}}},
        {"strokeRect", JS_PROP_C_W_E, JS_DEF_CFUNC, 7, .u.func = {4, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_rect_op}}},
        {"clearRect", JS_PROP_C_W_E, JS_DEF_CFUNC, 8, .u.func = {4, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_rect_op}}},
        {"beginPath", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"closePath", JS_PROP_C_W_E, JS_DEF_CFUNC, 1, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"moveTo", JS_PROP_C_W_E, JS_DEF_CFUNC, 2, .u.func = {2, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"lineTo", JS_PROP_C_W_E, JS_DEF_CFUNC, 3, .u.func = {2, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"quadraticCurveTo", JS_PROP_C_W_E, JS_DEF_CFUNC, 4, .u.func = {4, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"bezierCurveTo", JS_PROP_C_W_E, JS_DEF_CFUNC, 5, .u.func = {6, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"rect", JS_PROP_C_W_E, JS_DEF_CFUNC, 6, .u.func = {4, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"ellipse", JS_PROP_C_W_E, JS_DEF_CFUNC, 7, .u.func = {7, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"arcTo", JS_PROP_C_W_E, JS_DEF_CFUNC, 8, .u.func = {5, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"arc", JS_PROP_C_W_E, JS_DEF_CFUNC, 9, .u.func = {5, JS_CFUNC_generic_magic, {.generic_magic = ctx2d_path_op}}},
        {"translate", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {2, JS_CFUNC_generic, {.generic = ctx2d_translate}}},
        {"scale", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {2, JS_CFUNC_generic, {.generic = ctx2d_scale}}},
        {"rotate", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = ctx2d_rotate}}},
        {"transform", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {6, JS_CFUNC_generic, {.generic = ctx2d_transform}}},
        {"resetTransform", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = ctx2d_reset_transform}}},
        {"drawImage", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {3, JS_CFUNC_generic, {.generic = ctx2d_draw_image}}},
        {"getLineDash", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = ctx2d_get_line_dash}}},
        {"globalAlpha", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 2, .u.getset = {.get.getter_magic = ctx2d_num_get, .set.setter_magic = ctx2d_num_set}},
        {"lineWidth", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 3, .u.getset = {.get.getter_magic = ctx2d_num_get, .set.setter_magic = ctx2d_num_set}},
        {"miterLimit", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 4, .u.getset = {.get.getter_magic = ctx2d_num_get, .set.setter_magic = ctx2d_num_set}},
        {"imageSmoothingEnabled", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 7, .u.getset = {.get.getter_magic = ctx2d_num_get, .set.setter_magic = ctx2d_num_set}},
        {"lineDashOffset", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 9, .u.getset = {.get.getter_magic = ctx2d_num_get, .set.setter_magic = ctx2d_num_set}},
        {"lineCap", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, ENUM_CAP, .u.getset = {.get.getter_magic = ctx2d_enum_get, .set.setter_magic = ctx2d_enum_set}},
        {"lineJoin", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, ENUM_JOIN, .u.getset = {.get.getter_magic = ctx2d_enum_get, .set.setter_magic = ctx2d_enum_set}},
        {"imageSmoothingQuality", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, ENUM_QUALITY, .u.getset = {.get.getter_magic = ctx2d_enum_get, .set.setter_magic = ctx2d_enum_set}},
        {"globalCompositeOperation", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, ENUM_COMPOSITE, .u.getset = {.get.getter_magic = ctx2d_enum_get, .set.setter_magic = ctx2d_enum_set}},
        {"font", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = {.get.getter = ctx2d_font_get, .set.setter = ctx2d_font_set}},
        {"textAlign", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, ENUM_ALIGN, .u.getset = {.get.getter_magic = ctx2d_enum_get, .set.setter_magic = ctx2d_enum_set}},
        {"textBaseline", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, ENUM_BASELINE, .u.getset = {.get.getter_magic = ctx2d_enum_get, .set.setter_magic = ctx2d_enum_set}},
        {"direction", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, ENUM_DIRECTION, .u.getset = {.get.getter_magic = ctx2d_enum_get, .set.setter_magic = ctx2d_enum_set}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "CanvasRenderingContext2D", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, proto, hot_members, sizeof(hot_members) / sizeof(*hot_members)) < 0 ||
        JS_SetConstructor(ctx, ctor, proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "CanvasRenderingContext2D", JS_DupValue(ctx, ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;
    JS_SetClassProto(ctx, canvas2d_class, JS_DupValue(ctx, proto));

    JSValue arguments[] = {
        JS_NewCFunction(ctx, access, "canvasAccess", 2),
        JS_DupValue(ctx, node_state),
        install_matrix(ctx),
        script_canvas_paths_init(s),
        script_canvas_gradients_init(s),
        script_canvas_patterns_init(s),
        JS_NewCFunction(ctx, create_ctx2d_helper, "createCtx2D", 1),
        JS_NewCFunction(ctx, ctx2d_node_helper, "ctx2DNode", 1),
        JS_NewCFunction(ctx, ctx2d_set_obj_style, "ctx2DSetObjStyle", 4),
        JS_NewCFunction(ctx, ctx2d_install_fallbacks, "ctx2DInstallFallbacks", 5)
    };
    bool failed = false;
    for (unsigned i = 0; i < 10; ++i) failed = failed || JS_IsException(arguments[i]);
    JSValue init = failed ? JS_EXCEPTION : script_eval_builtin(ctx, canvas_bytecode, sizeof(canvas_bytecode));
    JSValue result = JS_IsException(init) ? JS_EXCEPTION : JS_Call(ctx, init, JS_UNDEFINED, 10, arguments);
    error = JS_IsException(result) ? -1 : 0;
    JS_FreeValue(ctx, result);
    JS_FreeValue(ctx, init);
    for (unsigned i = 0; i < 10; ++i) JS_FreeValue(ctx, arguments[i]);

done:
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
    JS_FreeValue(ctx, global);
    return error;
}
