/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    JSValue owner;
} NamedMapObject;

static JSClassID named_map_class;

static JSValue qualified(JSContext *ctx, const char *prefix, const char *name, size_t length)
{
    if (!prefix || !*prefix) return JS_NewStringLen(ctx, name, length);
    AsterScript *s = script_context(ctx);
    HtmlBuffer out = {0};
    bool ok = html_buffer_append(s->owner, &out, prefix, strlen(prefix)) &&
              html_buffer_cp(s->owner, &out, ':') &&
              html_buffer_append(s->owner, &out, name, length);
    JSValue value = ok ? JS_NewStringLen(ctx, out.data, out.length) : JS_ThrowOutOfMemory(ctx);
    html_buffer_free(s->owner, &out);
    return value;
}

static bool attr_has_upper(const DomAttribute *v)
{
    for (size_t i = 0; i < v->prefix.length; ++i) {
        unsigned char c = (unsigned char)v->prefix.data[i];
        if (c >= 'A' && c <= 'Z') return true;
    }
    for (size_t i = 0; i < v->name.length; ++i) {
        unsigned char c = (unsigned char)v->name.data[i];
        if (c >= 'A' && c <= 'Z') return true;
    }
    return false;
}

static bool attr_qname_equals(const DomAttribute *v, const char *key, size_t len)
{
    size_t plen = v->prefix.length;
    size_t total = v->name.length + (plen ? plen + 1 : 0);
    if (total != len) return false;
    if (plen) {
        if (memcmp(v->prefix.data, key, plen) != 0 || key[plen] != ':') return false;
        return !v->name.length || memcmp(v->name.data, key + plen + 1, v->name.length) == 0;
    }
    return !len || memcmp(v->name.data, key, len) == 0;
}

static size_t find_attr_by_name(AsterNode *n, const char *name, size_t length)
{
    if (strlen(name) != length) return n->attribute_count;
    for (size_t i = 0; i < n->attribute_count; ++i) {
        if (dom_attribute_matches(n, &n->attributes[i], name)) return i;
    }
    return n->attribute_count;
}

static size_t find_attr_ns(JSContext *ctx, AsterNode *n, JSValueConst uri_val, const char *name, size_t length, AsterStatus *st_out)
{
    AsterNamespace ns = ASTER_NS_NONE;
    AsterStatus status = ASTER_OK;
    if (!JS_IsNull(uri_val) && !JS_IsUndefined(uri_val)) {
        size_t size = 0;
        const char *uri = JS_ToCStringLen(ctx, &size, uri_val);
        if (!uri) { *st_out = ASTER_INVALID; return SIZE_MAX; }
        status = dom_namespace(n->document, uri, size, false, &ns);
        JS_FreeCString(ctx, uri);
    }
    if (status == ASTER_OK) {
        for (size_t i = 0; i < n->attribute_count; ++i) {
            DomAttribute *v = &n->attributes[i];
            if (v->ns == ns && v->name.length == length && !memcmp(html_string(&v->name), name, length)) {
                *st_out = ASTER_OK;
                return i;
            }
        }
    }
    *st_out = status == ASTER_NOT_FOUND ? ASTER_OK : status;
    return n->attribute_count;
}

static JSValue attr_at(JSContext *ctx, AsterNode *n, size_t index)
{
    if (index >= n->attribute_count) return JS_NULL;
    AsterNode *attr = dom_attribute_node(n, index);
    return attr ? script_wrap(script_context(ctx), attr) : JS_ThrowOutOfMemory(ctx);
}

static AsterNode *map_owner(JSContext *ctx, JSValueConst self)
{
    NamedMapObject *m = JS_GetOpaque2(ctx, self, named_map_class);
    if (!m) return NULL;
    AsterNode *n = script_node(ctx, m->owner);
    if (!n) return NULL;
    if (n->type != ASTER_NODE_ELEMENT) { JS_ThrowTypeError(ctx, "Invalid attribute receiver"); return NULL; }
    if (script_context(ctx)->owner->closed) { script_status(ctx, ASTER_CLOSED); return NULL; }
    return n;
}

static void map_finalize(JSRuntime *rt, JSValue val)
{
    NamedMapObject *m = JS_GetOpaque(val, named_map_class);
    if (!m) return;
    JS_FreeValueRT(rt, m->owner);
    js_free_rt(rt, m);
}

static void map_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    NamedMapObject *m = JS_GetOpaque(val, named_map_class);
    if (m) JS_MarkValue(rt, m->owner, mark);
}

static bool has_proto_prop(JSContext *ctx, JSValueConst obj, JSAtom prop)
{
    JSValue proto = JS_GetPrototype(ctx, obj);
    bool found = false;
    while (JS_IsObject(proto)) {
        int has = JS_GetOwnProperty(ctx, NULL, proto, prop);
        if (has > 0) { found = true; JS_FreeValue(ctx, proto); break; }
        if (has < 0) { JS_FreeValue(ctx, proto); break; }
        JSValue next = JS_GetPrototype(ctx, proto);
        JS_FreeValue(ctx, proto);
        proto = next;
    }
    return found;
}

static size_t map_find_named(JSContext *ctx, AsterNode *n, JSValueConst obj, JSAtom prop)
{
    JSValue key_val = JS_AtomToValue(ctx, prop);
    if (!JS_IsString(key_val)) { JS_FreeValue(ctx, key_val); return n->attribute_count; }
    if (has_proto_prop(ctx, obj, prop)) { JS_FreeValue(ctx, key_val); return n->attribute_count; }
    size_t len = 0;
    const char *key = JS_ToCStringLen(ctx, &len, key_val);
    JS_FreeValue(ctx, key_val);
    if (!key) return SIZE_MAX;
    bool html = dom_html_element(n);
    size_t hit = n->attribute_count;
    for (size_t i = 0; i < n->attribute_count; ++i) {
        const DomAttribute *v = &n->attributes[i];
        if (html && attr_has_upper(v)) continue;
        if (attr_qname_equals(v, key, len)) { hit = i; break; }
    }
    JS_FreeCString(ctx, key);
    return hit;
}

static int map_get_own(JSContext *ctx, JSPropertyDescriptor *desc, JSValueConst obj, JSAtom prop)
{
    NamedMapObject *m = JS_GetOpaque(obj, named_map_class);
    if (!m) return 0;
    AsterNode *n = script_node(ctx, m->owner);
    if (!n || n->type != ASTER_NODE_ELEMENT) return 0;
    if (script_context(ctx)->owner->closed) { script_status(ctx, ASTER_CLOSED); return -1; }
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    size_t hit;
    bool enumerable = false;
    if (is_idx) {
        if (idx >= n->attribute_count) return 0;
        hit = idx;
        enumerable = true;
    } else {
        hit = map_find_named(ctx, n, obj, prop);
        if (hit == SIZE_MAX) return -1;
        if (hit >= n->attribute_count) return 0;
    }
    if (desc) {
        JSValue val = attr_at(ctx, n, hit);
        if (JS_IsException(val)) return -1;
        *desc = (JSPropertyDescriptor){
            .flags = JS_PROP_CONFIGURABLE | (enumerable ? JS_PROP_ENUMERABLE : 0),
            .value = val, .getter = JS_UNDEFINED, .setter = JS_UNDEFINED
        };
    }
    return 1;
}

static int map_own_names(JSContext *ctx, JSPropertyEnum **out, uint32_t *plen, JSValueConst obj)
{
    *out = NULL; *plen = 0;
    NamedMapObject *m = JS_GetOpaque(obj, named_map_class);
    if (!m) return 0;
    AsterNode *n = script_node(ctx, m->owner);
    if (!n || n->type != ASTER_NODE_ELEMENT) return 0;
    if (script_context(ctx)->owner->closed) { script_status(ctx, ASTER_CLOSED); return -1; }
    if (!n->attribute_count) return 0;
    size_t max_count = n->attribute_count * 2;
    JSPropertyEnum *tab = js_malloc(ctx, max_count * sizeof(*tab));
    if (!tab) return -1;
    uint32_t count = 0;
    for (uint32_t i = 0; i < (uint32_t)n->attribute_count; ++i) {
        JSAtom a = JS_NewAtomUInt32(ctx, i);
        if (a == JS_ATOM_NULL) goto fail;
        tab[count++] = (JSPropertyEnum){.is_enumerable = true, .atom = a};
    }
    bool html = dom_html_element(n);
    AsterScript *s = script_context(ctx);
    for (size_t i = 0; i < n->attribute_count; ++i) {
        const DomAttribute *v = &n->attributes[i];
        if (html && attr_has_upper(v)) continue;
        JSAtom atom;
        if (v->prefix.length) {
            HtmlBuffer buf = {0};
            bool ok = html_buffer_append(s->owner, &buf, v->prefix.data, v->prefix.length) &&
                      html_buffer_cp(s->owner, &buf, ':') &&
                      html_buffer_append(s->owner, &buf, html_string(&v->name), v->name.length);
            atom = ok ? JS_NewAtomLen(ctx, buf.data, buf.length) : JS_ATOM_NULL;
            html_buffer_free(s->owner, &buf);
        } else {
            atom = JS_NewAtomLen(ctx, html_string(&v->name), v->name.length);
        }
        if (atom == JS_ATOM_NULL) goto fail;
        bool skip = has_proto_prop(ctx, obj, atom);
        for (uint32_t j = 0; !skip && j < count; ++j)
            if (tab[j].atom == atom) skip = true;
        if (skip) { JS_FreeAtom(ctx, atom); continue; }
        tab[count++] = (JSPropertyEnum){.is_enumerable = false, .atom = atom};
    }
    *out = tab;
    *plen = count;
    return 0;
fail:
    for (uint32_t j = 0; j < count; ++j) JS_FreeAtom(ctx, tab[j].atom);
    js_free(ctx, tab);
    return -1;
}

static int map_define(JSContext *ctx, JSValueConst obj, JSAtom prop, JSValueConst val,
                      JSValueConst getter, JSValueConst setter, int flags)
{
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    if (is_idx) return aster_qjs_readonly_property(ctx, flags, prop);
    NamedMapObject *m = JS_GetOpaque(obj, named_map_class);
    AsterNode *n = m ? script_node(ctx, m->owner) : NULL;
    if (n && n->type == ASTER_NODE_ELEMENT) {
        size_t hit = map_find_named(ctx, n, obj, prop);
        if (hit == SIZE_MAX) return -1;
        if (hit < n->attribute_count) return aster_qjs_readonly_property(ctx, flags, prop);
    }
    return JS_DefineProperty(ctx, obj, prop, val, getter, setter, flags | JS_PROP_NO_EXOTIC);
}

static int map_delete(JSContext *ctx, JSValueConst obj, JSAtom prop)
{
    NamedMapObject *m = JS_GetOpaque(obj, named_map_class);
    AsterNode *n = m ? script_node(ctx, m->owner) : NULL;
    if (!n || n->type != ASTER_NODE_ELEMENT) return 1;
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    if (is_idx) return idx >= n->attribute_count;
    size_t hit = map_find_named(ctx, n, obj, prop);
    if (hit == SIZE_MAX) return -1;
    return hit >= n->attribute_count;
}

static int map_prevent_extensions(JSContext *ctx, JSValueConst obj)
{
    (void)ctx; (void)obj;
    return 0;
}

static JSClassExoticMethods named_map_exotic = {
    .get_own_property = map_get_own,
    .get_own_property_names = map_own_names,
    .define_own_property = map_define,
    .delete_property = map_delete,
    .prevent_extensions = map_prevent_extensions
};

static JSValue map_length_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = map_owner(ctx, self);
    return n ? JS_NewInt64(ctx, (int64_t)n->attribute_count) : JS_EXCEPTION;
}

static JSValue map_item(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = map_owner(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t i = 0;
    if (JS_ToUint32(ctx, &i, argv[0]) < 0) return JS_EXCEPTION;
    return attr_at(ctx, n, i);
}

static JSValue map_get_named(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int ns_mode)
{
    AsterNode *n = map_owner(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (argc < (ns_mode ? 2 : 1)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    size_t len = 0;
    const char *name = JS_ToCStringLen(ctx, &len, argv[ns_mode ? 1 : 0]);
    if (!name) return JS_EXCEPTION;
    size_t idx;
    AsterStatus st = ASTER_OK;
    if (ns_mode) {
        idx = find_attr_ns(ctx, n, argv[0], name, len, &st);
        JS_FreeCString(ctx, name);
        if (idx == SIZE_MAX) return JS_EXCEPTION;
        if (st != ASTER_OK) return script_status(ctx, st);
    } else {
        idx = find_attr_by_name(n, name, len);
        JS_FreeCString(ctx, name);
    }
    return attr_at(ctx, n, idx);
}

static JSValue attach_or_detach(JSContext *ctx, AsterNode *n, JSValueConst attr_val, bool attach)
{
    AsterScript *s = script_context(ctx);
    AsterNode *attr = script_node(ctx, attr_val);
    if (!attr || attr->type != ASTER_NODE_ATTRIBUTE) return JS_ThrowTypeError(ctx, "Attr required");
    AsterNode *old = attr;
    AsterStatus status;
    if (attach) {
        status = dom_attribute_attach(n, attr, &old);
    } else {
        if (attr->form_owner != n) return script_dom_error(ctx, "NotFoundError", "Attribute is not owned by element");
        status = dom_attribute_detach(attr);
    }
    if (status == ASTER_BUSY) return script_dom_error(ctx, "InUseAttributeError", "Attribute belongs to another element");
    if (status == ASTER_OK) script_custom_flush(s);
    if (status == ASTER_OK && !old) status = script_sync(s);
    return status == ASTER_OK ? script_wrap(s, old) : script_status(ctx, status);
}

static JSValue map_set_named(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = map_owner(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Not enough arguments");
    return attach_or_detach(ctx, n, argv[0], true);
}

static JSValue map_remove_named(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int ns_mode)
{
    AsterNode *n = map_owner(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (argc < (ns_mode ? 2 : 1)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    size_t len = 0;
    const char *name = JS_ToCStringLen(ctx, &len, argv[ns_mode ? 1 : 0]);
    if (!name) return JS_EXCEPTION;
    size_t idx;
    AsterStatus st = ASTER_OK;
    if (ns_mode) {
        idx = find_attr_ns(ctx, n, argv[0], name, len, &st);
        JS_FreeCString(ctx, name);
        if (idx == SIZE_MAX) return JS_EXCEPTION;
        if (st != ASTER_OK) return script_status(ctx, st);
    } else {
        idx = find_attr_by_name(n, name, len);
        JS_FreeCString(ctx, name);
    }
    if (idx >= n->attribute_count) return script_dom_error(ctx, "NotFoundError", "Attribute not found");
    AsterNode *attr = dom_attribute_node(n, idx);
    if (!attr) return JS_ThrowOutOfMemory(ctx);
    AsterScript *s = script_context(ctx);
    AsterStatus status = dom_attribute_detach(attr);
    if (status == ASTER_OK) script_custom_flush(s);
    return status == ASTER_OK ? script_wrap(s, attr) : script_status(ctx, status);
}

static JSValue map_iterator(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv,
                            int magic, JSValue *data)
{
    (void)argc; (void)argv; (void)magic;
    if (!map_owner(ctx, self)) return JS_EXCEPTION;
    return JS_Call(ctx, data[0], self, 0, NULL);
}

static JSValue element_attributes_get(JSContext *ctx, JSValueConst self)
{
    AsterScript *s = script_context(ctx);
    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return JS_EXCEPTION;
    if (b->node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Invalid attribute receiver");
    if (s->owner->closed) return script_status(ctx, ASTER_CLOSED);
    if (!JS_IsUndefined(b->attrs)) return JS_DupValue(ctx, b->attrs);
    JSValue obj = JS_NewObjectClass(ctx, named_map_class);
    if (JS_IsException(obj)) return obj;
    NamedMapObject *m = js_malloc(ctx, sizeof(*m));
    if (!m) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    m->owner = JS_DupValue(ctx, self);
    JS_SetOpaque(obj, m);
    b->attrs = obj;
    return JS_DupValue(ctx, obj);
}

static AsterNode *elem_attr_receiver(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = script_node(ctx, self);
    if (!n) return NULL;
    if (n->type != ASTER_NODE_ELEMENT) { JS_ThrowTypeError(ctx, "Invalid attribute receiver"); return NULL; }
    if (script_context(ctx)->owner->closed) { script_status(ctx, ASTER_CLOSED); return NULL; }
    return n;
}

static JSValue elem_get_attr_node(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int ns_mode)
{
    AsterNode *n = elem_attr_receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (argc < (ns_mode ? 2 : 1)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    size_t len = 0;
    const char *name = JS_ToCStringLen(ctx, &len, argv[ns_mode ? 1 : 0]);
    if (!name) return JS_EXCEPTION;
    size_t idx;
    AsterStatus st = ASTER_OK;
    if (ns_mode) {
        idx = find_attr_ns(ctx, n, argv[0], name, len, &st);
        JS_FreeCString(ctx, name);
        if (idx == SIZE_MAX) return JS_EXCEPTION;
        if (st != ASTER_OK) return script_status(ctx, st);
    } else {
        idx = find_attr_by_name(n, name, len);
        JS_FreeCString(ctx, name);
    }
    return attr_at(ctx, n, idx);
}

static JSValue elem_set_remove_attr_node(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int attach)
{
    AsterNode *n = elem_attr_receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Not enough arguments");
    return attach_or_detach(ctx, n, argv[0], attach != 0);
}

static JSValue elem_get_attr_names(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterNode *n = elem_attr_receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    JSValue array = JS_NewArray(ctx);
    if (JS_IsException(array)) return array;
    for (size_t i = 0; i < n->attribute_count; ++i) {
        DomAttribute *v = &n->attributes[i];
        JSValue value = qualified(ctx, html_string(&v->prefix), html_string(&v->name), v->name.length);
        if (JS_IsException(value) || JS_SetPropertyUint32(ctx, array, (uint32_t)i, value) < 0) {
            JS_FreeValue(ctx, array);
            return JS_EXCEPTION;
        }
    }
    return array;
}

static JSValue elem_has_attributes(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterNode *n = elem_attr_receiver(ctx, self);
    return n ? JS_NewBool(ctx, n->attribute_count != 0) : JS_EXCEPTION;
}

static JSValue elem_toggle_attribute(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = elem_attr_receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Not enough arguments");
    size_t length = 0;
    const char *name = JS_ToCStringLen(ctx, &length, argv[0]);
    if (!name) return JS_EXCEPTION;
    if (!dom_local_name(name, length, true)) {
        JS_FreeCString(ctx, name);
        return script_dom_error(ctx, "InvalidCharacterError", "Invalid attribute name");
    }
    bool present = false, given = argc > 1 && !JS_IsUndefined(argv[1]), force = given && JS_ToBool(ctx, argv[1]);
    aster_node_attribute(n, name, &present);
    AsterStatus status = ASTER_OK;
    if (present && (!given || !force)) { status = aster_node_remove_attribute(n, name); present = false; }
    else if (!present && (!given || force)) { status = aster_node_set_attribute(n, name, "", 0); present = true; }
    JS_FreeCString(ctx, name);
    AsterScript *s = script_context(ctx);
    if (status == ASTER_OK) { script_custom_flush(s); status = script_sync(s); }
    return status == ASTER_OK ? JS_NewBool(ctx, present) : script_status(ctx, status);
}

static JSValue doc_create_attribute(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_DOCUMENT) return JS_ThrowTypeError(ctx, "Invalid attribute receiver");
    AsterScript *s = script_context(ctx);
    if (s->owner->closed) return script_status(ctx, ASTER_CLOSED);
    if (!argc) return JS_ThrowTypeError(ctx, "Not enough arguments");
    size_t length = 0;
    const char *name = JS_ToCStringLen(ctx, &length, argv[0]);
    if (!name) return JS_EXCEPTION;
    if (!dom_local_name(name, length, true)) {
        JS_FreeCString(ctx, name);
        return script_dom_error(ctx, "InvalidCharacterError", "Invalid attribute name");
    }
    AsterNode *attr = dom_new(n->document, ASTER_NODE_ATTRIBUTE, ASTER_NS_NONE, name, NULL, 0);
    JS_FreeCString(ctx, name);
    if (!attr) return JS_ThrowOutOfMemory(ctx);
    if (!n->document->xml_kind)
        for (size_t i = 0; i < attr->name.length; ++i)
            attr->name.data[i] = (char)html_lower((unsigned char)attr->name.data[i]);
    return script_wrap(s, attr);
}

static JSValue attr_prop_get(JSContext *ctx, JSValueConst self, int field)
{
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_ATTRIBUTE) return JS_ThrowTypeError(ctx, "Invalid attribute receiver");
    AsterScript *s = script_context(ctx);
    if (s->owner->closed) return script_status(ctx, ASTER_CLOSED);
    switch (field) {
    case 0: return qualified(ctx, n->prefix, html_string(&n->name), n->name.length);
    case 1: return JS_NewStringLen(ctx, html_string(&n->name), n->name.length);
    case 2: {
        AsterStringView uri = aster_node_namespace_uri(n);
        return uri.length ? JS_NewStringLen(ctx, uri.data, uri.length) : JS_NULL;
    }
    case 3: return n->prefix ? JS_NewString(ctx, n->prefix) : JS_NULL;
    case 4: return JS_NewStringLen(ctx, html_string(&n->data), n->data.length);
    case 5: return script_wrap(s, n->form_owner);
    default: return JS_TRUE;
    }
}

static JSValue attr_value_set(JSContext *ctx, JSValueConst self, JSValueConst value, int magic)
{
    (void)magic;
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_ATTRIBUTE) return JS_ThrowTypeError(ctx, "Invalid attribute receiver");
    AsterScript *s = script_context(ctx);
    if (s->owner->closed) return script_status(ctx, ASTER_CLOSED);
    size_t length = 0;
    const char *text = JS_ToCStringLen(ctx, &length, value);
    if (!text) return JS_EXCEPTION;
    AsterStatus status = aster_node_set_data(n, text, length);
    JS_FreeCString(ctx, text);
    if (status == ASTER_OK) { script_custom_flush(s); status = script_sync(s); }
    return script_status(ctx, status);
}

static AsterNode *html_receiver(JSContext *ctx, JSValueConst self)
{
    AsterNode *node = script_node(ctx, self);
    if (node && (node->type != ASTER_NODE_ELEMENT || node->ns != ASTER_NS_HTML)) {
        JS_ThrowTypeError(ctx, "Expected an HTMLElement"); return NULL;
    }
    return node;
}

static bool ascii_keyword(const char *text, size_t length, const char *keyword)
{
    if (length != strlen(keyword)) return false;
    for (size_t i = 0; i < length; ++i)
        if (html_lower((unsigned char)text[i]) != (unsigned char)keyword[i]) return false;
    return true;
}

static JSValue hidden_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *node = html_receiver(ctx, self); if (!node) return JS_EXCEPTION;
    bool present = false;
    AsterStringView attr = aster_node_attribute(node, "hidden", &present);
    return present && ascii_keyword(attr.data, attr.length, "until-found") ? JS_NewString(ctx, "until-found") : JS_NewBool(ctx, present);
}

static JSValue hidden_set(JSContext *ctx, JSValueConst self, JSValueConst value)
{
    AsterNode *node = html_receiver(ctx, self); if (!node) return JS_EXCEPTION;
    bool remove = JS_IsNull(value) || JS_IsUndefined(value), until = false;
    if (JS_IsBool(value) || JS_IsNumber(value)) remove = !JS_ToBool(ctx, value);
    else if (!remove) {
        size_t length; const char *text = JS_ToCStringLen(ctx, &length, value);
        if (!text) return JS_EXCEPTION;
        remove = length == 0; until = ascii_keyword(text, length, "until-found"); JS_FreeCString(ctx, text);
    }
    AsterStatus st = remove ? aster_node_remove_attribute(node, "hidden") :
        aster_node_set_attribute(node, "hidden", until ? "until-found" : "", until ? 11 : 0);
    if (st == ASTER_OK) { script_custom_flush(script_context(ctx)); st = script_sync(script_context(ctx)); }
    return st == ASTER_OK ? JS_UNDEFINED : script_status(ctx, st);
}

static AsterNode *dir_receiver(JSContext *ctx, JSValueConst self, int document)
{
    if (!document) return html_receiver(ctx, self);
    AsterNode *node = script_node(ctx, self);
    if (node && node->type != ASTER_NODE_DOCUMENT) {
        JS_ThrowTypeError(ctx, "Expected a Document"); return NULL;
    }
    return node;
}

static AsterNode *dir_element(AsterNode *node)
{
    if (node->type != ASTER_NODE_DOCUMENT) return node;
    for (AsterNode *child = node->first; child; child = child->next)
        if (child->type == ASTER_NODE_ELEMENT) return dom_is(child, "html") ? child : NULL;
    return NULL;
}

static JSValue dir_get(JSContext *ctx, JSValueConst self, int document)
{
    AsterNode *receiver = dir_receiver(ctx, self, document);
    if (!receiver) return JS_EXCEPTION;
    AsterNode *element = dir_element(receiver);
    switch (dom_dir_state(element)) {
    case DOM_DIR_LTR: return JS_NewString(ctx, "ltr");
    case DOM_DIR_RTL: return JS_NewString(ctx, "rtl");
    case DOM_DIR_AUTO: return JS_NewString(ctx, "auto");
    default: return JS_NewString(ctx, "");
    }
}

static JSValue dir_set(JSContext *ctx, JSValueConst self, JSValueConst value, int document)
{
    AsterNode *receiver = dir_receiver(ctx, self, document);
    if (!receiver) return JS_EXCEPTION;
    size_t length;
    const char *text = JS_ToCStringLen(ctx, &length, value);
    if (!text) return JS_EXCEPTION;
    AsterNode *element = dir_element(receiver);
    AsterStatus status = element ? dom_attribute(element, ASTER_NS_NONE, NULL, "dir", text, length) : ASTER_OK;
    JS_FreeCString(ctx, text);
    if (element && status == ASTER_OK) {
        AsterScript *s = script_context(ctx);
        script_custom_flush(s);
        status = script_sync(s);
    }
    return script_status(ctx, status);
}

enum { HEADING_ALIGN, LIST_TYPE, LIST_VALUE, BREAK_CLEAR, DETAILS_OPEN, DETAILS_NAME, DIV_ALIGN };
static const char *const reflected_names[] = {"align", "type", "value", "clear", "open", "name", "align"};

static AsterNode *reflected_receiver(JSContext *ctx, JSValueConst self, int field)
{
    AsterNode *node = script_node(ctx, self);
    if (!node) return NULL;
    bool valid;
    switch (field) {
    case DIV_ALIGN: valid = dom_is(node, "div"); break;
    case DETAILS_OPEN: case DETAILS_NAME: valid = dom_is(node, "details"); break;
    case HEADING_ALIGN: valid = dom_html_heading(node); break;
    default: valid = dom_is(node, field == BREAK_CLEAR ? "br" : "li"); break;
    }
    if (!valid) {
        JS_ThrowTypeError(ctx, "Illegal receiver for %s", reflected_names[field]);
        return NULL;
    }
    return node;
}

static JSValue reflected_get(JSContext *ctx, JSValueConst self, int field)
{
    AsterNode *node = reflected_receiver(ctx, self, field);
    if (!node) return JS_EXCEPTION;
    if (field == DETAILS_OPEN) {
        bool open; dom_control_attr(node, "open", &open);
        return JS_NewBool(ctx, open);
    }
    if (field == LIST_VALUE) {
        int32_t value = 0;
        dom_signed_int_attribute(node, "value", &value);
        return JS_NewInt32(ctx, value);
    }
    AsterStringView text = aster_node_attribute(node, reflected_names[field], NULL);
    return JS_NewStringLen(ctx, text.data ? text.data : "", text.length);
}

static JSValue reflected_set(JSContext *ctx, JSValueConst self, JSValueConst value, int field)
{
    AsterNode *node = reflected_receiver(ctx, self, field);
    if (!node) return JS_EXCEPTION;
    AsterStatus status;
    if (field == DETAILS_OPEN) {
        status = JS_ToBool(ctx, value) ? aster_node_set_attribute(node, "open", "", 0) : aster_node_remove_attribute(node, "open");
    } else if (field == LIST_VALUE) {
        int32_t number;
        if (JS_ToInt32(ctx, &number, value) < 0) return JS_EXCEPTION;
        char decimal[16];
        int length = snprintf(decimal, sizeof(decimal), "%" PRId32, number);
        status = aster_node_set_attribute(node, "value", decimal, (size_t)length);
    } else {
        size_t length;
        const char *text = JS_ToCStringLen(ctx, &length, value);
        if (!text) return JS_EXCEPTION;
        status = aster_node_set_attribute(node, reflected_names[field], text, length);
        JS_FreeCString(ctx, text);
    }
    if (status == ASTER_OK) {
        AsterScript *script = script_context(ctx);
        script_custom_flush(script);
        status = script_sync(script);
    }
    return script_status(ctx, status);
}

static JSValue content_editable_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT || node->ns != ASTER_NS_HTML)
        return JS_ThrowTypeError(ctx, "HTMLElement receiver required");
    bool present = false;
    AsterStringView v = aster_node_attribute(node, "contenteditable", &present);
    if (!present) return JS_NewString(ctx, "inherit");
    if (!v.length || ascii_keyword(v.data, v.length, "true")) return JS_NewString(ctx, "true");
    if (ascii_keyword(v.data, v.length, "false")) return JS_NewString(ctx, "false");
    if (ascii_keyword(v.data, v.length, "plaintext-only")) return JS_NewString(ctx, "plaintext-only");
    return JS_NewString(ctx, "inherit");
}

static JSValue content_editable_set(JSContext *ctx, JSValueConst self, JSValueConst value)
{
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT || node->ns != ASTER_NS_HTML)
        return JS_ThrowTypeError(ctx, "HTMLElement receiver required");
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, value);
    if (!text) return JS_EXCEPTION;
    AsterStatus status = ASTER_OK;
    if (ascii_keyword(text, len, "inherit")) status = aster_node_remove_attribute(node, "contenteditable");
    else if (ascii_keyword(text, len, "true")) status = aster_node_set_attribute(node, "contenteditable", "true", 4);
    else if (ascii_keyword(text, len, "false")) status = aster_node_set_attribute(node, "contenteditable", "false", 5);
    else if (ascii_keyword(text, len, "plaintext-only")) status = aster_node_set_attribute(node, "contenteditable", "plaintext-only", 14);
    else {
        JS_FreeCString(ctx, text);
        return script_dom_error(ctx, "SyntaxError", "Invalid contentEditable value");
    }
    JS_FreeCString(ctx, text);
    if (status == ASTER_OK) {
        AsterScript *script = script_context(ctx);
        script_custom_flush(script);
        status = script_sync(script);
    }
    return script_status(ctx, status);
}

static JSValue is_content_editable_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *node = script_node(ctx, self);
    if (!node) return JS_EXCEPTION;
    if (node->type != ASTER_NODE_ELEMENT || node->ns != ASTER_NS_HTML)
        return JS_ThrowTypeError(ctx, "HTMLElement receiver required");
    return JS_NewBool(ctx, dom_content_editable(node));
}

enum {
    HTML_GLOBAL_AUTOFOCUS,
    HTML_GLOBAL_INPUTMODE,
    HTML_GLOBAL_ENTERKEYHINT,
    HTML_GLOBAL_LANG,
    HTML_GLOBAL_NONCE,
    HTML_GLOBAL_DRAGGABLE,
    HTML_GLOBAL_SPELLCHECK,
    HTML_GLOBAL_AUTOCAPITALIZE
};

static JSValue html_global_get(JSContext *ctx, JSValueConst self, int field)
{
    AsterNode *node = html_receiver(ctx, self);
    if (!node) return JS_EXCEPTION;
    bool present = false;
    switch (field) {
    case HTML_GLOBAL_AUTOFOCUS:
        (void)aster_node_attribute(node, "autofocus", &present);
        return JS_NewBool(ctx, present);
    case HTML_GLOBAL_INPUTMODE: {
        static const char *const modes[] = {"none", "text", "tel", "url", "email", "numeric", "decimal", "search"};
        AsterStringView v = aster_node_attribute(node, "inputmode", &present);
        if (present) {
            for (size_t i = 0; i < sizeof(modes) / sizeof(*modes); ++i)
                if (ascii_keyword(v.data, v.length, modes[i])) return JS_NewString(ctx, modes[i]);
        }
        return JS_NewString(ctx, "");
    }
    case HTML_GLOBAL_ENTERKEYHINT: {
        static const char *const hints[] = {"enter", "done", "go", "next", "previous", "search", "send"};
        AsterStringView v = aster_node_attribute(node, "enterkeyhint", &present);
        if (present) {
            for (size_t i = 0; i < sizeof(hints) / sizeof(*hints); ++i)
                if (ascii_keyword(v.data, v.length, hints[i])) return JS_NewString(ctx, hints[i]);
        }
        return JS_NewString(ctx, "");
    }
    case HTML_GLOBAL_LANG: {
        AsterStringView v = aster_node_attribute(node, "lang", NULL);
        return JS_NewStringLen(ctx, v.data ? v.data : "", v.length);
    }
    case HTML_GLOBAL_NONCE: {
        AsterStringView v = aster_node_attribute(node, "nonce", NULL);
        return JS_NewStringLen(ctx, v.data ? v.data : "", v.length);
    }
    case HTML_GLOBAL_DRAGGABLE: {
        AsterStringView v = aster_node_attribute(node, "draggable", &present);
        if (present && ascii_keyword(v.data, v.length, "true")) return JS_TRUE;
        if (present && ascii_keyword(v.data, v.length, "false")) return JS_FALSE;
        if (dom_is(node, "img")) return JS_TRUE;
        if (dom_is(node, "a")) {
            bool has_href = false;
            (void)aster_node_attribute(node, "href", &has_href);
            return JS_NewBool(ctx, has_href);
        }
        return JS_FALSE;
    }
    case HTML_GLOBAL_SPELLCHECK:
        for (AsterNode *cur = node; cur; cur = cur->parent) {
            if (cur->type != ASTER_NODE_ELEMENT || cur->ns != ASTER_NS_HTML) continue;
            bool has = false;
            AsterStringView v = aster_node_attribute(cur, "spellcheck", &has);
            if (!has) continue;
            if (!v.length || ascii_keyword(v.data, v.length, "true")) return JS_TRUE;
            if (ascii_keyword(v.data, v.length, "false")) return JS_FALSE;
        }
        return JS_TRUE;
    case HTML_GLOBAL_AUTOCAPITALIZE: {
        AsterStringView v = aster_node_attribute(node, "autocapitalize", &present);
        if (present) {
            if (ascii_keyword(v.data, v.length, "none") || ascii_keyword(v.data, v.length, "off"))
                return JS_NewString(ctx, "none");
            if (ascii_keyword(v.data, v.length, "sentences") || ascii_keyword(v.data, v.length, "on"))
                return JS_NewString(ctx, "sentences");
            if (ascii_keyword(v.data, v.length, "words")) return JS_NewString(ctx, "words");
            if (ascii_keyword(v.data, v.length, "characters")) return JS_NewString(ctx, "characters");
        }
        return JS_NewString(ctx, "");
    }
    default:
        return JS_UNDEFINED;
    }
}

static JSValue html_global_set(JSContext *ctx, JSValueConst self, JSValueConst value, int field)
{
    AsterNode *node = html_receiver(ctx, self);
    if (!node) return JS_EXCEPTION;
    AsterStatus status = ASTER_OK;
    switch (field) {
    case HTML_GLOBAL_AUTOFOCUS:
        status = JS_ToBool(ctx, value)
            ? aster_node_set_attribute(node, "autofocus", "", 0)
            : aster_node_remove_attribute(node, "autofocus");
        break;
    case HTML_GLOBAL_DRAGGABLE:
        status = JS_ToBool(ctx, value)
            ? aster_node_set_attribute(node, "draggable", "true", 4)
            : aster_node_set_attribute(node, "draggable", "false", 5);
        break;
    case HTML_GLOBAL_SPELLCHECK:
        status = JS_ToBool(ctx, value)
            ? aster_node_set_attribute(node, "spellcheck", "true", 4)
            : aster_node_set_attribute(node, "spellcheck", "false", 5);
        break;
    default: {
        static const char *const attr_names[] = {
            [HTML_GLOBAL_INPUTMODE] = "inputmode",
            [HTML_GLOBAL_ENTERKEYHINT] = "enterkeyhint",
            [HTML_GLOBAL_LANG] = "lang",
            [HTML_GLOBAL_NONCE] = "nonce",
            [HTML_GLOBAL_AUTOCAPITALIZE] = "autocapitalize"
        };
        size_t len = 0;
        const char *text = JS_ToCStringLen(ctx, &len, value);
        if (!text) return JS_EXCEPTION;
        status = aster_node_set_attribute(node, attr_names[field], text, len);
        JS_FreeCString(ctx, text);
        break;
    }
    }
    if (status == ASTER_OK) {
        AsterScript *script = script_context(ctx);
        script_custom_flush(script);
        status = script_sync(script);
    }
    return script_status(ctx, status);
}

static JSValue illegal_constructor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

int script_attributes_init(AsterScript *s, JSValueConst state)
{
    (void)state;
    JSContext *ctx = s->context;
    JSCFunctionListEntry fields[] = {
        JS_CGETSET_MAGIC_DEF("align", reflected_get, reflected_set, HEADING_ALIGN),
        JS_CGETSET_MAGIC_DEF("type", reflected_get, reflected_set, LIST_TYPE),
        JS_CGETSET_MAGIC_DEF("value", reflected_get, reflected_set, LIST_VALUE),
        JS_CGETSET_MAGIC_DEF("clear", reflected_get, reflected_set, BREAK_CLEAR),
        JS_CGETSET_MAGIC_DEF("open", reflected_get, reflected_set, DETAILS_OPEN),
        JS_CGETSET_MAGIC_DEF("name", reflected_get, reflected_set, DETAILS_NAME),
        JS_CGETSET_MAGIC_DEF("align", reflected_get, reflected_set, DIV_ALIGN),
    };
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) fields[i].prop_flags |= JS_PROP_ENUMERABLE;
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_HEADING], fields, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_LI], fields + LIST_TYPE, 2) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_DIV], fields + DIV_ALIGN, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_DETAILS], fields + DETAILS_OPEN, 2) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_BR], fields + BREAK_CLEAR, 1) < 0) return -1;

    JSCFunctionListEntry global_attrs[] = {
        JS_CGETSET_DEF("hidden", hidden_get, hidden_set),
        JS_CGETSET_MAGIC_DEF("dir", dir_get, dir_set, 0),
        JS_CGETSET_DEF("contentEditable", content_editable_get, content_editable_set),
        JS_CGETSET_DEF("isContentEditable", is_content_editable_get, NULL),
        JS_CGETSET_MAGIC_DEF("autofocus", html_global_get, html_global_set, HTML_GLOBAL_AUTOFOCUS),
        JS_CGETSET_MAGIC_DEF("inputMode", html_global_get, html_global_set, HTML_GLOBAL_INPUTMODE),
        JS_CGETSET_MAGIC_DEF("enterKeyHint", html_global_get, html_global_set, HTML_GLOBAL_ENTERKEYHINT),
        JS_CGETSET_MAGIC_DEF("lang", html_global_get, html_global_set, HTML_GLOBAL_LANG),
        JS_CGETSET_MAGIC_DEF("nonce", html_global_get, html_global_set, HTML_GLOBAL_NONCE),
        JS_CGETSET_MAGIC_DEF("draggable", html_global_get, html_global_set, HTML_GLOBAL_DRAGGABLE),
        JS_CGETSET_MAGIC_DEF("spellcheck", html_global_get, html_global_set, HTML_GLOBAL_SPELLCHECK),
        JS_CGETSET_MAGIC_DEF("autocapitalize", html_global_get, html_global_set, HTML_GLOBAL_AUTOCAPITALIZE),
        JS_CGETSET_MAGIC_DEF("dir", dir_get, dir_set, 1),
    };
    const size_t html_global_count = sizeof(global_attrs) / sizeof(global_attrs[0]) - 1;
    for (size_t i = 0; i < sizeof(global_attrs) / sizeof(global_attrs[0]); ++i)
        global_attrs[i].prop_flags |= JS_PROP_ENUMERABLE;
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[4], global_attrs, (int)html_global_count) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[1], global_attrs + html_global_count, 1) < 0) return -1;

    JS_NewClassID(&named_map_class);
    JSClassDef cls = {
        .class_name = "NamedNodeMap",
        .finalizer = map_finalize,
        .gc_mark = map_mark,
        .exotic = &named_map_exotic
    };
    if (script_ensure_class(s->runtime, named_map_class, &cls) < 0) return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, illegal_constructor, "NamedNodeMap", 0, JS_CFUNC_constructor, 0);
    JSValue array_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Array");
    JSValue array_proto = JS_IsException(array_ctor) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, array_ctor, "prototype");
    JSValue array_values = JS_IsException(array_proto) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, array_proto, "values");
    int error = -1;
    if (JS_IsException(global) || JS_IsException(proto) || JS_IsException(ctor) || JS_IsException(array_values))
        goto done;

    static const JSCFunctionListEntry map_members[] = {
        {"length", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0,
         .u.getset = {.get.getter = map_length_get, .set.setter = NULL}},
        {"item", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = map_item}}},
        {"getNamedItem", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = map_get_named}}},
        {"getNamedItemNS", JS_PROP_C_W_E, JS_DEF_CFUNC, 1, .u.func = {2, JS_CFUNC_generic_magic, {.generic_magic = map_get_named}}},
        {"setNamedItem", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = map_set_named}}},
        {"setNamedItemNS", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = map_set_named}}},
        {"removeNamedItem", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = map_remove_named}}},
        {"removeNamedItemNS", JS_PROP_C_W_E, JS_DEF_CFUNC, 1, .u.func = {2, JS_CFUNC_generic_magic, {.generic_magic = map_remove_named}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "NamedNodeMap", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, proto, map_members, sizeof(map_members) / sizeof(*map_members)) < 0)
        goto done;

    {
        JSValue sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
        JSValue sym_iter = JS_IsException(sym_ctor) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, sym_ctor, "iterator");
        JS_FreeValue(ctx, sym_ctor);
        JSAtom iter_atom = JS_IsException(sym_iter) ? JS_ATOM_NULL : JS_ValueToAtom(ctx, sym_iter);
        JS_FreeValue(ctx, sym_iter);
        JSValue iter = iter_atom == JS_ATOM_NULL ? JS_EXCEPTION : JS_NewCFunctionData(ctx, map_iterator, 0, 0, 1, &array_values);
        int ok = (iter_atom == JS_ATOM_NULL || JS_IsException(iter)) ? -1 :
            JS_DefinePropertyValue(ctx, proto, iter_atom, iter, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
        if (iter_atom != JS_ATOM_NULL) JS_FreeAtom(ctx, iter_atom);
        if (ok < 0) goto done;
    }

    if (JS_SetConstructor(ctx, ctor, proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "NamedNodeMap", JS_DupValue(ctx, ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;
    JS_SetClassProto(ctx, named_map_class, JS_DupValue(ctx, proto));

    static const JSCFunctionListEntry attr_members[] = {
        {"name", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 0, .u.getset = {.get.getter_magic = attr_prop_get}},
        {"localName", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 1, .u.getset = {.get.getter_magic = attr_prop_get}},
        {"namespaceURI", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 2, .u.getset = {.get.getter_magic = attr_prop_get}},
        {"prefix", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 3, .u.getset = {.get.getter_magic = attr_prop_get}},
        {"value", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 4, .u.getset = {.get.getter_magic = attr_prop_get, .set.setter_magic = attr_value_set}},
        {"ownerElement", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 5, .u.getset = {.get.getter_magic = attr_prop_get}},
        {"specified", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, 6, .u.getset = {.get.getter_magic = attr_prop_get}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Attr", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[23], attr_members, sizeof(attr_members) / sizeof(*attr_members)) < 0)
        goto done;

    static const JSCFunctionListEntry elem_members[] = {
        {"attributes", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0,
         .u.getset = {.get.getter = element_attributes_get, .set.setter = NULL}},
        {"getAttributeNode", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = elem_get_attr_node}}},
        {"getAttributeNodeNS", JS_PROP_C_W_E, JS_DEF_CFUNC, 1, .u.func = {2, JS_CFUNC_generic_magic, {.generic_magic = elem_get_attr_node}}},
        {"setAttributeNode", JS_PROP_C_W_E, JS_DEF_CFUNC, 1, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = elem_set_remove_attr_node}}},
        {"setAttributeNodeNS", JS_PROP_C_W_E, JS_DEF_CFUNC, 1, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = elem_set_remove_attr_node}}},
        {"removeAttributeNode", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = elem_set_remove_attr_node}}},
        {"getAttributeNames", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = elem_get_attr_names}}},
        {"hasAttributes", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = elem_has_attributes}}},
        {"toggleAttribute", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = elem_toggle_attribute}}}
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[3], elem_members, sizeof(elem_members) / sizeof(*elem_members)) < 0)
        goto done;

    static const JSCFunctionListEntry doc_members[] = {
        {"createAttribute", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = doc_create_attribute}}}
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[1], doc_members, 1) < 0)
        goto done;

    error = script_dataset_init(s);

done:
    JS_FreeValue(ctx, array_values);
    JS_FreeValue(ctx, array_proto);
    JS_FreeValue(ctx, array_ctor);
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
    JS_FreeValue(ctx, global);
    return error;
}
