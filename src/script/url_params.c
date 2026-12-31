/* Aster | Ordered URL form data and native C11 URLSearchParams bindings | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "url_internal.h"
#include "qjs_modules.h"
#include <string.h>

typedef struct {
    size_t refs, n, v;
    char bytes[];
} Pair;

typedef struct {
    Pair **pairs;
    size_t count, capacity;
} List;

typedef struct {
    Aster *owner;
    JSValue url;
    List list;
    uint64_t version;
} Params;

typedef struct {
    JSValue list;
    size_t index;
    uint8_t kind; /* 0 = keys, 1 = values, 2 = entries */
} ParamsIter;

static JSClassID params_class, params_iter_class;

static void release(Aster *a, Pair *pair)
{
    if (!--pair->refs) aster_free(a, pair);
}

static void clear(Aster *a, List *l)
{
    for (size_t i = 0; i < l->count; ++i) release(a, l->pairs[i]);
    aster_free(a, l->pairs);
    *l = (List){0};
}

static void finalize(JSRuntime *rt, JSValue value)
{
    Params *p = JS_GetOpaque(value, params_class);
    if (p) { clear(p->owner, &p->list); JS_FreeValueRT(rt, p->url); js_free_rt(rt, p); }
}

static void mark(JSRuntime *rt, JSValueConst value, JS_MarkFunc *visit)
{
    Params *p = JS_GetOpaque(value, params_class);
    if (p) JS_MarkValue(rt, p->url, visit);
}

static void iter_finalize(JSRuntime *rt, JSValue value)
{
    ParamsIter *it = JS_GetOpaque(value, params_iter_class);
    if (it) { JS_FreeValueRT(rt, it->list); js_free_rt(rt, it); }
}

static void iter_mark(JSRuntime *rt, JSValueConst value, JS_MarkFunc *visit)
{
    ParamsIter *it = JS_GetOpaque(value, params_iter_class);
    if (it) JS_MarkValue(rt, it->list, visit);
}

static Pair *alloc_pair(Aster *a, const HtmlBuffer *name, const HtmlBuffer *value)
{
    if (name->length > SIZE_MAX - sizeof(Pair) || value->length > SIZE_MAX - sizeof(Pair) - name->length)
        return NULL;
    Pair *pair = aster_allocate(a, sizeof(*pair) + name->length + value->length);
    if (!pair) return NULL;
    *pair = (Pair){1, name->length, value->length};
    memcpy(pair->bytes, html_string(name), pair->n);
    memcpy(pair->bytes + pair->n, html_string(value), pair->v);
    return pair;
}

static bool reserve(Aster *a, List *l, size_t n)
{
    if (n <= l->capacity) return true;
    size_t cap = l->capacity <= SIZE_MAX / 2 ? l->capacity * 2 : n;
    if (cap < n) cap = n;
    if (cap < 4) cap = 4;
    if (cap > SIZE_MAX / sizeof(*l->pairs)) return false;
    Pair **slots = aster_reallocate(a, l->pairs, cap * sizeof(*slots));
    if (!slots) return false;
    l->pairs = slots;
    l->capacity = cap;
    return true;
}

static bool add(Aster *a, List *l, const HtmlBuffer *name, const HtmlBuffer *value)
{
    if (!reserve(a, l, l->count + 1)) return false;
    Pair *pair = alloc_pair(a, name, value);
    if (!pair) return false;
    l->pairs[l->count++] = pair;
    return true;
}

static int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    c = (char)html_lower((unsigned char)c);
    return c >= 'a' && c <= 'f' ? 10 + c - 'a' : -1;
}

/* Consume the longest valid UTF-8 prefix of one scalar, including interrupted sequences. */
static size_t scalar(const char *s, size_t n, uint32_t *out, bool js)
{
    const unsigned char *p = (const unsigned char *)s;
    *out = 0xfffd;
    if (p[0] < 128) { *out = p[0]; return 1; }
    if (p[0] < 0xc2 || p[0] > 0xf4) return 1;
    unsigned k = p[0] < 0xe0 ? 2 : p[0] < 0xf0 ? 3 : 4, v = p[0] & ((1u << (7 - k)) - 1);
    for (unsigned i = 1; i < k; ++i) {
        if (i == n || (p[i] & 0xc0) != 0x80) return i;
        if (i == 1 && ((p[0] == 0xe0 && p[i] < 0xa0) || (p[0] == 0xf0 && p[i] < 0x90) ||
            (p[0] == 0xf4 && p[i] > 0x8f) || (!js && p[0] == 0xed && p[i] >= 0xa0))) return 1;
        v = (v << 6) | (p[i] & 63);
    }
    if (v < 0xd800 || v > 0xdfff) *out = v;
    return k;
}

static bool scalar_string(Aster *a, HtmlBuffer *out, const char *s, size_t n, bool js)
{
    for (size_t i = 0; i < n;) {
        uint32_t cp;
        i += scalar(s + i, n - i, &cp, js);
        if (!html_buffer_cp(a, out, cp)) return false;
    }
    return true;
}

static bool decode(Aster *a, HtmlBuffer *out, const char *s, size_t n)
{
    HtmlBuffer raw = {0};
    bool ok = true;
    for (size_t i = 0; i < n && ok; ++i) {
        char c = s[i] == '+' ? ' ' : s[i];
        if (c == '%' && n - i >= 3 && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
            c = (char)(hex(s[i + 1]) * 16 + hex(s[i + 2]));
            i += 2;
        }
        ok = html_buffer_append(a, &raw, &c, 1);
    }
    if (ok) ok = scalar_string(a, out, html_string(&raw), raw.length, false);
    html_buffer_free(a, &raw);
    return ok;
}

static bool parse(Aster *a, List *list, const char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        size_t end = i;
        while (end < n && s[end] != '&') ++end;
        if (end > i) {
            size_t sep = i;
            while (sep < end && s[sep] != '=') ++sep;
            size_t value = sep + (sep < end);
            HtmlBuffer k = {0}, v = {0};
            bool ok = decode(a, &k, s + i, sep - i) && decode(a, &v, s + value, end - value) && add(a, list, &k, &v);
            html_buffer_free(a, &k);
            html_buffer_free(a, &v);
            if (!ok) return false;
        }
        i = end + (end < n);
    }
    return true;
}

static bool encode(Aster *a, HtmlBuffer *out, const char *s, size_t n)
{
    static const char hexes[] = "0123456789ABCDEF";
    for (size_t i = 0; i < n; ++i) {
        unsigned c = (unsigned char)s[i];
        char bytes[3];
        size_t count = 1;
        if (c == ' ') bytes[0] = '+';
        else if (html_alpha(c) || html_digit(c) || c == '*' || c == '-' || c == '.' || c == '_') bytes[0] = (char)c;
        else { bytes[0] = '%'; bytes[1] = hexes[c >> 4]; bytes[2] = hexes[c & 15]; count = 3; }
        if (!html_buffer_append(a, out, bytes, count)) return false;
    }
    return true;
}

static bool serialize(Aster *a, HtmlBuffer *out, const List *l)
{
    for (size_t i = 0; i < l->count; ++i) {
        const Pair *p = l->pairs[i];
        if ((i && !html_buffer_append(a, out, "&", 1)) || !encode(a, out, p->bytes, p->n) ||
            !html_buffer_append(a, out, "=", 1) || !encode(a, out, p->bytes + p->n, p->v)) return false;
    }
    return true;
}

static bool refresh(Params *p)
{
    UrlObject *u = script_url_object(p->url);
    if (!u || u->query_version == p->version) return true;
    List updated = {0};
    if (!parse(p->owner, &updated, html_string(&u->value.query), u->value.query.length)) {
        clear(p->owner, &updated);
        return false;
    }
    clear(p->owner, &p->list);
    p->list = updated;
    p->version = u->query_version;
    return true;
}

JSValue script_url_params_get(JSContext *ctx, JSValueConst self)
{
    UrlObject *u = script_url_object(self);
    if (!u) return JS_ThrowTypeError(ctx, "URL receiver required");
    if (JS_IsUndefined(u->params)) {
        JSValue v = JS_NewObjectClass(ctx, params_class);
        if (JS_IsException(v)) return v;
        Params *p = js_mallocz(ctx, sizeof(*p));
        if (!p) { JS_FreeValue(ctx, v); return JS_EXCEPTION; }
        p->owner = script_context(ctx)->owner;
        p->url = JS_DupValue(ctx, self);
        JS_SetOpaque(v, p);
        if (!refresh(p)) { JS_FreeValue(ctx, v); return JS_ThrowOutOfMemory(ctx); }
        u->params = v;
    }
    return JS_DupValue(ctx, u->params);
}

static bool argument(JSContext *ctx, JSValueConst value, HtmlBuffer *out)
{
    size_t n;
    const char *s = JS_ToCStringLen(ctx, &n, value);
    if (!s) return false;
    bool ok = scalar_string(script_context(ctx)->owner, out, s, n, true);
    JS_FreeCString(ctx, s);
    if (!ok) JS_ThrowOutOfMemory(ctx);
    return ok;
}

static bool equal(const char *s, size_t n, const HtmlBuffer *b)
{
    return n == b->length && (!n || !memcmp(s, html_string(b), n));
}

static JSAtom symbol_iterator_atom(JSContext *ctx)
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

static int iter_step_value(JSContext *ctx, JSValueConst iter, JSValueConst next_fn, bool *out_done, JSValue *out_val)
{
    *out_done = false;
    *out_val = JS_UNDEFINED;
    JSValue step = JS_Call(ctx, next_fn, iter, 0, NULL);
    if (JS_IsException(step)) return -1;
    if (!JS_IsObject(step) && !JS_IsFunction(ctx, step)) {
        JS_FreeValue(ctx, step);
        JS_ThrowTypeError(ctx, "Iterator result required");
        return -1;
    }
    JSValue done_v = JS_GetPropertyStr(ctx, step, "done");
    if (JS_IsException(done_v)) { JS_FreeValue(ctx, step); return -1; }
    int done = JS_ToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (done) {
        JS_FreeValue(ctx, step);
        *out_done = true;
        return 0;
    }
    JSValue val = JS_GetPropertyStr(ctx, step, "value");
    JS_FreeValue(ctx, step);
    if (JS_IsException(val)) return -1;
    *out_val = val;
    return 0;
}

static int init_from_sequence(JSContext *ctx, Params *p, JSValueConst init, JSValueConst method, JSAtom it_atom)
{
    if (!JS_IsFunction(ctx, method)) {
        JS_ThrowTypeError(ctx, "Expected iterable");
        return -1;
    }
    JSValue outer_iter = JS_Call(ctx, method, init, 0, NULL);
    if (JS_IsException(outer_iter)) return -1;
    if (!JS_IsObject(outer_iter) && !JS_IsFunction(ctx, outer_iter)) {
        JS_FreeValue(ctx, outer_iter);
        JS_ThrowTypeError(ctx, "Iterator required");
        return -1;
    }
    JSValue outer_next = JS_GetPropertyStr(ctx, outer_iter, "next");
    if (JS_IsException(outer_next)) { JS_FreeValue(ctx, outer_iter); return -1; }

    for (;;) {
        bool outer_done = false;
        JSValue entry = JS_UNDEFINED;
        if (iter_step_value(ctx, outer_iter, outer_next, &outer_done, &entry) < 0) {
            JS_FreeValue(ctx, outer_next);
            JS_FreeValue(ctx, outer_iter);
            return -1;
        }
        if (outer_done) break;

        if (JS_IsNull(entry) || (!JS_IsObject(entry) && !JS_IsFunction(ctx, entry))) {
            JS_FreeValue(ctx, entry);
            JS_ThrowTypeError(ctx, "Expected a pair");
            goto close_outer;
        }
        JSValue inner_method = JS_GetProperty(ctx, entry, it_atom);
        if (JS_IsException(inner_method)) {
            JS_FreeValue(ctx, entry);
            goto close_outer;
        }
        if (!JS_IsFunction(ctx, inner_method)) {
            JS_FreeValue(ctx, inner_method);
            JS_FreeValue(ctx, entry);
            JS_ThrowTypeError(ctx, "Expected a pair");
            goto close_outer;
        }
        JSValue inner_iter = JS_Call(ctx, inner_method, entry, 0, NULL);
        JS_FreeValue(ctx, inner_method);
        JS_FreeValue(ctx, entry);
        if (JS_IsException(inner_iter)) goto close_outer;
        if (!JS_IsObject(inner_iter) && !JS_IsFunction(ctx, inner_iter)) {
            JS_FreeValue(ctx, inner_iter);
            JS_ThrowTypeError(ctx, "Iterator required");
            goto close_outer;
        }
        JSValue inner_next = JS_GetPropertyStr(ctx, inner_iter, "next");
        if (JS_IsException(inner_next)) {
            JS_FreeValue(ctx, inner_iter);
            goto close_outer;
        }

        HtmlBuffer f0 = {0}, f1 = {0}, extra = {0};
        size_t nfields = 0;
        for (;;) {
            bool inner_done = false;
            JSValue field = JS_UNDEFINED;
            if (iter_step_value(ctx, inner_iter, inner_next, &inner_done, &field) < 0) {
                html_buffer_free(p->owner, &f0);
                html_buffer_free(p->owner, &f1);
                html_buffer_free(p->owner, &extra);
                JS_FreeValue(ctx, inner_next);
                JS_FreeValue(ctx, inner_iter);
                goto close_outer;
            }
            if (inner_done) break;
            HtmlBuffer *dst = nfields == 0 ? &f0 : (nfields == 1 ? &f1 : &extra);
            dst->length = 0;
            bool ok = argument(ctx, field, dst);
            JS_FreeValue(ctx, field);
            if (!ok) {
                html_buffer_free(p->owner, &f0);
                html_buffer_free(p->owner, &f1);
                html_buffer_free(p->owner, &extra);
                JS_FreeValue(ctx, inner_next);
                script_iterator_close_on_exception(ctx, inner_iter);
                JS_FreeValue(ctx, inner_iter);
                goto close_outer;
            }
            ++nfields;
        }
        html_buffer_free(p->owner, &extra);
        JS_FreeValue(ctx, inner_next);
        JS_FreeValue(ctx, inner_iter);

        if (nfields != 2) {
            html_buffer_free(p->owner, &f0);
            html_buffer_free(p->owner, &f1);
            JS_ThrowTypeError(ctx, "Expected two fields");
            goto close_outer;
        }
        bool added = add(p->owner, &p->list, &f0, &f1);
        html_buffer_free(p->owner, &f0);
        html_buffer_free(p->owner, &f1);
        if (!added) {
            JS_ThrowOutOfMemory(ctx);
            goto close_outer;
        }
    }
    JS_FreeValue(ctx, outer_next);
    JS_FreeValue(ctx, outer_iter);
    return 0;

close_outer:
    JS_FreeValue(ctx, outer_next);
    script_iterator_close_on_exception(ctx, outer_iter);
    JS_FreeValue(ctx, outer_iter);
    return -1;
}

static int init_from_record(JSContext *ctx, Params *p, JSValueConst init)
{
    JSPropertyEnum *tab = NULL;
    uint32_t len = 0;
    if (JS_GetOwnPropertyNames(ctx, &tab, &len, init, JS_GPN_STRING_MASK | JS_GPN_SYMBOL_MASK) < 0)
        return -1;
    int rc = 0;
    for (uint32_t i = 0; i < len; ++i) {
        JSPropertyDescriptor desc;
        int has = JS_GetOwnProperty(ctx, &desc, init, tab[i].atom);
        if (has < 0) { rc = -1; break; }
        if (!has) continue;
        bool is_enum = (desc.flags & JS_PROP_ENUMERABLE) != 0;
        JS_FreeValue(ctx, desc.value);
        JS_FreeValue(ctx, desc.getter);
        JS_FreeValue(ctx, desc.setter);
        if (!is_enum) continue;

        HtmlBuffer k = {0}, v = {0};
        JSValue key_val = JS_AtomToValue(ctx, tab[i].atom);
        bool ok_k = !JS_IsException(key_val) && argument(ctx, key_val, &k);
        JS_FreeValue(ctx, key_val);
        if (!ok_k) { html_buffer_free(p->owner, &k); rc = -1; break; }

        JSValue prop_val = JS_GetProperty(ctx, init, tab[i].atom);
        bool ok_v = !JS_IsException(prop_val) && argument(ctx, prop_val, &v);
        JS_FreeValue(ctx, prop_val);
        if (!ok_v) {
            html_buffer_free(p->owner, &k);
            html_buffer_free(p->owner, &v);
            rc = -1;
            break;
        }

        /* Collapse duplicate USVString keys in-place in insertion order */
        bool replaced = false;
        for (size_t j = 0; j < p->list.count; ++j) {
            if (equal(p->list.pairs[j]->bytes, p->list.pairs[j]->n, &k)) {
                Pair *np = alloc_pair(p->owner, &k, &v);
                if (!np) {
                    html_buffer_free(p->owner, &k);
                    html_buffer_free(p->owner, &v);
                    JS_ThrowOutOfMemory(ctx);
                    rc = -1;
                    break;
                }
                release(p->owner, p->list.pairs[j]);
                p->list.pairs[j] = np;
                replaced = true;
                break;
            }
        }
        if (rc < 0) break;
        if (!replaced && !add(p->owner, &p->list, &k, &v)) {
            html_buffer_free(p->owner, &k);
            html_buffer_free(p->owner, &v);
            JS_ThrowOutOfMemory(ctx);
            rc = -1;
            break;
        }
        html_buffer_free(p->owner, &k);
        html_buffer_free(p->owner, &v);
    }
    for (uint32_t i = 0; i < len; ++i) JS_FreeAtom(ctx, tab[i].atom);
    js_free(ctx, tab);
    return rc;
}

static JSValue params_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    JSValue obj = aster_qjs_object_from_constructor(ctx, new_target, params_class);
    if (JS_IsException(obj)) return obj;
    Params *p = js_mallocz(ctx, sizeof(*p));
    if (!p) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    p->owner = script_context(ctx)->owner;
    p->url = JS_UNDEFINED;
    JS_SetOpaque(obj, p);

    JSValueConst init = argc ? argv[0] : JS_UNDEFINED;
    if (JS_IsUndefined(init)) return obj;

    if (JS_IsNull(init) || (!JS_IsObject(init) && !JS_IsFunction(ctx, init))) {
        HtmlBuffer b = {0};
        if (!argument(ctx, init, &b)) {
            html_buffer_free(p->owner, &b);
            JS_FreeValue(ctx, obj);
            return JS_EXCEPTION;
        }
        size_t start = b.length && b.data[0] == '?';
        bool ok = parse(p->owner, &p->list, html_string(&b) + start, b.length - start);
        html_buffer_free(p->owner, &b);
        if (!ok) {
            JS_FreeValue(ctx, obj);
            return JS_ThrowOutOfMemory(ctx);
        }
        return obj;
    }

    JSAtom it_atom = symbol_iterator_atom(ctx);
    if (it_atom == JS_ATOM_NULL) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    JSValue method = JS_GetProperty(ctx, init, it_atom);
    if (JS_IsException(method)) {
        JS_FreeAtom(ctx, it_atom);
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    int rc;
    if (!JS_IsUndefined(method) && !JS_IsNull(method)) {
        rc = init_from_sequence(ctx, p, init, method, it_atom);
    } else {
        rc = init_from_record(ctx, p, init);
    }
    JS_FreeValue(ctx, method);
    JS_FreeAtom(ctx, it_atom);
    if (rc < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue make_iter_result(JSContext *ctx, JSValue val, bool done)
{
    JSValue res = JS_NewObject(ctx);
    if (JS_IsException(res)) { JS_FreeValue(ctx, val); return res; }
    if (JS_DefinePropertyValueStr(ctx, res, "value", val, JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, res, "done", JS_NewBool(ctx, done), JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, res);
        return JS_EXCEPTION;
    }
    return res;
}

static JSValue params_iter_next(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ParamsIter *it = JS_GetOpaque(self, params_iter_class);
    if (!it) return JS_ThrowTypeError(ctx, "URLSearchParams iterator required");
    if (JS_IsNull(it->list)) return make_iter_result(ctx, JS_UNDEFINED, true);
    Params *p = JS_GetOpaque2(ctx, it->list, params_class);
    if (!p) return JS_EXCEPTION;
    if (!refresh(p)) return JS_ThrowOutOfMemory(ctx);
    if (it->index >= p->list.count) {
        JS_FreeValue(ctx, it->list);
        it->list = JS_NULL;
        return make_iter_result(ctx, JS_UNDEFINED, true);
    }
    Pair *pair = p->list.pairs[it->index++];
    JSValue val;
    if (it->kind == 0) {
        val = JS_NewStringLen(ctx, pair->bytes, pair->n);
    } else if (it->kind == 1) {
        val = JS_NewStringLen(ctx, pair->bytes + pair->n, pair->v);
    } else {
        val = JS_NewArray(ctx);
        if (!JS_IsException(val)) {
            JSValue k = JS_NewStringLen(ctx, pair->bytes, pair->n);
            JSValue v = JS_NewStringLen(ctx, pair->bytes + pair->n, pair->v);
            if (JS_IsException(k) || JS_IsException(v) ||
                JS_DefinePropertyValueUint32(ctx, val, 0, k, JS_PROP_C_W_E) < 0 ||
                JS_DefinePropertyValueUint32(ctx, val, 1, v, JS_PROP_C_W_E) < 0) {
                if (JS_IsException(k)) JS_FreeValue(ctx, v);
                JS_FreeValue(ctx, val);
                return JS_EXCEPTION;
            }
        }
    }
    if (JS_IsException(val)) return val;
    return make_iter_result(ctx, val, false);
}

static JSValue params_iterate(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    (void)argc; (void)argv;
    if (!JS_GetOpaque2(ctx, self, params_class)) return JS_EXCEPTION;
    JSValue obj = JS_NewObjectClass(ctx, params_iter_class);
    if (JS_IsException(obj)) return obj;
    ParamsIter *it = js_malloc(ctx, sizeof(*it));
    if (!it) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *it = (ParamsIter){.list = JS_DupValue(ctx, self), .index = 0, .kind = (uint8_t)kind};
    JS_SetOpaque(obj, it);
    return obj;
}

static JSValue params_for_each(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    Params *p = JS_GetOpaque2(ctx, self, params_class);
    if (!p) return JS_EXCEPTION;
    if (argc < 1 || !JS_IsFunction(ctx, argv[0]))
        return JS_ThrowTypeError(ctx, "Expected callback");
    JSValueConst this_arg = argc > 1 ? argv[1] : JS_UNDEFINED;
    for (size_t i = 0; ; ++i) {
        if (!refresh(p)) return JS_ThrowOutOfMemory(ctx);
        if (i >= p->list.count) break;
        Pair *pair = p->list.pairs[i];
        JSValue v_str = JS_NewStringLen(ctx, pair->bytes + pair->n, pair->v);
        JSValue k_str = JS_NewStringLen(ctx, pair->bytes, pair->n);
        if (JS_IsException(v_str) || JS_IsException(k_str)) {
            JS_FreeValue(ctx, v_str);
            JS_FreeValue(ctx, k_str);
            return JS_EXCEPTION;
        }
        JSValueConst args[3] = {v_str, k_str, self};
        JSValue res = JS_Call(ctx, argv[0], this_arg, 3, args);
        JS_FreeValue(ctx, v_str);
        JS_FreeValue(ctx, k_str);
        if (JS_IsException(res)) return JS_EXCEPTION;
        JS_FreeValue(ctx, res);
    }
    return JS_UNDEFINED;
}

static JSValue size(JSContext *ctx, JSValueConst self)
{
    Params *p = JS_GetOpaque2(ctx, self, params_class);
    if (!p) return JS_EXCEPTION;
    return refresh(p) ? JS_NewInt64(ctx, (int64_t)p->list.count) : JS_ThrowOutOfMemory(ctx);
}

static int order(const Pair *a, const Pair *b)
{
    size_t i = 0, j = 0;
    while (i < a->n && j < b->n) {
        uint32_t x, y;
        i += scalar(a->bytes + i, a->n - i, &x, false);
        j += scalar(b->bytes + j, b->n - j, &y, false);
        /* BMP scalars above the surrogate range follow every surrogate pair in UTF-16. */
        if (x >= 0xe000 && x <= 0xffff) x += 0x110000;
        if (y >= 0xe000 && y <= 0xffff) y += 0x110000;
        if (x != y) return x < y ? -1 : 1;
    }
    return i == a->n ? (j == b->n ? 0 : -1) : 1;
}

static bool sort(Aster *a, List *l)
{
    if (l->count < 2) return true;
    Pair **temp = aster_allocate(a, l->count * sizeof(*temp));
    if (!temp) return false;
    for (size_t width = 1; width < l->count; width *= 2) {
        for (size_t lo = 0; lo < l->count; lo += 2 * width) {
            size_t mid = lo + width < l->count ? lo + width : l->count;
            size_t hi = mid + width < l->count ? mid + width : l->count;
            size_t i = lo, j = mid;
            for (size_t k = lo; k < hi; ++k)
                temp[k] = j == hi || (i < mid && order(l->pairs[i], l->pairs[j]) <= 0) ?
                    l->pairs[i++] : l->pairs[j++];
        }
        memcpy(l->pairs, temp, l->count * sizeof(*temp));
    }
    aster_free(a, temp);
    return true;
}

enum { GET, ALL, HAS, APPEND, SET, DELETE, SORT, STRINGIFY };

static bool change(Params *p, int op, const HtmlBuffer *k, const HtmlBuffer *v, bool with_value)
{
    UrlObject *u = script_url_object(p->url);
    if (!u && op == APPEND) return add(p->owner, &p->list, k, v);
    List next = {0};
    bool replaced = false, ok = reserve(p->owner, &next, p->list.count + (op == APPEND || op == SET));
    for (size_t i = 0; ok && i < p->list.count; ++i) {
        Pair *old = p->list.pairs[i];
        if ((op == DELETE || op == SET) && equal(old->bytes, old->n, k)) {
            if (op == SET) {
                if (!replaced) ok = add(p->owner, &next, k, v);
                replaced = true;
                continue;
            }
            if (!with_value || equal(old->bytes + old->n, old->v, v)) continue;
        }
        ++old->refs;
        next.pairs[next.count++] = old;
    }
    if (ok && (op == APPEND || (op == SET && !replaced))) ok = add(p->owner, &next, k, v);
    if (ok && op == SORT) ok = sort(p->owner, &next);
    HtmlBuffer encoded = {0};
    if (ok && u) ok = serialize(p->owner, &encoded, &next);
    if (ok) {
        clear(p->owner, &p->list);
        p->list = next;
        next = (List){0};
        if (u) {
            html_buffer_free(p->owner, &u->value.query);
            u->value.query = encoded;
            encoded = (HtmlBuffer){0};
            u->value.has_query = u->value.query.length != 0;
            p->version = ++u->query_version;
            if (!u->value.has_query && !u->value.has_fragment && u->value.opaque) {
                HtmlBuffer *path = &u->value.path;
                while (path->length && path->data[path->length - 1] == ' ') path->data[--path->length] = 0;
            }
        }
    }
    clear(p->owner, &next);
    html_buffer_free(p->owner, &encoded);
    return ok;
}

static JSValue operate(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int op)
{
    Params *p = JS_GetOpaque2(ctx, self, params_class);
    if (!p) return JS_EXCEPTION;
    bool required = op == APPEND || op == SET;
    int need = required ? 2 : op >= SORT ? 0 : 1;
    if (argc < need) return JS_ThrowTypeError(ctx, "Missing URLSearchParams argument");
    bool with_value = required || ((op == HAS || op == DELETE) && argc > 1 && !JS_IsUndefined(argv[1]));
    HtmlBuffer k = {0}, v = {0};
    JSValue result = JS_EXCEPTION;
    if ((need && !argument(ctx, argv[0], &k)) || (with_value && !argument(ctx, argv[1], &v))) goto done;
    if (!refresh(p)) { JS_ThrowOutOfMemory(ctx); goto done; }
    if (op == STRINGIFY) {
        HtmlBuffer text = {0};
        result = serialize(p->owner, &text, &p->list) ? JS_NewStringLen(ctx, html_string(&text), text.length) : JS_ThrowOutOfMemory(ctx);
        html_buffer_free(p->owner, &text);
    } else if (op >= APPEND) {
        result = change(p, op, &k, &v, with_value) ? JS_UNDEFINED : JS_ThrowOutOfMemory(ctx);
    } else {
        result = op == ALL ? JS_NewArray(ctx) : op == HAS ? JS_FALSE : JS_NULL;
        if (JS_IsException(result)) goto done;
        uint32_t index = 0;
        for (size_t i = 0; i < p->list.count; ++i) {
            Pair *pair = p->list.pairs[i];
            if (!equal(pair->bytes, pair->n, &k) || (with_value && !equal(pair->bytes + pair->n, pair->v, &v))) continue;
            if (op == HAS) { result = JS_TRUE; break; }
            JSValue text = JS_NewStringLen(ctx, pair->bytes + pair->n, pair->v);
            if (op == GET) { result = text; break; }
            if (JS_IsException(text) || JS_SetPropertyUint32(ctx, result, index++, text) < 0) {
                JS_FreeValue(ctx, result);
                result = JS_EXCEPTION;
                break;
            }
        }
    }
done:
    html_buffer_free(p->owner, &k);
    html_buffer_free(p->owner, &v);
    return result;
}

static JSValue get_intrinsic_iterator_proto(JSContext *ctx)
{
    JSAtom it_atom = symbol_iterator_atom(ctx);
    if (it_atom == JS_ATOM_NULL) return JS_EXCEPTION;
    JSValue arr = JS_NewArray(ctx);
    JSValue fn = JS_IsException(arr) ? JS_EXCEPTION : JS_GetProperty(ctx, arr, it_atom);
    JS_FreeAtom(ctx, it_atom);
    JSValue ait = JS_IsException(fn) ? JS_EXCEPTION : JS_Call(ctx, fn, arr, 0, NULL);
    JSValue p1 = JS_IsException(ait) ? JS_EXCEPTION : JS_GetPrototype(ctx, ait);
    JSValue p2 = JS_IsException(p1) ? JS_EXCEPTION : JS_GetPrototype(ctx, p1);
    JS_FreeValue(ctx, p1);
    JS_FreeValue(ctx, ait);
    JS_FreeValue(ctx, fn);
    JS_FreeValue(ctx, arr);
    return p2;
}

int script_url_params_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&params_class);
    JS_NewClassID(&params_iter_class);
    JSClassDef cls = {.class_name = "URLSearchParams", .finalizer = finalize, .gc_mark = mark};
    JSClassDef iter_cls = {.class_name = "URLSearchParams Iterator", .finalizer = iter_finalize, .gc_mark = iter_mark};
    if (script_ensure_class(s->runtime, params_class, &cls) < 0 ||
        script_ensure_class(s->runtime, params_iter_class, &iter_cls) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue base_iter_proto = get_intrinsic_iterator_proto(ctx);
    JSValue iter_proto = JS_IsException(base_iter_proto) ? JS_EXCEPTION : JS_NewObjectProto(ctx, base_iter_proto);
    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, params_ctor, "URLSearchParams", 0, JS_CFUNC_constructor, 0);
    JSAtom it_atom = symbol_iterator_atom(ctx);
    int rc = -1;

    if (JS_IsException(global) || JS_IsException(iter_proto) ||
        JS_IsException(proto) || JS_IsException(ctor) || it_atom == JS_ATOM_NULL)
        goto done;

    static const JSCFunctionListEntry iter_methods[] = {
        SCRIPT_IDL_METHOD("next", 0, params_iter_next),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "URLSearchParams Iterator", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry methods[] = {
        URL_OPERATION("get", 1, operate, GET),
        URL_OPERATION("getAll", 1, operate, ALL),
        URL_OPERATION("has", 1, operate, HAS),
        URL_OPERATION("append", 2, operate, APPEND),
        URL_OPERATION("set", 2, operate, SET),
        URL_OPERATION("delete", 1, operate, DELETE),
        URL_OPERATION("sort", 0, operate, SORT),
        URL_OPERATION("toString", 0, operate, STRINGIFY),
        URL_OPERATION("entries", 0, params_iterate, 2),
        URL_OPERATION("keys", 0, params_iterate, 0),
        URL_OPERATION("values", 0, params_iterate, 1),
        URL_METHOD("forEach", 1, params_for_each),
        URL_GETTER("size", size),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "URLSearchParams", JS_PROP_CONFIGURABLE)
    };

    if (JS_SetPropertyFunctionList(ctx, iter_proto, iter_methods, sizeof(iter_methods) / sizeof(*iter_methods)) < 0 ||
        JS_SetPropertyFunctionList(ctx, proto, methods, sizeof(methods) / sizeof(*methods)) < 0 ||
        JS_SetConstructor(ctx, ctor, proto) < 0)
        goto done;

    JSValue entries_fn = JS_GetPropertyStr(ctx, proto, "entries");
    if (JS_IsException(entries_fn) ||
        JS_DefinePropertyValue(ctx, proto, it_atom, entries_fn, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;

    JS_SetClassProto(ctx, params_iter_class, JS_DupValue(ctx, iter_proto));
    JS_SetClassProto(ctx, params_class, JS_DupValue(ctx, proto));

    if (JS_DefinePropertyValueStr(ctx, global, "URLSearchParams", JS_DupValue(ctx, ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;
    rc = 0;

done:
    if (it_atom != JS_ATOM_NULL) JS_FreeAtom(ctx, it_atom);
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
    JS_FreeValue(ctx, iter_proto);
    JS_FreeValue(ctx, base_iter_proto);
    JS_FreeValue(ctx, global);
    return rc;
}
