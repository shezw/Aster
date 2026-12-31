/* Aster | Native C11 DOMMatrixReadOnly & DOMMatrix bindings | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "transform.h"
#include <math.h>
#include <string.h>

static JSClassID matrix_ro_class, matrix_class;

static bool is_obj_or_fn(JSContext *ctx, JSValueConst v)
{
    return JS_IsObject(v) || JS_IsFunction(ctx, v);
}

int script_freeze_object(JSContext *ctx, JSValueConst obj)
{
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue obj_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Object");
    JSValue freeze_fn = JS_IsException(obj_ctor) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, obj_ctor, "freeze");
    JSValue res = JS_IsException(freeze_fn) ? JS_EXCEPTION : JS_Call(ctx, freeze_fn, obj_ctor, 1, &obj);
    int rc = JS_IsException(res) ? -1 : 0;
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, freeze_fn);
    JS_FreeValue(ctx, obj_ctor);
    JS_FreeValue(ctx, global);
    return rc;
}

void script_iterator_close_on_exception(JSContext *ctx, JSValueConst iter)
{
    JSValue saved = JS_GetException(ctx);
    JSValue ret_fn = JS_GetPropertyStr(ctx, iter, "return");
    if (JS_IsException(ret_fn)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (!JS_IsUndefined(ret_fn) && !JS_IsNull(ret_fn)) {
            JSValue res = JS_Call(ctx, ret_fn, iter, 0, NULL);
            if (JS_IsException(res)) JS_FreeValue(ctx, JS_GetException(ctx));
            else JS_FreeValue(ctx, res);
        }
        JS_FreeValue(ctx, ret_fn);
    }
    JS_Throw(ctx, saved);
}

int script_matrix_dictionary(JSContext *ctx, JSValueConst val, bool validate, double out[6])
{
    static const char *const keys[6] = {"a", "b", "c", "d", "e", "f"};
    static const char *const aliases[6] = {"m11", "m12", "m21", "m22", "m41", "m42"};
    out[0] = 1; out[1] = 0; out[2] = 0; out[3] = 1; out[4] = 0; out[5] = 0;
    if (JS_IsUndefined(val) || JS_IsNull(val)) return 0;
    if (!is_obj_or_fn(ctx, val)) {
        JS_ThrowTypeError(ctx, "Matrix dictionary required");
        return -1;
    }
    bool has_s[6] = {false}, has_l[6] = {false};
    double sv[6] = {0}, lv[6] = {0};
    for (int i = 0; i < 6; ++i) {
        JSValue prop = JS_GetPropertyStr(ctx, val, keys[i]);
        if (JS_IsException(prop)) return -1;
        if (!JS_IsUndefined(prop)) {
            int rc = JS_ToFloat64(ctx, &sv[i], prop);
            JS_FreeValue(ctx, prop);
            if (rc < 0) return -1;
            has_s[i] = true;
        }
    }
    for (int i = 0; i < 6; ++i) {
        JSValue prop = JS_GetPropertyStr(ctx, val, aliases[i]);
        if (JS_IsException(prop)) return -1;
        if (!JS_IsUndefined(prop)) {
            int rc = JS_ToFloat64(ctx, &lv[i], prop);
            JS_FreeValue(ctx, prop);
            if (rc < 0) return -1;
            has_l[i] = true;
        }
    }
    for (int i = 0; i < 6; ++i) {
        if (validate && has_s[i] && has_l[i] && !(sv[i] == lv[i]) && !(isnan(sv[i]) && isnan(lv[i]))) {
            JS_ThrowTypeError(ctx, "Matrix aliases disagree");
            return -1;
        }
        if (has_s[i]) out[i] = sv[i];
        else if (has_l[i]) out[i] = lv[i];
    }
    return 0;
}

static JSAtom get_symbol_iterator_atom(JSContext *ctx)
{
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue sym = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Symbol");
    JSValue it = JS_IsException(sym) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, sym, "iterator");
    JSAtom atom = JS_IsException(it) ? JS_ATOM_NULL : JS_ValueToAtom(ctx, it);
    JS_FreeValue(ctx, it);
    JS_FreeValue(ctx, sym);
    JS_FreeValue(ctx, global);
    return atom;
}

/* Returns 1 if sequence read (6 or 16 elements in out_vals, *out_count = 6|16),
 * 0 if not iterable, or -1 on JS exception. */
static int try_read_matrix_sequence(JSContext *ctx, JSValueConst v, double out_vals[16], int *out_count)
{
    *out_count = 0;
    if (!is_obj_or_fn(ctx, v)) return 0;
    JSAtom it_atom = get_symbol_iterator_atom(ctx);
    if (it_atom == JS_ATOM_NULL) return -1;
    JSValue method = JS_GetProperty(ctx, v, it_atom);
    JS_FreeAtom(ctx, it_atom);
    if (JS_IsException(method)) return -1;
    if (JS_IsUndefined(method) || JS_IsNull(method)) {
        JS_FreeValue(ctx, method);
        return 0;
    }
    if (!JS_IsFunction(ctx, method)) {
        JS_FreeValue(ctx, method);
        JS_ThrowTypeError(ctx, "Iterator method must be callable");
        return -1;
    }
    JSValue iter = JS_Call(ctx, method, v, 0, NULL);
    JS_FreeValue(ctx, method);
    if (JS_IsException(iter)) return -1;
    if (!is_obj_or_fn(ctx, iter)) {
        JS_FreeValue(ctx, iter);
        JS_ThrowTypeError(ctx, "Iterator required");
        return -1;
    }
    JSValue next = JS_GetPropertyStr(ctx, iter, "next");
    if (JS_IsException(next)) { JS_FreeValue(ctx, iter); return -1; }
    int count = 0;
    bool overlong = false;
    for (;;) {
        JSValue step = JS_Call(ctx, next, iter, 0, NULL);
        if (JS_IsException(step)) {
            JS_FreeValue(ctx, next);
            JS_FreeValue(ctx, iter);
            return -1;
        }
        if (!is_obj_or_fn(ctx, step)) {
            JS_FreeValue(ctx, step);
            JS_FreeValue(ctx, next);
            JS_FreeValue(ctx, iter);
            JS_ThrowTypeError(ctx, "Iterator result required");
            return -1;
        }
        JSValue done_val = JS_GetPropertyStr(ctx, step, "done");
        if (JS_IsException(done_val)) {
            JS_FreeValue(ctx, step);
            JS_FreeValue(ctx, next);
            JS_FreeValue(ctx, iter);
            return -1;
        }
        int done = JS_ToBool(ctx, done_val);
        JS_FreeValue(ctx, done_val);
        if (done) {
            JS_FreeValue(ctx, step);
            break;
        }
        JSValue val_prop = JS_GetPropertyStr(ctx, step, "value");
        JS_FreeValue(ctx, step);
        if (JS_IsException(val_prop)) {
            JS_FreeValue(ctx, next);
            JS_FreeValue(ctx, iter);
            return -1;
        }
        double num = 0;
        int rc = JS_ToFloat64(ctx, &num, val_prop);
        JS_FreeValue(ctx, val_prop);
        if (rc < 0) {
            JS_FreeValue(ctx, next);
            script_iterator_close_on_exception(ctx, iter);
            JS_FreeValue(ctx, iter);
            return -1;
        }
        if (count < 16) out_vals[count++] = num;
        else overlong = true;
    }
    JS_FreeValue(ctx, next);
    JS_FreeValue(ctx, iter);
    if (overlong || (count != 6 && count != 16)) {
        JS_ThrowTypeError(ctx, "Matrix requires 6 or 16 values");
        return -1;
    }
    *out_count = count;
    return 1;
}

#if !ASTER_CSS3D_ENABLE

typedef struct { double v[6]; } ScriptMatrix;

static void matrix_finalize(JSRuntime *rt, JSValue val)
{
    ScriptMatrix *m = JS_GetOpaque(val, matrix_class);
    if (!m) m = JS_GetOpaque(val, matrix_ro_class);
    js_free_rt(rt, m);
}

static ScriptMatrix *matrix_state(JSContext *ctx, JSValueConst self)
{
    ScriptMatrix *m = JS_GetOpaque(self, matrix_class);
    if (!m) m = JS_GetOpaque(self, matrix_ro_class);
    if (!m) JS_ThrowTypeError(ctx, "Illegal DOMMatrix receiver");
    return m;
}

static JSValue new_matrix_object(JSContext *ctx, JSClassID id, const double v[6])
{
    JSValue obj = JS_NewObjectClass(ctx, id);
    if (JS_IsException(obj)) return obj;
    ScriptMatrix *m = js_malloc(ctx, sizeof(*m));
    if (!m) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    memcpy(m->v, v, sizeof(m->v));
    JS_SetOpaque(obj, m);
    return obj;
}

static void matrix_product(const double a[6], const double b[6], double out[6])
{
    double r[6] = {
        a[0] * b[0] + a[2] * b[1],
        a[1] * b[0] + a[3] * b[1],
        a[0] * b[2] + a[2] * b[3],
        a[1] * b[2] + a[3] * b[3],
        a[0] * b[4] + a[2] * b[5] + a[4],
        a[1] * b[4] + a[3] * b[5] + a[5]
    };
    memcpy(out, r, sizeof(r));
}

static void matrix_full16(const double v[6], double out[16])
{
    out[0] = v[0]; out[1] = v[1]; out[2] = 0; out[3] = 0;
    out[4] = v[2]; out[5] = v[3]; out[6] = 0; out[7] = 0;
    out[8] = 0;    out[9] = 0;    out[10] = 1; out[11] = 0;
    out[12] = v[4]; out[13] = v[5]; out[14] = 0; out[15] = 1;
}

static int parse_matrix_str(JSContext *ctx, JSValueConst val, double out[6])
{
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, val);
    if (!text) return -1;
    CssAffine m;
    AsterStatus st = css_transform_parse_matrix(script_context(ctx)->owner, (AsterStringView){text, len}, &m);
    JS_FreeCString(ctx, text);
    if (st == ASTER_INVALID) {
        script_dom_error(ctx, "SyntaxError", "Invalid standalone CSS transform");
        return -1;
    }
    if (st != ASTER_OK) {
        script_status(ctx, st);
        return -1;
    }
    out[0] = m.a; out[1] = m.b; out[2] = m.c; out[3] = m.d; out[4] = m.e; out[5] = m.f;
    return 0;
}

static int parse_matrix_initial(JSContext *ctx, JSValueConst v, double out[6])
{
    out[0] = 1; out[1] = 0; out[2] = 0; out[3] = 1; out[4] = 0; out[5] = 0;
    if (JS_IsUndefined(v)) return 0;
    double values[16];
    int count = 0;
    int sr = try_read_matrix_sequence(ctx, v, values, &count);
    if (sr < 0) return -1;
    if (sr > 0) {
        if (count == 16) {
            for (int i = 0; i < 16; ++i) {
                if (i == 0 || i == 1 || i == 4 || i == 5 || i == 12 || i == 13) continue;
                double expected = (i == 10 || i == 15) ? 1.0 : 0.0;
                if (!(values[i] == expected)) {
                    script_dom_error(ctx, "NotSupportedError", "3D matrices are not implemented");
                    return -1;
                }
            }
            out[0] = values[0]; out[1] = values[1];
            out[2] = values[4]; out[3] = values[5];
            out[4] = values[12]; out[5] = values[13];
        } else {
            memcpy(out, values, 6 * sizeof(double));
        }
        return 0;
    }
    return parse_matrix_str(ctx, v, out);
}

static JSValue matrix_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv, int mutable)
{
    JSClassID id = mutable ? matrix_class : matrix_ro_class;
    JSValue obj = aster_qjs_object_from_constructor(ctx, new_target, id);
    if (JS_IsException(obj)) return obj;
    double v[6];
    if (parse_matrix_initial(ctx, argc ? argv[0] : JS_UNDEFINED, v) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    ScriptMatrix *m = js_malloc(ctx, sizeof(*m));
    if (!m) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    memcpy(m->v, v, sizeof(v));
    JS_SetOpaque(obj, m);
    return obj;
}

static JSValue matrix_from_matrix(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    JSValue obj = JS_CallConstructor(ctx, self, 0, NULL);
    if (JS_IsException(obj)) return obj;
    ScriptMatrix *m = matrix_state(ctx, obj);
    if (!m || script_matrix_dictionary(ctx, argc ? argv[0] : JS_UNDEFINED, true, m->v) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue matrix_from_typed_array(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_f64)
{
    const char *ctor_name = is_f64 ? "Float64Array" : "Float32Array";
    const char *err_msg = is_f64 ? "Float64Array required" : "Float32Array required";
    JSValueConst arg = argc ? argv[0] : JS_UNDEFINED;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ta_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, ctor_name);
    JS_FreeValue(ctx, global);
    if (JS_IsException(ta_ctor)) return JS_EXCEPTION;
    int inst = JS_IsInstanceOf(ctx, arg, ta_ctor);
    JS_FreeValue(ctx, ta_ctor);
    if (inst < 0) return JS_EXCEPTION;
    if (!inst) return JS_ThrowTypeError(ctx, "%s", err_msg);
    return JS_CallConstructor(ctx, self, 1, &arg);
}

static JSValue matrix_get_2d(JSContext *ctx, JSValueConst self, int idx)
{
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    if (idx >= 100) return JS_NewFloat64(ctx, idx == 101 ? 1.0 : 0.0);
    return JS_NewFloat64(ctx, m->v[idx]);
}

static JSValue matrix_set_2d(JSContext *ctx, JSValueConst self, JSValueConst val, int idx)
{
    ScriptMatrix *m = JS_GetOpaque(self, matrix_class);
    if (!m) return JS_ThrowTypeError(ctx, "Illegal DOMMatrix receiver");
    double d;
    if (JS_ToFloat64(ctx, &d, val) < 0) return JS_EXCEPTION;
    m->v[idx] = d;
    return JS_UNDEFINED;
}

static JSValue matrix_is_2d(JSContext *ctx, JSValueConst self)
{
    return matrix_state(ctx, self) ? JS_TRUE : JS_EXCEPTION;
}

static JSValue matrix_is_identity(JSContext *ctx, JSValueConst self)
{
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    bool id = (m->v[0] == 1.0 && m->v[1] == 0.0 && m->v[2] == 0.0 &&
               m->v[3] == 1.0 && m->v[4] == 0.0 && m->v[5] == 0.0);
    return JS_NewBool(ctx, id);
}

static int apply_translate(JSContext *ctx, double v[6], int argc, JSValueConst *argv)
{
    double x = 0, y = 0, z = 0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &x, argv[0]) < 0) return -1;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToFloat64(ctx, &y, argv[1]) < 0) return -1;
    if (argc > 2 && !JS_IsUndefined(argv[2]) && JS_ToFloat64(ctx, &z, argv[2]) < 0) return -1;
    if (!(z == 0.0)) {
        script_dom_error(ctx, "NotSupportedError", "3D matrices are not implemented");
        return -1;
    }
    const double rhs[6] = {1, 0, 0, 1, x, y};
    matrix_product(v, rhs, v);
    return 0;
}

static int apply_scale(JSContext *ctx, double v[6], int argc, JSValueConst *argv)
{
    double x = 1, y, z = 1, ox = 0, oy = 0, oz = 0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &x, argv[0]) < 0) return -1;
    y = x;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToFloat64(ctx, &y, argv[1]) < 0) return -1;
    if (argc > 2 && !JS_IsUndefined(argv[2]) && JS_ToFloat64(ctx, &z, argv[2]) < 0) return -1;
    if (argc > 3 && !JS_IsUndefined(argv[3]) && JS_ToFloat64(ctx, &ox, argv[3]) < 0) return -1;
    if (argc > 4 && !JS_IsUndefined(argv[4]) && JS_ToFloat64(ctx, &oy, argv[4]) < 0) return -1;
    if (argc > 5 && !JS_IsUndefined(argv[5]) && JS_ToFloat64(ctx, &oz, argv[5]) < 0) return -1;
    if (!(z == 1.0) || !(oz == 0.0)) {
        script_dom_error(ctx, "NotSupportedError", "3D matrices are not implemented");
        return -1;
    }
    const double rhs[6] = {x, 0, 0, y, ox * (1.0 - x), oy * (1.0 - y)};
    matrix_product(v, rhs, v);
    return 0;
}

static int apply_rotate(JSContext *ctx, double v[6], int argc, JSValueConst *argv)
{
    double angle = 0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &angle, argv[0]) < 0) return -1;
    double rad = angle * 3.14159265358979323846 / 180.0;
    double c = cos(rad), s = sin(rad);
    const double rhs[6] = {c, s, -s, c, 0, 0};
    matrix_product(v, rhs, v);
    return 0;
}

static void apply_invert(double v[6])
{
    double a0 = v[0], a1 = v[1], a2 = v[2], a3 = v[3], a4 = v[4], a5 = v[5];
    double det = a0 * a3 - a1 * a2;
    if (det != 0.0 && !isnan(det)) {
        v[0] = a3 / det;
        v[1] = -a1 / det;
        v[2] = -a2 / det;
        v[3] = a0 / det;
        v[4] = (a2 * a5 - a3 * a4) / det;
        v[5] = (a1 * a4 - a0 * a5) / det;
    } else {
        for (int i = 0; i < 6; ++i) v[i] = NAN;
    }
}

static JSValue matrix_multiply(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    double rhs[6], res[6];
    if (script_matrix_dictionary(ctx, argc ? argv[0] : JS_UNDEFINED, true, rhs) < 0) return JS_EXCEPTION;
    matrix_product(m->v, rhs, res);
    return new_matrix_object(ctx, matrix_class, res);
}

static JSValue matrix_inverse(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    double res[6];
    memcpy(res, m->v, sizeof(res));
    apply_invert(res);
    return new_matrix_object(ctx, matrix_class, res);
}

static JSValue matrix_translate(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    double res[6];
    memcpy(res, m->v, sizeof(res));
    if (apply_translate(ctx, res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix_object(ctx, matrix_class, res);
}

static JSValue matrix_scale(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    double res[6];
    memcpy(res, m->v, sizeof(res));
    if (apply_scale(ctx, res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix_object(ctx, matrix_class, res);
}

static JSValue matrix_rotate(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    double res[6];
    memcpy(res, m->v, sizeof(res));
    if (apply_rotate(ctx, res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix_object(ctx, matrix_class, res);
}

static JSValue matrix_flip(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int flip_y)
{
    (void)argc; (void)argv;
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    const double rhs[6] = {flip_y ? 1.0 : -1.0, 0, 0, flip_y ? -1.0 : 1.0, 0, 0};
    double res[6];
    matrix_product(m->v, rhs, res);
    return new_matrix_object(ctx, matrix_class, res);
}

static JSValue matrix_transform_point(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    if (!matrix_state(ctx, self)) return JS_EXCEPTION;
    JSValue pt = script_new_dom_point_from_init(ctx, argc ? argv[0] : JS_UNDEFINED);
    if (JS_IsException(pt)) return pt;
    JSValue fn = JS_GetPropertyStr(ctx, pt, "matrixTransform");
    JSValue res = JS_IsException(fn) ? JS_EXCEPTION : JS_Call(ctx, fn, pt, 1, &self);
    JS_FreeValue(ctx, fn);
    JS_FreeValue(ctx, pt);
    return res;
}

static JSValue matrix_to_typed_array(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_f64)
{
    (void)argc; (void)argv;
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    double full[16];
    matrix_full16(m->v, full);
    JSValue ab;
    if (is_f64) {
        ab = JS_NewArrayBufferCopy(ctx, (const uint8_t *)full, sizeof(full));
    } else {
        float f32[16];
        for (int i = 0; i < 16; ++i) f32[i] = (float)full[i];
        ab = JS_NewArrayBufferCopy(ctx, (const uint8_t *)f32, sizeof(f32));
    }
    if (JS_IsException(ab)) return ab;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ta_ctor = JS_IsException(global) ? JS_EXCEPTION :
        JS_GetPropertyStr(ctx, global, is_f64 ? "Float64Array" : "Float32Array");
    JS_FreeValue(ctx, global);
    JSValue res = JS_IsException(ta_ctor) ? JS_EXCEPTION : JS_CallConstructor(ctx, ta_ctor, 1, &ab);
    JS_FreeValue(ctx, ta_ctor);
    JS_FreeValue(ctx, ab);
    return res;
}

static JSValue matrix_to_string(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    for (int i = 0; i < 6; ++i) {
        if (!isfinite(m->v[i]))
            return script_dom_error(ctx, "InvalidStateError", "Nonfinite matrix");
    }
    Aster *a = script_context(ctx)->owner;
    HtmlBuffer buf = {0};
    bool ok = html_buffer_append(a, &buf, "matrix(", 7);
    for (int i = 0; i < 6 && ok; ++i) {
        if (i > 0) ok = html_buffer_append(a, &buf, ", ", 2);
        if (!ok) break;
        JSValue num = JS_NewFloat64(ctx, m->v[i]);
        size_t slen = 0;
        const char *s = JS_ToCStringLen(ctx, &slen, num);
        JS_FreeValue(ctx, num);
        if (!s) { html_buffer_free(a, &buf); return JS_EXCEPTION; }
        ok = html_buffer_append(a, &buf, s, slen);
        JS_FreeCString(ctx, s);
    }
    if (ok) ok = html_buffer_append(a, &buf, ")", 1);
    JSValue res = ok ? JS_NewStringLen(ctx, html_string(&buf), buf.length) : JS_ThrowOutOfMemory(ctx);
    html_buffer_free(a, &buf);
    return res;
}

static JSValue matrix_to_json(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptMatrix *m = matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    static const char *const keys6[6] = {"a", "b", "c", "d", "e", "f"};
    static const char *const keys16[16] = {
        "m11", "m12", "m13", "m14",
        "m21", "m22", "m23", "m24",
        "m31", "m32", "m33", "m34",
        "m41", "m42", "m43", "m44"
    };
    double full[16];
    matrix_full16(m->v, full);
    for (int i = 0; i < 6; ++i) {
        if (JS_DefinePropertyValueStr(ctx, o, keys6[i], JS_NewFloat64(ctx, m->v[i]), JS_PROP_C_W_E) < 0)
            goto fail;
    }
    for (int i = 0; i < 16; ++i) {
        if (JS_DefinePropertyValueStr(ctx, o, keys16[i], JS_NewFloat64(ctx, full[i]), JS_PROP_C_W_E) < 0)
            goto fail;
    }
    bool id = (m->v[0] == 1.0 && m->v[1] == 0.0 && m->v[2] == 0.0 &&
               m->v[3] == 1.0 && m->v[4] == 0.0 && m->v[5] == 0.0);
    if (JS_DefinePropertyValueStr(ctx, o, "is2D", JS_TRUE, JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, o, "isIdentity", JS_NewBool(ctx, id), JS_PROP_C_W_E) < 0)
        goto fail;
    return o;
fail:
    JS_FreeValue(ctx, o);
    return JS_EXCEPTION;
}

static ScriptMatrix *mutable_matrix_state(JSContext *ctx, JSValueConst self)
{
    ScriptMatrix *m = JS_GetOpaque(self, matrix_class);
    if (!m) JS_ThrowTypeError(ctx, "Illegal DOMMatrix receiver");
    return m;
}

static JSValue matrix_multiply_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int pre)
{
    ScriptMatrix *m = mutable_matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    double other[6];
    if (script_matrix_dictionary(ctx, argc ? argv[0] : JS_UNDEFINED, true, other) < 0) return JS_EXCEPTION;
    if (pre) matrix_product(other, m->v, m->v);
    else matrix_product(m->v, other, m->v);
    return JS_DupValue(ctx, self);
}

static JSValue matrix_translate_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix *m = mutable_matrix_state(ctx, self);
    if (!m || apply_translate(ctx, m->v, argc, argv) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix_scale_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix *m = mutable_matrix_state(ctx, self);
    if (!m || apply_scale(ctx, m->v, argc, argv) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix_rotate_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix *m = mutable_matrix_state(ctx, self);
    if (!m || apply_rotate(ctx, m->v, argc, argv) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix_invert_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptMatrix *m = mutable_matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    apply_invert(m->v);
    return JS_DupValue(ctx, self);
}

static JSValue matrix_set_matrix_value(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix *m = mutable_matrix_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Transform string required");
    double next[6];
    if (parse_matrix_str(ctx, argv[0], next) < 0) return JS_EXCEPTION;
    memcpy(m->v, next, sizeof(next));
    return JS_DupValue(ctx, self);
}

int script_matrix_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&matrix_ro_class);
    JS_NewClassID(&matrix_class);
    JSClassDef ro_def = {.class_name = "DOMMatrixReadOnly", .finalizer = matrix_finalize};
    JSClassDef m_def = {.class_name = "DOMMatrix", .finalizer = matrix_finalize};
    if (script_ensure_class(s->runtime, matrix_ro_class, &ro_def) < 0 ||
        script_ensure_class(s->runtime, matrix_class, &m_def) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ro_proto = JS_NewObject(ctx);
    JSValue ro_ctor = JS_NewCFunctionMagic(ctx, matrix_ctor, "DOMMatrixReadOnly", 0, JS_CFUNC_constructor_magic, 0);
    JSValue m_proto = JS_IsException(ro_proto) ? JS_EXCEPTION : JS_NewObjectProto(ctx, ro_proto);
    JSValue m_ctor = JS_NewCFunctionMagic(ctx, matrix_ctor, "DOMMatrix", 0, JS_CFUNC_constructor_magic, 1);
    int rc = -1;

    if (JS_IsException(global) || JS_IsException(ro_proto) || JS_IsException(ro_ctor) ||
        JS_IsException(m_proto) || JS_IsException(m_ctor))
        goto done;

    static const JSCFunctionListEntry ro_static[] = {
        SCRIPT_IDL_METHOD("fromMatrix", 0, matrix_from_matrix),
        SCRIPT_IDL_METHOD_MAGIC("fromFloat32Array", 1, matrix_from_typed_array, 0),
        SCRIPT_IDL_METHOD_MAGIC("fromFloat64Array", 1, matrix_from_typed_array, 1)
    };
    static const JSCFunctionListEntry ro_members[] = {
        SCRIPT_IDL_GETTER("is2D", matrix_is_2d),
        SCRIPT_IDL_GETTER("isIdentity", matrix_is_identity),
        SCRIPT_IDL_GETTER_MAGIC("a", matrix_get_2d, 0),
        SCRIPT_IDL_GETTER_MAGIC("b", matrix_get_2d, 1),
        SCRIPT_IDL_GETTER_MAGIC("c", matrix_get_2d, 2),
        SCRIPT_IDL_GETTER_MAGIC("d", matrix_get_2d, 3),
        SCRIPT_IDL_GETTER_MAGIC("e", matrix_get_2d, 4),
        SCRIPT_IDL_GETTER_MAGIC("f", matrix_get_2d, 5),
        SCRIPT_IDL_GETTER_MAGIC("m11", matrix_get_2d, 0),
        SCRIPT_IDL_GETTER_MAGIC("m12", matrix_get_2d, 1),
        SCRIPT_IDL_GETTER_MAGIC("m13", matrix_get_2d, 100),
        SCRIPT_IDL_GETTER_MAGIC("m14", matrix_get_2d, 100),
        SCRIPT_IDL_GETTER_MAGIC("m21", matrix_get_2d, 2),
        SCRIPT_IDL_GETTER_MAGIC("m22", matrix_get_2d, 3),
        SCRIPT_IDL_GETTER_MAGIC("m23", matrix_get_2d, 100),
        SCRIPT_IDL_GETTER_MAGIC("m24", matrix_get_2d, 100),
        SCRIPT_IDL_GETTER_MAGIC("m31", matrix_get_2d, 100),
        SCRIPT_IDL_GETTER_MAGIC("m32", matrix_get_2d, 100),
        SCRIPT_IDL_GETTER_MAGIC("m33", matrix_get_2d, 101),
        SCRIPT_IDL_GETTER_MAGIC("m34", matrix_get_2d, 100),
        SCRIPT_IDL_GETTER_MAGIC("m41", matrix_get_2d, 4),
        SCRIPT_IDL_GETTER_MAGIC("m42", matrix_get_2d, 5),
        SCRIPT_IDL_GETTER_MAGIC("m43", matrix_get_2d, 100),
        SCRIPT_IDL_GETTER_MAGIC("m44", matrix_get_2d, 101),
        SCRIPT_IDL_METHOD("multiply", 0, matrix_multiply),
        SCRIPT_IDL_METHOD("inverse", 0, matrix_inverse),
        SCRIPT_IDL_METHOD("translate", 0, matrix_translate),
        SCRIPT_IDL_METHOD("scale", 0, matrix_scale),
        SCRIPT_IDL_METHOD("rotate", 0, matrix_rotate),
        SCRIPT_IDL_METHOD_MAGIC("flipX", 0, matrix_flip, 0),
        SCRIPT_IDL_METHOD_MAGIC("flipY", 0, matrix_flip, 1),
        SCRIPT_IDL_METHOD("transformPoint", 0, matrix_transform_point),
        SCRIPT_IDL_METHOD_MAGIC("toFloat32Array", 0, matrix_to_typed_array, 0),
        SCRIPT_IDL_METHOD_MAGIC("toFloat64Array", 0, matrix_to_typed_array, 1),
        SCRIPT_IDL_METHOD("toString", 0, matrix_to_string),
        SCRIPT_IDL_METHOD("toJSON", 0, matrix_to_json),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMMatrixReadOnly", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry m_members[] = {
        SCRIPT_IDL_GETSET_MAGIC("a", matrix_get_2d, matrix_set_2d, 0),
        SCRIPT_IDL_GETSET_MAGIC("b", matrix_get_2d, matrix_set_2d, 1),
        SCRIPT_IDL_GETSET_MAGIC("c", matrix_get_2d, matrix_set_2d, 2),
        SCRIPT_IDL_GETSET_MAGIC("d", matrix_get_2d, matrix_set_2d, 3),
        SCRIPT_IDL_GETSET_MAGIC("e", matrix_get_2d, matrix_set_2d, 4),
        SCRIPT_IDL_GETSET_MAGIC("f", matrix_get_2d, matrix_set_2d, 5),
        SCRIPT_IDL_GETSET_MAGIC("m11", matrix_get_2d, matrix_set_2d, 0),
        SCRIPT_IDL_GETSET_MAGIC("m12", matrix_get_2d, matrix_set_2d, 1),
        SCRIPT_IDL_GETSET_MAGIC("m21", matrix_get_2d, matrix_set_2d, 2),
        SCRIPT_IDL_GETSET_MAGIC("m22", matrix_get_2d, matrix_set_2d, 3),
        SCRIPT_IDL_GETSET_MAGIC("m41", matrix_get_2d, matrix_set_2d, 4),
        SCRIPT_IDL_GETSET_MAGIC("m42", matrix_get_2d, matrix_set_2d, 5),
        SCRIPT_IDL_METHOD_MAGIC("multiplySelf", 0, matrix_multiply_self, 0),
        SCRIPT_IDL_METHOD_MAGIC("preMultiplySelf", 0, matrix_multiply_self, 1),
        SCRIPT_IDL_METHOD("translateSelf", 0, matrix_translate_self),
        SCRIPT_IDL_METHOD("scaleSelf", 0, matrix_scale_self),
        SCRIPT_IDL_METHOD("rotateSelf", 0, matrix_rotate_self),
        SCRIPT_IDL_METHOD("invertSelf", 0, matrix_invert_self),
        SCRIPT_IDL_METHOD("setMatrixValue", 1, matrix_set_matrix_value),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMMatrix", JS_PROP_CONFIGURABLE)
    };

    if (JS_SetPropertyFunctionList(ctx, ro_ctor, ro_static, sizeof(ro_static) / sizeof(*ro_static)) < 0 ||
        JS_SetPropertyFunctionList(ctx, ro_proto, ro_members, sizeof(ro_members) / sizeof(*ro_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, m_proto, m_members, sizeof(m_members) / sizeof(*m_members)) < 0 ||
        JS_SetConstructor(ctx, ro_ctor, ro_proto) < 0 ||
        JS_SetConstructor(ctx, m_ctor, m_proto) < 0 ||
        JS_SetPrototype(ctx, m_ctor, ro_ctor) < 0)
        goto done;

    JS_SetClassProto(ctx, matrix_ro_class, JS_DupValue(ctx, ro_proto));
    JS_SetClassProto(ctx, matrix_class, JS_DupValue(ctx, m_proto));

    if (JS_DefinePropertyValueStr(ctx, global, "DOMMatrixReadOnly", JS_DupValue(ctx, ro_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMMatrix", JS_DupValue(ctx, m_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;
    rc = 0;

done:
    JS_FreeValue(ctx, m_ctor);
    JS_FreeValue(ctx, m_proto);
    JS_FreeValue(ctx, ro_ctor);
    JS_FreeValue(ctx, ro_proto);
    JS_FreeValue(ctx, global);
    return rc;
}

#else /* ASTER_CSS3D_ENABLE */

typedef struct {
    double m[16];
    bool is_2d;
} ScriptMatrix3D;

static const double k_id16[16] = {
    1.0, 0.0, 0.0, 0.0,
    0.0, 1.0, 0.0, 0.0,
    0.0, 0.0, 1.0, 0.0,
    0.0, 0.0, 0.0, 1.0
};
static const int k_idx2d[6] = {0, 1, 4, 5, 12, 13};

static void m3d_set_id(ScriptMatrix3D *s)
{
    memcpy(s->m, k_id16, sizeof(k_id16));
    s->is_2d = true;
}

static void m3d_from6(ScriptMatrix3D *s, const double v[6])
{
    memcpy(s->m, k_id16, sizeof(k_id16));
    for (int i = 0; i < 6; ++i) s->m[k_idx2d[i]] = v[i];
    s->is_2d = true;
}

static bool m3d_is_identity(const double m[16])
{
    for (int i = 0; i < 16; ++i) {
        if (m[i] != k_id16[i]) return false;
    }
    return true;
}

static bool same_or_nan(double a, double b)
{
    return a == b || (isnan(a) && isnan(b));
}

static void matrix3d_finalize(JSRuntime *rt, JSValue val)
{
    ScriptMatrix3D *m = JS_GetOpaque(val, matrix_class);
    if (!m) m = JS_GetOpaque(val, matrix_ro_class);
    js_free_rt(rt, m);
}

static ScriptMatrix3D *matrix3d_state(JSContext *ctx, JSValueConst self)
{
    ScriptMatrix3D *m = JS_GetOpaque(self, matrix_class);
    if (!m) m = JS_GetOpaque(self, matrix_ro_class);
    if (!m) JS_ThrowTypeError(ctx, "Illegal DOMMatrix receiver");
    return m;
}

static ScriptMatrix3D *mutable_matrix3d_state(JSContext *ctx, JSValueConst self)
{
    ScriptMatrix3D *m = JS_GetOpaque(self, matrix_class);
    if (!m) JS_ThrowTypeError(ctx, "Illegal DOMMatrix receiver");
    return m;
}

static JSValue new_matrix3d_object(JSContext *ctx, JSClassID id, const ScriptMatrix3D *src)
{
    JSValue obj = JS_NewObjectClass(ctx, id);
    if (JS_IsException(obj)) return obj;
    ScriptMatrix3D *m = js_malloc(ctx, sizeof(*m));
    if (!m) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *m = *src;
    JS_SetOpaque(obj, m);
    return obj;
}

static int read_opt_num(JSContext *ctx, JSValueConst obj, const char *key, bool *has, double *out)
{
    *has = false;
    *out = 0.0;
    JSValue p = JS_GetPropertyStr(ctx, obj, key);
    if (JS_IsException(p)) return -1;
    if (JS_IsUndefined(p)) return 0;
    int rc = JS_ToFloat64(ctx, out, p);
    JS_FreeValue(ctx, p);
    if (rc < 0) return -1;
    *has = true;
    return 0;
}

static int dictionary_3d(JSContext *ctx, JSValueConst val, ScriptMatrix3D *out)
{
    m3d_set_id(out);
    if (JS_IsUndefined(val) || JS_IsNull(val)) return 0;
    if (!is_obj_or_fn(ctx, val)) {
        JS_ThrowTypeError(ctx, "DOMMatrixInit dictionary required");
        return -1;
    }
    /* Web IDL lexicographic order: a..f, is2D, m11..m44 */
    static const char *const k_short[6] = {"a", "b", "c", "d", "e", "f"};
    static const char *const k_m16[16] = {
        "m11", "m12", "m13", "m14",
        "m21", "m22", "m23", "m24",
        "m31", "m32", "m33", "m34",
        "m41", "m42", "m43", "m44"
    };
    bool has_s[6] = {false};
    double sv[6] = {0};
    for (int i = 0; i < 6; ++i) {
        if (read_opt_num(ctx, val, k_short[i], &has_s[i], &sv[i]) < 0) return -1;
    }
    int explicit_is2d = -1;
    {
        JSValue p = JS_GetPropertyStr(ctx, val, "is2D");
        if (JS_IsException(p)) return -1;
        if (!JS_IsUndefined(p)) explicit_is2d = JS_ToBool(ctx, p) > 0 ? 1 : 0;
        JS_FreeValue(ctx, p);
    }
    bool has_m[16] = {false};
    double mv[16] = {0};
    for (int i = 0; i < 16; ++i) {
        if (read_opt_num(ctx, val, k_m16[i], &has_m[i], &mv[i]) < 0) return -1;
    }
    static const double defs2d[6] = {1.0, 0.0, 0.0, 1.0, 0.0, 0.0};
    for (int i = 0; i < 6; ++i) {
        int slot = k_idx2d[i];
        if (has_s[i] && has_m[slot] && !same_or_nan(sv[i], mv[slot])) {
            JS_ThrowTypeError(ctx, "Matrix aliases disagree");
            return -1;
        }
        out->m[slot] = has_s[i] ? sv[i] : (has_m[slot] ? mv[slot] : defs2d[i]);
    }
    static const int rest_slots[10] = {2, 3, 6, 7, 8, 9, 10, 11, 14, 15};
    bool has_3d = false;
    for (int i = 0; i < 10; ++i) {
        int slot = rest_slots[i];
        if (has_m[slot]) {
            out->m[slot] = mv[slot];
            if (mv[slot] != k_id16[slot]) has_3d = true;
        }
    }
    if (explicit_is2d == 1 && has_3d) {
        JS_ThrowTypeError(ctx, "DOMMatrixInit with is2D=true has 3D components");
        return -1;
    }
    out->is_2d = (explicit_is2d < 0) ? !has_3d : (explicit_is2d != 0);
    return 0;
}

static int parse_matrix3d_str(JSContext *ctx, JSValueConst val, ScriptMatrix3D *out)
{
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, val);
    if (!text) return -1;
    CssMatrix4 m4;
    bool is_2d = true;
    AsterStatus st = css_transform_parse_matrix4(script_context(ctx)->owner,
                                                 (AsterStringView){text, len}, &m4, &is_2d);
    JS_FreeCString(ctx, text);
    if (st == ASTER_INVALID) {
        script_dom_error(ctx, "SyntaxError", "Invalid standalone CSS transform");
        return -1;
    }
    if (st != ASTER_OK) {
        script_status(ctx, st);
        return -1;
    }
    memcpy(out->m, m4.m, sizeof(out->m));
    out->is_2d = is_2d;
    return 0;
}

static int parse_matrix3d_initial(JSContext *ctx, JSValueConst v, ScriptMatrix3D *out)
{
    m3d_set_id(out);
    if (JS_IsUndefined(v)) return 0;
    double values[16];
    int count = 0;
    int sr = try_read_matrix_sequence(ctx, v, values, &count);
    if (sr < 0) return -1;
    if (sr > 0) {
        if (count == 6) {
            m3d_from6(out, values);
        } else {
            memcpy(out->m, values, sizeof(out->m));
            out->is_2d = false;
        }
        return 0;
    }
    return parse_matrix3d_str(ctx, v, out);
}

static void m3d_mul(const ScriptMatrix3D *a, const ScriptMatrix3D *b, ScriptMatrix3D *out)
{
    ScriptMatrix3D r;
    if (a->is_2d && b->is_2d) {
        memcpy(r.m, k_id16, sizeof(k_id16));
        r.m[0]  = a->m[0] * b->m[0]  + a->m[4] * b->m[1];
        r.m[1]  = a->m[1] * b->m[0]  + a->m[5] * b->m[1];
        r.m[4]  = a->m[0] * b->m[4]  + a->m[4] * b->m[5];
        r.m[5]  = a->m[1] * b->m[4]  + a->m[5] * b->m[5];
        r.m[12] = a->m[0] * b->m[12] + a->m[4] * b->m[13] + a->m[12];
        r.m[13] = a->m[1] * b->m[12] + a->m[5] * b->m[13] + a->m[13];
        r.is_2d = true;
    } else {
        for (int col = 0; col < 4; ++col) {
            double b0 = b->m[col * 4 + 0];
            double b1 = b->m[col * 4 + 1];
            double b2 = b->m[col * 4 + 2];
            double b3 = b->m[col * 4 + 3];
            for (int row = 0; row < 4; ++row) {
                r.m[col * 4 + row] = a->m[row] * b0 + a->m[4 + row] * b1 +
                                     a->m[8 + row] * b2 + a->m[12 + row] * b3;
            }
        }
        r.is_2d = false;
    }
    *out = r;
}

static void m3d_rot_axis(double x, double y, double z, double angle_deg, double out[16])
{
    double len = hypot(hypot(x, y), z);
    if (!isfinite(len) || !isfinite(angle_deg)) {
        for (int i = 0; i < 16; ++i) out[i] = NAN;
        return;
    }
    memcpy(out, k_id16, sizeof(k_id16));
    if (len == 0.0) return;
    double nx = x / len, ny = y / len, nz = z / len;
    double half = (angle_deg * 3.14159265358979323846 / 180.0) * 0.5;
    double s = sin(half), sc = s * cos(half), sq = s * s;
    out[0]  = 1.0 - 2.0 * (ny * ny + nz * nz) * sq;
    out[1]  = 2.0 * (nx * ny * sq + nz * sc);
    out[2]  = 2.0 * (nx * nz * sq - ny * sc);
    out[4]  = 2.0 * (nx * ny * sq - nz * sc);
    out[5]  = 1.0 - 2.0 * (nx * nx + nz * nz) * sq;
    out[6]  = 2.0 * (ny * nz * sq + nx * sc);
    out[8]  = 2.0 * (nx * nz * sq + ny * sc);
    out[9]  = 2.0 * (ny * nz * sq - nx * sc);
    out[10] = 1.0 - 2.0 * (nx * nx + ny * ny) * sq;
}

static void m3d_invert(ScriptMatrix3D *s)
{
    const double *m = s->m;
    if (s->is_2d) {
        double det = m[0] * m[5] - m[1] * m[4];
        if (!isfinite(det) || det == 0.0) {
            for (int i = 0; i < 16; ++i) s->m[i] = NAN;
            s->is_2d = false;
            return;
        }
        ScriptMatrix3D r;
        memcpy(r.m, k_id16, sizeof(k_id16));
        r.m[0]  =  m[5] / det;
        r.m[1]  = -m[1] / det;
        r.m[4]  = -m[4] / det;
        r.m[5]  =  m[0] / det;
        r.m[12] = (m[4] * m[13] - m[5] * m[12]) / det;
        r.m[13] = (m[1] * m[12] - m[0] * m[13]) / det;
        r.is_2d = true;
        *s = r;
        return;
    }
    double s0 = m[0] * m[5] - m[4] * m[1], s1 = m[0] * m[6] - m[4] * m[2], s2 = m[0] * m[7] - m[4] * m[3];
    double s3 = m[1] * m[6] - m[5] * m[2], s4 = m[1] * m[7] - m[5] * m[3], s5 = m[2] * m[7] - m[6] * m[3];
    double c5 = m[10] * m[15] - m[14] * m[11], c4 = m[9] * m[15] - m[13] * m[11], c3 = m[9] * m[14] - m[13] * m[10];
    double c2 = m[8] * m[15] - m[12] * m[11],  c1 = m[8] * m[14] - m[12] * m[10], c0 = m[8] * m[13] - m[12] * m[9];
    double det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
    if (!isfinite(det) || det == 0.0) {
        for (int i = 0; i < 16; ++i) s->m[i] = NAN;
        s->is_2d = false;
        return;
    }
    double inv = 1.0 / det;
    double r[16];
    r[0]  = ( m[5] * c5 - m[6] * c4 + m[7] * c3) * inv;
    r[1]  = (-m[1] * c5 + m[2] * c4 - m[3] * c3) * inv;
    r[2]  = ( m[13] * s5 - m[14] * s4 + m[15] * s3) * inv;
    r[3]  = (-m[9] * s5 + m[10] * s4 - m[11] * s3) * inv;
    r[4]  = (-m[4] * c5 + m[6] * c2 - m[7] * c1) * inv;
    r[5]  = ( m[0] * c5 - m[2] * c2 + m[3] * c1) * inv;
    r[6]  = (-m[12] * s5 + m[14] * s2 - m[15] * s1) * inv;
    r[7]  = ( m[8] * s5 - m[10] * s2 + m[11] * s1) * inv;
    r[8]  = ( m[4] * c4 - m[5] * c2 + m[7] * c0) * inv;
    r[9]  = (-m[0] * c4 + m[1] * c2 - m[3] * c0) * inv;
    r[10] = ( m[12] * s4 - m[13] * s2 + m[15] * s0) * inv;
    r[11] = (-m[8] * s4 + m[9] * s2 - m[11] * s0) * inv;
    r[12] = (-m[4] * c3 + m[5] * c1 - m[6] * c0) * inv;
    r[13] = ( m[0] * c3 - m[1] * c1 + m[2] * c0) * inv;
    r[14] = (-m[12] * s3 + m[13] * s1 - m[14] * s0) * inv;
    r[15] = ( m[8] * s3 - m[9] * s1 + m[10] * s0) * inv;
    memcpy(s->m, r, sizeof(r));
    s->is_2d = false;
}

static void m3d_translate_raw(ScriptMatrix3D *s, double tx, double ty, double tz)
{
    ScriptMatrix3D t;
    m3d_set_id(&t);
    t.m[12] = tx; t.m[13] = ty; t.m[14] = tz;
    t.is_2d = (tz == 0.0);
    m3d_mul(s, &t, s);
}

static int m3d_apply_translate(JSContext *ctx, ScriptMatrix3D *s, int argc, JSValueConst *argv)
{
    double tx = 0.0, ty = 0.0, tz = 0.0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &tx, argv[0]) < 0) return -1;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToFloat64(ctx, &ty, argv[1]) < 0) return -1;
    if (argc > 2 && !JS_IsUndefined(argv[2]) && JS_ToFloat64(ctx, &tz, argv[2]) < 0) return -1;
    m3d_translate_raw(s, tx, ty, tz);
    return 0;
}

static int m3d_apply_scale(JSContext *ctx, ScriptMatrix3D *s, int argc, JSValueConst *argv)
{
    double sx = 1.0, sy, sz = 1.0, ox = 0.0, oy = 0.0, oz = 0.0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &sx, argv[0]) < 0) return -1;
    sy = sx;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToFloat64(ctx, &sy, argv[1]) < 0) return -1;
    if (argc > 2 && !JS_IsUndefined(argv[2]) && JS_ToFloat64(ctx, &sz, argv[2]) < 0) return -1;
    if (argc > 3 && !JS_IsUndefined(argv[3]) && JS_ToFloat64(ctx, &ox, argv[3]) < 0) return -1;
    if (argc > 4 && !JS_IsUndefined(argv[4]) && JS_ToFloat64(ctx, &oy, argv[4]) < 0) return -1;
    if (argc > 5 && !JS_IsUndefined(argv[5]) && JS_ToFloat64(ctx, &oz, argv[5]) < 0) return -1;
    bool has_o = (ox != 0.0 || oy != 0.0 || oz != 0.0);
    if (has_o) m3d_translate_raw(s, ox, oy, oz);
    ScriptMatrix3D sm;
    m3d_set_id(&sm);
    sm.m[0] = sx; sm.m[5] = sy; sm.m[10] = sz;
    sm.is_2d = (sz == 1.0);
    m3d_mul(s, &sm, s);
    if (has_o) m3d_translate_raw(s, -ox, -oy, -oz);
    return 0;
}

static int m3d_apply_scale_non_uniform(JSContext *ctx, ScriptMatrix3D *s, int argc, JSValueConst *argv)
{
    double sx = 1.0, sy = 1.0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &sx, argv[0]) < 0) return -1;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToFloat64(ctx, &sy, argv[1]) < 0) return -1;
    ScriptMatrix3D sm;
    m3d_set_id(&sm);
    sm.m[0] = sx; sm.m[5] = sy;
    m3d_mul(s, &sm, s);
    return 0;
}

static int m3d_apply_scale3d(JSContext *ctx, ScriptMatrix3D *s, int argc, JSValueConst *argv)
{
    double k = 1.0, ox = 0.0, oy = 0.0, oz = 0.0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &k, argv[0]) < 0) return -1;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToFloat64(ctx, &ox, argv[1]) < 0) return -1;
    if (argc > 2 && !JS_IsUndefined(argv[2]) && JS_ToFloat64(ctx, &oy, argv[2]) < 0) return -1;
    if (argc > 3 && !JS_IsUndefined(argv[3]) && JS_ToFloat64(ctx, &oz, argv[3]) < 0) return -1;
    bool has_o = (ox != 0.0 || oy != 0.0 || oz != 0.0);
    if (has_o) m3d_translate_raw(s, ox, oy, oz);
    ScriptMatrix3D sm;
    m3d_set_id(&sm);
    sm.m[0] = k; sm.m[5] = k; sm.m[10] = k;
    sm.is_2d = (k == 1.0);
    m3d_mul(s, &sm, s);
    if (has_o) m3d_translate_raw(s, -ox, -oy, -oz);
    return 0;
}

static int m3d_apply_rotate(JSContext *ctx, ScriptMatrix3D *s, int argc, JSValueConst *argv)
{
    double rx = 0.0, ry = 0.0, rz = 0.0;
    bool has_y = argc > 1 && !JS_IsUndefined(argv[1]);
    bool has_z = argc > 2 && !JS_IsUndefined(argv[2]);
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &rx, argv[0]) < 0) return -1;
    if (has_y && JS_ToFloat64(ctx, &ry, argv[1]) < 0) return -1;
    if (has_z && JS_ToFloat64(ctx, &rz, argv[2]) < 0) return -1;
    if (!has_y && !has_z) { rz = rx; rx = 0.0; ry = 0.0; }
    if (rx != 0.0 || ry != 0.0) s->is_2d = false;
    if (rz != 0.0) {
        double a = rz * 3.14159265358979323846 / 180.0;
        double c = cos(a), sn = sin(a);
        ScriptMatrix3D rm;
        m3d_set_id(&rm);
        rm.m[0] = c; rm.m[1] = sn; rm.m[4] = -sn; rm.m[5] = c;
        m3d_mul(s, &rm, s);
    }
    if (ry != 0.0) {
        ScriptMatrix3D rm = {.is_2d = false};
        m3d_rot_axis(0.0, 1.0, 0.0, ry, rm.m);
        m3d_mul(s, &rm, s);
    }
    if (rx != 0.0) {
        ScriptMatrix3D rm = {.is_2d = false};
        m3d_rot_axis(1.0, 0.0, 0.0, rx, rm.m);
        m3d_mul(s, &rm, s);
    }
    return 0;
}

static int m3d_apply_rotate_from_vec(JSContext *ctx, ScriptMatrix3D *s, int argc, JSValueConst *argv)
{
    double x = 0.0, y = 0.0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &x, argv[0]) < 0) return -1;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToFloat64(ctx, &y, argv[1]) < 0) return -1;
    if (x != 0.0 || y != 0.0) {
        double a = atan2(y, x);
        double c = cos(a), sn = sin(a);
        ScriptMatrix3D rm;
        m3d_set_id(&rm);
        rm.m[0] = c; rm.m[1] = sn; rm.m[4] = -sn; rm.m[5] = c;
        m3d_mul(s, &rm, s);
    }
    return 0;
}

static int m3d_apply_rotate_axis(JSContext *ctx, ScriptMatrix3D *s, int argc, JSValueConst *argv)
{
    double x = 0.0, y = 0.0, z = 0.0, angle = 0.0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &x, argv[0]) < 0) return -1;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToFloat64(ctx, &y, argv[1]) < 0) return -1;
    if (argc > 2 && !JS_IsUndefined(argv[2]) && JS_ToFloat64(ctx, &z, argv[2]) < 0) return -1;
    if (argc > 3 && !JS_IsUndefined(argv[3]) && JS_ToFloat64(ctx, &angle, argv[3]) < 0) return -1;
    ScriptMatrix3D rm;
    m3d_rot_axis(x, y, z, angle, rm.m);
    rm.is_2d = (x == 0.0 && y == 0.0);
    m3d_mul(s, &rm, s);
    return 0;
}

static int m3d_apply_skew(JSContext *ctx, ScriptMatrix3D *s, int argc, JSValueConst *argv, int is_y)
{
    double deg = 0.0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToFloat64(ctx, &deg, argv[0]) < 0) return -1;
    double t = tan(deg * 3.14159265358979323846 / 180.0);
    ScriptMatrix3D sm;
    m3d_set_id(&sm);
    if (is_y) sm.m[1] = t;
    else sm.m[4] = t;
    m3d_mul(s, &sm, s);
    return 0;
}

static JSValue matrix3d_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv, int mutable)
{
    JSClassID id = mutable ? matrix_class : matrix_ro_class;
    JSValue obj = aster_qjs_object_from_constructor(ctx, new_target, id);
    if (JS_IsException(obj)) return obj;
    ScriptMatrix3D st;
    if (parse_matrix3d_initial(ctx, argc ? argv[0] : JS_UNDEFINED, &st) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    ScriptMatrix3D *m = js_malloc(ctx, sizeof(*m));
    if (!m) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *m = st;
    JS_SetOpaque(obj, m);
    return obj;
}

static JSValue matrix3d_from_matrix(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    JSValue obj = JS_CallConstructor(ctx, self, 0, NULL);
    if (JS_IsException(obj)) return obj;
    ScriptMatrix3D *m = matrix3d_state(ctx, obj);
    if (!m || dictionary_3d(ctx, argc ? argv[0] : JS_UNDEFINED, m) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue matrix3d_from_typed_array(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_f64)
{
    const char *ctor_name = is_f64 ? "Float64Array" : "Float32Array";
    const char *err_msg = is_f64 ? "Float64Array(6 or 16) required" : "Float32Array(6 or 16) required";
    JSValueConst arg = argc ? argv[0] : JS_UNDEFINED;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ta_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, ctor_name);
    JS_FreeValue(ctx, global);
    if (JS_IsException(ta_ctor)) return JS_EXCEPTION;
    int inst = JS_IsInstanceOf(ctx, arg, ta_ctor);
    JS_FreeValue(ctx, ta_ctor);
    if (inst < 0) return JS_EXCEPTION;
    if (!inst) return JS_ThrowTypeError(ctx, "%s", err_msg);
    size_t boff = 0, blen = 0, bpe = 0;
    JSValue ab = JS_GetTypedArrayBuffer(ctx, arg, &boff, &blen, &bpe);
    if (JS_IsException(ab)) return ab;
    JS_FreeValue(ctx, ab);
    size_t elems = bpe ? (blen / bpe) : 0;
    if (elems != 6u && elems != 16u) return JS_ThrowTypeError(ctx, "%s", err_msg);
    return JS_CallConstructor(ctx, self, 1, &arg);
}

static JSValue matrix3d_get_slot(JSContext *ctx, JSValueConst self, int slot)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    return m ? JS_NewFloat64(ctx, m->m[slot]) : JS_EXCEPTION;
}

static JSValue matrix3d_set_2d_alias(JSContext *ctx, JSValueConst self, JSValueConst val, int slot)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    double d;
    if (JS_ToFloat64(ctx, &d, val) < 0) return JS_EXCEPTION;
    m->m[slot] = d;
    return JS_UNDEFINED;
}

static JSValue matrix3d_set_m16(JSContext *ctx, JSValueConst self, JSValueConst val, int slot)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    double d;
    if (JS_ToFloat64(ctx, &d, val) < 0) return JS_EXCEPTION;
    m->m[slot] = d;
    bool is_2d_slot = (slot == 0 || slot == 1 || slot == 4 || slot == 5 || slot == 12 || slot == 13);
    if (!is_2d_slot && d != k_id16[slot]) m->is_2d = false;
    return JS_UNDEFINED;
}

static JSValue matrix3d_is_2d(JSContext *ctx, JSValueConst self)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    return m ? JS_NewBool(ctx, m->is_2d) : JS_EXCEPTION;
}

static JSValue matrix3d_is_identity(JSContext *ctx, JSValueConst self)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    return m ? JS_NewBool(ctx, m3d_is_identity(m->m)) : JS_EXCEPTION;
}

static JSValue matrix3d_multiply(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D rhs, res;
    if (dictionary_3d(ctx, argc ? argv[0] : JS_UNDEFINED, &rhs) < 0) return JS_EXCEPTION;
    m3d_mul(m, &rhs, &res);
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_inverse(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D res = *m;
    m3d_invert(&res);
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_translate(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D res = *m;
    if (m3d_apply_translate(ctx, &res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_scale(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D res = *m;
    if (m3d_apply_scale(ctx, &res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_scale_non_uniform(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D res = *m;
    if (m3d_apply_scale_non_uniform(ctx, &res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_scale3d(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D res = *m;
    if (m3d_apply_scale3d(ctx, &res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_rotate(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D res = *m;
    if (m3d_apply_rotate(ctx, &res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_rotate_from_vec(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D res = *m;
    if (m3d_apply_rotate_from_vec(ctx, &res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_rotate_axis(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D res = *m;
    if (m3d_apply_rotate_axis(ctx, &res, argc, argv) < 0) return JS_EXCEPTION;
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_skew(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_y)
{
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D res = *m;
    if (m3d_apply_skew(ctx, &res, argc, argv, is_y) < 0) return JS_EXCEPTION;
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_flip(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int flip_y)
{
    (void)argc; (void)argv;
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D f, res;
    m3d_set_id(&f);
    if (flip_y) f.m[5] = -1.0;
    else f.m[0] = -1.0;
    m3d_mul(m, &f, &res);
    return new_matrix3d_object(ctx, matrix_class, &res);
}

static JSValue matrix3d_transform_point(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    if (!matrix3d_state(ctx, self)) return JS_EXCEPTION;
    JSValue pt = script_new_dom_point_from_init(ctx, argc ? argv[0] : JS_UNDEFINED);
    if (JS_IsException(pt)) return pt;
    JSValue fn = JS_GetPropertyStr(ctx, pt, "matrixTransform");
    JSValue res = JS_IsException(fn) ? JS_EXCEPTION : JS_Call(ctx, fn, pt, 1, &self);
    JS_FreeValue(ctx, fn);
    JS_FreeValue(ctx, pt);
    return res;
}

static JSValue matrix3d_to_typed_array(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_f64)
{
    (void)argc; (void)argv;
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    JSValue ab;
    if (is_f64) {
        ab = JS_NewArrayBufferCopy(ctx, (const uint8_t *)m->m, sizeof(m->m));
    } else {
        float f32[16];
        for (int i = 0; i < 16; ++i) f32[i] = (float)m->m[i];
        ab = JS_NewArrayBufferCopy(ctx, (const uint8_t *)f32, sizeof(f32));
    }
    if (JS_IsException(ab)) return ab;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ta_ctor = JS_IsException(global) ? JS_EXCEPTION :
        JS_GetPropertyStr(ctx, global, is_f64 ? "Float64Array" : "Float32Array");
    JS_FreeValue(ctx, global);
    JSValue res = JS_IsException(ta_ctor) ? JS_EXCEPTION : JS_CallConstructor(ctx, ta_ctor, 1, &ab);
    JS_FreeValue(ctx, ta_ctor);
    JS_FreeValue(ctx, ab);
    return res;
}

static JSValue matrix3d_to_string(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    for (int i = 0; i < 16; ++i) {
        if (!isfinite(m->m[i]))
            return script_dom_error(ctx, "InvalidStateError", "Nonfinite matrix");
    }
    Aster *a = script_context(ctx)->owner;
    HtmlBuffer buf = {0};
    bool ok;
    int count = m->is_2d ? 6 : 16;
    ok = m->is_2d ? html_buffer_append(a, &buf, "matrix(", 7)
                  : html_buffer_append(a, &buf, "matrix3d(", 9);
    for (int i = 0; i < count && ok; ++i) {
        if (i > 0) ok = html_buffer_append(a, &buf, ", ", 2);
        if (!ok) break;
        double v = m->is_2d ? m->m[k_idx2d[i]] : m->m[i];
        if (v == 0.0) v = 0.0;
        JSValue num = JS_NewFloat64(ctx, v);
        size_t slen = 0;
        const char *s = JS_ToCStringLen(ctx, &slen, num);
        JS_FreeValue(ctx, num);
        if (!s) { html_buffer_free(a, &buf); return JS_EXCEPTION; }
        ok = html_buffer_append(a, &buf, s, slen);
        JS_FreeCString(ctx, s);
    }
    if (ok) ok = html_buffer_append(a, &buf, ")", 1);
    JSValue res = ok ? JS_NewStringLen(ctx, html_string(&buf), buf.length) : JS_ThrowOutOfMemory(ctx);
    html_buffer_free(a, &buf);
    return res;
}

static JSValue matrix3d_to_json(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptMatrix3D *m = matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    static const char *const keys6[6] = {"a", "b", "c", "d", "e", "f"};
    static const char *const keys16[16] = {
        "m11", "m12", "m13", "m14",
        "m21", "m22", "m23", "m24",
        "m31", "m32", "m33", "m34",
        "m41", "m42", "m43", "m44"
    };
    for (int i = 0; i < 6; ++i) {
        if (JS_DefinePropertyValueStr(ctx, o, keys6[i], JS_NewFloat64(ctx, m->m[k_idx2d[i]]), JS_PROP_C_W_E) < 0)
            goto fail;
    }
    for (int i = 0; i < 16; ++i) {
        if (JS_DefinePropertyValueStr(ctx, o, keys16[i], JS_NewFloat64(ctx, m->m[i]), JS_PROP_C_W_E) < 0)
            goto fail;
    }
    if (JS_DefinePropertyValueStr(ctx, o, "is2D", JS_NewBool(ctx, m->is_2d), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, o, "isIdentity", JS_NewBool(ctx, m3d_is_identity(m->m)), JS_PROP_C_W_E) < 0)
        goto fail;
    return o;
fail:
    JS_FreeValue(ctx, o);
    return JS_EXCEPTION;
}

static JSValue matrix3d_multiply_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int pre)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    ScriptMatrix3D other;
    if (dictionary_3d(ctx, argc ? argv[0] : JS_UNDEFINED, &other) < 0) return JS_EXCEPTION;
    if (pre) m3d_mul(&other, m, m);
    else m3d_mul(m, &other, m);
    return JS_DupValue(ctx, self);
}

static JSValue matrix3d_translate_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m || m3d_apply_translate(ctx, m, argc, argv) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix3d_scale_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m || m3d_apply_scale(ctx, m, argc, argv) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix3d_scale3d_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m || m3d_apply_scale3d(ctx, m, argc, argv) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix3d_rotate_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m || m3d_apply_rotate(ctx, m, argc, argv) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix3d_rotate_from_vec_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m || m3d_apply_rotate_from_vec(ctx, m, argc, argv) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix3d_rotate_axis_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m || m3d_apply_rotate_axis(ctx, m, argc, argv) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix3d_skew_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_y)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m || m3d_apply_skew(ctx, m, argc, argv, is_y) < 0) return JS_EXCEPTION;
    return JS_DupValue(ctx, self);
}

static JSValue matrix3d_invert_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    m3d_invert(m);
    return JS_DupValue(ctx, self);
}

static JSValue matrix3d_set_matrix_value(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptMatrix3D *m = mutable_matrix3d_state(ctx, self);
    if (!m) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Transform string required");
    ScriptMatrix3D next;
    if (parse_matrix3d_str(ctx, argv[0], &next) < 0) return JS_EXCEPTION;
    *m = next;
    return JS_DupValue(ctx, self);
}

int script_matrix_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&matrix_ro_class);
    JS_NewClassID(&matrix_class);
    JSClassDef ro_def = {.class_name = "DOMMatrixReadOnly", .finalizer = matrix3d_finalize};
    JSClassDef m_def = {.class_name = "DOMMatrix", .finalizer = matrix3d_finalize};
    if (script_ensure_class(s->runtime, matrix_ro_class, &ro_def) < 0 ||
        script_ensure_class(s->runtime, matrix_class, &m_def) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ro_proto = JS_NewObject(ctx);
    JSValue ro_ctor = JS_NewCFunctionMagic(ctx, matrix3d_ctor, "DOMMatrixReadOnly", 0, JS_CFUNC_constructor_magic, 0);
    JSValue m_proto = JS_IsException(ro_proto) ? JS_EXCEPTION : JS_NewObjectProto(ctx, ro_proto);
    JSValue m_ctor = JS_NewCFunctionMagic(ctx, matrix3d_ctor, "DOMMatrix", 0, JS_CFUNC_constructor_magic, 1);
    int rc = -1;

    if (JS_IsException(global) || JS_IsException(ro_proto) || JS_IsException(ro_ctor) ||
        JS_IsException(m_proto) || JS_IsException(m_ctor))
        goto done;

    static const JSCFunctionListEntry ro_static[] = {
        SCRIPT_IDL_METHOD("fromMatrix", 0, matrix3d_from_matrix),
        SCRIPT_IDL_METHOD_MAGIC("fromFloat32Array", 1, matrix3d_from_typed_array, 0),
        SCRIPT_IDL_METHOD_MAGIC("fromFloat64Array", 1, matrix3d_from_typed_array, 1)
    };
    static const JSCFunctionListEntry ro_members[] = {
        SCRIPT_IDL_GETTER("is2D", matrix3d_is_2d),
        SCRIPT_IDL_GETTER("isIdentity", matrix3d_is_identity),
        SCRIPT_IDL_GETTER_MAGIC("a", matrix3d_get_slot, 0),
        SCRIPT_IDL_GETTER_MAGIC("b", matrix3d_get_slot, 1),
        SCRIPT_IDL_GETTER_MAGIC("c", matrix3d_get_slot, 4),
        SCRIPT_IDL_GETTER_MAGIC("d", matrix3d_get_slot, 5),
        SCRIPT_IDL_GETTER_MAGIC("e", matrix3d_get_slot, 12),
        SCRIPT_IDL_GETTER_MAGIC("f", matrix3d_get_slot, 13),
        SCRIPT_IDL_GETTER_MAGIC("m11", matrix3d_get_slot, 0),
        SCRIPT_IDL_GETTER_MAGIC("m12", matrix3d_get_slot, 1),
        SCRIPT_IDL_GETTER_MAGIC("m13", matrix3d_get_slot, 2),
        SCRIPT_IDL_GETTER_MAGIC("m14", matrix3d_get_slot, 3),
        SCRIPT_IDL_GETTER_MAGIC("m21", matrix3d_get_slot, 4),
        SCRIPT_IDL_GETTER_MAGIC("m22", matrix3d_get_slot, 5),
        SCRIPT_IDL_GETTER_MAGIC("m23", matrix3d_get_slot, 6),
        SCRIPT_IDL_GETTER_MAGIC("m24", matrix3d_get_slot, 7),
        SCRIPT_IDL_GETTER_MAGIC("m31", matrix3d_get_slot, 8),
        SCRIPT_IDL_GETTER_MAGIC("m32", matrix3d_get_slot, 9),
        SCRIPT_IDL_GETTER_MAGIC("m33", matrix3d_get_slot, 10),
        SCRIPT_IDL_GETTER_MAGIC("m34", matrix3d_get_slot, 11),
        SCRIPT_IDL_GETTER_MAGIC("m41", matrix3d_get_slot, 12),
        SCRIPT_IDL_GETTER_MAGIC("m42", matrix3d_get_slot, 13),
        SCRIPT_IDL_GETTER_MAGIC("m43", matrix3d_get_slot, 14),
        SCRIPT_IDL_GETTER_MAGIC("m44", matrix3d_get_slot, 15),
        SCRIPT_IDL_METHOD("multiply", 0, matrix3d_multiply),
        SCRIPT_IDL_METHOD("inverse", 0, matrix3d_inverse),
        SCRIPT_IDL_METHOD("translate", 0, matrix3d_translate),
        SCRIPT_IDL_METHOD("scale", 0, matrix3d_scale),
        SCRIPT_IDL_METHOD("scaleNonUniform", 0, matrix3d_scale_non_uniform),
        SCRIPT_IDL_METHOD("scale3d", 0, matrix3d_scale3d),
        SCRIPT_IDL_METHOD("rotate", 0, matrix3d_rotate),
        SCRIPT_IDL_METHOD("rotateFromVector", 0, matrix3d_rotate_from_vec),
        SCRIPT_IDL_METHOD("rotateAxisAngle", 0, matrix3d_rotate_axis),
        SCRIPT_IDL_METHOD_MAGIC("skewX", 0, matrix3d_skew, 0),
        SCRIPT_IDL_METHOD_MAGIC("skewY", 0, matrix3d_skew, 1),
        SCRIPT_IDL_METHOD_MAGIC("flipX", 0, matrix3d_flip, 0),
        SCRIPT_IDL_METHOD_MAGIC("flipY", 0, matrix3d_flip, 1),
        SCRIPT_IDL_METHOD("transformPoint", 0, matrix3d_transform_point),
        SCRIPT_IDL_METHOD_MAGIC("toFloat32Array", 0, matrix3d_to_typed_array, 0),
        SCRIPT_IDL_METHOD_MAGIC("toFloat64Array", 0, matrix3d_to_typed_array, 1),
        SCRIPT_IDL_METHOD("toString", 0, matrix3d_to_string),
        SCRIPT_IDL_METHOD("toJSON", 0, matrix3d_to_json),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMMatrixReadOnly", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry m_members[] = {
        SCRIPT_IDL_GETSET_MAGIC("a", matrix3d_get_slot, matrix3d_set_2d_alias, 0),
        SCRIPT_IDL_GETSET_MAGIC("b", matrix3d_get_slot, matrix3d_set_2d_alias, 1),
        SCRIPT_IDL_GETSET_MAGIC("c", matrix3d_get_slot, matrix3d_set_2d_alias, 4),
        SCRIPT_IDL_GETSET_MAGIC("d", matrix3d_get_slot, matrix3d_set_2d_alias, 5),
        SCRIPT_IDL_GETSET_MAGIC("e", matrix3d_get_slot, matrix3d_set_2d_alias, 12),
        SCRIPT_IDL_GETSET_MAGIC("f", matrix3d_get_slot, matrix3d_set_2d_alias, 13),
        SCRIPT_IDL_GETSET_MAGIC("m11", matrix3d_get_slot, matrix3d_set_m16, 0),
        SCRIPT_IDL_GETSET_MAGIC("m12", matrix3d_get_slot, matrix3d_set_m16, 1),
        SCRIPT_IDL_GETSET_MAGIC("m13", matrix3d_get_slot, matrix3d_set_m16, 2),
        SCRIPT_IDL_GETSET_MAGIC("m14", matrix3d_get_slot, matrix3d_set_m16, 3),
        SCRIPT_IDL_GETSET_MAGIC("m21", matrix3d_get_slot, matrix3d_set_m16, 4),
        SCRIPT_IDL_GETSET_MAGIC("m22", matrix3d_get_slot, matrix3d_set_m16, 5),
        SCRIPT_IDL_GETSET_MAGIC("m23", matrix3d_get_slot, matrix3d_set_m16, 6),
        SCRIPT_IDL_GETSET_MAGIC("m24", matrix3d_get_slot, matrix3d_set_m16, 7),
        SCRIPT_IDL_GETSET_MAGIC("m31", matrix3d_get_slot, matrix3d_set_m16, 8),
        SCRIPT_IDL_GETSET_MAGIC("m32", matrix3d_get_slot, matrix3d_set_m16, 9),
        SCRIPT_IDL_GETSET_MAGIC("m33", matrix3d_get_slot, matrix3d_set_m16, 10),
        SCRIPT_IDL_GETSET_MAGIC("m34", matrix3d_get_slot, matrix3d_set_m16, 11),
        SCRIPT_IDL_GETSET_MAGIC("m41", matrix3d_get_slot, matrix3d_set_m16, 12),
        SCRIPT_IDL_GETSET_MAGIC("m42", matrix3d_get_slot, matrix3d_set_m16, 13),
        SCRIPT_IDL_GETSET_MAGIC("m43", matrix3d_get_slot, matrix3d_set_m16, 14),
        SCRIPT_IDL_GETSET_MAGIC("m44", matrix3d_get_slot, matrix3d_set_m16, 15),
        SCRIPT_IDL_METHOD_MAGIC("multiplySelf", 0, matrix3d_multiply_self, 0),
        SCRIPT_IDL_METHOD_MAGIC("preMultiplySelf", 0, matrix3d_multiply_self, 1),
        SCRIPT_IDL_METHOD("translateSelf", 0, matrix3d_translate_self),
        SCRIPT_IDL_METHOD("scaleSelf", 0, matrix3d_scale_self),
        SCRIPT_IDL_METHOD("scale3dSelf", 0, matrix3d_scale3d_self),
        SCRIPT_IDL_METHOD("rotateSelf", 0, matrix3d_rotate_self),
        SCRIPT_IDL_METHOD("rotateFromVectorSelf", 0, matrix3d_rotate_from_vec_self),
        SCRIPT_IDL_METHOD("rotateAxisAngleSelf", 0, matrix3d_rotate_axis_self),
        SCRIPT_IDL_METHOD_MAGIC("skewXSelf", 0, matrix3d_skew_self, 0),
        SCRIPT_IDL_METHOD_MAGIC("skewYSelf", 0, matrix3d_skew_self, 1),
        SCRIPT_IDL_METHOD("invertSelf", 0, matrix3d_invert_self),
        SCRIPT_IDL_METHOD("setMatrixValue", 1, matrix3d_set_matrix_value),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMMatrix", JS_PROP_CONFIGURABLE)
    };

    if (JS_SetPropertyFunctionList(ctx, ro_ctor, ro_static, sizeof(ro_static) / sizeof(*ro_static)) < 0 ||
        JS_SetPropertyFunctionList(ctx, ro_proto, ro_members, sizeof(ro_members) / sizeof(*ro_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, m_proto, m_members, sizeof(m_members) / sizeof(*m_members)) < 0 ||
        JS_SetConstructor(ctx, ro_ctor, ro_proto) < 0 ||
        JS_SetConstructor(ctx, m_ctor, m_proto) < 0 ||
        JS_SetPrototype(ctx, m_ctor, ro_ctor) < 0)
        goto done;

    JS_SetClassProto(ctx, matrix_ro_class, JS_DupValue(ctx, ro_proto));
    JS_SetClassProto(ctx, matrix_class, JS_DupValue(ctx, m_proto));

    if (JS_DefinePropertyValueStr(ctx, global, "DOMMatrixReadOnly", JS_DupValue(ctx, ro_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMMatrix", JS_DupValue(ctx, m_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "WebKitCSSMatrix", JS_DupValue(ctx, m_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;
    rc = 0;

done:
    JS_FreeValue(ctx, m_ctor);
    JS_FreeValue(ctx, m_proto);
    JS_FreeValue(ctx, ro_ctor);
    JS_FreeValue(ctx, ro_proto);
    JS_FreeValue(ctx, global);
    return rc;
}

#endif /* ASTER_CSS3D_ENABLE */
