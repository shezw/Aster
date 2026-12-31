/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "../css/document_style.h"
#include <math.h>
#include <string.h>
#include "live_range.h"

typedef struct { double x, y, w, h; } ScriptRect;
typedef struct { JSValue *items; uint32_t count; } ScriptRectList;
typedef struct { double x, y, z, w; } ScriptPoint;
typedef struct { JSValue p[4]; } ScriptQuad;

static JSClassID rect_ro_class, rect_class, rect_list_class, point_ro_class, point_class, quad_class;

static double js_min(double a, double b)
{
    if (isnan(a) || isnan(b)) return NAN;
    if (a == 0.0 && b == 0.0) return signbit(a) ? a : b;
    return a < b ? a : b;
}

static double js_max(double a, double b)
{
    if (isnan(a) || isnan(b)) return NAN;
    if (a == 0.0 && b == 0.0) return signbit(a) ? b : a;
    return a > b ? a : b;
}

static void rect_finalize(JSRuntime *rt, JSValue val)
{
    ScriptRect *r = JS_GetOpaque(val, rect_class);
    if (!r) r = JS_GetOpaque(val, rect_ro_class);
    js_free_rt(rt, r);
}

static ScriptRect *rect_data(JSContext *ctx, JSValueConst self)
{
    ScriptRect *r = JS_GetOpaque(self, rect_class);
    if (!r) r = JS_GetOpaque(self, rect_ro_class);
    if (!r) JS_ThrowTypeError(ctx, "Illegal DOMRect receiver");
    return r;
}

static JSValue new_rect_object(JSContext *ctx, JSClassID id, double x, double y, double w, double h)
{
    JSValue obj = JS_NewObjectClass(ctx, id);
    if (JS_IsException(obj)) return obj;
    ScriptRect *r = js_malloc(ctx, sizeof(*r));
    if (!r) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *r = (ScriptRect){x, y, w, h};
    JS_SetOpaque(obj, r);
    return obj;
}

static JSValue rect_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv, int mutable)
{
    double v[4] = {0, 0, 0, 0};
    for (int i = 0; i < 4 && i < argc; ++i) {
        if (!JS_IsUndefined(argv[i]) && JS_ToFloat64(ctx, &v[i], argv[i]) < 0) return JS_EXCEPTION;
    }
    JSClassID id = mutable ? rect_class : rect_ro_class;
    JSValue obj = aster_qjs_object_from_constructor(ctx, new_target, id);
    if (JS_IsException(obj)) return obj;
    ScriptRect *r = js_malloc(ctx, sizeof(*r));
    if (!r) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *r = (ScriptRect){v[0], v[1], v[2], v[3]};
    JS_SetOpaque(obj, r);
    return obj;
}

static int read_rect_dict(JSContext *ctx, JSValueConst arg, double out[4])
{
    out[0] = out[1] = out[2] = out[3] = 0;
    if (JS_IsUndefined(arg) || JS_IsNull(arg)) return 0;
    if (!JS_IsObject(arg) && !JS_IsFunction(ctx, arg)) { JS_ThrowTypeError(ctx, "DOMRectInit dictionary required"); return -1; }
    /* Web IDL reads dictionary members in lexicographic order: height, width, x, y. */
    static const char *const keys[4] = {"height", "width", "x", "y"};
    static const int map[4] = {3, 2, 0, 1};
    for (int i = 0; i < 4; ++i) {
        JSValue val = JS_GetPropertyStr(ctx, arg, keys[i]);
        if (JS_IsException(val)) return -1;
        if (!JS_IsUndefined(val)) {
            int ok = JS_ToFloat64(ctx, &out[map[i]], val);
            JS_FreeValue(ctx, val);
            if (ok < 0) return -1;
        }
    }
    return 0;
}

static JSValue rect_from_rect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int mutable)
{
    (void)self;
    double v[4];
    if (read_rect_dict(ctx, argc ? argv[0] : JS_UNDEFINED, v) < 0) return JS_EXCEPTION;
    return new_rect_object(ctx, mutable ? rect_class : rect_ro_class, v[0], v[1], v[2], v[3]);
}

static JSValue rect_get(JSContext *ctx, JSValueConst self, int field)
{
    ScriptRect *r = rect_data(ctx, self);
    if (!r) return JS_EXCEPTION;
    switch (field) {
    case 0: return JS_NewFloat64(ctx, r->x);
    case 1: return JS_NewFloat64(ctx, r->y);
    case 2: return JS_NewFloat64(ctx, r->w);
    case 3: return JS_NewFloat64(ctx, r->h);
    case 4: return JS_NewFloat64(ctx, js_min(r->y, r->y + r->h));
    case 5: return JS_NewFloat64(ctx, js_max(r->x, r->x + r->w));
    case 6: return JS_NewFloat64(ctx, js_max(r->y, r->y + r->h));
    default: return JS_NewFloat64(ctx, js_min(r->x, r->x + r->w));
    }
}

static JSValue rect_set(JSContext *ctx, JSValueConst self, JSValueConst value, int field)
{
    ScriptRect *r = JS_GetOpaque(self, rect_class);
    if (!r) return JS_ThrowTypeError(ctx, "Illegal DOMRect receiver");
    double v;
    if (JS_ToFloat64(ctx, &v, value) < 0) return JS_EXCEPTION;
    if (field == 0) r->x = v;
    else if (field == 1) r->y = v;
    else if (field == 2) r->w = v;
    else r->h = v;
    return JS_UNDEFINED;
}

static JSValue rect_to_json(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptRect *r = rect_data(ctx, self);
    if (!r) return JS_EXCEPTION;
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    const char *keys[8] = {"x", "y", "width", "height", "top", "right", "bottom", "left"};
    double vals[8] = {
        r->x, r->y, r->w, r->h,
        js_min(r->y, r->y + r->h), js_max(r->x, r->x + r->w),
        js_max(r->y, r->y + r->h), js_min(r->x, r->x + r->w)
    };
    for (int i = 0; i < 8; ++i) {
        if (JS_DefinePropertyValueStr(ctx, o, keys[i], JS_NewFloat64(ctx, vals[i]), JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, o);
            return JS_EXCEPTION;
        }
    }
    return o;
}

/* DOMRectList */
static void rect_list_finalize(JSRuntime *rt, JSValue val)
{
    ScriptRectList *l = JS_GetOpaque(val, rect_list_class);
    if (!l) return;
    for (uint32_t i = 0; i < l->count; ++i) JS_FreeValueRT(rt, l->items[i]);
    js_free_rt(rt, l->items);
    js_free_rt(rt, l);
}

static void rect_list_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    ScriptRectList *l = JS_GetOpaque(val, rect_list_class);
    if (!l) return;
    for (uint32_t i = 0; i < l->count; ++i) JS_MarkValue(rt, l->items[i], mark);
}

static int rect_list_get_own(JSContext *ctx, JSPropertyDescriptor *desc, JSValueConst obj, JSAtom prop)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx <= 0) return is_idx;
    ScriptRectList *l = JS_GetOpaque(obj, rect_list_class);
    if (!l || idx >= l->count) return 0;
    if (desc) {
        *desc = (JSPropertyDescriptor){
            .flags = JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE,
            .value = JS_DupValue(ctx, l->items[idx]), .getter = JS_UNDEFINED, .setter = JS_UNDEFINED
        };
    }
    return 1;
}

static int rect_list_own_names(JSContext *ctx, JSPropertyEnum **out, uint32_t *plen, JSValueConst obj)
{
    *out = NULL; *plen = 0;
    ScriptRectList *l = JS_GetOpaque(obj, rect_list_class);
    if (!l || !l->count) return 0;
    JSPropertyEnum *tab = js_malloc(ctx, (size_t)l->count * sizeof(*tab));
    if (!tab) return -1;
    for (uint32_t i = 0; i < l->count; ++i) {
        tab[i] = (JSPropertyEnum){.is_enumerable = true, .atom = JS_NewAtomUInt32(ctx, i)};
        if (tab[i].atom == JS_ATOM_NULL) {
            for (uint32_t j = 0; j < i; ++j) JS_FreeAtom(ctx, tab[j].atom);
            js_free(ctx, tab);
            return -1;
        }
    }
    *out = tab;
    *plen = l->count;
    return 0;
}

static int rect_list_define(JSContext *ctx, JSValueConst obj, JSAtom prop, JSValueConst val,
                            JSValueConst getter, JSValueConst setter, int flags)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    if (is_idx) return aster_qjs_readonly_property(ctx, flags, prop);
    return JS_DefineProperty(ctx, obj, prop, val, getter, setter, flags | JS_PROP_NO_EXOTIC);
}

static int rect_list_delete(JSContext *ctx, JSValueConst obj, JSAtom prop)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx <= 0) return is_idx < 0 ? -1 : 1;
    ScriptRectList *l = JS_GetOpaque(obj, rect_list_class);
    return !l || idx >= l->count;
}

static int rect_list_prevent_extensions(JSContext *ctx, JSValueConst obj)
{
    (void)ctx; (void)obj;
    return 0;
}

static JSClassExoticMethods rect_list_exotic = {
    .get_own_property = rect_list_get_own,
    .get_own_property_names = rect_list_own_names,
    .define_own_property = rect_list_define,
    .delete_property = rect_list_delete,
    .prevent_extensions = rect_list_prevent_extensions
};

static JSValue rect_list_length(JSContext *ctx, JSValueConst self)
{
    ScriptRectList *l = JS_GetOpaque2(ctx, self, rect_list_class);
    return l ? JS_NewUint32(ctx, l->count) : JS_EXCEPTION;
}

static JSValue rect_list_item(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptRectList *l = JS_GetOpaque2(ctx, self, rect_list_class);
    if (!l) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Index required");
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0) return JS_EXCEPTION;
    return idx < l->count ? JS_DupValue(ctx, l->items[idx]) : JS_NULL;
}

/* DOMPointReadOnly & DOMPoint */
static void point_finalize(JSRuntime *rt, JSValue val)
{
    ScriptPoint *p = JS_GetOpaque(val, point_class);
    if (!p) p = JS_GetOpaque(val, point_ro_class);
    js_free_rt(rt, p);
}

static ScriptPoint *point_data(JSContext *ctx, JSValueConst self)
{
    ScriptPoint *p = JS_GetOpaque(self, point_class);
    if (!p) p = JS_GetOpaque(self, point_ro_class);
    if (!p) JS_ThrowTypeError(ctx, "Illegal DOMPoint receiver");
    return p;
}

static JSValue new_point_object(JSContext *ctx, JSClassID id, double x, double y, double z, double w)
{
    JSValue obj = JS_NewObjectClass(ctx, id);
    if (JS_IsException(obj)) return obj;
    ScriptPoint *p = js_malloc(ctx, sizeof(*p));
    if (!p) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *p = (ScriptPoint){x, y, z, w};
    JS_SetOpaque(obj, p);
    return obj;
}

static JSValue point_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv, int mutable)
{
    double v[4] = {0, 0, 0, 1};
    for (int i = 0; i < 4 && i < argc; ++i) {
        if (!JS_IsUndefined(argv[i]) && JS_ToFloat64(ctx, &v[i], argv[i]) < 0) return JS_EXCEPTION;
    }
    JSClassID id = mutable ? point_class : point_ro_class;
    JSValue obj = aster_qjs_object_from_constructor(ctx, new_target, id);
    if (JS_IsException(obj)) return obj;
    ScriptPoint *p = js_malloc(ctx, sizeof(*p));
    if (!p) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *p = (ScriptPoint){v[0], v[1], v[2], v[3]};
    JS_SetOpaque(obj, p);
    return obj;
}

static int read_point_dict(JSContext *ctx, JSValueConst arg, double out[4])
{
    out[0] = out[1] = out[2] = 0; out[3] = 1;
    if (JS_IsUndefined(arg) || JS_IsNull(arg)) return 0;
    if (!JS_IsObject(arg) && !JS_IsFunction(ctx, arg)) { JS_ThrowTypeError(ctx, "DOMPointInit dictionary required"); return -1; }
    static const char *const keys[4] = {"w", "x", "y", "z"};
    static const int map[4] = {3, 0, 1, 2};
    for (int i = 0; i < 4; ++i) {
        JSValue val = JS_GetPropertyStr(ctx, arg, keys[i]);
        if (JS_IsException(val)) return -1;
        if (!JS_IsUndefined(val)) {
            int ok = JS_ToFloat64(ctx, &out[map[i]], val);
            JS_FreeValue(ctx, val);
            if (ok < 0) return -1;
        }
    }
    return 0;
}

static JSValue point_from_point(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int mutable)
{
    (void)self;
    double v[4];
    if (read_point_dict(ctx, argc ? argv[0] : JS_UNDEFINED, v) < 0) return JS_EXCEPTION;
    return new_point_object(ctx, mutable ? point_class : point_ro_class, v[0], v[1], v[2], v[3]);
}

static JSValue point_get(JSContext *ctx, JSValueConst self, int field)
{
    ScriptPoint *p = point_data(ctx, self);
    if (!p) return JS_EXCEPTION;
    return JS_NewFloat64(ctx, field == 0 ? p->x : field == 1 ? p->y : field == 2 ? p->z : p->w);
}

static JSValue point_set(JSContext *ctx, JSValueConst self, JSValueConst value, int field)
{
    ScriptPoint *p = JS_GetOpaque(self, point_class);
    if (!p) return JS_ThrowTypeError(ctx, "Illegal DOMPoint receiver");
    double v;
    if (JS_ToFloat64(ctx, &v, value) < 0) return JS_EXCEPTION;
    if (field == 0) p->x = v;
    else if (field == 1) p->y = v;
    else if (field == 2) p->z = v;
    else p->w = v;
    return JS_UNDEFINED;
}

static JSValue point_matrix_transform(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ScriptPoint *p = point_data(ctx, self);
    if (!p) return JS_EXCEPTION;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue dm = JS_GetPropertyStr(ctx, global, "DOMMatrixReadOnly");
    JS_FreeValue(ctx, global);
    if (JS_IsException(dm)) return dm;
    if (!JS_IsObject(dm) && !JS_IsFunction(ctx, dm)) {
        JS_FreeValue(ctx, dm);
        return new_point_object(ctx, point_class, p->x, p->y, p->z, p->w);
    }
    JSValue from_fn = JS_GetPropertyStr(ctx, dm, "fromMatrix");
    JSValue arg = argc ? JS_DupValue(ctx, argv[0]) : JS_NewObject(ctx);
    JSValue m = (JS_IsException(from_fn) || JS_IsException(arg)) ? JS_EXCEPTION : JS_Call(ctx, from_fn, dm, 1, &arg);
    JS_FreeValue(ctx, arg);
    JS_FreeValue(ctx, from_fn);
    JS_FreeValue(ctx, dm);
    if (JS_IsException(m)) return m;
    JSValue is2d_val = JS_GetPropertyStr(ctx, m, "is2D");
    if (JS_IsException(is2d_val)) { JS_FreeValue(ctx, m); return is2d_val; }
    bool is_2d = JS_ToBool(ctx, is2d_val) > 0;
    JS_FreeValue(ctx, is2d_val);
    if (is_2d && p->z == 0.0 && p->w == 1.0) {
        static const char *const k2[6] = {"m11", "m21", "m41", "m12", "m22", "m42"};
        double v2[6];
        for (int i = 0; i < 6; ++i) {
            JSValue kv = JS_GetPropertyStr(ctx, m, k2[i]);
            if (JS_IsException(kv)) { JS_FreeValue(ctx, m); return kv; }
            int ok = JS_ToFloat64(ctx, &v2[i], kv);
            JS_FreeValue(ctx, kv);
            if (ok < 0) { JS_FreeValue(ctx, m); return JS_EXCEPTION; }
        }
        JS_FreeValue(ctx, m);
        return new_point_object(ctx, point_class,
            v2[0]*p->x + v2[1]*p->y + v2[2],
            v2[3]*p->x + v2[4]*p->y + v2[5], 0.0, 1.0);
    }
    static const char *const mkeys[16] = {
        "m11","m21","m31","m41", "m12","m22","m32","m42",
        "m13","m23","m33","m43", "m14","m24","m34","m44"
    };
    double mv[16];
    for (int i = 0; i < 16; ++i) {
        JSValue kv = JS_GetPropertyStr(ctx, m, mkeys[i]);
        if (JS_IsException(kv)) { JS_FreeValue(ctx, m); return kv; }
        int ok = JS_ToFloat64(ctx, &mv[i], kv);
        JS_FreeValue(ctx, kv);
        if (ok < 0) { JS_FreeValue(ctx, m); return JS_EXCEPTION; }
    }
    JS_FreeValue(ctx, m);
    return new_point_object(ctx, point_class,
        mv[0]*p->x + mv[1]*p->y + mv[2]*p->z + mv[3]*p->w,
        mv[4]*p->x + mv[5]*p->y + mv[6]*p->z + mv[7]*p->w,
        mv[8]*p->x + mv[9]*p->y + mv[10]*p->z + mv[11]*p->w,
        mv[12]*p->x + mv[13]*p->y + mv[14]*p->z + mv[15]*p->w);
}

static JSValue point_to_json(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptPoint *p = point_data(ctx, self);
    if (!p) return JS_EXCEPTION;
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    const char *keys[4] = {"x", "y", "z", "w"};
    double vals[4] = {p->x, p->y, p->z, p->w};
    for (int i = 0; i < 4; ++i) {
        if (JS_DefinePropertyValueStr(ctx, o, keys[i], JS_NewFloat64(ctx, vals[i]), JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, o);
            return JS_EXCEPTION;
        }
    }
    return o;
}

typedef struct { JSContext *ctx; JSValue *items; uint32_t count, cap; bool exception; } NativeRectSink;

static AsterStatus append_native_rect(void *opaque, const double rect[4])
{
    NativeRectSink *sink = opaque;
    JSContext *ctx = sink->ctx;
    if (sink->count == UINT32_MAX) return ASTER_LIMIT;
    if (sink->count == sink->cap) {
        uint32_t ncap = sink->cap ? sink->cap * 2 : 4;
        JSValue *nitems = js_realloc(ctx, sink->items, (size_t)ncap * sizeof(*nitems));
        if (!nitems) { sink->exception = true; return ASTER_NOMEM; }
        sink->items = nitems;
        sink->cap = ncap;
    }
    JSValue r = new_rect_object(ctx, rect_class, rect[0], rect[1], rect[2], rect[3]);
    if (JS_IsException(r)) { sink->exception = true; return ASTER_NOMEM; }
    sink->items[sink->count++] = r;
    return ASTER_OK;
}

static JSValue finalize_rect_list(JSContext *ctx, NativeRectSink *sink)
{
    JSValue obj = JS_NewObjectClass(ctx, rect_list_class);
    if (JS_IsException(obj)) goto fail;
    ScriptRectList *l = js_malloc(ctx, sizeof(*l));
    if (!l) { JS_FreeValue(ctx, obj); goto fail; }
    l->items = sink->items;
    l->count = sink->count;
    sink->items = NULL;
    sink->count = 0;
    JS_SetOpaque(obj, l);
    return obj;
fail:
    for (uint32_t i = 0; i < sink->count; ++i) JS_FreeValue(ctx, sink->items[i]);
    js_free(ctx, sink->items);
    sink->items = NULL;
    sink->count = 0;
    return JS_EXCEPTION;
}

typedef struct { bool any, extent, area; double first[4], x, y, right, bottom; } RangeBounds;

static AsterStatus collect_bounds(void *opaque, const double r[4])
{
    RangeBounds *bounds = opaque;
    if (!bounds->any) { memcpy(bounds->first, r, sizeof bounds->first); bounds->any = true; }
    if (!r[2] && !r[3]) return ASTER_OK;
    if (r[2] && r[3]) bounds->area = true;
    if (!bounds->extent) {
        bounds->x = r[0]; bounds->y = r[1]; bounds->right = r[0] + r[2]; bounds->bottom = r[1] + r[3]; bounds->extent = true;
    } else {
        bounds->x = fmin(bounds->x, r[0]); bounds->y = fmin(bounds->y, r[1]);
        bounds->right = fmax(bounds->right, r[0] + r[2]); bounds->bottom = fmax(bounds->bottom, r[1] + r[3]);
    }
    return ASTER_OK;
}

static JSValue elem_get_bounding_client_rect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterScript *script = script_context(ctx);
    uint64_t hp0 = script->hotpath_enabled ? aster_now_ns(script->owner) : 0;
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Element required");
    AsterDocument *document = node->document;
    double rect[4] = {0};
    AsterStatus status = ASTER_OK;
    if (document->view_rect) status = document->view_rect(document->view, node, rect);
    if (hp0) { ++script->hotpath.read_geom_cnt; script->hotpath.read_geom_ns += aster_now_ns(script->owner) - hp0; }
    if (status != ASTER_OK && status != ASTER_NOT_FOUND) return script_status(ctx, status);
    return new_rect_object(ctx, rect_class, rect[0], rect[1], rect[2], rect[3]);
}

static JSValue elem_get_client_rects(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Element required");
    NativeRectSink sink = {.ctx = ctx};
    AsterDocument *document = node->document;
    AsterStatus status = ASTER_OK;
    if (document->view_rects) status = document->view_rects(document->view, node, append_native_rect, &sink);
    if (status != ASTER_OK) {
        for (uint32_t i = 0; i < sink.count; ++i) JS_FreeValue(ctx, sink.items[i]);
        js_free(ctx, sink.items);
        return sink.exception ? JS_EXCEPTION : script_status(ctx, status);
    }
    return finalize_rect_list(ctx, &sink);
}

static JSValue range_get_bounding_client_rect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    DomLiveRange *r = script_live_range(ctx, self);
    if (!r) return JS_EXCEPTION;
    AsterDocument *d = r->start.node->document;
    RangeBounds box = {0};
    AsterStatus st = d->view_range_rects ? d->view_range_rects(d->view, r->start, r->end, collect_bounds, &box) : ASTER_OK;
    if (st != ASTER_OK) return script_status(ctx, st);
    double *v = box.first;
    if (box.area) { v[0] = box.x; v[1] = box.y; v[2] = box.right - box.x; v[3] = box.bottom - box.y; }
    return new_rect_object(ctx, rect_class, v[0], v[1], v[2], v[3]);
}

static JSValue range_get_client_rects(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    DomLiveRange *r = script_live_range(ctx, self);
    if (!r) return JS_EXCEPTION;
    AsterDocument *d = r->start.node->document;
    NativeRectSink sink = {.ctx = ctx};
    AsterStatus st = d->view_range_rects ? d->view_range_rects(d->view, r->start, r->end, append_native_rect, &sink) : ASTER_OK;
    if (st != ASTER_OK) {
        for (uint32_t i = 0; i < sink.count; ++i) JS_FreeValue(ctx, sink.items[i]);
        js_free(ctx, sink.items);
        return sink.exception ? JS_EXCEPTION : script_status(ctx, st);
    }
    return finalize_rect_list(ctx, &sink);
}

static JSValue box_metric_get(JSContext *ctx, JSValueConst self, int metric)
{
    AsterScript *script = script_context(ctx);
    uint64_t hp0 = script->hotpath_enabled ? aster_now_ns(script->owner) : 0;
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT || ((metric < 4 || metric == 8) && node->ns != ASTER_NS_HTML))
        return JS_ThrowTypeError(ctx, "Illegal layout metric receiver");
    double values[8] = {0};
    AsterNode *parent = NULL;
    AsterDocument *document = node->document;
    AsterStatus status = document->view_metrics ? document->view_metrics(document->view, node, values, &parent) : ASTER_OK;
    if (hp0) { ++script->hotpath.read_geom_cnt; script->hotpath.read_geom_ns += aster_now_ns(script->owner) - hp0; }
    if (status != ASTER_OK) return script_status(ctx, status);
    if (metric == 8) return parent ? script_wrap(script, parent) : JS_NULL;
    double value = floor(values[metric] + 0.5);
    return JS_NewInt32(ctx, (int32_t)fmax(INT32_MIN, fmin(INT32_MAX, value)));
}

static JSValue elem_scroll_get(JSContext *ctx, JSValueConst self, int metric)
{
    AsterScript *script = script_context(ctx);
    uint64_t hp0 = script->hotpath_enabled ? aster_now_ns(script->owner) : 0;
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Element required");
    double values[4] = {0};
    AsterDocument *document = node->document;
    AsterStatus status = document->view_scroll_metrics ? document->view_scroll_metrics(document->view, node, values) : ASTER_OK;
    if (hp0) { ++script->hotpath.read_geom_cnt; script->hotpath.read_geom_ns += aster_now_ns(script->owner) - hp0; }
    if (status != ASTER_OK) return script_status(ctx, status);
    return metric < 2 ? JS_NewFloat64(ctx, values[metric]) :
        JS_NewInt32(ctx, (int32_t)fmax(0, fmin(INT32_MAX, floor(values[metric] + 0.5))));
}

static JSValue elem_scroll_set(JSContext *ctx, JSValueConst self, JSValueConst value, int metric)
{
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Element required");
    double requested = 0;
    if (JS_ToFloat64(ctx, &requested, value) < 0) return JS_EXCEPTION;
    AsterDocument *document = node->document;
    double values[4] = {0};
    AsterStatus status = document->view_scroll_metrics ? document->view_scroll_metrics(document->view, node, values) : ASTER_OK;
    if (status != ASTER_OK) return script_status(ctx, status);
    values[metric] = isfinite(requested) ? requested : 0;
    if (document->view_scroll)
        status = document->view_scroll(document->view, node, values[0], values[1], 0, NULL, (DomScrollCompletion){0});
    return script_status(ctx, status);
}

static JSValue window_scroll_get(JSContext *ctx, JSValueConst self, int metric)
{
    (void)self;
    AsterDocument *document = script_context(ctx)->document;
    double values[4] = {0};
    AsterStatus status = document->view_scroll_metrics ? document->view_scroll_metrics(document->view, NULL, values) : ASTER_OK;
    if (status != ASTER_OK) return script_status(ctx, status);
    return JS_NewFloat64(ctx, values[metric]);
}

static JSValue doc_scrolling_element_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_DOCUMENT) return JS_ThrowTypeError(ctx, "Document required");
    AsterDocument *document = node->document;
    AsterNode *element = NULL;
    if (document->view_scrolling_element) {
        AsterStatus status = document->view_scrolling_element(document->view, &element);
        if (status != ASTER_OK) return script_status(ctx, status);
    } else {
        element = node->first;
        while (element && element->type != ASTER_NODE_ELEMENT) element = element->next;
        if (document->mode == ASTER_QUIRKS) {
            element = element && dom_is(element, "html") ? element->first : NULL;
            while (element && !dom_is(element, "body")) element = element->next;
        }
    }
    return element ? script_wrap(script_context(ctx), element) : JS_NULL;
}

JSValue script_new_dom_rect(JSContext *ctx, double x, double y, double w, double h)
{
    return new_rect_object(ctx, rect_class, x, y, w, h);
}

JSValue script_new_dom_rect_ro(JSContext *ctx, double x, double y, double w, double h)
{
    return new_rect_object(ctx, rect_ro_class, x, y, w, h);
}

JSValue script_new_dom_point_from_init(JSContext *ctx, JSValueConst init)
{
    double v[4];
    if (read_point_dict(ctx, init, v) < 0) return JS_EXCEPTION;
    return new_point_object(ctx, point_class, v[0], v[1], v[2], v[3]);
}

/* DOMQuad */
static void quad_finalize(JSRuntime *rt, JSValue val)
{
    ScriptQuad *q = JS_GetOpaque(val, quad_class);
    if (!q) return;
    for (int i = 0; i < 4; ++i) JS_FreeValueRT(rt, q->p[i]);
    js_free_rt(rt, q);
}

static void quad_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    ScriptQuad *q = JS_GetOpaque(val, quad_class);
    if (!q) return;
    for (int i = 0; i < 4; ++i) JS_MarkValue(rt, q->p[i], mark);
}

static ScriptQuad *quad_data(JSContext *ctx, JSValueConst self)
{
    ScriptQuad *q = JS_GetOpaque(self, quad_class);
    if (!q) JS_ThrowTypeError(ctx, "Illegal DOMQuad receiver");
    return q;
}

static JSValue new_quad_from_points(JSContext *ctx, JSValueConst new_target, JSValue pts[4])
{
    JSValue obj = JS_IsUndefined(new_target) ? JS_NewObjectClass(ctx, quad_class) :
        aster_qjs_object_from_constructor(ctx, new_target, quad_class);
    if (JS_IsException(obj)) {
        for (int i = 0; i < 4; ++i) JS_FreeValue(ctx, pts[i]);
        return obj;
    }
    ScriptQuad *q = js_malloc(ctx, sizeof(*q));
    if (!q) {
        for (int i = 0; i < 4; ++i) JS_FreeValue(ctx, pts[i]);
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    for (int i = 0; i < 4; ++i) q->p[i] = pts[i];
    JS_SetOpaque(obj, q);
    return obj;
}

static JSValue quad_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    JSValue pts[4] = {JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED};
    for (int i = 0; i < 4; ++i) {
        pts[i] = script_new_dom_point_from_init(ctx, i < argc ? argv[i] : JS_UNDEFINED);
        if (JS_IsException(pts[i])) {
            for (int j = 0; j < i; ++j) JS_FreeValue(ctx, pts[j]);
            return JS_EXCEPTION;
        }
    }
    return new_quad_from_points(ctx, new_target, pts);
}

static JSValue quad_from_rect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    double r[4];
    if (read_rect_dict(ctx, argc ? argv[0] : JS_UNDEFINED, r) < 0) return JS_EXCEPTION;
    double coords[4][2] = {
        {r[0], r[1]}, {r[0] + r[2], r[1]}, {r[0] + r[2], r[1] + r[3]}, {r[0], r[1] + r[3]}
    };
    JSValue pts[4];
    for (int i = 0; i < 4; ++i) {
        pts[i] = new_point_object(ctx, point_class, coords[i][0], coords[i][1], 0, 1);
        if (JS_IsException(pts[i])) {
            for (int j = 0; j < i; ++j) JS_FreeValue(ctx, pts[j]);
            return JS_EXCEPTION;
        }
    }
    return new_quad_from_points(ctx, JS_UNDEFINED, pts);
}

static JSValue quad_from_quad(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    JSValueConst other = argc ? argv[0] : JS_UNDEFINED;
    JSValue raw[4] = {JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED};
    if (!JS_IsUndefined(other) && !JS_IsNull(other)) {
        if (!JS_IsObject(other) && !JS_IsFunction(ctx, other))
            return JS_ThrowTypeError(ctx, "DOMQuadInit dictionary required");
        static const char *const pnames[4] = {"p1", "p2", "p3", "p4"};
        for (int i = 0; i < 4; ++i) {
            raw[i] = JS_GetPropertyStr(ctx, other, pnames[i]);
            if (JS_IsException(raw[i])) {
                for (int j = 0; j < i; ++j) JS_FreeValue(ctx, raw[j]);
                return JS_EXCEPTION;
            }
        }
    }
    JSValue pts[4];
    for (int i = 0; i < 4; ++i) {
        pts[i] = script_new_dom_point_from_init(ctx, raw[i]);
        JS_FreeValue(ctx, raw[i]);
        if (JS_IsException(pts[i])) {
            for (int j = i + 1; j < 4; ++j) JS_FreeValue(ctx, raw[j]);
            for (int j = 0; j < i; ++j) JS_FreeValue(ctx, pts[j]);
            return JS_EXCEPTION;
        }
    }
    return new_quad_from_points(ctx, JS_UNDEFINED, pts);
}

static JSValue quad_get_p(JSContext *ctx, JSValueConst self, int idx)
{
    ScriptQuad *q = quad_data(ctx, self);
    return q ? JS_DupValue(ctx, q->p[idx]) : JS_EXCEPTION;
}

static JSValue quad_get_bounds(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptQuad *q = quad_data(ctx, self);
    if (!q) return JS_EXCEPTION;
    double left = 0, top = 0, right = 0, bottom = 0;
    for (int i = 0; i < 4; ++i) {
        ScriptPoint *pt = point_data(ctx, q->p[i]);
        if (!pt) return JS_EXCEPTION;
        if (i == 0) {
            left = right = pt->x;
            top = bottom = pt->y;
        } else {
            left = js_min(left, pt->x);
            right = js_max(right, pt->x);
            top = js_min(top, pt->y);
            bottom = js_max(bottom, pt->y);
        }
    }
    return new_rect_object(ctx, rect_class, left, top, right - left, bottom - top);
}

static JSValue quad_to_json(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptQuad *q = quad_data(ctx, self);
    if (!q) return JS_EXCEPTION;
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    static const char *const keys[4] = {"p1", "p2", "p3", "p4"};
    for (int i = 0; i < 4; ++i) {
        JSValue pj = point_to_json(ctx, q->p[i], 0, NULL);
        if (JS_IsException(pj) || JS_DefinePropertyValueStr(ctx, o, keys[i], pj, JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, o);
            return JS_EXCEPTION;
        }
    }
    return o;
}

static int read_bool_prop(JSContext *ctx, JSValueConst obj, const char *name)
{
    JSValue v = JS_GetPropertyStr(ctx, obj, name);
    if (JS_IsException(v)) return -1;
    int b = JS_ToBool(ctx, v);
    JS_FreeValue(ctx, v);
    return b;
}

static JSValue elem_check_visibility(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    uint32_t flags = 0;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && !JS_IsNull(argv[0])) {
        JSValueConst o = argv[0];
        if (!JS_IsObject(o) && !JS_IsFunction(ctx, o))
            return JS_ThrowTypeError(ctx, "CheckVisibilityOptions dictionary required");
        int b1 = read_bool_prop(ctx, o, "checkOpacity");
        if (b1 < 0) return JS_EXCEPTION;
        if (!b1) { b1 = read_bool_prop(ctx, o, "opacityProperty"); if (b1 < 0) return JS_EXCEPTION; }
        if (b1) flags |= 1u;

        int b2 = read_bool_prop(ctx, o, "checkVisibilityCSS");
        if (b2 < 0) return JS_EXCEPTION;
        if (!b2) { b2 = read_bool_prop(ctx, o, "visibilityProperty"); if (b2 < 0) return JS_EXCEPTION; }
        if (b2) flags |= 2u;

        int b3 = read_bool_prop(ctx, o, "contentVisibilityAuto");
        if (b3 < 0) return JS_EXCEPTION;
        if (b3) flags |= 4u;
    }
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Element required");
    AsterDocument *doc = node->document;
    if (dom_tree_root(node, true) != doc->root) return JS_FALSE;
    CssDocumentStyle *styles = NULL;
    AsterStatus status = css_document_style_acquire(doc, &styles);
    if (status != ASTER_OK) return script_status(ctx, status);
    const CssComputed *style = NULL;
    status = css_document_style_get(styles, node, &style);
    if (status == ASTER_NOT_FOUND) return JS_FALSE;
    if (status != ASTER_OK) return script_status(ctx, status);
    if (css_computed_keyword(style, CSS_DISPLAY, "none") || css_computed_keyword(style, CSS_DISPLAY, "contents"))
        return JS_FALSE;
    if ((flags & 2u) && !css_computed_keyword(style, CSS_VISIBILITY, "visible"))
        return JS_FALSE;
    for (AsterNode *p = node; p && p->type == ASTER_NODE_ELEMENT; p = dom_flat_parent(p)) {
        const CssComputed *ps = NULL;
        status = css_document_style_get(styles, p, &ps);
        if (status == ASTER_NOT_FOUND) return JS_FALSE;
        if (status != ASTER_OK) return script_status(ctx, status);
        if (css_computed_keyword(ps, CSS_DISPLAY, "none")) return JS_FALSE;
        if (p != node) {
            if (css_computed_keyword(ps, CSS_CONTENT_VISIBILITY, "hidden")) return JS_FALSE;
            if ((flags & 4u) && css_computed_keyword(ps, CSS_CONTENT_VISIBILITY, "auto") &&
                css_document_window_state(p) == 0) return JS_FALSE;
        }
        if ((flags & 1u) && ps->values[CSS_OPACITY].data.number == 0) return JS_FALSE;
    }
    return JS_TRUE;
}

static int parse_scroll_enum(JSContext *ctx, JSValueConst obj, const char *prop,
                             const char *const *allowed, int count, int fallback, const char *err_msg)
{
    JSValue v = JS_GetPropertyStr(ctx, obj, prop);
    if (JS_IsException(v)) return -1;
    if (JS_IsUndefined(v)) return fallback;
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, v);
    JS_FreeValue(ctx, v);
    if (!text) return -1;
    int found = -1;
    for (int i = 0; i < count; ++i) {
        if (strlen(allowed[i]) == len && !memcmp(allowed[i], text, len)) { found = i; break; }
    }
    JS_FreeCString(ctx, text);
    if (found < 0) JS_ThrowTypeError(ctx, "%s", err_msg);
    return found;
}

static JSValue reject_scroll_promise(JSContext *ctx, JSValue promise, JSValue funcs[2])
{
    JSValue err = JS_GetException(ctx);
    JSValue res = JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err);
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, err);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

static JSValue elem_scroll_into_view(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    JSValue funcs[2];
    JSValue promise = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(promise)) return promise;

    AsterNode *node = script_node(ctx, self);
    if (!node) return reject_scroll_promise(ctx, promise, funcs);
    if (node->type != ASTER_NODE_ELEMENT) {
        JS_ThrowTypeError(ctx, "Element required");
        return reject_scroll_promise(ctx, promise, funcs);
    }

    static const char *const behaviors[3] = {"auto", "instant", "smooth"};
    static const char *const alignments[4] = {"start", "center", "end", "nearest"};
    static const char *const containers[2] = {"all", "nearest"};
    int block = 0, inl = 3, nearest = 0, behavior = 0;
    JSValueConst arg = argc ? argv[0] : JS_UNDEFINED;
    if (!JS_IsUndefined(arg) && !JS_IsNull(arg)) {
        if (JS_IsObject(arg) || JS_IsFunction(ctx, arg)) {
            behavior = parse_scroll_enum(ctx, arg, "behavior", behaviors, 3, 0, "Invalid scroll option");
            if (behavior < 0) return reject_scroll_promise(ctx, promise, funcs);
            block = parse_scroll_enum(ctx, arg, "block", alignments, 4, 0, "Invalid scroll option");
            if (block < 0) return reject_scroll_promise(ctx, promise, funcs);
            nearest = parse_scroll_enum(ctx, arg, "container", containers, 2, 0, "Invalid scroll option");
            if (nearest < 0) return reject_scroll_promise(ctx, promise, funcs);
            inl = parse_scroll_enum(ctx, arg, "inline", alignments, 4, 3, "Invalid scroll option");
            if (inl < 0) return reject_scroll_promise(ctx, promise, funcs);
        } else if (!JS_ToBool(ctx, arg)) {
            block = 2;
        }
    }

    DomScrollIntoOptions opts = {(DomScrollAlignment)block, (DomScrollAlignment)inl, nearest != 0};
    JSValue res = script_scroll(script_context(ctx), node->document, node, 0, 0, (unsigned)behavior, &opts, funcs[0]);
    if (JS_IsException(res)) return reject_scroll_promise(ctx, promise, funcs);
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

static int parse_scroll_to_args(JSContext *ctx, int argc, JSValueConst *argv,
                                double *out_x, double *out_y, unsigned *out_mask, unsigned *out_behavior)
{
    if (argc >= 2) {
        if (JS_ToFloat64(ctx, out_x, argv[0]) < 0 || JS_ToFloat64(ctx, out_y, argv[1]) < 0) return -1;
        *out_mask = 3u;
        *out_behavior = 0u;
        return 0;
    }
    *out_x = 0; *out_y = 0; *out_mask = 0; *out_behavior = 0;
    if (argc == 0 || JS_IsUndefined(argv[0]) || JS_IsNull(argv[0])) return 0;
    JSValueConst opts = argv[0];
    if (!JS_IsObject(opts) && !JS_IsFunction(ctx, opts)) {
        JS_ThrowTypeError(ctx, "ScrollToOptions required");
        return -1;
    }
    static const char *const behaviors[3] = {"auto", "instant", "smooth"};
    int beh = parse_scroll_enum(ctx, opts, "behavior", behaviors, 3, 0, "Invalid scroll behavior");
    if (beh < 0) return -1;
    *out_behavior = (unsigned)beh;

    JSValue left_v = JS_GetPropertyStr(ctx, opts, "left");
    if (JS_IsException(left_v)) return -1;
    if (!JS_IsUndefined(left_v)) {
        int rc = JS_ToFloat64(ctx, out_x, left_v);
        JS_FreeValue(ctx, left_v);
        if (rc < 0) return -1;
        *out_mask |= 1u;
    }
    JSValue top_v = JS_GetPropertyStr(ctx, opts, "top");
    if (JS_IsException(top_v)) return -1;
    if (!JS_IsUndefined(top_v)) {
        int rc = JS_ToFloat64(ctx, out_y, top_v);
        JS_FreeValue(ctx, top_v);
        if (rc < 0) return -1;
        *out_mask |= 2u;
    }
    return 0;
}

/* magic: bit 0 = is_by, bit 1 = is_window */
static JSValue scroll_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int magic)
{
    JSValue funcs[2];
    JSValue promise = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(promise)) return promise;

    bool is_by = (magic & 1) != 0;
    bool is_win = (magic & 2) != 0;
    AsterScript *s = script_context(ctx);
    AsterDocument *doc = s->document;
    AsterNode *node = NULL;

    if (is_win) {
        if (!JS_IsUndefined(self) && !JS_IsNull(self)) {
            JSValue global = JS_GetGlobalObject(ctx);
            bool eq = JS_StrictEq(ctx, self, global);
            JS_FreeValue(ctx, global);
            if (!eq) {
                JS_ThrowTypeError(ctx, "Window required");
                return reject_scroll_promise(ctx, promise, funcs);
            }
        }
    } else {
        node = script_node(ctx, self);
        if (!node) return reject_scroll_promise(ctx, promise, funcs);
        if (node->type != ASTER_NODE_ELEMENT) {
            JS_ThrowTypeError(ctx, "Element required");
            return reject_scroll_promise(ctx, promise, funcs);
        }
        doc = node->document;
    }

    double x = 0, y = 0;
    unsigned mask = 0, behavior = 0;
    if (parse_scroll_to_args(ctx, argc, argv, &x, &y, &mask, &behavior) < 0)
        return reject_scroll_promise(ctx, promise, funcs);

    if (node) doc = node->document;
    if (!isfinite(x)) x = 0;
    if (!isfinite(y)) y = 0;
    double current[4] = {0};
    AsterStatus st = doc->view_scroll_metrics ? doc->view_scroll_metrics(doc->view, node, current) : ASTER_OK;
    if (st != ASTER_OK) {
        script_status(ctx, st);
        return reject_scroll_promise(ctx, promise, funcs);
    }
    x = is_by ? current[0] + x : ((mask & 1u) ? x : current[0]);
    y = is_by ? current[1] + y : ((mask & 2u) ? y : current[1]);

    JSValue res = script_scroll(s, doc, node, x, y, behavior, NULL, funcs[0]);
    if (JS_IsException(res)) return reject_scroll_promise(ctx, promise, funcs);
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

static JSValue illegal_constructor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

int script_geometry_init(AsterScript *script)
{
    JSContext *ctx = script->context;
    JS_NewClassID(&rect_ro_class);
    JS_NewClassID(&rect_class);
    JS_NewClassID(&rect_list_class);
    JS_NewClassID(&point_ro_class);
    JS_NewClassID(&point_class);
    JS_NewClassID(&quad_class);

    JSClassDef rect_ro_def = {.class_name = "DOMRectReadOnly", .finalizer = rect_finalize};
    JSClassDef rect_def = {.class_name = "DOMRect", .finalizer = rect_finalize};
    JSClassDef list_def = {.class_name = "DOMRectList", .finalizer = rect_list_finalize, .gc_mark = rect_list_mark, .exotic = &rect_list_exotic};
    JSClassDef pt_ro_def = {.class_name = "DOMPointReadOnly", .finalizer = point_finalize};
    JSClassDef pt_def = {.class_name = "DOMPoint", .finalizer = point_finalize};
    JSClassDef quad_def = {.class_name = "DOMQuad", .finalizer = quad_finalize, .gc_mark = quad_mark};
    if (script_ensure_class(script->runtime, rect_ro_class, &rect_ro_def) < 0 ||
        script_ensure_class(script->runtime, rect_class, &rect_def) < 0 ||
        script_ensure_class(script->runtime, rect_list_class, &list_def) < 0 ||
        script_ensure_class(script->runtime, point_ro_class, &pt_ro_def) < 0 ||
        script_ensure_class(script->runtime, point_class, &pt_def) < 0 ||
        script_ensure_class(script->runtime, quad_class, &quad_def) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ro_proto = JS_NewObject(ctx);
    JSValue ro_ctor = JS_NewCFunctionMagic(ctx, rect_ctor, "DOMRectReadOnly", 0, JS_CFUNC_constructor_magic, 0);
    JSValue r_proto = JS_IsException(ro_proto) ? JS_EXCEPTION : JS_NewObjectProto(ctx, ro_proto);
    JSValue r_ctor = JS_NewCFunctionMagic(ctx, rect_ctor, "DOMRect", 0, JS_CFUNC_constructor_magic, 1);
    JSValue rl_proto = JS_NewObject(ctx);
    JSValue rl_ctor = JS_NewCFunction2(ctx, illegal_constructor, "DOMRectList", 0, JS_CFUNC_constructor, 0);
    JSValue pro_proto = JS_NewObject(ctx);
    JSValue pro_ctor = JS_NewCFunctionMagic(ctx, point_ctor, "DOMPointReadOnly", 0, JS_CFUNC_constructor_magic, 0);
    JSValue p_proto = JS_IsException(pro_proto) ? JS_EXCEPTION : JS_NewObjectProto(ctx, pro_proto);
    JSValue p_ctor = JS_NewCFunctionMagic(ctx, point_ctor, "DOMPoint", 0, JS_CFUNC_constructor_magic, 1);
    JSValue q_proto = JS_NewObject(ctx);
    JSValue q_ctor = JS_NewCFunction2(ctx, quad_ctor, "DOMQuad", 0, JS_CFUNC_constructor, 0);
    JSValue range_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Range");
    JSValue range_proto = JS_IsException(range_ctor) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, range_ctor, "prototype");
    int error = -1;

    if (JS_IsException(global) || JS_IsException(ro_proto) || JS_IsException(ro_ctor) ||
        JS_IsException(r_proto) || JS_IsException(r_ctor) || JS_IsException(rl_proto) || JS_IsException(rl_ctor) ||
        JS_IsException(pro_proto) || JS_IsException(pro_ctor) || JS_IsException(p_proto) || JS_IsException(p_ctor) ||
        JS_IsException(q_proto) || JS_IsException(q_ctor) ||
        JS_IsException(range_proto))
        goto done;

    static const JSCFunctionListEntry rect_ro_members[] = {
        {"x", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0, .u.getset = {.get.getter_magic = rect_get}},
        {"y", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1, .u.getset = {.get.getter_magic = rect_get}},
        {"width", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 2, .u.getset = {.get.getter_magic = rect_get}},
        {"height", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 3, .u.getset = {.get.getter_magic = rect_get}},
        {"top", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 4, .u.getset = {.get.getter_magic = rect_get}},
        {"right", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 5, .u.getset = {.get.getter_magic = rect_get}},
        {"bottom", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 6, .u.getset = {.get.getter_magic = rect_get}},
        {"left", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 7, .u.getset = {.get.getter_magic = rect_get}},
        {"toJSON", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = rect_to_json}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMRectReadOnly", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry rect_members[] = {
        {"x", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0, .u.getset = {.get.getter_magic = rect_get, .set.setter_magic = rect_set}},
        {"y", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1, .u.getset = {.get.getter_magic = rect_get, .set.setter_magic = rect_set}},
        {"width", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 2, .u.getset = {.get.getter_magic = rect_get, .set.setter_magic = rect_set}},
        {"height", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 3, .u.getset = {.get.getter_magic = rect_get, .set.setter_magic = rect_set}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMRect", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry rect_ro_static[] = {
        {"fromRect", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = rect_from_rect}}}
    };
    static const JSCFunctionListEntry rect_static[] = {
        {"fromRect", JS_PROP_C_W_E, JS_DEF_CFUNC, 1, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = rect_from_rect}}}
    };
    static const JSCFunctionListEntry rl_members[] = {
        {"length", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = {.get.getter = rect_list_length}},
        {"item", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = rect_list_item}}},
        JS_ALIAS_BASE_DEF("[Symbol.iterator]", "values", 1),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMRectList", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry pt_ro_members[] = {
        {"x", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0, .u.getset = {.get.getter_magic = point_get}},
        {"y", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1, .u.getset = {.get.getter_magic = point_get}},
        {"z", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 2, .u.getset = {.get.getter_magic = point_get}},
        {"w", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 3, .u.getset = {.get.getter_magic = point_get}},
        {"matrixTransform", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = point_matrix_transform}}},
        {"toJSON", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = point_to_json}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMPointReadOnly", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry pt_members[] = {
        {"x", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0, .u.getset = {.get.getter_magic = point_get, .set.setter_magic = point_set}},
        {"y", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1, .u.getset = {.get.getter_magic = point_get, .set.setter_magic = point_set}},
        {"z", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 2, .u.getset = {.get.getter_magic = point_get, .set.setter_magic = point_set}},
        {"w", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 3, .u.getset = {.get.getter_magic = point_get, .set.setter_magic = point_set}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMPoint", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry pt_ro_static[] = {
        {"fromPoint", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = point_from_point}}}
    };
    static const JSCFunctionListEntry pt_static[] = {
        {"fromPoint", JS_PROP_C_W_E, JS_DEF_CFUNC, 1, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = point_from_point}}}
    };
    static const JSCFunctionListEntry quad_members[] = {
        SCRIPT_IDL_GETTER_MAGIC("p1", quad_get_p, 0),
        SCRIPT_IDL_GETTER_MAGIC("p2", quad_get_p, 1),
        SCRIPT_IDL_GETTER_MAGIC("p3", quad_get_p, 2),
        SCRIPT_IDL_GETTER_MAGIC("p4", quad_get_p, 3),
        SCRIPT_IDL_METHOD("getBounds", 0, quad_get_bounds),
        SCRIPT_IDL_METHOD("toJSON", 0, quad_to_json),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMQuad", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry quad_static[] = {
        SCRIPT_IDL_METHOD("fromRect", 0, quad_from_rect),
        SCRIPT_IDL_METHOD("fromQuad", 0, quad_from_quad)
    };

    if (JS_SetPropertyFunctionList(ctx, ro_proto, rect_ro_members, sizeof(rect_ro_members) / sizeof(*rect_ro_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, r_proto, rect_members, sizeof(rect_members) / sizeof(*rect_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, ro_ctor, rect_ro_static, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, r_ctor, rect_static, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, rl_proto, rl_members, sizeof(rl_members) / sizeof(*rl_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, pro_proto, pt_ro_members, sizeof(pt_ro_members) / sizeof(*pt_ro_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, p_proto, pt_members, sizeof(pt_members) / sizeof(*pt_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, pro_ctor, pt_ro_static, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, p_ctor, pt_static, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, q_proto, quad_members, sizeof(quad_members) / sizeof(*quad_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, q_ctor, quad_static, sizeof(quad_static) / sizeof(*quad_static)) < 0)
        goto done;

    if (JS_SetConstructor(ctx, ro_ctor, ro_proto) < 0 ||
        JS_SetConstructor(ctx, r_ctor, r_proto) < 0 ||
        JS_SetPrototype(ctx, r_ctor, ro_ctor) < 0 ||
        JS_SetConstructor(ctx, rl_ctor, rl_proto) < 0 ||
        JS_SetConstructor(ctx, pro_ctor, pro_proto) < 0 ||
        JS_SetConstructor(ctx, p_ctor, p_proto) < 0 ||
        JS_SetPrototype(ctx, p_ctor, pro_ctor) < 0 ||
        JS_SetConstructor(ctx, q_ctor, q_proto) < 0)
        goto done;

    JS_SetClassProto(ctx, rect_ro_class, JS_DupValue(ctx, ro_proto));
    JS_SetClassProto(ctx, rect_class, JS_DupValue(ctx, r_proto));
    JS_SetClassProto(ctx, rect_list_class, JS_DupValue(ctx, rl_proto));
    JS_SetClassProto(ctx, point_ro_class, JS_DupValue(ctx, pro_proto));
    JS_SetClassProto(ctx, point_class, JS_DupValue(ctx, p_proto));
    JS_SetClassProto(ctx, quad_class, JS_DupValue(ctx, q_proto));

    if (JS_DefinePropertyValueStr(ctx, global, "DOMRectReadOnly", JS_DupValue(ctx, ro_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMRect", JS_DupValue(ctx, r_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMRectList", JS_DupValue(ctx, rl_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMPointReadOnly", JS_DupValue(ctx, pro_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMPoint", JS_DupValue(ctx, p_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMQuad", JS_DupValue(ctx, q_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;

    static const JSCFunctionListEntry elem_geom[] = {
        {"getBoundingClientRect", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = elem_get_bounding_client_rect}}},
        {"getClientRects", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = elem_get_client_rects}}},
        SCRIPT_IDL_METHOD("checkVisibility", 0, elem_check_visibility),
        SCRIPT_IDL_METHOD("scrollIntoView", 0, elem_scroll_into_view),
        SCRIPT_IDL_METHOD_MAGIC("scroll", 0, scroll_method, 0),
        SCRIPT_IDL_METHOD_MAGIC("scrollTo", 0, scroll_method, 0),
        SCRIPT_IDL_METHOD_MAGIC("scrollBy", 0, scroll_method, 1),
        {"clientLeft", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 4, .u.getset = {.get.getter_magic = box_metric_get}},
        {"clientTop", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 5, .u.getset = {.get.getter_magic = box_metric_get}},
        {"clientWidth", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 6, .u.getset = {.get.getter_magic = box_metric_get}},
        {"clientHeight", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 7, .u.getset = {.get.getter_magic = box_metric_get}},
        {"scrollLeft", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0, .u.getset = {.get.getter_magic = elem_scroll_get, .set.setter_magic = elem_scroll_set}},
        {"scrollTop", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1, .u.getset = {.get.getter_magic = elem_scroll_get, .set.setter_magic = elem_scroll_set}},
        {"scrollWidth", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 2, .u.getset = {.get.getter_magic = elem_scroll_get}},
        {"scrollHeight", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 3, .u.getset = {.get.getter_magic = elem_scroll_get}}
    };
    static const JSCFunctionListEntry html_geom[] = {
        {"offsetLeft", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0, .u.getset = {.get.getter_magic = box_metric_get}},
        {"offsetTop", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1, .u.getset = {.get.getter_magic = box_metric_get}},
        {"offsetWidth", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 2, .u.getset = {.get.getter_magic = box_metric_get}},
        {"offsetHeight", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 3, .u.getset = {.get.getter_magic = box_metric_get}},
        {"offsetParent", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 8, .u.getset = {.get.getter_magic = box_metric_get}}
    };
    static const JSCFunctionListEntry range_geom[] = {
        {"getBoundingClientRect", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = range_get_bounding_client_rect}}},
        {"getClientRects", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = range_get_client_rects}}}
    };
    static const JSCFunctionListEntry win_geom[] = {
        {"scrollX", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0, .u.getset = {.get.getter_magic = window_scroll_get}},
        {"pageXOffset", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0, .u.getset = {.get.getter_magic = window_scroll_get}},
        {"scrollY", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1, .u.getset = {.get.getter_magic = window_scroll_get}},
        {"pageYOffset", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1, .u.getset = {.get.getter_magic = window_scroll_get}},
        SCRIPT_IDL_METHOD_MAGIC("scroll", 0, scroll_method, 2),
        SCRIPT_IDL_METHOD_MAGIC("scrollTo", 0, scroll_method, 2),
        SCRIPT_IDL_METHOD_MAGIC("scrollBy", 0, scroll_method, 3)
    };
    static const JSCFunctionListEntry doc_geom[] = {
        {"scrollingElement", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = {.get.getter = doc_scrolling_element_get}}
    };

    if (JS_SetPropertyFunctionList(ctx, script->prototypes[3], elem_geom, sizeof(elem_geom) / sizeof(*elem_geom)) < 0 ||
        JS_SetPropertyFunctionList(ctx, script->prototypes[4], html_geom, sizeof(html_geom) / sizeof(*html_geom)) < 0 ||
        JS_SetPropertyFunctionList(ctx, range_proto, range_geom, sizeof(range_geom) / sizeof(*range_geom)) < 0 ||
        JS_SetPropertyFunctionList(ctx, global, win_geom, sizeof(win_geom) / sizeof(*win_geom)) < 0 ||
        JS_SetPropertyFunctionList(ctx, script->prototypes[1], doc_geom, 1) < 0)
        goto done;

    error = script_caret_init(script);

done:
    JS_FreeValue(ctx, range_proto);
    JS_FreeValue(ctx, range_ctor);
    JS_FreeValue(ctx, q_ctor);
    JS_FreeValue(ctx, q_proto);
    JS_FreeValue(ctx, p_ctor);
    JS_FreeValue(ctx, p_proto);
    JS_FreeValue(ctx, pro_ctor);
    JS_FreeValue(ctx, pro_proto);
    JS_FreeValue(ctx, rl_ctor);
    JS_FreeValue(ctx, rl_proto);
    JS_FreeValue(ctx, r_ctor);
    JS_FreeValue(ctx, r_proto);
    JS_FreeValue(ctx, ro_ctor);
    JS_FreeValue(ctx, ro_proto);
    JS_FreeValue(ctx, global);
    return error;
}
