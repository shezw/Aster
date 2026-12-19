/* Aster | DOMStringMap native exotic binding | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include <string.h>

typedef struct {
    JSValue owner;
} DatasetObject;

static JSClassID dataset_class;

static bool lower(unsigned char c) { return c >= 'a' && c <= 'z'; }
static bool upper(unsigned char c) { return c >= 'A' && c <= 'Z'; }

static bool atom_is_string(JSContext *ctx, JSAtom atom)
{
    JSValue v = JS_AtomToValue(ctx, atom);
    bool is_str = JS_IsString(v);
    JS_FreeValue(ctx, v);
    return is_str;
}

static unsigned char name_byte(const DomAttribute *attr, size_t i)
{
    size_t prefix = attr->prefix.length;
    if (!prefix) return (unsigned char)attr->name.data[i];
    if (i < prefix) return (unsigned char)attr->prefix.data[i];
    return i == prefix ? ':' : (unsigned char)attr->name.data[i - prefix - 1];
}

static bool property_key(const DomAttribute *attr, const AsterStringView *wanted,
                         char *output, size_t *key_length)
{
    size_t length = attr->name.length + (attr->prefix.length ? attr->prefix.length + 1 : 0);
    if (length < 5) return false;
    for (size_t i = 0; i < 5; ++i)
        if (name_byte(attr, i) != (unsigned char)"data-"[i]) return false;
    size_t count = 0;
    for (size_t i = 5; i < length; ++i) {
        unsigned char c = name_byte(attr, i);
        if (upper(c)) return false;
        if (c == '-' && i + 1 < length && lower(name_byte(attr, i + 1)))
            c = (unsigned char)(name_byte(attr, ++i) - ('a' - 'A'));
        if (wanted && (count >= wanted->length || c != (unsigned char)wanted->data[count])) return false;
        if (output) output[count] = (char)c;
        ++count;
    }
    if (key_length) *key_length = count;
    return !wanted || count == wanted->length;
}

static const DomAttribute *find_dataset_attr(AsterNode *node, AsterStringView key, size_t *index_out)
{
    for (size_t i = 0; i < node->attribute_count; ++i) {
        const DomAttribute *attr = &node->attributes[i];
        if (property_key(attr, &key, NULL, NULL)) {
            if (index_out) *index_out = i;
            return attr;
        }
    }
    return NULL;
}

static int write_dataset_value(JSContext *ctx, AsterNode *node, AsterStringView key, JSValueConst value)
{
    if (node->document->owner->closed) { script_status(ctx, ASTER_CLOSED); return -1; }
    for (size_t i = 1; i < key.length; ++i) {
        if (key.data[i - 1] == '-' && lower((unsigned char)key.data[i])) {
            script_dom_error(ctx, "SyntaxError", "Hyphen before lowercase letter in dataset key");
            return -1;
        }
    }
    Aster *owner = node->document->owner;
    HtmlBuffer name = {0};
    bool ok = html_buffer_append(owner, &name, "data-", 5);
    for (size_t i = 0; ok && i < key.length; ++i) {
        char c = key.data[i];
        if (upper((unsigned char)c)) {
            ok = html_buffer_cp(owner, &name, '-');
            c = (char)(c + ('a' - 'A'));
        }
        if (ok) ok = html_buffer_append(owner, &name, &c, 1);
    }
    int ret = -1;
    if (!ok) {
        JS_ThrowOutOfMemory(ctx);
    } else if (!dom_local_name(name.data, name.length, true)) {
        script_dom_error(ctx, "InvalidCharacterError", "Invalid data attribute name");
    } else {
        size_t length = 0;
        const char *text = JS_ToCStringLen(ctx, &length, value);
        if (text) {
            AsterStatus status = dom_attribute(node, ASTER_NS_NONE, NULL, name.data, text, length);
            JS_FreeCString(ctx, text);
            if (status == ASTER_OK) {
                script_custom_flush(script_context(ctx));
                status = script_sync(script_context(ctx));
            }
            if (status == ASTER_OK) ret = 1;
            else script_status(ctx, status);
        }
    }
    html_buffer_free(owner, &name);
    return ret;
}

static void dataset_finalize(JSRuntime *rt, JSValue obj)
{
    DatasetObject *d = JS_GetOpaque(obj, dataset_class);
    if (!d) return;
    JS_FreeValueRT(rt, d->owner);
    js_free_rt(rt, d);
}

static void dataset_mark(JSRuntime *rt, JSValueConst obj, JS_MarkFunc *mark)
{
    DatasetObject *d = JS_GetOpaque(obj, dataset_class);
    if (d) JS_MarkValue(rt, d->owner, mark);
}

static AsterNode *dataset_node(JSContext *ctx, JSValueConst obj)
{
    DatasetObject *d = JS_GetOpaque(obj, dataset_class);
    return d ? script_node(ctx, d->owner) : NULL;
}

static int dataset_get_own(JSContext *ctx, JSPropertyDescriptor *desc, JSValueConst obj, JSAtom prop)
{
    if (!atom_is_string(ctx, prop)) return 0;
    AsterNode *node = dataset_node(ctx, obj);
    if (!node) return 0;
    if (node->document->owner->closed) { script_status(ctx, ASTER_CLOSED); return -1; }
    JSValue key_val = JS_AtomToString(ctx, prop);
    if (JS_IsException(key_val)) return -1;
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, key_val);
    JS_FreeValue(ctx, key_val);
    if (!text) return -1;
    const DomAttribute *attr = find_dataset_attr(node, (AsterStringView){text, len}, NULL);
    JS_FreeCString(ctx, text);
    if (!attr) return 0;
    if (desc) {
        JSValue val = JS_NewStringLen(ctx, html_string(&attr->value), attr->value.length);
        if (JS_IsException(val)) return -1;
        *desc = (JSPropertyDescriptor){
            .flags = JS_PROP_C_W_E,
            .value = val, .getter = JS_UNDEFINED, .setter = JS_UNDEFINED
        };
    }
    return 1;
}

static int dataset_own_names(JSContext *ctx, JSPropertyEnum **out, uint32_t *plen, JSValueConst obj)
{
    *out = NULL; *plen = 0;
    AsterNode *node = dataset_node(ctx, obj);
    if (!node) return 0;
    if (node->document->owner->closed) { script_status(ctx, ASTER_CLOSED); return -1; }
    Aster *owner = node->document->owner;
    JSPropertyEnum *tab = NULL;
    uint32_t count = 0, cap = 0;
    char scratch[96];
    for (size_t i = 0; i < node->attribute_count; ++i) {
        size_t size = 0;
        const DomAttribute *attr = &node->attributes[i];
        if (!property_key(attr, NULL, NULL, &size)) continue;
        char *key = size <= sizeof(scratch) ? scratch : aster_allocate(owner, size);
        if (!key) { JS_ThrowOutOfMemory(ctx); goto fail; }
        property_key(attr, NULL, key, NULL);
        JSAtom atom = JS_NewAtomLen(ctx, key, size);
        if (key != scratch) aster_free(owner, key);
        if (atom == JS_ATOM_NULL) goto fail;
        bool dup = false;
        for (uint32_t j = 0; j < count; ++j) {
            if (tab[j].atom == atom) { dup = true; break; }
        }
        if (dup) { JS_FreeAtom(ctx, atom); continue; }
        if (count == cap) {
            uint32_t ncap = cap ? cap * 2 : 8;
            JSPropertyEnum *ntab = js_realloc(ctx, tab, (size_t)ncap * sizeof(*ntab));
            if (!ntab) { JS_FreeAtom(ctx, atom); goto fail; }
            tab = ntab;
            cap = ncap;
        }
        tab[count++] = (JSPropertyEnum){.is_enumerable = true, .atom = atom};
    }
    *out = tab;
    *plen = count;
    return 0;
fail:
    for (uint32_t j = 0; j < count; ++j) JS_FreeAtom(ctx, tab[j].atom);
    js_free(ctx, tab);
    return -1;
}

static int dataset_set_prop(JSContext *ctx, JSValueConst obj, JSAtom prop, JSValueConst value,
                            JSValueConst receiver, int flags)
{
    bool is_str = atom_is_string(ctx, prop);
    bool same_receiver = JS_IsObject(receiver) && JS_VALUE_GET_PTR(receiver) == JS_VALUE_GET_PTR(obj);
    AsterNode *node = dataset_node(ctx, obj);
    if (!node) return -1;
    if (is_str && same_receiver) {
        JSValue key_val = JS_AtomToString(ctx, prop);
        if (JS_IsException(key_val)) return -1;
        size_t len = 0;
        const char *text = JS_ToCStringLen(ctx, &len, key_val);
        JS_FreeValue(ctx, key_val);
        if (!text) return -1;
        int ret = write_dataset_value(ctx, node, (AsterStringView){text, len}, value);
        JS_FreeCString(ctx, text);
        return ret;
    }
    if (!is_str) {
        if (same_receiver)
            return JS_DefinePropertyValue(ctx, obj, prop, JS_DupValue(ctx, value),
                                          JS_PROP_C_W_E | JS_PROP_NO_EXOTIC | (flags & JS_PROP_THROW));
    }
    if (!JS_IsObject(receiver)) {
        if (flags & JS_PROP_THROW) return aster_qjs_readonly_property(ctx, flags, prop);
        return 0;
    }
    JSPropertyDescriptor rdesc;
    int has = JS_GetOwnProperty(ctx, &rdesc, receiver, prop);
    if (has < 0) return -1;
    if (has) {
        bool writable = (rdesc.flags & JS_PROP_WRITABLE) != 0;
        bool is_accessor = (rdesc.flags & JS_PROP_GETSET) != 0;
        JS_FreeValue(ctx, rdesc.value);
        JS_FreeValue(ctx, rdesc.getter);
        JS_FreeValue(ctx, rdesc.setter);
        if (is_accessor)
            return JS_SetProperty(ctx, receiver, prop, JS_DupValue(ctx, value));
        if (!writable) {
            if (flags & JS_PROP_THROW) return aster_qjs_readonly_property(ctx, flags, prop);
            return 0;
        }
        return JS_DefineProperty(ctx, receiver, prop, value, JS_UNDEFINED, JS_UNDEFINED,
                                 JS_PROP_HAS_VALUE | (flags & JS_PROP_THROW));
    }
    return JS_DefineProperty(ctx, receiver, prop, value, JS_UNDEFINED, JS_UNDEFINED,
                             JS_PROP_HAS_VALUE | JS_PROP_HAS_WRITABLE | JS_PROP_HAS_ENUMERABLE |
                             JS_PROP_HAS_CONFIGURABLE | JS_PROP_C_W_E | (flags & JS_PROP_THROW));
}

static int dataset_define_prop(JSContext *ctx, JSValueConst obj, JSAtom prop, JSValueConst value,
                               JSValueConst getter, JSValueConst setter, int flags)
{
    if (!atom_is_string(ctx, prop))
        return JS_DefineProperty(ctx, obj, prop, value, getter, setter, flags | JS_PROP_NO_EXOTIC);
    if ((flags & (JS_PROP_HAS_GET | JS_PROP_HAS_SET)) ||
        ((flags & JS_PROP_HAS_CONFIGURABLE) && !(flags & JS_PROP_CONFIGURABLE)))
        return aster_qjs_readonly_property(ctx, flags, prop);
    AsterNode *node = dataset_node(ctx, obj);
    if (!node) return -1;
    JSValue key_val = JS_AtomToString(ctx, prop);
    if (JS_IsException(key_val)) return -1;
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, key_val);
    JS_FreeValue(ctx, key_val);
    if (!text) return -1;
    JSValue val = (flags & JS_PROP_HAS_VALUE) ? value : JS_UNDEFINED;
    int ret = write_dataset_value(ctx, node, (AsterStringView){text, len}, val);
    JS_FreeCString(ctx, text);
    return ret;
}

static int dataset_delete_prop(JSContext *ctx, JSValueConst obj, JSAtom prop)
{
    if (!atom_is_string(ctx, prop)) return 1;
    AsterNode *node = dataset_node(ctx, obj);
    if (!node) return 1;
    if (node->document->owner->closed) { script_status(ctx, ASTER_CLOSED); return -1; }
    JSValue key_val = JS_AtomToString(ctx, prop);
    if (JS_IsException(key_val)) return -1;
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, key_val);
    JS_FreeValue(ctx, key_val);
    if (!text) return -1;
    size_t idx = 0;
    const DomAttribute *attr = find_dataset_attr(node, (AsterStringView){text, len}, &idx);
    JS_FreeCString(ctx, text);
    if (!attr) return 1;
    AsterStatus status = dom_remove_attribute_at(node, idx);
    if (status == ASTER_OK) {
        script_custom_flush(script_context(ctx));
        status = script_sync(script_context(ctx));
    }
    if (status != ASTER_OK) { script_status(ctx, status); return -1; }
    return 1;
}

static int dataset_prevent_extensions(JSContext *ctx, JSValueConst obj)
{
    (void)ctx; (void)obj;
    return 0;
}

static JSClassExoticMethods dataset_exotic = {
    .get_own_property = dataset_get_own,
    .get_own_property_names = dataset_own_names,
    .set_property = dataset_set_prop,
    .define_own_property = dataset_define_prop,
    .delete_property = dataset_delete_prop,
    .prevent_extensions = dataset_prevent_extensions
};

static JSValue illegal_constructor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static JSValue element_dataset_get(JSContext *ctx, JSValueConst self)
{
    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return JS_EXCEPTION;
    AsterNode *node = b->node;
    if (node->type != ASTER_NODE_ELEMENT ||
        !(node->ns == ASTER_NS_HTML || node->ns == ASTER_NS_SVG || node->ns == ASTER_NS_MATHML))
        return JS_ThrowTypeError(ctx, "Expected HTML, SVG or MathML element");
    if (node->document->owner->closed) return script_status(ctx, ASTER_CLOSED);
    if (!JS_IsUndefined(b->dataset)) return JS_DupValue(ctx, b->dataset);
    JSValue obj = JS_NewObjectClass(ctx, dataset_class);
    if (JS_IsException(obj)) return obj;
    DatasetObject *d = js_malloc(ctx, sizeof(*d));
    if (!d) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    d->owner = JS_DupValue(ctx, self);
    JS_SetOpaque(obj, d);
    b->dataset = obj;
    return JS_DupValue(ctx, obj);
}

int script_dataset_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&dataset_class);
    JSClassDef cls = {
        .class_name = "DOMStringMap",
        .finalizer = dataset_finalize,
        .gc_mark = dataset_mark,
        .exotic = &dataset_exotic
    };
    if (script_ensure_class(s->runtime, dataset_class, &cls) < 0) return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, illegal_constructor, "DOMStringMap", 0, JS_CFUNC_constructor, 0);
    int error = -1;
    if (JS_IsException(global) || JS_IsException(proto) || JS_IsException(ctor)) goto done;

    static const JSCFunctionListEntry tag[] = {
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMStringMap", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, proto, tag, 1) < 0 ||
        JS_SetConstructor(ctx, ctor, proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMStringMap", JS_DupValue(ctx, ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;
    JS_SetClassProto(ctx, dataset_class, JS_DupValue(ctx, proto));

    static const JSCFunctionListEntry elem_ds[] = {
        {"dataset", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0,
         .u.getset = {.get.getter = element_dataset_get, .set.setter = NULL}}
    };
    const unsigned protos[3] = {4, 5, 6};
    for (size_t i = 0; i < 3; ++i)
        if (JS_SetPropertyFunctionList(ctx, s->prototypes[protos[i]], elem_ds, 1) < 0) goto done;

    error = 0;
done:
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
    JS_FreeValue(ctx, global);
    return error;
}
