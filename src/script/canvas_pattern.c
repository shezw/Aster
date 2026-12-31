/* Aster | Native C11 CanvasPattern bindings | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../canvas/pattern.h"
#include "../dom/canvas.h"
#include "../dom/image.h"
#if SVG_ENABLE && XML_ENABLE
#include "../svg/image_style.h"
#endif
#include <math.h>
#include <string.h>

static JSClassID pattern_class;

static void finalized(JSRuntime *runtime, JSValue value)
{
    (void)runtime;
    canvas_pattern_release(JS_GetOpaque(value, pattern_class));
}

CanvasPattern *script_canvas_pattern(JSValueConst value)
{
    return JS_GetOpaque(value, pattern_class);
}

static JSValue create_pattern_impl(JSContext *ctx, AsterNode *canvas, AsterNode *source,
                                   const char *repetition, size_t length)
{
    bool is_canvas = dom_is(source, "canvas");
    double width = 0, height = 0;
    AsterBitmap *bitmap = NULL;
    AsterStatus status = ASTER_OK;
#if SVG_ENABLE && XML_ENABLE
    AsterDocument *vector = NULL;
#endif
    if (is_canvas) {
        width = dom_canvas_dimension(source, false);
        height = dom_canvas_dimension(source, true);
        if (!width || !height)
            return script_dom_error(ctx, "InvalidStateError", "Source Canvas has a zero dimension");
    } else {
        if (dom_image_broken(source))
            return script_dom_error(ctx, "InvalidStateError", "Image loading failed");
        if (!dom_image_has_content(source)) return JS_NULL;
        bitmap = dom_image_ensure_resolution(source, UINT32_MAX, UINT32_MAX);
        AsterImageSize size = aster_bitmap_size(bitmap);
        width = size.width;
        height = size.height;
#if SVG_ENABLE && XML_ENABLE
        vector = dom_image_vector(source);
        if (vector) {
            CanvasPaintInfo info = canvas_paint_info(canvas->canvas);
            status = svg_image_concrete_size(vector, info.width, info.height, &width, &height);
        }
#endif
        if (status != ASTER_OK) return script_status(ctx, status);
        if (!width || !height) return JS_NULL;
    }
    unsigned repeat;
    if (!length || (length == 6 && !memcmp(repetition, "repeat", 6))) repeat = 3;
    else if (length == 8 && !memcmp(repetition, "repeat-x", 8)) repeat = 1;
    else if (length == 8 && !memcmp(repetition, "repeat-y", 8)) repeat = 2;
    else if (length == 9 && !memcmp(repetition, "no-repeat", 9)) repeat = 0;
    else return script_dom_error(ctx, "SyntaxError", "Invalid repetition mode");

    bool owned = false;
    if (is_canvas && source->canvas && !canvas_paint_info(source->canvas).lost) {
        status = canvas_paint_snapshot(source->canvas, &bitmap);
        owned = true;
    }
#if SVG_ENABLE && XML_ENABLE
    if (vector) {
        if (!isfinite(width) || !isfinite(height) || ceil(width) > INT32_MAX / 4 || ceil(height) > INT32_MAX)
            return script_status(ctx, ASTER_LIMIT);
        CanvasPaint *tile = NULL;
        status = canvas_paint_create(canvas->document->owner, (uint32_t)ceil(width), (uint32_t)ceil(height), &tile);
        if (status == ASTER_OK) {
            CanvasPaintState state = canvas_paint_state(tile);
            state.transform = (CanvasMatrix){ceil(width) / width, 0, 0, ceil(height) / height, 0, 0};
            status = canvas_paint_set_state(tile, &state);
        }
        CanvasImageRect rect = {0, 0, width, height, 0, 0, width, height};
        if (status == ASTER_OK) status = canvas_paint_vector(tile, vector, width, height, &rect);
        if (status == ASTER_OK) { status = canvas_paint_snapshot(tile, &bitmap); owned = true; }
        canvas_paint_destroy(tile);
    }
#endif
    CanvasPattern *p = NULL;
    if (status == ASTER_OK) status = canvas_pattern_create(canvas->document->owner, bitmap, width, height, repeat, &p);
    if (owned) aster_bitmap_release(bitmap);
    if (status != ASTER_OK) return script_status(ctx, status);
    JSValue result = JS_NewObjectClass(ctx, pattern_class);
    if (JS_IsException(result)) { canvas_pattern_release(p); return result; }
    JS_SetOpaque(result, p);
    return result;
}

JSValue script_canvas_pattern_new(JSContext *ctx, AsterNode *canvas, JSValueConst image, JSValueConst repetition)
{
    AsterNode *source = script_node(ctx, image);
    if (!source) return JS_EXCEPTION;
    if ((!dom_is(source, "canvas") && !dom_is(source, "img")) || source->document->owner != canvas->document->owner)
        return JS_ThrowTypeError(ctx, "Expected an HTMLImageElement or HTMLCanvasElement");
    const char *rep = "";
    size_t len = 0;
    const char *cstr = NULL;
    if (!JS_IsNull(repetition)) {
        cstr = JS_ToCStringLen(ctx, &len, repetition);
        if (!cstr) return JS_EXCEPTION;
        rep = cstr;
    }
    JSValue res = create_pattern_impl(ctx, canvas, source, rep, len);
    if (cstr) JS_FreeCString(ctx, cstr);
    return res;
}

static JSValue pattern_set_transform(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CanvasPattern *p = JS_GetOpaque2(ctx, self, pattern_class);
    if (!p) return JS_EXCEPTION;
    double v[6];
    if (script_matrix_dictionary(ctx, argc ? argv[0] : JS_UNDEFINED, true, v) < 0)
        return JS_EXCEPTION;
    for (int i = 0; i < 6; ++i) {
        if (!isfinite(v[i])) return JS_UNDEFINED;
    }
    return script_status(ctx, canvas_pattern_transform(p, (CanvasMatrix){v[0], v[1], v[2], v[3], v[4], v[5]}));
}

static JSValue illegal_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

int script_canvas_patterns_register(AsterScript *s, JSValueConst global)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&pattern_class);
    JSClassDef cls = {.class_name = "CanvasPattern", .finalizer = finalized};
    if (script_ensure_class(s->runtime, pattern_class, &cls) < 0) return -1;

    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, illegal_ctor, "CanvasPattern", 0, JS_CFUNC_constructor, 0);
    static const JSCFunctionListEntry entries[] = {
        SCRIPT_IDL_METHOD("setTransform", 0, pattern_set_transform),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "CanvasPattern", JS_PROP_CONFIGURABLE)
    };
    int rc = -1;
    if (!JS_IsException(proto) && !JS_IsException(ctor) &&
        JS_SetPropertyFunctionList(ctx, proto, entries, 2) >= 0 &&
        JS_SetConstructor(ctx, ctor, proto) >= 0 &&
        JS_DefinePropertyValueStr(ctx, global, "CanvasPattern", JS_DupValue(ctx, ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) >= 0) {
        JS_SetClassProto(ctx, pattern_class, JS_DupValue(ctx, proto));
        rc = 0;
    }
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
    return rc;
}
