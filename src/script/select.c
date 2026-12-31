/* Aster | A S T E R | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "select.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static AsterNode *select_receiver(JSContext *ctx, JSValueConst val, int kind)
{
    AsterScript *s = script_context(ctx);
    AsterNode *n = script_node(ctx, val);
    if (!n) return NULL;
    static const char *const names[] = {"select", "option", "optgroup"};
    if (kind < 0 || kind > 2 || !dom_is(n, names[kind])) {
        JS_ThrowTypeError(ctx, "Illegal select control receiver");
        return NULL;
    }
    if (s->owner->closed) {
        (void)script_status(ctx, ASTER_CLOSED);
        return NULL;
    }
    return n;
}

static JSValue flush_select(JSContext *ctx, AsterNode *n, AsterStatus status)
{
    AsterScript *s = script_context(ctx);
    if (status == ASTER_OK) status = dom_controls_flush(n->document);
    if (status == ASTER_OK) status = script_sync(s);
    return status == ASTER_OK ? JS_UNDEFINED : script_status(ctx, status);
}

static bool has_ns_none(const AsterNode *n, const char *key)
{
    size_t klen = strlen(key);
    for (size_t i = 0; i < n->attribute_count; ++i) {
        const DomAttribute *a = &n->attributes[i];
        if (a->ns == ASTER_NS_NONE && a->name.length == klen && !memcmp(html_string(&a->name), key, klen))
            return true;
    }
    return false;
}

static AsterStringView get_ns_none(const AsterNode *n, const char *key)
{
    size_t klen = strlen(key);
    for (size_t i = 0; i < n->attribute_count; ++i) {
        const DomAttribute *a = &n->attributes[i];
        if (a->ns == ASTER_NS_NONE && a->name.length == klen && !memcmp(html_string(&a->name), key, klen))
            return (AsterStringView){html_string(&a->value), a->value.length};
    }
    return (AsterStringView){"", 0};
}

static JSValue set_ns_none(JSContext *ctx, AsterNode *n, const char *key, const char *val, size_t vlen)
{
    AsterScript *s = script_context(ctx);
    AsterStatus st = dom_attribute(n, ASTER_NS_NONE, "", key, val, vlen);
    if (st == ASTER_OK) st = script_sync(s);
    if (s->custom_head) script_custom_flush(s);
    return st == ASTER_OK ? JS_UNDEFINED : script_status(ctx, st);
}

static JSValue remove_ns_none(JSContext *ctx, AsterNode *n, const char *key)
{
    AsterScript *s = script_context(ctx);
    size_t klen = strlen(key);
    AsterStatus st = ASTER_OK;
    for (size_t i = 0; i < n->attribute_count; ++i) {
        const DomAttribute *a = &n->attributes[i];
        if (a->ns == ASTER_NS_NONE && a->name.length == klen && !memcmp(html_string(&a->name), key, klen)) {
            st = dom_remove_attribute_at(n, i);
            if (st == ASTER_OK) st = script_sync(s);
            break;
        }
    }
    if (s->custom_head) script_custom_flush(s);
    return st == ASTER_OK ? JS_UNDEFINED : script_status(ctx, st);
}

/* magic: (kind << 4) | attr_idx */
static const char *const bool_attr_keys[] = {"disabled", "multiple", "required", "selected"};

static JSValue select_bool_get(JSContext *ctx, JSValueConst self, int magic)
{
    AsterNode *n = select_receiver(ctx, self, magic >> 4);
    return n ? JS_NewBool(ctx, has_ns_none(n, bool_attr_keys[magic & 15])) : JS_EXCEPTION;
}

static JSValue select_bool_set(JSContext *ctx, JSValueConst self, JSValueConst val, int magic)
{
    AsterNode *n = select_receiver(ctx, self, magic >> 4);
    if (!n) return JS_EXCEPTION;
    const char *key = bool_attr_keys[magic & 15];
    return JS_ToBool(ctx, val) ? set_ns_none(ctx, n, key, "", 0) : remove_ns_none(ctx, n, key);
}

static JSValue select_str_attr_get(JSContext *ctx, JSValueConst self, int is_optgroup_label)
{
    AsterNode *n = select_receiver(ctx, self, is_optgroup_label ? 2 : 0);
    if (!n) return JS_EXCEPTION;
    AsterStringView v = get_ns_none(n, is_optgroup_label ? "label" : "name");
    return JS_NewStringLen(ctx, v.data, v.length);
}

static JSValue select_str_attr_set(JSContext *ctx, JSValueConst self, JSValueConst val, int is_optgroup_label)
{
    AsterNode *n = select_receiver(ctx, self, is_optgroup_label ? 2 : 0);
    if (!n) return JS_EXCEPTION;
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, val);
    if (!s) return JS_EXCEPTION;
    JSValue res = set_ns_none(ctx, n, is_optgroup_label ? "label" : "name", s, len);
    JS_FreeCString(ctx, s);
    return res;
}

static JSValue select_form_get(JSContext *ctx, JSValueConst self, int kind)
{
    AsterNode *n = select_receiver(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    AsterNode *sel = kind ? dom_select_owner(n) : n;
    return script_wrap(script_context(ctx), sel ? sel->form_owner : NULL);
}

static JSValue select_type_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    return JS_NewString(ctx, has_ns_none(n, "multiple") ? "select-multiple" : "select-one");
}

static JSValue select_size_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    return n ? JS_NewUint32(ctx, dom_select_size(n, false)) : JS_EXCEPTION;
}

static JSValue select_size_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    uint32_t sz = 0;
    if (JS_ToUint32(ctx, &sz, val) < 0) return JS_EXCEPTION;
    if (sz > 2147483647u) sz = 0;
    char buf[16];
    int len = snprintf(buf, sizeof(buf), "%" PRIu32, sz);
    return set_ns_none(ctx, n, "size", buf, (size_t)len);
}

static JSValue select_index_get_node(JSContext *ctx, AsterNode *n)
{ return JS_NewInt32(ctx, dom_select_index(n)); }

static JSValue select_index_set_node(JSContext *ctx, AsterNode *n, JSValueConst val)
{
    int32_t idx = 0;
    if (JS_ToInt32(ctx, &idx, val) < 0) return JS_EXCEPTION;
    dom_select_index_set(n, idx);
    return flush_select(ctx, n, ASTER_OK);
}

static JSValue select_index_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    return n ? select_index_get_node(ctx, n) : JS_EXCEPTION;
}

static JSValue select_index_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    return n ? select_index_set_node(ctx, n, val) : JS_EXCEPTION;
}

static JSValue select_value_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    AsterScript *s = script_context(ctx);
    AsterNode *option = dom_select_item(n, (uint32_t)dom_select_index(n));
    HtmlBuffer text = {0};
    AsterStatus st = option ? dom_option_string(option, 1, &text) : ASTER_OK;
    JSValue res = st == ASTER_OK ? JS_NewStringLen(ctx, html_string(&text), text.length) : script_status(ctx, st);
    html_buffer_free(s->owner, &text);
    return res;
}

static JSValue select_value_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    size_t len = 0;
    const char *str = JS_ToCStringLen(ctx, &len, val);
    if (!str) return JS_EXCEPTION;
    AsterStatus st = dom_select_value_set(n, str, len);
    JS_FreeCString(ctx, str);
    return flush_select(ctx, n, st);
}

static JSValue select_length_get_node(JSContext *ctx, AsterNode *n)
{ return JS_NewUint32(ctx, dom_select_count(n)); }

static JSValue select_length_set_node(JSContext *ctx, AsterNode *n, JSValueConst val)
{
    uint32_t len = 0;
    if (JS_ToUint32(ctx, &len, val) < 0) return JS_EXCEPTION;
    AsterStatus st = dom_select_length_set(n, len);
    return flush_select(ctx, n, st);
}

static JSValue select_length_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    return n ? select_length_get_node(ctx, n) : JS_EXCEPTION;
}

static JSValue select_length_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    return n ? select_length_set_node(ctx, n, val) : JS_EXCEPTION;
}

static JSValue select_replace_at(JSContext *ctx, AsterNode *n, uint32_t index, JSValueConst value)
{
    AsterNode *option = NULL;
    if (!JS_IsNull(value) && !JS_IsUndefined(value)) {
        option = script_node(ctx, value);
        if (!option || !dom_is(option, "option")) {
            if (!JS_HasException(ctx))
                JS_ThrowTypeError(ctx, "Expected an option or null");
            return JS_EXCEPTION;
        }
    }
    AsterStatus st = dom_select_replace(n, index, option);
    if (st == ASTER_INVALID)
        return script_dom_error(ctx, "HierarchyRequestError", "Invalid option insertion");
    return flush_select(ctx, n, st);
}

static JSValue select_options_write_cb(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    uint32_t index = 0;
    if (argc < 2 || JS_ToUint32(ctx, &index, argv[0]) < 0) return JS_EXCEPTION;
    return select_replace_at(ctx, n, index, argv[1]);
}

static JSValue select_coll_get(JSContext *ctx, JSValueConst self, int is_selected_only)
{
    if (!select_receiver(ctx, self, 0)) return JS_EXCEPTION;
    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return JS_EXCEPTION;
    if (JS_IsUndefined(b->state)) {
        b->state = JS_NewArray(ctx);
        if (JS_IsException(b->state)) { b->state = JS_UNDEFINED; return JS_EXCEPTION; }
    }
    uint32_t slot = is_selected_only ? 6 : 5;
    JSValue cached = JS_GetPropertyUint32(ctx, b->state, slot);
    if (!JS_IsUndefined(cached)) return cached;
    JSValue obj = script_create_options_collection(script_context(ctx), self, !is_selected_only);
    if (JS_IsException(obj)) return obj;
    if (JS_SetPropertyUint32(ctx, b->state, slot, JS_DupValue(ctx, obj)) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue select_add_impl(JSContext *ctx, AsterNode *n, int argc, JSValueConst *argv)
{
    if (argc < 1) return JS_ThrowTypeError(ctx, "Element required");
    AsterNode *element = script_node(ctx, argv[0]);
    if (!element || !dom_name_in(element, "option optgroup")) {
        if (!JS_HasException(ctx))
            JS_ThrowTypeError(ctx, "Expected option or optgroup");
        return JS_EXCEPTION;
    }
    AsterNode *before = NULL;
    if (argc > 1 && !JS_IsNull(argv[1]) && !JS_IsUndefined(argv[1])) {
        ScriptNode *bb = script_binding(script_context(ctx), argv[1]);
        if (bb && bb->node->type == ASTER_NODE_ELEMENT && bb->node->ns == ASTER_NS_HTML) {
            before = bb->node;
        } else {
            int32_t idx = 0;
            if (JS_ToInt32(ctx, &idx, argv[1]) < 0) return JS_EXCEPTION;
            if (idx >= 0) before = dom_select_item(n, (uint32_t)idx);
        }
    }
    for (AsterNode *p = n; p; p = p->parent)
        if (p == element)
            return script_dom_error(ctx, "HierarchyRequestError", "Element is an ancestor of select");
    if (before) {
        AsterNode *p = before->parent;
        while (p && p != n) p = p->parent;
        if (!p) return script_dom_error(ctx, "NotFoundError", "Reference is outside select");
    }
    if (element == before) return flush_select(ctx, n, ASTER_OK);
    AsterStatus st = aster_node_insert(before ? before->parent : n, element, before);
    if (st == ASTER_INVALID)
        return script_dom_error(ctx, "HierarchyRequestError", "Invalid select insertion");
    return flush_select(ctx, n, st);
}

static JSValue select_remove_index(JSContext *ctx, AsterNode *n, JSValueConst idx_val)
{
    int32_t index = 0;
    if (JS_ToInt32(ctx, &index, idx_val) < 0) return JS_EXCEPTION;
    if (index >= 0) {
        AsterNode *option = dom_select_item(n, (uint32_t)index);
        if (option) dom_unlink(option);
    }
    return flush_select(ctx, n, ASTER_OK);
}

static JSValue select_add(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    return n ? select_add_impl(ctx, n, argc, argv) : JS_EXCEPTION;
}

static JSValue select_remove(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = select_receiver(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    if (!argc) {
        AsterScript *s = script_context(ctx);
        AsterStatus st = dom_edit_nodes(n, DOM_REMOVE, NULL, 0);
        if (s->custom_head) script_custom_flush(s);
        if (script_sync(s) != ASTER_OK) return JS_EXCEPTION;
        return script_status(ctx, st);
    }
    return select_remove_index(ctx, n, argv[0]);
}

static JSValue select_item(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    if (!select_receiver(ctx, self, 0)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Index required");
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0) return JS_EXCEPTION;
    JSValue args[4] = {self, JS_NewInt32(ctx, 3), JS_NULL, JS_NewInt64(ctx, (int64_t)idx)};
    return script_collection(ctx, JS_UNDEFINED, 4, args);
}

static JSValue select_named_item(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    if (!select_receiver(ctx, self, 0)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Name required");
    size_t len = 0;
    const char *str = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!str) return JS_EXCEPTION;
    if (!len) { JS_FreeCString(ctx, str); return JS_NULL; }
    JSValue key = JS_NewStringLen(ctx, str, len);
    JS_FreeCString(ctx, str);
    if (JS_IsException(key)) return key;
    JSValue args[5] = {self, JS_NewInt32(ctx, 3), JS_NULL, JS_NewInt64(ctx, -2), key};
    JSValue res = script_collection(ctx, JS_UNDEFINED, 5, args);
    JS_FreeValue(ctx, key);
    return res;
}

static AsterNode *hoc_select_root(JSContext *ctx, JSValueConst self)
{
    JSValue root = script_options_collection_root(ctx, self);
    if (JS_IsException(root)) return NULL;
    AsterNode *n = select_receiver(ctx, root, 0);
    JS_FreeValue(ctx, root);
    return n;
}

static JSValue hoc_length_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = hoc_select_root(ctx, self);
    return n ? select_length_get_node(ctx, n) : JS_EXCEPTION;
}

static JSValue hoc_length_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    AsterNode *n = hoc_select_root(ctx, self);
    return n ? select_length_set_node(ctx, n, val) : JS_EXCEPTION;
}

static JSValue hoc_index_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = hoc_select_root(ctx, self);
    return n ? select_index_get_node(ctx, n) : JS_EXCEPTION;
}

static JSValue hoc_index_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    AsterNode *n = hoc_select_root(ctx, self);
    return n ? select_index_set_node(ctx, n, val) : JS_EXCEPTION;
}

static JSValue hoc_add(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = hoc_select_root(ctx, self);
    return n ? select_add_impl(ctx, n, argc, argv) : JS_EXCEPTION;
}

static JSValue hoc_remove(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = hoc_select_root(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Index required");
    return select_remove_index(ctx, n, argv[0]);
}

static JSValue option_index_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = select_receiver(ctx, self, 1);
    if (!n) return JS_EXCEPTION;
    AsterNode *sel = dom_select_owner(n);
    int32_t i = 0;
    if (sel)
        for (AsterNode *p = dom_select_next(sel, NULL); p && p != n; p = dom_select_next(sel, p))
            ++i;
    return JS_NewInt32(ctx, i);
}

static JSValue option_selected_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = select_receiver(ctx, self, 1);
    return n ? JS_NewBool(ctx, n->selected) : JS_EXCEPTION;
}

static JSValue option_selected_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    AsterNode *n = select_receiver(ctx, self, 1);
    if (!n) return JS_EXCEPTION;
    dom_option_selected(n, JS_ToBool(ctx, val) != 0, true);
    return flush_select(ctx, n, ASTER_OK);
}

static JSValue option_string_get(JSContext *ctx, JSValueConst self, int mode)
{
    AsterNode *n = select_receiver(ctx, self, 1);
    if (!n) return JS_EXCEPTION;
    AsterScript *s = script_context(ctx);
    HtmlBuffer text = {0};
    AsterStatus st = dom_option_string(n, mode, &text);
    JSValue res = st == ASTER_OK ? JS_NewStringLen(ctx, html_string(&text), text.length) : script_status(ctx, st);
    html_buffer_free(s->owner, &text);
    return res;
}

static JSValue option_string_set(JSContext *ctx, JSValueConst self, JSValueConst val, int mode)
{
    AsterNode *n = select_receiver(ctx, self, 1);
    if (!n) return JS_EXCEPTION;
    size_t len = 0;
    const char *str = JS_ToCStringLen(ctx, &len, val);
    if (!str) return JS_EXCEPTION;
    if (mode == 0) {
        AsterScript *s = script_context(ctx);
        AsterNode *child = len ? dom_new(n->document, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, str, len) : NULL;
        JS_FreeCString(ctx, str);
        AsterStatus st = (len && !child) ? ASTER_NOMEM : dom_replace_all(n, child);
        if (s->custom_head) script_custom_flush(s);
        if (st == ASTER_OK) st = script_sync(s);
        return st == ASTER_OK ? JS_UNDEFINED : script_status(ctx, st);
    }
    JSValue res = set_ns_none(ctx, n, mode == 1 ? "value" : "label", str, len);
    JS_FreeCString(ctx, str);
    return res;
}

static JSValue option_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    (void)new_target;
    AsterScript *s = script_context(ctx);
    size_t text_len = 0, val_len = 0;
    const char *text = NULL, *val = NULL;
    bool has_val = argc > 1 && !JS_IsUndefined(argv[1]);
    if (argc > 0 && !JS_IsUndefined(argv[0])) {
        text = JS_ToCStringLen(ctx, &text_len, argv[0]);
        if (!text) return JS_EXCEPTION;
    }
    if (has_val) {
        val = JS_ToCStringLen(ctx, &val_len, argv[1]);
        if (!val) { JS_FreeCString(ctx, text); return JS_EXCEPTION; }
    }
    bool def_sel = argc > 2 && JS_ToBool(ctx, argv[2]);
    bool sel = argc > 3 && JS_ToBool(ctx, argv[3]);

    JSValue wrapped = JS_UNDEFINED;
    if (s->definitions) {
        wrapped = script_custom_create(s, s->document, "option", NULL);
        if (JS_IsException(wrapped)) {
            JS_FreeCString(ctx, val);
            JS_FreeCString(ctx, text);
            return JS_EXCEPTION;
        }
    }
    AsterNode *n;
    if (!JS_IsUndefined(wrapped)) {
        n = script_node(ctx, wrapped);
    } else {
        n = dom_new(s->document, ASTER_NODE_ELEMENT, ASTER_NS_HTML, "option", NULL, 0);
        if (!n) {
            JS_FreeCString(ctx, val);
            JS_FreeCString(ctx, text);
            return JS_ThrowOutOfMemory(ctx);
        }
    }

    AsterStatus st = ASTER_OK;
    if (text_len > 0) {
        AsterNode *child = dom_new(s->document, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, text, text_len);
        st = child ? dom_replace_all(n, child) : ASTER_NOMEM;
    }
    if (st == ASTER_OK && has_val)
        st = dom_attribute(n, ASTER_NS_NONE, "", "value", val, val_len);
    if (st == ASTER_OK && def_sel)
        st = dom_attribute(n, ASTER_NS_NONE, "", "selected", "", 0);
    JS_FreeCString(ctx, val);
    JS_FreeCString(ctx, text);

    if (st != ASTER_OK) {
        if (JS_IsUndefined(wrapped)) dom_discard(n);
        else JS_FreeValue(ctx, wrapped);
        return script_status(ctx, st);
    }
    n->selected = sel;
    if (s->custom_head) script_custom_flush(s);
    if (!JS_IsUndefined(wrapped)) {
        if (script_sync(s) != ASTER_OK) { JS_FreeValue(ctx, wrapped); return JS_EXCEPTION; }
        return wrapped;
    }
    return script_wrap(s, n);
}

static JSValue illegal_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

int script_select_init(AsterScript *s, JSValueConst state)
{
    (void)state;
    JSContext *ctx = s->context;
    static const JSCFunctionListEntry select_entries[] = {
        SCRIPT_IDL_GETSET_MAGIC("disabled", select_bool_get, select_bool_set, (0 << 4) | 0),
        SCRIPT_IDL_GETSET_MAGIC("multiple", select_bool_get, select_bool_set, (0 << 4) | 1),
        SCRIPT_IDL_GETSET_MAGIC("required", select_bool_get, select_bool_set, (0 << 4) | 2),
        SCRIPT_IDL_GETTER_MAGIC("form", select_form_get, 0),
        SCRIPT_IDL_GETSET_MAGIC("name", select_str_attr_get, select_str_attr_set, 0),
        SCRIPT_IDL_GETTER("type", select_type_get),
        SCRIPT_IDL_GETSET("size", select_size_get, select_size_set),
        SCRIPT_IDL_GETSET("selectedIndex", select_index_get, select_index_set),
        SCRIPT_IDL_GETSET("value", select_value_get, select_value_set),
        SCRIPT_IDL_GETSET("length", select_length_get, select_length_set),
        SCRIPT_IDL_GETTER_MAGIC("options", select_coll_get, 0),
        SCRIPT_IDL_GETTER_MAGIC("selectedOptions", select_coll_get, 1),
        SCRIPT_IDL_METHOD("add", 1, select_add),
        SCRIPT_IDL_METHOD("remove", 0, select_remove),
        SCRIPT_IDL_METHOD("item", 1, select_item),
        SCRIPT_IDL_METHOD("namedItem", 1, select_named_item),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLSelectElement", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry option_entries[] = {
        SCRIPT_IDL_GETSET_MAGIC("disabled", select_bool_get, select_bool_set, (1 << 4) | 0),
        SCRIPT_IDL_GETSET_MAGIC("defaultSelected", select_bool_get, select_bool_set, (1 << 4) | 3),
        SCRIPT_IDL_GETTER_MAGIC("form", select_form_get, 1),
        SCRIPT_IDL_GETTER("index", option_index_get),
        SCRIPT_IDL_GETSET("selected", option_selected_get, option_selected_set),
        SCRIPT_IDL_GETSET_MAGIC("value", option_string_get, option_string_set, 1),
        SCRIPT_IDL_GETSET_MAGIC("label", option_string_get, option_string_set, 2),
        SCRIPT_IDL_GETSET_MAGIC("text", option_string_get, option_string_set, 0),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLOptionElement", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry optgroup_entries[] = {
        SCRIPT_IDL_GETSET_MAGIC("disabled", select_bool_get, select_bool_set, (2 << 4) | 0),
        SCRIPT_IDL_GETSET_MAGIC("label", select_str_attr_get, select_str_attr_set, 1),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLOptGroupElement", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry hoc_entries[] = {
        SCRIPT_IDL_GETSET("length", hoc_length_get, hoc_length_set),
        SCRIPT_IDL_GETSET("selectedIndex", hoc_index_get, hoc_index_set),
        SCRIPT_IDL_METHOD("add", 1, hoc_add),
        SCRIPT_IDL_METHOD("remove", 1, hoc_remove),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLOptionsCollection", JS_PROP_CONFIGURABLE)
    };

    if (JS_SetPropertyFunctionList(ctx, s->prototypes[20], select_entries, sizeof(select_entries) / sizeof(*select_entries)) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[21], option_entries, sizeof(option_entries) / sizeof(*option_entries)) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[22], optgroup_entries, sizeof(optgroup_entries) / sizeof(*optgroup_entries)) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue hc_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "HTMLCollection");
    JSValue hoc_proto = JS_NewObjectProto(ctx, s->htmlcoll_proto);
    JSValue hoc_ctor = JS_NewCFunction2(ctx, illegal_ctor, "HTMLOptionsCollection", 0, JS_CFUNC_constructor, 0);
    JSValue opt_ctor = JS_NewCFunction2(ctx, option_ctor, "Option", 0, JS_CFUNC_constructor, 0);
    JSValue write_fn = JS_NewCFunction(ctx, select_options_write_cb, "optionsWrite", 2);
    int err = -1;

    if (JS_IsException(global) || JS_IsException(hc_ctor) || JS_IsException(hoc_proto) ||
        JS_IsException(hoc_ctor) || JS_IsException(opt_ctor) || JS_IsException(write_fn))
        goto done;

    if (JS_SetPrototype(ctx, hoc_ctor, hc_ctor) < 0 ||
        JS_SetPropertyFunctionList(ctx, hoc_proto, hoc_entries, sizeof(hoc_entries) / sizeof(*hoc_entries)) < 0 ||
        JS_SetConstructor(ctx, hoc_ctor, hoc_proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "HTMLOptionsCollection", JS_DupValue(ctx, hoc_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, opt_ctor, "prototype", JS_DupValue(ctx, s->prototypes[21]), 0) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "Option", JS_DupValue(ctx, opt_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;

    s->options_coll_proto = JS_DupValue(ctx, hoc_proto);
    s->options_write_fn = JS_DupValue(ctx, write_fn);
    err = 0;

done:
    JS_FreeValue(ctx, write_fn);
    JS_FreeValue(ctx, opt_ctor);
    JS_FreeValue(ctx, hoc_ctor);
    JS_FreeValue(ctx, hoc_proto);
    JS_FreeValue(ctx, hc_ctor);
    JS_FreeValue(ctx, global);
    return err;
}

/* Native indexed properties keep a select a native Node. No Proxy or parallel
 * JS list is placed between DOM identity, GC graph edges and event dispatch. */
int script_index_atom(JSContext *ctx, JSAtom atom, uint32_t *out)
{
    return aster_qjs_atom_array_index(ctx, atom, out);
}

static AsterNode *wrapped_node(JSContext *ctx, JSValueConst obj)
{
    ScriptNode *b = script_binding(script_context(ctx), obj);
    return b ? b->node : NULL;
}

static int get_index(JSContext *ctx, JSPropertyDescriptor *desc, JSValueConst obj, JSAtom prop)
{
    AsterNode *n = wrapped_node(ctx, obj);
    if (!dom_is(n, "select")) return script_named_get(ctx, n, obj, prop, desc);
    uint32_t index;
    int found = script_index_atom(ctx, prop, &index);
    if (found <= 0) return found;
    AsterNode *option = dom_select_item(n, index);
    if (!option) return 0;
    if (desc) {
        JSValue value = script_wrap(script_context(ctx), option);
        if (JS_IsException(value)) return -1;
        *desc = (JSPropertyDescriptor){
            .flags = JS_PROP_C_W_E, .value = value, .getter = JS_UNDEFINED, .setter = JS_UNDEFINED
        };
    }
    return 1;
}

static int own_indices(JSContext *ctx, JSPropertyEnum **out, uint32_t *length, JSValueConst obj)
{
    *out = NULL;
    *length = 0;
    AsterNode *n = wrapped_node(ctx, obj);
    if (!dom_is(n, "select")) return script_named_keys(ctx, n, obj, out, length);
    uint32_t count = dom_select_count(n);
    if (!count) return 0;
    JSPropertyEnum *p = js_malloc(ctx, (size_t)count * sizeof(*p));
    if (!p) return -1;
    for (uint32_t i = 0; i < count; ++i) {
        p[i] = (JSPropertyEnum){.is_enumerable = true, .atom = JS_NewAtomUInt32(ctx, i)};
        if (!p[i].atom) {
            for (uint32_t j = 0; j < i; ++j) JS_FreeAtom(ctx, p[j].atom);
            js_free(ctx, p);
            return -1;
        }
    }
    *out = p;
    *length = count;
    return 0;
}

static int delete_index(JSContext *ctx, JSValueConst obj, JSAtom prop)
{
    AsterNode *n = wrapped_node(ctx, obj);
    if (!dom_is(n, "select")) {
        int found = script_named_get(ctx, n, obj, prop, NULL);
        return found < 0 ? -1 : !found;
    }
    uint32_t index;
    int found = script_index_atom(ctx, prop, &index);
    return found < 0 ? -1 : !(found && dom_select_item(n, index));
}

static int define_index(JSContext *ctx, JSValueConst obj, JSAtom prop, JSValueConst value,
                        JSValueConst getter, JSValueConst setter, int flags)
{
    AsterNode *n = wrapped_node(ctx, obj);
    uint32_t index = 0;
    int found = 0;
    if (dom_is(n, "select")) {
        found = script_index_atom(ctx, prop, &index);
    } else {
        int readonly = dom_is(n, "form") ? script_index_atom(ctx, prop, &index) : 0;
        if (!readonly) readonly = script_named_get(ctx, n, obj, prop, NULL);
        if (readonly < 0) return -1;
        if (readonly) {
            if (flags & JS_PROP_THROW) { JS_ThrowTypeError(ctx, "Read-only DOM property"); return -1; }
            return 0;
        }
    }
    if (found < 0) return -1;
    if (!found) return JS_DefineProperty(ctx, obj, prop, value, getter, setter, flags | JS_PROP_NO_EXOTIC);
    if (flags & (JS_PROP_HAS_GET | JS_PROP_HAS_SET)) return 0;
    JSValue res = select_replace_at(ctx, n, index, value);
    int success = JS_IsException(res) ? -1 : 1;
    JS_FreeValue(ctx, res);
    return success;
}

JSClassExoticMethods script_node_exotic = {
    .get_own_property = get_index,
    .get_own_property_names = own_indices,
    .delete_property = delete_index,
    .define_own_property = define_index
};
