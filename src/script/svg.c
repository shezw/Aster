/* Aster | A S T E R | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../svg/query.h"
#include <math.h>
#include <string.h>

#define SVG_PI 3.14159265358979323846

typedef struct { float v[4]; } ScriptSvgRect;
typedef struct { float v[2]; } ScriptSvgPoint;
typedef struct { double v[6]; } ScriptSvgMatrix;

static JSClassID svg_rect_class, svg_point_class, svg_matrix_class;

static void svg_rect_finalize(JSRuntime *rt, JSValue val)
{ js_free_rt(rt, JS_GetOpaque(val, svg_rect_class)); }
static void svg_point_finalize(JSRuntime *rt, JSValue val)
{ js_free_rt(rt, JS_GetOpaque(val, svg_point_class)); }
static void svg_matrix_finalize(JSRuntime *rt, JSValue val)
{ js_free_rt(rt, JS_GetOpaque(val, svg_matrix_class)); }

unsigned script_svg_prototype(const AsterNode *node)
{
    if (!node || node->type != ASTER_NODE_ELEMENT || node->ns != ASTER_NS_SVG) return 0;
    const char *name = html_string(&node->name);
    if (!strcmp(name, "svg")) return SCRIPT_SVG_ROOT;
    static const char *const geometry[] = {"path", "rect", "circle", "ellipse", "line", "polyline", "polygon"};
    for (size_t i = 0; i < sizeof(geometry) / sizeof(*geometry); ++i)
        if (!strcmp(name, geometry[i])) return SCRIPT_SVG_GEOMETRY;
    static const char *const graphics[] = {"g", "a", "defs", "symbol", "text", "tspan", "textPath", "image", "foreignObject", "use"};
    for (size_t i = 0; i < sizeof(graphics) / sizeof(*graphics); ++i)
        if (!strcmp(name, graphics[i])) return SCRIPT_SVG_GRAPHICS;
    return 5;
}

static int parse_svg_num(JSContext *ctx, JSValueConst val, bool as_float, double *out)
{
    double n = 0;
    if (JS_ToFloat64(ctx, &n, val) < 0) return -1;
    if (as_float) n = (double)(float)n;
    if (!isfinite(n)) {
        JS_ThrowTypeError(ctx, "Finite SVG number required");
        return -1;
    }
    *out = n;
    return 0;
}

static JSValue new_svg_rect(JSContext *ctx, const double vals[4])
{
    JSValue obj = JS_NewObjectClass(ctx, svg_rect_class);
    if (JS_IsException(obj)) return obj;
    ScriptSvgRect *r = js_malloc(ctx, sizeof(*r));
    if (!r) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    for (int i = 0; i < 4; ++i) r->v[i] = (float)vals[i];
    JS_SetOpaque(obj, r);
    return obj;
}

static JSValue new_svg_point(JSContext *ctx, const double vals[2])
{
    JSValue obj = JS_NewObjectClass(ctx, svg_point_class);
    if (JS_IsException(obj)) return obj;
    ScriptSvgPoint *p = js_malloc(ctx, sizeof(*p));
    if (!p) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    p->v[0] = (float)vals[0];
    p->v[1] = (float)vals[1];
    JS_SetOpaque(obj, p);
    return obj;
}

static JSValue new_svg_matrix(JSContext *ctx, const double vals[6])
{
    JSValue obj = JS_NewObjectClass(ctx, svg_matrix_class);
    if (JS_IsException(obj)) return obj;
    ScriptSvgMatrix *m = js_malloc(ctx, sizeof(*m));
    if (!m) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    memcpy(m->v, vals, sizeof(m->v));
    JS_SetOpaque(obj, m);
    return obj;
}

static void mul_svg_mat(const double a[6], const double b[6], double out[6])
{
    out[0] = a[0] * b[0] + a[2] * b[1];
    out[1] = a[1] * b[0] + a[3] * b[1];
    out[2] = a[0] * b[2] + a[2] * b[3];
    out[3] = a[1] * b[2] + a[3] * b[3];
    out[4] = a[0] * b[4] + a[2] * b[5] + a[4];
    out[5] = a[1] * b[4] + a[3] * b[5] + a[5];
}

static JSValue svg_rect_get(JSContext *ctx, JSValueConst self, int idx)
{
    ScriptSvgRect *r = JS_GetOpaque(self, svg_rect_class);
    if (!r) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    return JS_NewFloat64(ctx, r->v[idx]);
}

static JSValue svg_rect_set(JSContext *ctx, JSValueConst self, JSValueConst val, int idx)
{
    ScriptSvgRect *r = JS_GetOpaque(self, svg_rect_class);
    if (!r) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    double n;
    if (parse_svg_num(ctx, val, true, &n) < 0) return JS_EXCEPTION;
    r->v[idx] = (float)n;
    return JS_UNDEFINED;
}

static JSValue svg_point_get(JSContext *ctx, JSValueConst self, int idx)
{
    ScriptSvgPoint *p = JS_GetOpaque(self, svg_point_class);
    if (!p) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    return JS_NewFloat64(ctx, p->v[idx]);
}

static JSValue svg_point_set(JSContext *ctx, JSValueConst self, JSValueConst val, int idx)
{
    ScriptSvgPoint *p = JS_GetOpaque(self, svg_point_class);
    if (!p) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    double n;
    if (parse_svg_num(ctx, val, true, &n) < 0) return JS_EXCEPTION;
    p->v[idx] = (float)n;
    return JS_UNDEFINED;
}

static JSValue svg_point_transform(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptSvgPoint *p = JS_GetOpaque(self, svg_point_class);
    if (!p) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    if (argc < 1) return JS_ThrowTypeError(ctx, "Missing SVG argument");
    ScriptSvgMatrix *m = JS_GetOpaque(argv[0], svg_matrix_class);
    if (!m) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    double out[2] = {
        m->v[0] * p->v[0] + m->v[2] * p->v[1] + m->v[4],
        m->v[1] * p->v[0] + m->v[3] * p->v[1] + m->v[5]
    };
    return new_svg_point(ctx, out);
}

static JSValue svg_matrix_get(JSContext *ctx, JSValueConst self, int idx)
{
    ScriptSvgMatrix *m = JS_GetOpaque(self, svg_matrix_class);
    if (!m) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    return JS_NewFloat64(ctx, m->v[idx]);
}

static JSValue svg_matrix_set(JSContext *ctx, JSValueConst self, JSValueConst val, int idx)
{
    ScriptSvgMatrix *m = JS_GetOpaque(self, svg_matrix_class);
    if (!m) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    double n;
    if (parse_svg_num(ctx, val, false, &n) < 0) return JS_EXCEPTION;
    m->v[idx] = n;
    return JS_UNDEFINED;
}

enum {
    MAT_MULTIPLY, MAT_INVERSE, MAT_TRANSLATE, MAT_SCALE, MAT_SCALE_NON_UNIFORM,
    MAT_ROTATE, MAT_ROTATE_VECTOR, MAT_FLIP_X, MAT_FLIP_Y, MAT_SKEW_X, MAT_SKEW_Y
};

static JSValue svg_matrix_op(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int op)
{
    ScriptSvgMatrix *m = JS_GetOpaque(self, svg_matrix_class);
    if (!m) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    int req = (op == MAT_TRANSLATE || op == MAT_SCALE_NON_UNIFORM || op == MAT_ROTATE_VECTOR) ? 2 :
              (op == MAT_INVERSE || op == MAT_FLIP_X || op == MAT_FLIP_Y) ? 0 : 1;
    if (argc < req) return JS_ThrowTypeError(ctx, "Missing SVG argument");

    double b[6] = {1, 0, 0, 1, 0, 0}, out[6];
    if (op == MAT_MULTIPLY) {
        ScriptSvgMatrix *other = JS_GetOpaque(argv[0], svg_matrix_class);
        if (!other) return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
        mul_svg_mat(m->v, other->v, out);
        return new_svg_matrix(ctx, out);
    }
    if (op == MAT_INVERSE) {
        const double *a = m->v;
        double det = a[0] * a[3] - a[1] * a[2];
        if (det == 0.0 || !isfinite(det))
            return script_dom_error(ctx, "InvalidStateError", "Matrix is not invertible");
        double inv[6] = {
            a[3] / det, -a[1] / det, -a[2] / det, a[0] / det,
            (a[2] * a[5] - a[3] * a[4]) / det, (a[1] * a[4] - a[0] * a[5]) / det
        };
        return new_svg_matrix(ctx, inv);
    }
    if (op == MAT_FLIP_X) {
        b[0] = -1.0;
    } else if (op == MAT_FLIP_Y) {
        b[3] = -1.0;
    } else {
        double x = 0, y = 0;
        if (parse_svg_num(ctx, argv[0], true, &x) < 0) return JS_EXCEPTION;
        if (req == 2 && parse_svg_num(ctx, argv[1], true, &y) < 0) return JS_EXCEPTION;
        switch (op) {
        case MAT_TRANSLATE: b[4] = x; b[5] = y; break;
        case MAT_SCALE: b[0] = x; b[3] = x; break;
        case MAT_SCALE_NON_UNIFORM: b[0] = x; b[3] = y; break;
        case MAT_ROTATE: {
            double rad = x * SVG_PI / 180.0, c = cos(rad), s = sin(rad);
            b[0] = c; b[1] = s; b[2] = -s; b[3] = c;
            break;
        }
        case MAT_ROTATE_VECTOR: {
            if (x == 0.0 || y == 0.0)
                return script_dom_error(ctx, "InvalidAccessError", "Rotation vector component is zero");
            double rad = atan2(y, x), c = cos(rad), s = sin(rad);
            b[0] = c; b[1] = s; b[2] = -s; b[3] = c;
            break;
        }
        case MAT_SKEW_X: b[2] = tan(x * SVG_PI / 180.0); break;
        default: b[1] = tan(x * SVG_PI / 180.0); break;
        }
    }
    mul_svg_mat(m->v, b, out);
    return new_svg_matrix(ctx, out);
}

static int point_dictionary(JSContext *ctx, JSValueConst value, double out[2])
{
    out[0] = out[1] = 0;
    if (JS_IsUndefined(value) || JS_IsNull(value)) return 0;
    if (!JS_IsObject(value) && !JS_IsFunction(ctx, value)) {
        JS_ThrowTypeError(ctx, "DOMPointInit object required");
        return -1;
    }
    /* Web IDL dictionary members are read in lexicographic order. */
    static const char *const names[] = {"w", "x", "y", "z"};
    for (unsigned i = 0; i < 4; ++i) {
        JSValue member = JS_GetPropertyStr(ctx, value, names[i]);
        if (JS_IsException(member)) return -1;
        double number = i == 0 ? 1 : 0;
        int error = JS_IsUndefined(member) ? 0 : JS_ToFloat64(ctx, &number, member);
        JS_FreeValue(ctx, member);
        if (error < 0) return -1;
        if (i == 1 || i == 2) out[i - 1] = number;
    }
    return 0;
}

static JSValue svg_element_query(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int mode)
{
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    unsigned kind = script_svg_prototype(node);
    if (kind < SCRIPT_SVG_GRAPHICS || (mode >= 4 && kind != SCRIPT_SVG_GEOMETRY))
        return JS_ThrowTypeError(ctx, "Illegal SVG receiver");

    unsigned operation = mode ? (unsigned)mode - 1 : 0;
    double values[6] = {0};
    if (mode >= 4) {
        if (point_dictionary(ctx, argc > 0 ? argv[0] : JS_UNDEFINED, values) < 0)
            return JS_EXCEPTION;
        if (!isfinite(values[0]) || !isfinite(values[1]))
            return JS_FALSE;
    }
    AsterDocument *d = node->document;
    AsterStatus status = d->view_svg_query
        ? d->view_svg_query(d->view, node, operation, values)
        : svg_document_query(node, operation, values);
    if (mode >= 4) {
        if (status == ASTER_NOT_FOUND)
            return script_dom_error(ctx, "InvalidStateError", "SVG geometry cannot be resolved");
        return status == ASTER_OK ? JS_NewBool(ctx, values[0] != 0) : script_status(ctx, status);
    }
    if (mode && status == ASTER_NOT_FOUND) return JS_NULL;
    if (status != ASTER_OK && status != ASTER_NOT_FOUND) return script_status(ctx, status);
    return mode ? new_svg_matrix(ctx, values) : new_svg_rect(ctx, values);
}

static JSValue svg_root_create(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int which)
{
    (void)argc; (void)argv;
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (script_svg_prototype(node) != SCRIPT_SVG_ROOT)
        return JS_ThrowTypeError(ctx, "Illegal SVG receiver");
    static const double zero4[4] = {0, 0, 0, 0};
    static const double ident6[6] = {1, 0, 0, 1, 0, 0};
    return which == 0 ? new_svg_rect(ctx, zero4) :
           which == 1 ? new_svg_point(ctx, zero4) :
                        new_svg_matrix(ctx, ident6);
}

static JSValue illegal_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static int copy_own_prop(JSContext *ctx, JSValueConst dst, JSValueConst src, const char *name)
{
    JSAtom atom = JS_NewAtom(ctx, name);
    if (atom == JS_ATOM_NULL) return -1;
    JSPropertyDescriptor desc;
    int has = JS_GetOwnProperty(ctx, &desc, src, atom);
    if (has <= 0) { JS_FreeAtom(ctx, atom); return -1; }
    int flags = ((desc.flags & JS_PROP_CONFIGURABLE) ? (JS_PROP_HAS_CONFIGURABLE | JS_PROP_CONFIGURABLE) : JS_PROP_HAS_CONFIGURABLE) |
                ((desc.flags & JS_PROP_ENUMERABLE) ? (JS_PROP_HAS_ENUMERABLE | JS_PROP_ENUMERABLE) : JS_PROP_HAS_ENUMERABLE);
    int rc;
    if (desc.flags & JS_PROP_GETSET) {
        rc = JS_DefineProperty(ctx, dst, atom, JS_UNDEFINED, desc.getter, desc.setter,
                               flags | JS_PROP_HAS_GET | JS_PROP_HAS_SET);
    } else {
        flags |= (desc.flags & JS_PROP_WRITABLE) ? (JS_PROP_HAS_WRITABLE | JS_PROP_WRITABLE) : JS_PROP_HAS_WRITABLE;
        rc = JS_DefineProperty(ctx, dst, atom, desc.value, JS_UNDEFINED, JS_UNDEFINED,
                               flags | JS_PROP_HAS_VALUE);
    }
    JS_FreeValue(ctx, desc.value);
    JS_FreeValue(ctx, desc.getter);
    JS_FreeValue(ctx, desc.setter);
    JS_FreeAtom(ctx, atom);
    return rc < 0 ? -1 : 0;
}

static int register_svg_type(JSContext *ctx, JSValueConst global, JSClassID cls, const char *name,
                             const JSCFunctionListEntry *entries, int count)
{
    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, illegal_ctor, name, 0, JS_CFUNC_constructor, 0);
    int err = -1;
    if (!JS_IsException(proto) && !JS_IsException(ctor) &&
        JS_SetPropertyFunctionList(ctx, proto, entries, count) >= 0 &&
        JS_SetConstructor(ctx, ctor, proto) >= 0 &&
        JS_DefinePropertyValueStr(ctx, global, name, JS_DupValue(ctx, ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) >= 0) {
        JS_SetClassProto(ctx, cls, JS_DupValue(ctx, proto));
        err = 0;
    }
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
    return err;
}

int script_svg_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&svg_rect_class);
    JS_NewClassID(&svg_point_class);
    JS_NewClassID(&svg_matrix_class);
    static const JSClassDef rect_def = {.class_name = "SVGRect", .finalizer = svg_rect_finalize};
    static const JSClassDef point_def = {.class_name = "SVGPoint", .finalizer = svg_point_finalize};
    static const JSClassDef matrix_def = {.class_name = "SVGMatrix", .finalizer = svg_matrix_finalize};
    if (script_ensure_class(s->runtime, svg_rect_class, &rect_def) < 0 ||
        script_ensure_class(s->runtime, svg_point_class, &point_def) < 0 ||
        script_ensure_class(s->runtime, svg_matrix_class, &matrix_def) < 0)
        return -1;

    static const JSCFunctionListEntry rect_entries[] = {
        SCRIPT_IDL_GETSET_MAGIC("x", svg_rect_get, svg_rect_set, 0),
        SCRIPT_IDL_GETSET_MAGIC("y", svg_rect_get, svg_rect_set, 1),
        SCRIPT_IDL_GETSET_MAGIC("width", svg_rect_get, svg_rect_set, 2),
        SCRIPT_IDL_GETSET_MAGIC("height", svg_rect_get, svg_rect_set, 3),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "SVGRect", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry point_entries[] = {
        SCRIPT_IDL_GETSET_MAGIC("x", svg_point_get, svg_point_set, 0),
        SCRIPT_IDL_GETSET_MAGIC("y", svg_point_get, svg_point_set, 1),
        SCRIPT_IDL_METHOD("matrixTransform", 1, svg_point_transform),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "SVGPoint", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry matrix_entries[] = {
        SCRIPT_IDL_GETSET_MAGIC("a", svg_matrix_get, svg_matrix_set, 0),
        SCRIPT_IDL_GETSET_MAGIC("b", svg_matrix_get, svg_matrix_set, 1),
        SCRIPT_IDL_GETSET_MAGIC("c", svg_matrix_get, svg_matrix_set, 2),
        SCRIPT_IDL_GETSET_MAGIC("d", svg_matrix_get, svg_matrix_set, 3),
        SCRIPT_IDL_GETSET_MAGIC("e", svg_matrix_get, svg_matrix_set, 4),
        SCRIPT_IDL_GETSET_MAGIC("f", svg_matrix_get, svg_matrix_set, 5),
        SCRIPT_IDL_METHOD_MAGIC("multiply", 1, svg_matrix_op, MAT_MULTIPLY),
        SCRIPT_IDL_METHOD_MAGIC("inverse", 0, svg_matrix_op, MAT_INVERSE),
        SCRIPT_IDL_METHOD_MAGIC("translate", 2, svg_matrix_op, MAT_TRANSLATE),
        SCRIPT_IDL_METHOD_MAGIC("scale", 1, svg_matrix_op, MAT_SCALE),
        SCRIPT_IDL_METHOD_MAGIC("scaleNonUniform", 2, svg_matrix_op, MAT_SCALE_NON_UNIFORM),
        SCRIPT_IDL_METHOD_MAGIC("rotate", 1, svg_matrix_op, MAT_ROTATE),
        SCRIPT_IDL_METHOD_MAGIC("rotateFromVector", 2, svg_matrix_op, MAT_ROTATE_VECTOR),
        SCRIPT_IDL_METHOD_MAGIC("flipX", 0, svg_matrix_op, MAT_FLIP_X),
        SCRIPT_IDL_METHOD_MAGIC("flipY", 0, svg_matrix_op, MAT_FLIP_Y),
        SCRIPT_IDL_METHOD_MAGIC("skewX", 1, svg_matrix_op, MAT_SKEW_X),
        SCRIPT_IDL_METHOD_MAGIC("skewY", 1, svg_matrix_op, MAT_SKEW_Y),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "SVGMatrix", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry graphics_entries[] = {
        SCRIPT_IDL_METHOD_MAGIC("getBBox", 0, svg_element_query, 0),
        SCRIPT_IDL_METHOD_MAGIC("getCTM", 0, svg_element_query, 2),
        SCRIPT_IDL_METHOD_MAGIC("getScreenCTM", 0, svg_element_query, 3),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "SVGGraphicsElement", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry geometry_entries[] = {
        SCRIPT_IDL_METHOD_MAGIC("isPointInFill", 0, svg_element_query, 4),
        SCRIPT_IDL_METHOD_MAGIC("isPointInStroke", 0, svg_element_query, 5),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "SVGGeometryElement", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry root_entries[] = {
        SCRIPT_IDL_METHOD_MAGIC("createSVGRect", 0, svg_root_create, 0),
        SCRIPT_IDL_METHOD_MAGIC("createSVGPoint", 0, svg_root_create, 1),
        SCRIPT_IDL_METHOD_MAGIC("createSVGMatrix", 0, svg_root_create, 2),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "SVGSVGElement", JS_PROP_CONFIGURABLE)
    };

    JSValue global = JS_GetGlobalObject(ctx);
    int err = -1;
    if (JS_IsException(global)) goto done;
    if (register_svg_type(ctx, global, svg_rect_class, "SVGRect", rect_entries, sizeof(rect_entries) / sizeof(*rect_entries)) < 0 ||
        register_svg_type(ctx, global, svg_point_class, "SVGPoint", point_entries, sizeof(point_entries) / sizeof(*point_entries)) < 0 ||
        register_svg_type(ctx, global, svg_matrix_class, "SVGMatrix", matrix_entries, sizeof(matrix_entries) / sizeof(*matrix_entries)) < 0)
        goto done;
    if (copy_own_prop(ctx, s->prototypes[5], s->prototypes[4], "focus") < 0 ||
        copy_own_prop(ctx, s->prototypes[5], s->prototypes[4], "blur") < 0 ||
        copy_own_prop(ctx, s->prototypes[5], s->prototypes[4], "tabIndex") < 0)
        goto done;
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_SVG_GRAPHICS], graphics_entries, 4) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_SVG_GEOMETRY], geometry_entries, 3) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_SVG_ROOT], root_entries, 4) < 0)
        goto done;

    err = 0;
done:
    JS_FreeValue(ctx, global);
    return err;
}
