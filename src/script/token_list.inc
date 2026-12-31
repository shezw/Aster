/* Aster | DOMTokenList native exotic binding | 2026-11-28
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "qjs_modules.h"
#include <string.h>

enum {
    TOKEN_VOCAB_NONE = 0,
    TOKEN_VOCAB_ANCHOR_REL = 1,
    TOKEN_VOCAB_LINK_REL = 2,
    TOKEN_VOCAB_BLOCKING = 3
};

typedef struct {
    JSValue owner;
    AsterNode *node;
    const char *attr;
    uint8_t vocab;
} TokenListObject;

static JSClassID token_list_class;

static bool is_ascii_ws(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}

static bool token_eq(AsterStringView a, const char *b, size_t blen)
{
    return a.length == blen && (!blen || memcmp(a.data, b, blen) == 0);
}

static bool token_contains_ws(const char *s, size_t len)
{
    for (size_t i = 0; i < len; ++i)
        if (is_ascii_ws((unsigned char)s[i])) return true;
    return false;
}

/* Parse unique ordered tokens from an attribute string into `out`.
 * Returns token count; if count exceeds stack_cap, allocates via aster_allocate into *heap_out. */
static size_t parse_unique_tokens(Aster *owner, AsterStringView raw,
                                  AsterStringView *stack_buf, size_t stack_cap,
                                  AsterStringView **heap_out, size_t *cap_out, bool *oom)
{
    *heap_out = NULL;
    *oom = false;
    AsterStringView *list = stack_buf;
    size_t cap = stack_cap, count = 0;
    size_t i = 0;
    while (i < raw.length) {
        while (i < raw.length && is_ascii_ws((unsigned char)raw.data[i])) ++i;
        size_t start = i;
        while (i < raw.length && !is_ascii_ws((unsigned char)raw.data[i])) ++i;
        if (i == start) break;
        AsterStringView tok = {raw.data + start, i - start};
        bool dup = false;
        for (size_t j = 0; j < count; ++j) {
            if (token_eq(list[j], tok.data, tok.length)) { dup = true; break; }
        }
        if (dup) continue;
        if (count == cap) {
            size_t ncap = cap * 2;
            AsterStringView *nl = aster_allocate(owner, ncap * sizeof(*nl));
            if (!nl) { *oom = true; return count; }
            memcpy(nl, list, count * sizeof(*nl));
            if (*heap_out) aster_free(owner, *heap_out);
            *heap_out = nl;
            list = nl;
            cap = ncap;
        }
        list[count++] = tok;
    }
    if (cap_out) *cap_out = cap;
    return count;
}

static AsterStatus commit_tokens(AsterScript *s, AsterNode *node, const char *attr,
                                 bool was_present, const AsterStringView *tokens, size_t count)
{
    if (!count && !was_present) return ASTER_OK;
    HtmlBuffer buf = {0};
    bool ok = true;
    for (size_t i = 0; i < count && ok; ++i) {
        if (i > 0) ok = html_buffer_cp(s->owner, &buf, ' ');
        if (ok) ok = html_buffer_append(s->owner, &buf, tokens[i].data, tokens[i].length);
    }
    AsterStatus st = ok ? aster_node_set_attribute(node, attr, html_string(&buf), buf.length) : ASTER_NOMEM;
    html_buffer_free(s->owner, &buf);
    if (st == ASTER_OK) {
        if (s->custom_head) script_custom_flush(s);
        st = script_sync(s);
    }
    return st;
}

static TokenListObject *token_list_receiver(JSContext *ctx, JSValueConst self)
{
    return JS_GetOpaque2(ctx, self, token_list_class);
}

static void token_list_finalize(JSRuntime *rt, JSValue val)
{
    TokenListObject *t = JS_GetOpaque(val, token_list_class);
    if (!t) return;
    JS_FreeValueRT(rt, t->owner);
    js_free_rt(rt, t);
}

static void token_list_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    TokenListObject *t = JS_GetOpaque(val, token_list_class);
    if (t) JS_MarkValue(rt, t->owner, mark);
}

static int token_list_get_own(JSContext *ctx, JSPropertyDescriptor *desc, JSValueConst obj, JSAtom prop)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx <= 0) return is_idx;
    TokenListObject *t = JS_GetOpaque(obj, token_list_class);
    if (!t) return 0;
    AsterNode *n = t->node;
    if (!n) return 0;
    AsterStringView raw = aster_node_attribute(n, t->attr, NULL);
    AsterStringView stack[64], *heap = NULL;
    bool oom = false;
    size_t count = parse_unique_tokens(n->document->owner, raw, stack, 64, &heap, NULL, &oom);
    AsterStringView *list = heap ? heap : stack;
    int ret = 0;
    if (oom) { JS_ThrowOutOfMemory(ctx); ret = -1; }
    else if (idx < count) {
        ret = 1;
        if (desc) {
            JSValue v = JS_NewStringLen(ctx, list[idx].data, list[idx].length);
            if (JS_IsException(v)) ret = -1;
            else *desc = (JSPropertyDescriptor){
                .flags = JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE,
                .value = v, .getter = JS_UNDEFINED, .setter = JS_UNDEFINED
            };
        }
    }
    if (heap) aster_free(n->document->owner, heap);
    return ret;
}

static int token_list_own_names(JSContext *ctx, JSPropertyEnum **out, uint32_t *plen, JSValueConst obj)
{
    *out = NULL; *plen = 0;
    TokenListObject *t = JS_GetOpaque(obj, token_list_class);
    if (!t) return 0;
    AsterNode *n = t->node;
    if (!n) return 0;
    AsterStringView raw = aster_node_attribute(n, t->attr, NULL);
    AsterStringView stack[64], *heap = NULL;
    bool oom = false;
    size_t count = parse_unique_tokens(n->document->owner, raw, stack, 64, &heap, NULL, &oom);
    if (heap) aster_free(n->document->owner, heap);
    if (oom) { JS_ThrowOutOfMemory(ctx); return -1; }
    if (!count) return 0;
    JSPropertyEnum *tab = js_malloc(ctx, count * sizeof(*tab));
    if (!tab) return -1;
    for (uint32_t i = 0; i < (uint32_t)count; ++i) {
        tab[i] = (JSPropertyEnum){.is_enumerable = true, .atom = JS_NewAtomUInt32(ctx, i)};
        if (tab[i].atom == JS_ATOM_NULL) {
            for (uint32_t j = 0; j < i; ++j) JS_FreeAtom(ctx, tab[j].atom);
            js_free(ctx, tab);
            return -1;
        }
    }
    *out = tab;
    *plen = (uint32_t)count;
    return 0;
}

static int token_list_define(JSContext *ctx, JSValueConst obj, JSAtom prop, JSValueConst val,
                             JSValueConst getter, JSValueConst setter, int flags)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    if (is_idx) return aster_qjs_readonly_property(ctx, flags, prop);
    return JS_DefineProperty(ctx, obj, prop, val, getter, setter, flags | JS_PROP_NO_EXOTIC);
}

static int token_list_delete(JSContext *ctx, JSValueConst obj, JSAtom prop)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx <= 0) return is_idx < 0 ? -1 : 1;
    TokenListObject *t = JS_GetOpaque(obj, token_list_class);
    AsterNode *n = t ? script_node(ctx, t->owner) : NULL;
    if (!n) return 1;
    AsterStringView raw = aster_node_attribute(n, t->attr, NULL);
    AsterStringView stack[64], *heap = NULL;
    bool oom = false;
    size_t count = parse_unique_tokens(n->document->owner, raw, stack, 64, &heap, NULL, &oom);
    if (heap) aster_free(n->document->owner, heap);
    if (oom) { JS_ThrowOutOfMemory(ctx); return -1; }
    return idx >= count;
}

static int token_list_prevent_extensions(JSContext *ctx, JSValueConst obj)
{
    (void)ctx; (void)obj;
    return 0;
}

static JSClassExoticMethods token_list_exotic = {
    .get_own_property = token_list_get_own,
    .get_own_property_names = token_list_own_names,
    .define_own_property = token_list_define,
    .delete_property = token_list_delete,
    .prevent_extensions = token_list_prevent_extensions
};

static JSValue token_list_value_get(JSContext *ctx, JSValueConst self)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    AsterNode *n = t->node;
    if (!n) return JS_EXCEPTION;
    AsterStringView raw = aster_node_attribute(n, t->attr, NULL);
    return JS_NewStringLen(ctx, raw.data ? raw.data : "", raw.length);
}

static JSValue token_list_value_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    AsterNode *n = t->node;
    if (!n) return JS_EXCEPTION;
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, val);
    if (!text) return JS_EXCEPTION;
    AsterScript *s = script_context(ctx);
    AsterStatus st = aster_node_set_attribute(n, t->attr, text, len);
    JS_FreeCString(ctx, text);
    if (st == ASTER_OK) {
        if (s->custom_head) script_custom_flush(s);
        st = script_sync(s);
    }
    return script_status(ctx, st);
}

static JSValue token_list_to_string(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    return token_list_value_get(ctx, self);
}

static JSValue token_list_length_get(JSContext *ctx, JSValueConst self)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    AsterNode *n = t->node;
    if (!n) return JS_EXCEPTION;
    AsterStringView raw = aster_node_attribute(n, t->attr, NULL);
    AsterStringView stack[64], *heap = NULL;
    bool oom = false;
    size_t count = parse_unique_tokens(n->document->owner, raw, stack, 64, &heap, NULL, &oom);
    if (heap) aster_free(n->document->owner, heap);
    if (oom) return JS_ThrowOutOfMemory(ctx);
    return JS_NewUint32(ctx, (uint32_t)count);
}

static JSValue token_list_item(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Index required");
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0) return JS_EXCEPTION;
    AsterNode *n = t->node;
    if (!n) return JS_EXCEPTION;
    AsterStringView raw = aster_node_attribute(n, t->attr, NULL);
    AsterStringView stack[64], *heap = NULL;
    bool oom = false;
    size_t count = parse_unique_tokens(n->document->owner, raw, stack, 64, &heap, NULL, &oom);
    AsterStringView *list = heap ? heap : stack;
    JSValue res = oom ? JS_ThrowOutOfMemory(ctx) :
        (idx < count ? JS_NewStringLen(ctx, list[idx].data, list[idx].length) : JS_NULL);
    if (heap) aster_free(n->document->owner, heap);
    return res;
}

static JSValue token_list_contains(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Token required");
    size_t tlen = 0;
    const char *tok = JS_ToCStringLen(ctx, &tlen, argv[0]);
    if (!tok) return JS_EXCEPTION;
    if (!tlen || token_contains_ws(tok, tlen)) {
        JS_FreeCString(ctx, tok);
        return JS_FALSE;
    }
    AsterNode *n = t->node;
    if (!n) { JS_FreeCString(ctx, tok); return JS_EXCEPTION; }
    AsterStringView raw = aster_node_attribute(n, t->attr, NULL);
    bool found = false;
    size_t i = 0;
    while (i < raw.length) {
        while (i < raw.length && is_ascii_ws((unsigned char)raw.data[i])) ++i;
        size_t start = i;
        while (i < raw.length && !is_ascii_ws((unsigned char)raw.data[i])) ++i;
        if (i - start == tlen && memcmp(raw.data + start, tok, tlen) == 0) { found = true; break; }
    }
    JS_FreeCString(ctx, tok);
    return JS_NewBool(ctx, found);
}

static JSValue check_token_str(JSContext *ctx, const char *s, size_t len)
{
    if (!len) return script_dom_error(ctx, "SyntaxError", "Token is empty");
    if (token_contains_ws(s, len))
        return script_dom_error(ctx, "InvalidCharacterError", "Token contains whitespace");
    return JS_UNDEFINED;
}

static JSValue token_list_add(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    AsterNode *n = t->node;
    if (!n) return JS_EXCEPTION;
    Aster *owner = n->document->owner;
    const char *arg_stack[16];
    size_t len_stack[16];
    const char **arg_strs = argc <= 16 ? arg_stack : aster_allocate(owner, (size_t)argc * sizeof(*arg_strs));
    size_t *arg_lens = argc <= 16 ? len_stack : aster_allocate(owner, (size_t)argc * sizeof(*arg_lens));
    if (!arg_strs || !arg_lens) {
        if (arg_strs && arg_strs != arg_stack) aster_free(owner, arg_strs);
        if (arg_lens && arg_lens != len_stack) aster_free(owner, arg_lens);
        return JS_ThrowOutOfMemory(ctx);
    }
    int parsed = 0;
    JSValue res = JS_UNDEFINED;
    for (; parsed < argc; ++parsed) {
        arg_strs[parsed] = JS_ToCStringLen(ctx, &arg_lens[parsed], argv[parsed]);
        if (!arg_strs[parsed]) { res = JS_EXCEPTION; goto cleanup_args; }
    }
    for (int i = 0; i < argc; ++i) {
        res = check_token_str(ctx, arg_strs[i], arg_lens[i]);
        if (JS_IsException(res)) goto cleanup_args;
    }
    bool present = false;
    AsterStringView raw = aster_node_attribute(n, t->attr, &present);
    AsterStringView stack[64], *heap = NULL;
    size_t cap = 64;
    bool oom = false;
    size_t count = parse_unique_tokens(owner, raw, stack, 64, &heap, &cap, &oom);
    AsterStringView *list = heap ? heap : stack;
    if (oom) { res = JS_ThrowOutOfMemory(ctx); goto cleanup_list; }
    for (int i = 0; i < argc; ++i) {
        bool dup = false;
        for (size_t j = 0; j < count; ++j)
            if (token_eq(list[j], arg_strs[i], arg_lens[i])) { dup = true; break; }
        if (dup) continue;
        if (count == cap) {
            size_t ncap = cap * 2;
            AsterStringView *nl = aster_allocate(owner, ncap * sizeof(*nl));
            if (!nl) { res = JS_ThrowOutOfMemory(ctx); goto cleanup_list; }
            memcpy(nl, list, count * sizeof(*nl));
            if (heap) aster_free(owner, heap);
            heap = nl; list = nl; cap = ncap;
        }
        list[count++] = (AsterStringView){arg_strs[i], arg_lens[i]};
    }
    res = script_status(ctx, commit_tokens(script_context(ctx), n, t->attr, present, list, count));
cleanup_list:
    if (heap) aster_free(owner, heap);
cleanup_args:
    for (int i = 0; i < parsed; ++i) JS_FreeCString(ctx, arg_strs[i]);
    if (arg_strs != arg_stack) aster_free(owner, arg_strs);
    if (arg_lens != len_stack) aster_free(owner, arg_lens);
    return res;
}

static JSValue token_list_remove(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    AsterNode *n = t->node;
    if (!n) return JS_EXCEPTION;
    Aster *owner = n->document->owner;
    const char *arg_stack[16];
    size_t len_stack[16];
    const char **arg_strs = argc <= 16 ? arg_stack : aster_allocate(owner, (size_t)argc * sizeof(*arg_strs));
    size_t *arg_lens = argc <= 16 ? len_stack : aster_allocate(owner, (size_t)argc * sizeof(*arg_lens));
    if (!arg_strs || !arg_lens) {
        if (arg_strs && arg_strs != arg_stack) aster_free(owner, arg_strs);
        if (arg_lens && arg_lens != len_stack) aster_free(owner, arg_lens);
        return JS_ThrowOutOfMemory(ctx);
    }
    int parsed = 0;
    JSValue res = JS_UNDEFINED;
    for (; parsed < argc; ++parsed) {
        arg_strs[parsed] = JS_ToCStringLen(ctx, &arg_lens[parsed], argv[parsed]);
        if (!arg_strs[parsed]) { res = JS_EXCEPTION; goto cleanup_args; }
    }
    for (int i = 0; i < argc; ++i) {
        res = check_token_str(ctx, arg_strs[i], arg_lens[i]);
        if (JS_IsException(res)) goto cleanup_args;
    }
    bool present = false;
    AsterStringView raw = aster_node_attribute(n, t->attr, &present);
    AsterStringView stack[64], *heap = NULL;
    bool oom = false;
    size_t count = parse_unique_tokens(owner, raw, stack, 64, &heap, NULL, &oom);
    AsterStringView *list = heap ? heap : stack;
    if (oom) { res = JS_ThrowOutOfMemory(ctx); goto cleanup_list; }
    size_t out = 0;
    for (size_t i = 0; i < count; ++i) {
        bool drop = false;
        for (int j = 0; j < argc; ++j)
            if (token_eq(list[i], arg_strs[j], arg_lens[j])) { drop = true; break; }
        if (!drop) list[out++] = list[i];
    }
    res = script_status(ctx, commit_tokens(script_context(ctx), n, t->attr, present, list, out));
cleanup_list:
    if (heap) aster_free(owner, heap);
cleanup_args:
    for (int i = 0; i < parsed; ++i) JS_FreeCString(ctx, arg_strs[i]);
    if (arg_strs != arg_stack) aster_free(owner, arg_strs);
    if (arg_lens != len_stack) aster_free(owner, arg_lens);
    return res;
}

static JSValue token_list_toggle(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Token required");
    size_t tlen = 0;
    const char *tok = JS_ToCStringLen(ctx, &tlen, argv[0]);
    if (!tok) return JS_EXCEPTION;
    bool has_force = argc >= 2 && !JS_IsUndefined(argv[1]);
    bool force = has_force ? JS_ToBool(ctx, argv[1]) != 0 : false;
    JSValue vres = check_token_str(ctx, tok, tlen);
    if (JS_IsException(vres)) { JS_FreeCString(ctx, tok); return vres; }
    AsterNode *n = t->node;
    if (!n) { JS_FreeCString(ctx, tok); return JS_EXCEPTION; }
    Aster *owner = n->document->owner;
    bool present = false;
    AsterStringView raw = aster_node_attribute(n, t->attr, &present);
    AsterStringView stack[64], *heap = NULL;
    size_t cap = 64;
    bool oom = false;
    size_t count = parse_unique_tokens(owner, raw, stack, 64, &heap, &cap, &oom);
    AsterStringView *list = heap ? heap : stack;
    JSValue res = JS_FALSE;
    if (oom) { res = JS_ThrowOutOfMemory(ctx); goto done; }
    size_t idx = count;
    for (size_t i = 0; i < count; ++i)
        if (token_eq(list[i], tok, tlen)) { idx = i; break; }
    if (idx < count) {
        if (!has_force || !force) {
            for (size_t i = idx + 1; i < count; ++i) list[i - 1] = list[i];
            --count;
            AsterStatus st = commit_tokens(script_context(ctx), n, t->attr, present, list, count);
            res = st == ASTER_OK ? JS_FALSE : script_status(ctx, st);
        } else {
            res = JS_TRUE;
        }
    } else if (!has_force || force) {
        if (count == cap) {
            size_t ncap = cap * 2;
            AsterStringView *nl = aster_allocate(owner, ncap * sizeof(*nl));
            if (!nl) { res = JS_ThrowOutOfMemory(ctx); goto done; }
            memcpy(nl, list, count * sizeof(*nl));
            if (heap) aster_free(owner, heap);
            heap = nl; list = nl;
        }
        list[count++] = (AsterStringView){tok, tlen};
        AsterStatus st = commit_tokens(script_context(ctx), n, t->attr, present, list, count);
        res = st == ASTER_OK ? JS_TRUE : script_status(ctx, st);
    } else {
        res = JS_FALSE;
    }
done:
    if (heap) aster_free(owner, heap);
    JS_FreeCString(ctx, tok);
    return res;
}

static JSValue token_list_replace(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Two tokens required");
    size_t old_len = 0, new_len = 0;
    const char *old_s = JS_ToCStringLen(ctx, &old_len, argv[0]);
    if (!old_s) return JS_EXCEPTION;
    const char *new_s = JS_ToCStringLen(ctx, &new_len, argv[1]);
    if (!new_s) { JS_FreeCString(ctx, old_s); return JS_EXCEPTION; }
    JSValue vres = check_token_str(ctx, old_s, old_len);
    if (JS_IsException(vres)) { JS_FreeCString(ctx, old_s); JS_FreeCString(ctx, new_s); return vres; }
    vres = check_token_str(ctx, new_s, new_len);
    if (JS_IsException(vres)) { JS_FreeCString(ctx, old_s); JS_FreeCString(ctx, new_s); return vres; }
    AsterNode *n = t->node;
    if (!n) { JS_FreeCString(ctx, old_s); JS_FreeCString(ctx, new_s); return JS_EXCEPTION; }
    Aster *owner = n->document->owner;
    bool present = false;
    AsterStringView raw = aster_node_attribute(n, t->attr, &present);
    AsterStringView stack[64], *heap = NULL;
    bool oom = false;
    size_t count = parse_unique_tokens(owner, raw, stack, 64, &heap, NULL, &oom);
    AsterStringView *list = heap ? heap : stack;
    JSValue res = JS_FALSE;
    if (oom) { res = JS_ThrowOutOfMemory(ctx); goto done; }
    size_t idx = count, other = count;
    for (size_t i = 0; i < count; ++i) {
        if (idx == count && token_eq(list[i], old_s, old_len)) idx = i;
        if (other == count && token_eq(list[i], new_s, new_len)) other = i;
    }
    if (idx < count) {
        if (other < count && other != idx) {
            size_t first = idx < other ? idx : other;
            size_t second = idx < other ? other : idx;
            list[first] = (AsterStringView){new_s, new_len};
            for (size_t i = second + 1; i < count; ++i) list[i - 1] = list[i];
            --count;
        } else {
            list[idx] = (AsterStringView){new_s, new_len};
        }
        AsterStatus st = commit_tokens(script_context(ctx), n, t->attr, present, list, count);
        res = st == ASTER_OK ? JS_TRUE : script_status(ctx, st);
    }
done:
    if (heap) aster_free(owner, heap);
    JS_FreeCString(ctx, old_s);
    JS_FreeCString(ctx, new_s);
    return res;
}

static JSValue token_list_supports(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    TokenListObject *t = token_list_receiver(ctx, self);
    if (!t) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Token required");
    size_t len = 0;
    const char *tok = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!tok) return JS_EXCEPTION;
    if (t->vocab == TOKEN_VOCAB_NONE) {
        JS_FreeCString(ctx, tok);
        return JS_ThrowTypeError(ctx, "Attribute has no supported-token vocabulary");
    }
    static const char *const anchor_vocab[] = {"noopener", "noreferrer", "opener", NULL};
    static const char *const link_vocab[] = {"stylesheet", "modulepreload", NULL};
    const char *const *vocab = t->vocab == TOKEN_VOCAB_ANCHOR_REL ? anchor_vocab :
                               t->vocab == TOKEN_VOCAB_LINK_REL ? link_vocab : NULL;
    bool ok = false;
    if (vocab) {
        for (size_t k = 0; vocab[k]; ++k) {
            size_t vlen = strlen(vocab[k]);
            if (vlen != len) continue;
            bool eq = true;
            for (size_t i = 0; i < len; ++i) {
                unsigned char c = (unsigned char)tok[i];
                if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
                if (c != (unsigned char)vocab[k][i]) { eq = false; break; }
            }
            if (eq) { ok = true; break; }
        }
    }
    JS_FreeCString(ctx, tok);
    return JS_NewBool(ctx, ok);
}

static JSValue create_token_list_obj(JSContext *ctx, JSValueConst owner, const char *attr, uint8_t vocab)
{
    JSValue obj = JS_NewObjectClass(ctx, token_list_class);
    if (JS_IsException(obj)) return obj;
    TokenListObject *t = js_malloc(ctx, sizeof(*t));
    if (!t) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    t->owner = JS_DupValue(ctx, owner);
    t->node = script_node(ctx, owner);
    t->attr = attr;
    t->vocab = vocab;
    JS_SetOpaque(obj, t);
    return obj;
}

enum {
    TL_CLASSLIST = 0, TL_PART, TL_ANCHOR_REL, TL_AREA_REL, TL_LINK_REL, TL_LINK_SIZES, TL_LINK_BLOCKING, TL_SCRIPT_BLOCKING
};

static JSValue element_token_list_get(JSContext *ctx, JSValueConst self, int kind)
{
    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return JS_EXCEPTION;
    AsterNode *n = b->node;
    bool valid = false;
    const char *attr = "class";
    uint8_t vocab = TOKEN_VOCAB_NONE;
    const char *cache_key = NULL;
    switch (kind) {
    case TL_CLASSLIST: valid = n->type == ASTER_NODE_ELEMENT; attr = "class"; break;
    case TL_PART: valid = n->type == ASTER_NODE_ELEMENT; attr = "part"; cache_key = "_tl_part"; break;
    case TL_ANCHOR_REL: valid = dom_is(n, "a"); attr = "rel"; vocab = TOKEN_VOCAB_ANCHOR_REL; cache_key = "_tl_rel"; break;
    case TL_AREA_REL: valid = dom_is(n, "area"); attr = "rel"; vocab = TOKEN_VOCAB_ANCHOR_REL; cache_key = "_tl_rel"; break;
    case TL_LINK_REL: valid = dom_is(n, "link"); attr = "rel"; vocab = TOKEN_VOCAB_LINK_REL; cache_key = "_tl_rel"; break;
    case TL_LINK_SIZES: valid = dom_is(n, "link"); attr = "sizes"; cache_key = "_tl_sizes"; break;
    case TL_LINK_BLOCKING: valid = dom_is(n, "link"); attr = "blocking"; vocab = TOKEN_VOCAB_BLOCKING; cache_key = "_tl_blk"; break;
    case TL_SCRIPT_BLOCKING: valid = dom_is(n, "script"); attr = "blocking"; vocab = TOKEN_VOCAB_BLOCKING; cache_key = "_tl_blk"; break;
    }
    if (!valid) return JS_ThrowTypeError(ctx, "Illegal DOMTokenList receiver");
    if (kind == TL_CLASSLIST) {
        if (!JS_IsUndefined(b->class_list)) return JS_DupValue(ctx, b->class_list);
        JSValue obj = create_token_list_obj(ctx, self, attr, vocab);
        if (JS_IsException(obj)) return obj;
        b->class_list = obj;
        return JS_DupValue(ctx, obj);
    }
    if (JS_IsUndefined(b->state)) {
        b->state = JS_NewArray(ctx);
        if (JS_IsException(b->state)) { b->state = JS_UNDEFINED; return JS_EXCEPTION; }
    }
    JSValue cached = JS_GetPropertyStr(ctx, b->state, cache_key);
    if (!JS_IsUndefined(cached)) return cached;
    JSValue obj = create_token_list_obj(ctx, self, attr, vocab);
    if (JS_IsException(obj)) return obj;
    if (JS_SetPropertyStr(ctx, b->state, cache_key, JS_DupValue(ctx, obj)) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue element_token_list_set(JSContext *ctx, JSValueConst self, JSValueConst val, int kind)
{
    JSValue list = element_token_list_get(ctx, self, kind);
    if (JS_IsException(list)) return list;
    JSValue res = token_list_value_set(ctx, list, val);
    JS_FreeValue(ctx, list);
    return res;
}
