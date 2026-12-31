/* Aster | CSSOM View caret positions | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "live_range.h"
#include <math.h>

typedef struct {
    JSValue wrapper;
    uint32_t offset;
} ScriptCaret;
static JSClassID caret_class;

static void release(JSRuntime *rt, JSValue obj)
{
    ScriptCaret *p = JS_GetOpaque(obj, caret_class);
    if (p) { JS_FreeValueRT(rt, p->wrapper); js_free_rt(rt, p); }
}

static void trace(JSRuntime *rt, JSValueConst obj, JS_MarkFunc *mark)
{
    ScriptCaret *p = JS_GetOpaque(obj, caret_class);
    if (p) JS_MarkValue(rt, p->wrapper, mark);
}

static JSValue illegal(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static JSValue property(JSContext *ctx, JSValueConst obj, int offset)
{
    ScriptCaret *p = JS_GetOpaque2(ctx, obj, caret_class);
    if (!p) return JS_EXCEPTION;
    return offset ? JS_NewUint32(ctx, p->offset) : JS_DupValue(ctx, p->wrapper);
}

static JSValue client_rect(JSContext *ctx, JSValueConst obj, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ScriptCaret *p = JS_GetOpaque2(ctx, obj, caret_class);
    if (!p) return JS_EXCEPTION;
    AsterNode *n = script_node(ctx, p->wrapper);
    if (!n) return JS_EXCEPTION;
    AsterDocument *d = n->document;
    double rect[4] = {0};
    if (d->view_caret_geometry) {
        AsterStatus st = d->view_caret_geometry(d->view, (DomPoint){n, p->offset}, rect);
        if (st != ASTER_OK && st != ASTER_NOT_FOUND) return script_status(ctx, st);
    }
    return script_new_dom_rect(ctx, rect[0], rect[1], rect[2], rect[3]);
}

static int parse_shadow_roots(JSContext *ctx, JSValueConst options, AsterNode ***out_roots, size_t *out_count)
{
    *out_roots = NULL;
    *out_count = 0;
    if (JS_IsNull(options) || JS_IsUndefined(options)) return 0;
    if (!JS_IsObject(options) && !JS_IsFunction(ctx, options)) {
        JS_ThrowTypeError(ctx, "Expected a dictionary");
        return -1;
    }
    JSValue value = JS_GetPropertyStr(ctx, options, "shadowRoots");
    if (JS_IsException(value)) return -1;
    if (JS_IsUndefined(value)) return 0;
    if (JS_IsNull(value) || (!JS_IsObject(value) && !JS_IsFunction(ctx, value))) {
        JS_FreeValue(ctx, value);
        JS_ThrowTypeError(ctx, "Expected a sequence of ShadowRoot objects");
        return -1;
    }
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue sym = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Symbol");
    JSValue it_sym = JS_IsException(sym) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, sym, "iterator");
    JSAtom it_atom = JS_IsException(it_sym) ? JS_ATOM_NULL : JS_ValueToAtom(ctx, it_sym);
    JS_FreeValue(ctx, it_sym);
    JS_FreeValue(ctx, sym);
    JS_FreeValue(ctx, global);
    if (it_atom == JS_ATOM_NULL) { JS_FreeValue(ctx, value); return -1; }
    JSValue method = JS_GetProperty(ctx, value, it_atom);
    JS_FreeAtom(ctx, it_atom);
    if (JS_IsException(method)) { JS_FreeValue(ctx, value); return -1; }
    if (!JS_IsFunction(ctx, method)) {
        JS_FreeValue(ctx, method);
        JS_FreeValue(ctx, value);
        JS_ThrowTypeError(ctx, "Expected a sequence of ShadowRoot objects");
        return -1;
    }
    JSValue iter = JS_Call(ctx, method, value, 0, NULL);
    JS_FreeValue(ctx, method);
    JS_FreeValue(ctx, value);
    if (JS_IsException(iter)) return -1;
    if (!JS_IsObject(iter) && !JS_IsFunction(ctx, iter)) {
        JS_FreeValue(ctx, iter);
        JS_ThrowTypeError(ctx, "Iterator required");
        return -1;
    }
    JSValue next = JS_GetPropertyStr(ctx, iter, "next");
    if (JS_IsException(next)) { JS_FreeValue(ctx, iter); return -1; }

    AsterNode **roots = NULL;
    size_t count = 0, cap = 0;
    for (;;) {
        JSValue step = JS_Call(ctx, next, iter, 0, NULL);
        if (JS_IsException(step)) goto fail_no_close;
        if (!JS_IsObject(step) && !JS_IsFunction(ctx, step)) {
            JS_FreeValue(ctx, step);
            JS_ThrowTypeError(ctx, "Iterator result required");
            goto fail_no_close;
        }
        JSValue done_val = JS_GetPropertyStr(ctx, step, "done");
        if (JS_IsException(done_val)) { JS_FreeValue(ctx, step); goto fail_no_close; }
        int done = JS_ToBool(ctx, done_val);
        JS_FreeValue(ctx, done_val);
        if (done) { JS_FreeValue(ctx, step); break; }
        JSValue item = JS_GetPropertyStr(ctx, step, "value");
        JS_FreeValue(ctx, step);
        if (JS_IsException(item)) goto fail_no_close;
        AsterNode *root = script_node(ctx, item);
        JS_FreeValue(ctx, item);
        if (!root) goto fail_close;
        if (!dom_shadow_host(root)) {
            JS_ThrowTypeError(ctx, "Expected a ShadowRoot");
            goto fail_close;
        }
        if (count == cap) {
            size_t ncap = cap ? cap * 2 : 4;
            AsterNode **next_buf = js_realloc(ctx, roots, ncap * sizeof(*next_buf));
            if (!next_buf) goto fail_close;
            roots = next_buf;
            cap = ncap;
        }
        roots[count++] = root;
    }
    JS_FreeValue(ctx, next);
    JS_FreeValue(ctx, iter);
    *out_roots = roots;
    *out_count = count;
    return 0;

fail_close:
    script_iterator_close_on_exception(ctx, iter);
fail_no_close:
    js_free(ctx, roots);
    JS_FreeValue(ctx, next);
    JS_FreeValue(ctx, iter);
    return -1;
}

static bool is_exposed(AsterNode *root, AsterNode *const *roots, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        for (AsterNode *node = roots[i]; node; node = node->parent ? node->parent : dom_shadow_host(node))
            if (node == root) return true;
    }
    return false;
}

static JSValue position_object(JSContext *ctx, DomPoint point, AsterNode *const *roots, size_t root_count)
{
    for (;;) {
        AsterNode *root = dom_tree_root(point.node, false), *host = dom_shadow_host(root);
        if (!host) break;
        if (is_exposed(root, roots, root_count)) break;
        if (!host->parent) return JS_NULL;
        point = (DomPoint){host->parent, dom_node_index(host)};
    }
    JSValue obj = JS_NewObjectClass(ctx, caret_class);
    if (JS_IsException(obj)) return obj;
    ScriptCaret *p = js_malloc(ctx, sizeof(*p));
    if (!p) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    p->offset = point.offset;
    p->wrapper = script_wrap(script_context(ctx), point.node);
    if (JS_IsException(p->wrapper)) { js_free(ctx, p); JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    JS_SetOpaque(obj, p);
    return obj;
}

static JSValue from_point(JSContext *ctx, JSValueConst obj, int argc, JSValueConst *argv)
{
    AsterNode *n = script_node(ctx, obj);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_DOCUMENT || argc < 2)
        return JS_ThrowTypeError(ctx, "Expected Document and two coordinates");
    double x, y;
    if (JS_ToFloat64(ctx, &x, argv[0]) < 0) return JS_EXCEPTION;
    if (!isfinite(x)) return JS_ThrowTypeError(ctx, "Expected a finite x coordinate");
    if (JS_ToFloat64(ctx, &y, argv[1]) < 0) return JS_EXCEPTION;
    if (!isfinite(y)) return JS_ThrowTypeError(ctx, "Expected a finite y coordinate");
    AsterNode **roots = NULL;
    size_t root_count = 0;
    if (parse_shadow_roots(ctx, argc > 2 ? argv[2] : JS_UNDEFINED, &roots, &root_count) < 0)
        return JS_EXCEPTION;
    AsterDocument *d = n->document;
    DomPoint point = {0};
    AsterStatus st = d->view_caret_point ? d->view_caret_point(d->view, x, y, &point) : ASTER_OK;
    JSValue result = st != ASTER_OK ? script_status(ctx, st) :
        point.node ? position_object(ctx, point, roots, root_count) : JS_NULL;
    js_free(ctx, roots);
    return result;
}

int script_caret_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&caret_class);
    JSClassDef cls = {.class_name = "CaretPosition", .finalizer = release, .gc_mark = trace};
    if (script_ensure_class(s->runtime, caret_class, &cls) < 0) return -1;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, illegal, "CaretPosition", 0, JS_CFUNC_constructor, 0);
    static const JSCFunctionListEntry properties[] = {
        SCRIPT_IDL_GETTER_MAGIC("offsetNode", property, 0),
        SCRIPT_IDL_GETTER_MAGIC("offset", property, 1),
        SCRIPT_IDL_METHOD("getClientRect", 0, client_rect),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "CaretPosition", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry doc_methods[] = {
        SCRIPT_IDL_METHOD("caretPositionFromPoint", 2, from_point)
    };
    bool ok = !JS_IsException(global) && !JS_IsException(proto) && !JS_IsException(ctor) &&
        JS_SetPropertyFunctionList(ctx, proto, properties, sizeof(properties) / sizeof(*properties)) >= 0 &&
        JS_SetPropertyFunctionList(ctx, s->prototypes[1], doc_methods, 1) >= 0 &&
        JS_SetConstructor(ctx, ctor, proto) >= 0 &&
        JS_DefinePropertyValueStr(ctx, global, "CaretPosition", JS_DupValue(ctx, ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) >= 0;
    if (ok) JS_SetClassProto(ctx, caret_class, JS_DupValue(ctx, proto));
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
    JS_FreeValue(ctx, global);
    return ok ? 0 : -1;
}
