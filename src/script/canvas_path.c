/* Aster | Native C11 Path2D & roundRect bindings | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "../canvas/path.h"
#include <math.h>

static JSClassID path_class;

static void finalized(JSRuntime *runtime, JSValue value)
{
    (void)runtime;
    CanvasPath *p = JS_GetOpaque(value, path_class);
    if (!p) return;
    Aster *owner = p->owner;
    canvas_path_dispose(p);
    aster_free(owner, p);
}

CanvasPath *script_canvas_path(JSContext *ctx, JSValueConst value)
{
    return JS_GetOpaque2(ctx, value, path_class);
}

CanvasPath *script_canvas_path_opt(JSValueConst value)
{
    return JS_GetOpaque(value, path_class);
}

JSValue script_canvas_path_build(JSContext *ctx, CanvasPath *path, CanvasPaint *paint, int argc, JSValueConst *argv)
{
    int32_t action;
    static const unsigned arity[] = {0, 0, 2, 2, 4, 6, 4, 8, 5, 12};
    if (argc < 1) return JS_ThrowTypeError(ctx, "Path operation required");
    if (JS_ToInt32(ctx, &action, argv[0]) < 0) return JS_EXCEPTION;
    if ((unsigned)action >= sizeof(arity) / sizeof(*arity) || argc < (int)arity[action] + 1)
        return JS_ThrowTypeError(ctx, "Invalid path operation");
    double values[12] = {0};
    bool finite = true;
    for (unsigned i = 0; i < arity[action]; ++i) {
        if (JS_ToFloat64(ctx, &values[i], argv[i + 1]) < 0) return JS_EXCEPTION;
        finite = finite && isfinite(values[i]);
    }
    if (!finite) return JS_UNDEFINED;
    if (paint && canvas_paint_info(paint).lost) return JS_UNDEFINED;
    AsterStatus status = path ? canvas_path_build(path, CANVAS_MATRIX_IDENTITY, (CanvasPathOperation)action, values) :
        canvas_paint_build(paint, (CanvasPathOperation)action, values);
    if (status == ASTER_INVALID && (action == CANVAS_PATH_ELLIPSE || action == CANVAS_PATH_ARC_TO))
        return script_dom_error(ctx, "IndexSizeError", "Negative radius");
    if (status == ASTER_INVALID && action == CANVAS_PATH_ROUND_RECT)
        return JS_ThrowRangeError(ctx, "Negative radius");
    return script_status(ctx, status);
}

static int parse_point_radius(JSContext *ctx, JSValueConst val, double out[2])
{
    if (JS_IsUndefined(val) || JS_IsNull(val) || JS_IsObject(val) || JS_IsFunction(ctx, val)) {
        out[0] = 0; out[1] = 0;
        if (JS_IsUndefined(val) || JS_IsNull(val)) return 0;
        static const char *const keys[4] = {"w", "x", "y", "z"};
        double vals[4] = {1, 0, 0, 0};
        for (int i = 0; i < 4; ++i) {
            JSValue p = JS_GetPropertyStr(ctx, val, keys[i]);
            if (JS_IsException(p)) return -1;
            if (!JS_IsUndefined(p)) {
                int rc = JS_ToFloat64(ctx, &vals[i], p);
                JS_FreeValue(ctx, p);
                if (rc < 0) return -1;
            }
        }
        out[0] = vals[1];
        out[1] = vals[2];
        return 0;
    }
    double n = 0;
    if (JS_ToFloat64(ctx, &n, val) < 0) return -1;
    out[0] = out[1] = n;
    return 0;
}

int script_canvas_round_rect(JSContext *ctx, CanvasPath *path, CanvasPaint *paint, int argc, JSValueConst *argv)
{
    if (argc < 4) { JS_ThrowTypeError(ctx, "Not enough arguments"); return -1; }
    double coords[4];
    for (int i = 0; i < 4; ++i) {
        if (JS_ToFloat64(ctx, &coords[i], argv[i]) < 0) return -1;
    }

    double pairs[4][2] = {{0, 0}};
    int count = 0;
    JSValueConst rarg = (argc > 4 && !JS_IsUndefined(argv[4])) ? argv[4] : JS_NewInt32(ctx, 0);
    bool handled_seq = false;

    if (!JS_IsNull(rarg) && (JS_IsObject(rarg) || JS_IsFunction(ctx, rarg))) {
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue sym = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Symbol");
        JSValue it_s = JS_IsException(sym) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, sym, "iterator");
        JSAtom it_atom = JS_IsException(it_s) ? JS_ATOM_NULL : JS_ValueToAtom(ctx, it_s);
        JS_FreeValue(ctx, it_s);
        JS_FreeValue(ctx, sym);
        JS_FreeValue(ctx, global);
        if (it_atom == JS_ATOM_NULL) return -1;
        JSValue method = JS_GetProperty(ctx, rarg, it_atom);
        JS_FreeAtom(ctx, it_atom);
        if (JS_IsException(method)) return -1;
        if (!JS_IsUndefined(method) && !JS_IsNull(method)) {
            handled_seq = true;
            if (!JS_IsFunction(ctx, method)) {
                JS_FreeValue(ctx, method);
                JS_ThrowTypeError(ctx, "Radius iterator is not callable");
                return -1;
            }
            JSValue iter = JS_Call(ctx, method, rarg, 0, NULL);
            JS_FreeValue(ctx, method);
            if (JS_IsException(iter)) return -1;
            if (!JS_IsObject(iter) && !JS_IsFunction(ctx, iter)) {
                JS_FreeValue(ctx, iter);
                JS_ThrowTypeError(ctx, "Iterator required");
                return -1;
            }
            JSValue next = JS_GetPropertyStr(ctx, iter, "next");
            if (JS_IsException(next)) { JS_FreeValue(ctx, iter); return -1; }
            for (;;) {
                JSValue step = JS_Call(ctx, next, iter, 0, NULL);
                if (JS_IsException(step)) { JS_FreeValue(ctx, next); JS_FreeValue(ctx, iter); return -1; }
                if (!JS_IsObject(step) && !JS_IsFunction(ctx, step)) {
                    JS_FreeValue(ctx, step); JS_FreeValue(ctx, next); JS_FreeValue(ctx, iter);
                    JS_ThrowTypeError(ctx, "Iterator result required");
                    return -1;
                }
                JSValue done_v = JS_GetPropertyStr(ctx, step, "done");
                if (JS_IsException(done_v)) {
                    JS_FreeValue(ctx, step); JS_FreeValue(ctx, next); JS_FreeValue(ctx, iter);
                    return -1;
                }
                int done = JS_ToBool(ctx, done_v);
                JS_FreeValue(ctx, done_v);
                if (done) { JS_FreeValue(ctx, step); break; }
                JSValue item = JS_GetPropertyStr(ctx, step, "value");
                JS_FreeValue(ctx, step);
                if (JS_IsException(item)) { JS_FreeValue(ctx, next); JS_FreeValue(ctx, iter); return -1; }
                double tmp[2];
                int rc = parse_point_radius(ctx, item, tmp);
                JS_FreeValue(ctx, item);
                if (rc < 0) {
                    JS_FreeValue(ctx, next);
                    script_iterator_close_on_exception(ctx, iter);
                    JS_FreeValue(ctx, iter);
                    return -1;
                }
                if (count < 4) { pairs[count][0] = tmp[0]; pairs[count][1] = tmp[1]; }
                ++count;
            }
            JS_FreeValue(ctx, next);
            JS_FreeValue(ctx, iter);
        } else {
            JS_FreeValue(ctx, method);
        }
    }
    if (!handled_seq) {
        if (parse_point_radius(ctx, rarg, pairs[0]) < 0) return -1;
        count = 1;
    }

    if (!isfinite(coords[0]) || !isfinite(coords[1]) || !isfinite(coords[2]) || !isfinite(coords[3]))
        return 0;
    if (count < 1 || count > 4) {
        JS_ThrowRangeError(ctx, "One to four radii required");
        return -1;
    }
    for (int i = 0; i < count; ++i) {
        if (!isfinite(pairs[i][0]) || !isfinite(pairs[i][1])) return 0;
        if (pairs[i][0] < 0 || pairs[i][1] < 0) {
            JS_ThrowRangeError(ctx, "Negative radius");
            return -1;
        }
    }
    if (paint && canvas_paint_info(paint).lost) return 0;

    static const int map[4][4] = {{0, 0, 0, 0}, {0, 1, 0, 1}, {0, 1, 2, 1}, {0, 1, 2, 3}};
    const int *idx = map[count - 1];
    double values[12] = {
        coords[0], coords[1], coords[2], coords[3],
        pairs[idx[0]][0], pairs[idx[0]][1],
        pairs[idx[1]][0], pairs[idx[1]][1],
        pairs[idx[2]][0], pairs[idx[2]][1],
        pairs[idx[3]][0], pairs[idx[3]][1]
    };
    AsterStatus st = path ? canvas_path_build(path, CANVAS_MATRIX_IDENTITY, CANVAS_PATH_ROUND_RECT, values) :
        canvas_paint_build(paint, CANVAS_PATH_ROUND_RECT, values);
    if (st == ASTER_INVALID) {
        JS_ThrowRangeError(ctx, "Negative radius");
        return -1;
    }
    if (st != ASTER_OK) {
        (void)script_status(ctx, st);
        return -1;
    }
    return 0;
}

static JSValue path_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    JSValue obj = aster_qjs_object_from_constructor(ctx, new_target, path_class);
    if (JS_IsException(obj)) return obj;
    Aster *owner = script_context(ctx)->owner;
    CanvasPath *p = aster_allocate(owner, sizeof(*p));
    if (!p) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    *p = (CanvasPath){.owner = owner};

    AsterStatus status = ASTER_OK;
    if (argc > 0 && !JS_IsUndefined(argv[0])) {
        CanvasPath *source = JS_GetOpaque(argv[0], path_class);
        if (source) {
            status = canvas_path_add(p, source, CANVAS_MATRIX_IDENTITY, false);
        } else {
            size_t len = 0;
            const char *text = JS_ToCStringLen(ctx, &len, argv[0]);
            if (!text) { aster_free(owner, p); JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
            status = canvas_path_parse(p, text, len);
            JS_FreeCString(ctx, text);
        }
    }
    if (status != ASTER_OK) {
        canvas_path_dispose(p);
        aster_free(owner, p);
        JS_FreeValue(ctx, obj);
        return script_status(ctx, status);
    }
    JS_SetOpaque(obj, p);
    return obj;
}

static JSValue path_op(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int action)
{
    CanvasPath *p = JS_GetOpaque2(ctx, self, path_class);
    if (!p) return JS_EXCEPTION;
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
    if (!finite) return JS_UNDEFINED;
    AsterStatus st = canvas_path_build(p, CANVAS_MATRIX_IDENTITY, op, v);
    if (st == ASTER_INVALID && (op == CANVAS_PATH_ELLIPSE || op == CANVAS_PATH_ARC_TO))
        return script_dom_error(ctx, "IndexSizeError", "Negative radius");
    return script_status(ctx, st);
}

static JSValue path_round_rect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CanvasPath *p = JS_GetOpaque2(ctx, self, path_class);
    if (!p) return JS_EXCEPTION;
    return script_canvas_round_rect(ctx, p, NULL, argc, argv) < 0 ? JS_EXCEPTION : JS_UNDEFINED;
}

static JSValue path_add_path(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CanvasPath *target = JS_GetOpaque2(ctx, self, path_class);
    if (!target) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    CanvasPath *source = JS_GetOpaque2(ctx, argv[0], path_class);
    if (!source) return JS_EXCEPTION;
    double m[6];
    if (script_matrix_dictionary(ctx, argc > 1 ? argv[1] : JS_UNDEFINED, source->count != 0, m) < 0)
        return JS_EXCEPTION;
    for (int i = 0; i < 6; ++i) {
        if (!isfinite(m[i])) return JS_UNDEFINED;
    }
    return script_status(ctx, canvas_path_add(target, source, (CanvasMatrix){m[0], m[1], m[2], m[3], m[4], m[5]}, true));
}

int script_canvas_paths_register(AsterScript *s, JSValueConst global)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&path_class);
    JSClassDef cls = {.class_name = "Path2D", .finalizer = finalized};
    if (script_ensure_class(s->runtime, path_class, &cls) < 0) return -1;

    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, path_ctor, "Path2D", 0, JS_CFUNC_constructor, 0);
    static const JSCFunctionListEntry entries[] = {
        SCRIPT_IDL_METHOD_MAGIC("closePath", 0, path_op, 1),
        SCRIPT_IDL_METHOD_MAGIC("moveTo", 2, path_op, 2),
        SCRIPT_IDL_METHOD_MAGIC("lineTo", 2, path_op, 3),
        SCRIPT_IDL_METHOD_MAGIC("quadraticCurveTo", 4, path_op, 4),
        SCRIPT_IDL_METHOD_MAGIC("bezierCurveTo", 6, path_op, 5),
        SCRIPT_IDL_METHOD_MAGIC("rect", 4, path_op, 6),
        SCRIPT_IDL_METHOD_MAGIC("ellipse", 7, path_op, 7),
        SCRIPT_IDL_METHOD_MAGIC("arcTo", 5, path_op, 8),
        SCRIPT_IDL_METHOD_MAGIC("arc", 5, path_op, 9),
        SCRIPT_IDL_METHOD("roundRect", 4, path_round_rect),
        SCRIPT_IDL_METHOD("addPath", 1, path_add_path),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Path2D", JS_PROP_CONFIGURABLE)
    };
    int rc = -1;
    if (!JS_IsException(proto) && !JS_IsException(ctor) &&
        JS_SetPropertyFunctionList(ctx, proto, entries, sizeof(entries) / sizeof(*entries)) >= 0 &&
        JS_SetConstructor(ctx, ctor, proto) >= 0 &&
        JS_DefinePropertyValueStr(ctx, global, "Path2D", JS_DupValue(ctx, ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) >= 0) {
        JS_SetClassProto(ctx, path_class, JS_DupValue(ctx, proto));
        rc = 0;
    }
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
    return rc;
}
