/* Aster | Native exotic NodeList, HTMLCollection, RadioNodeList, HTMLFormControlsCollection | 2026-11-28
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

enum { LIST_ITER_KEYS = 0, LIST_ITER_VALUES = 1, LIST_ITER_ENTRIES = 2 };
typedef struct {
    JSValue target;
    uint32_t index;
    uint8_t kind;
} ListIterator;

static JSClassID list_iter_class, collection_class;

static void list_iter_finalize(JSRuntime *rt, JSValue val)
{
    ListIterator *it = JS_GetOpaque(val, list_iter_class);
    if (!it) return;
    JS_FreeValueRT(rt, it->target);
    js_free_rt(rt, it);
}

static void list_iter_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    ListIterator *it = JS_GetOpaque(val, list_iter_class);
    if (it) JS_MarkValue(rt, it->target, mark);
}

static JSValue list_iter_next(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ListIterator *it = JS_GetOpaque2(ctx, self, list_iter_class);
    if (!it) return JS_EXCEPTION;
    JSValue result = JS_NewObject(ctx);
    if (JS_IsException(result)) return result;
    if (JS_IsUndefined(it->target)) {
        JS_DefinePropertyValueStr(ctx, result, "value", JS_UNDEFINED, JS_PROP_C_W_E);
        JS_DefinePropertyValueStr(ctx, result, "done", JS_TRUE, JS_PROP_C_W_E);
        return result;
    }
    JSValue len_v = JS_GetPropertyStr(ctx, it->target, "length");
    if (JS_IsException(len_v)) { JS_FreeValue(ctx, result); return JS_EXCEPTION; }
    uint32_t len = 0;
    int ok = JS_ToUint32(ctx, &len, len_v);
    JS_FreeValue(ctx, len_v);
    if (ok < 0) { JS_FreeValue(ctx, result); return JS_EXCEPTION; }
    if (it->index >= len) {
        JS_FreeValue(ctx, it->target);
        it->target = JS_UNDEFINED;
        JS_DefinePropertyValueStr(ctx, result, "value", JS_UNDEFINED, JS_PROP_C_W_E);
        JS_DefinePropertyValueStr(ctx, result, "done", JS_TRUE, JS_PROP_C_W_E);
        return result;
    }
    uint32_t idx = it->index++;
    JSValue val;
    if (it->kind == LIST_ITER_KEYS) {
        val = JS_NewUint32(ctx, idx);
    } else {
        JSValue item_fn = JS_GetPropertyStr(ctx, it->target, "item");
        JSValue idx_v = JS_NewUint32(ctx, idx);
        JSValue elem = JS_IsException(item_fn) ? JS_EXCEPTION : JS_Call(ctx, item_fn, it->target, 1, &idx_v);
        JS_FreeValue(ctx, item_fn);
        if (JS_IsException(elem)) { JS_FreeValue(ctx, result); return JS_EXCEPTION; }
        if (it->kind == LIST_ITER_VALUES) {
            val = elem;
        } else {
            val = JS_NewArray(ctx);
            if (JS_IsException(val) ||
                JS_DefinePropertyValueUint32(ctx, val, 0, JS_NewUint32(ctx, idx), JS_PROP_C_W_E) < 0 ||
                JS_DefinePropertyValueUint32(ctx, val, 1, elem, JS_PROP_C_W_E) < 0) {
                JS_FreeValue(ctx, elem);
                JS_FreeValue(ctx, val);
                JS_FreeValue(ctx, result);
                return JS_EXCEPTION;
            }
        }
    }
    if (JS_DefinePropertyValueStr(ctx, result, "value", val, JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, result, "done", JS_FALSE, JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, result);
        return JS_EXCEPTION;
    }
    return result;
}

static JSValue list_iter_self(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    return JS_DupValue(ctx, self);
}

static JSValue make_list_iterator(JSContext *ctx, JSValueConst target, int kind)
{
    JSValue obj = JS_NewObjectClass(ctx, list_iter_class);
    if (JS_IsException(obj)) return obj;
    ListIterator *it = js_malloc(ctx, sizeof(*it));
    if (!it) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    it->target = JS_DupValue(ctx, target);
    it->index = 0;
    it->kind = (uint8_t)kind;
    JS_SetOpaque(obj, it);
    return obj;
}

static JSValue generic_list_iter(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    (void)argc; (void)argv;
    /* Receiver check: either CollectionObject or TokenListObject */
    if (!JS_GetOpaque(self, collection_class) && !JS_GetOpaque(self, token_list_class))
        return JS_ThrowTypeError(ctx, "Illegal iterator receiver");
    return make_list_iterator(ctx, self, kind);
}

static JSValue generic_list_foreach(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    if (!JS_GetOpaque(self, collection_class) && !JS_GetOpaque(self, token_list_class))
        return JS_ThrowTypeError(ctx, "Illegal forEach receiver");
    if (!argc || !JS_IsFunction(ctx, argv[0]))
        return JS_ThrowTypeError(ctx, "Callback required");
    JSValue this_arg = argc > 1 ? argv[1] : JS_UNDEFINED;
    bool is_token = JS_GetOpaque(self, token_list_class) != NULL;
    JSValue len_v = JS_GetPropertyStr(ctx, self, "length");
    if (JS_IsException(len_v)) return JS_EXCEPTION;
    uint32_t length = 0;
    int ok = JS_ToUint32(ctx, &length, len_v);
    JS_FreeValue(ctx, len_v);
    if (ok < 0) return JS_EXCEPTION;
    for (uint32_t i = 0; ; ++i) {
        JSValue cur_len_v = JS_GetPropertyStr(ctx, self, "length");
        if (JS_IsException(cur_len_v)) return JS_EXCEPTION;
        uint32_t cur_len = 0;
        ok = JS_ToUint32(ctx, &cur_len, cur_len_v);
        JS_FreeValue(ctx, cur_len_v);
        if (ok < 0) return JS_EXCEPTION;
        if (is_token ? (i >= cur_len) : (i >= length)) break;
        if (i >= cur_len) continue;
        JSValue item_fn = JS_GetPropertyStr(ctx, self, "item");
        JSValue idx_v = JS_NewUint32(ctx, i);
        JSValue elem = JS_IsException(item_fn) ? JS_EXCEPTION : JS_Call(ctx, item_fn, self, 1, &idx_v);
        JS_FreeValue(ctx, item_fn);
        if (JS_IsException(elem)) return JS_EXCEPTION;
        JSValue cb_args[3] = {elem, JS_NewUint32(ctx, i), self};
        JSValue res = JS_Call(ctx, argv[0], this_arg, 3, cb_args);
        JS_FreeValue(ctx, elem);
        if (JS_IsException(res)) return JS_EXCEPTION;
        JS_FreeValue(ctx, res);
    }
    return JS_UNDEFINED;
}

typedef enum { COLL_LIVE = 0, COLL_SNAPSHOT = 1, COLL_CALLBACK = 2 } CollMode;
typedef enum {
    COLL_SUB_NODELIST = 0,
    COLL_SUB_HTMLCOLLECTION = 1,
    COLL_SUB_RADIONODELIST = 2,
    COLL_SUB_FORMCONTROLS = 3,
    COLL_SUB_OPTIONS = 4
} CollSubtype;

typedef struct {
    CollMode mode;
    CollSubtype subtype;
    bool elements;
    int kind;
    JSValue root;
    JSValue key;
    JSValue uri;
    JSValue read_fn;
    JSValue write_fn;
    JSValue *items;
    uint32_t count;
} CollectionObject;

static void coll_finalize(JSRuntime *rt, JSValue val)
{
    CollectionObject *co = JS_GetOpaque(val, collection_class);
    if (!co) return;
    JS_FreeValueRT(rt, co->root);
    JS_FreeValueRT(rt, co->key);
    JS_FreeValueRT(rt, co->uri);
    JS_FreeValueRT(rt, co->read_fn);
    JS_FreeValueRT(rt, co->write_fn);
    for (uint32_t i = 0; i < co->count; ++i) JS_FreeValueRT(rt, co->items[i]);
    js_free_rt(rt, co->items);
    js_free_rt(rt, co);
}

static void coll_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    CollectionObject *co = JS_GetOpaque(val, collection_class);
    if (!co) return;
    JS_MarkValue(rt, co->root, mark);
    JS_MarkValue(rt, co->key, mark);
    JS_MarkValue(rt, co->uri, mark);
    JS_MarkValue(rt, co->read_fn, mark);
    JS_MarkValue(rt, co->write_fn, mark);
    for (uint32_t i = 0; i < co->count; ++i) JS_MarkValue(rt, co->items[i], mark);
}

static JSValue coll_read_raw(JSContext *ctx, CollectionObject *co, int64_t idx, JSValueConst named)
{
    if (co->mode == COLL_SNAPSHOT) {
        if (idx == -1) return JS_NewUint32(ctx, co->count);
        if (idx < 0 || (uint64_t)idx >= co->count) return JS_NULL;
        return JS_DupValue(ctx, co->items[(uint32_t)idx]);
    }
    if (co->mode == COLL_LIVE) {
        JSValue args[6] = { co->root, JS_NewInt32(ctx, co->kind), co->key, JS_NewInt64(ctx, idx), named, co->uri };
        int argc = JS_IsUndefined(co->uri) ? (JS_IsUndefined(named) ? 4 : 5) : 6;
        return script_collection(ctx, JS_UNDEFINED, argc, args);
    }
    JSValue args[2] = { JS_NewInt64(ctx, idx), named };
    int argc = JS_IsUndefined(named) ? 1 : 2;
    return JS_Call(ctx, co->read_fn, JS_UNDEFINED, argc, args);
}

static bool coll_has_proto_prop(JSContext *ctx, JSValueConst obj, JSAtom prop)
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

static JSValue coll_named_lookup(JSContext *ctx, CollectionObject *co, JSValueConst obj, JSAtom prop)
{
    if (!co->elements) return JS_NULL;
    JSValue key_val = JS_AtomToValue(ctx, prop);
    if (!JS_IsString(key_val)) { JS_FreeValue(ctx, key_val); return JS_NULL; }
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, key_val);
    if (!s || !len) { JS_FreeCString(ctx, s); JS_FreeValue(ctx, key_val); return s ? JS_NULL : JS_EXCEPTION; }
    JS_FreeCString(ctx, s);
    if (coll_has_proto_prop(ctx, obj, prop)) { JS_FreeValue(ctx, key_val); return JS_NULL; }
    JSValue res = coll_read_raw(ctx, co, -2, key_val);
    JS_FreeValue(ctx, key_val);
    return res;
}

static int coll_get_own(JSContext *ctx, JSPropertyDescriptor *desc, JSValueConst obj, JSAtom prop)
{
    CollectionObject *co = JS_GetOpaque(obj, collection_class);
    if (!co) return 0;
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    JSValue val;
    if (is_idx) {
        val = coll_read_raw(ctx, co, (int64_t)idx, JS_UNDEFINED);
    } else {
        if (!co->elements) return 0;
        val = coll_named_lookup(ctx, co, obj, prop);
    }
    if (JS_IsException(val)) return -1;
    if (JS_IsNull(val) || JS_IsUndefined(val)) { JS_FreeValue(ctx, val); return 0; }
    if (desc) {
        bool writable = co->subtype == COLL_SUB_OPTIONS && is_idx;
        bool enumerable = is_idx || co->subtype == COLL_SUB_OPTIONS || co->subtype == COLL_SUB_FORMCONTROLS;
        *desc = (JSPropertyDescriptor){
            .flags = JS_PROP_CONFIGURABLE | (writable ? JS_PROP_WRITABLE : 0) | (enumerable ? JS_PROP_ENUMERABLE : 0),
            .value = val, .getter = JS_UNDEFINED, .setter = JS_UNDEFINED
        };
    } else {
        JS_FreeValue(ctx, val);
    }
    return 1;
}

static int coll_own_names(JSContext *ctx, JSPropertyEnum **out, uint32_t *plen, JSValueConst obj)
{
    *out = NULL; *plen = 0;
    CollectionObject *co = JS_GetOpaque(obj, collection_class);
    if (!co) return 0;
    JSValue len_v = coll_read_raw(ctx, co, -1, JS_UNDEFINED);
    if (JS_IsException(len_v)) return -1;
    uint32_t len = 0;
    int ok = JS_ToUint32(ctx, &len, len_v);
    JS_FreeValue(ctx, len_v);
    if (ok < 0) return -1;
    if (!len) return 0;
    uint32_t cap = co->elements ? len * 3 : len;
    if (cap < len) cap = len;
    JSPropertyEnum *tab = js_malloc(ctx, (size_t)cap * sizeof(*tab));
    if (!tab) return -1;
    uint32_t count = 0;
    for (uint32_t i = 0; i < len; ++i) {
        JSAtom a = JS_NewAtomUInt32(ctx, i);
        if (a == JS_ATOM_NULL) goto fail;
        tab[count++] = (JSPropertyEnum){.is_enumerable = true, .atom = a};
    }
    if (co->elements) {
        bool named_enum = co->subtype == COLL_SUB_OPTIONS || co->subtype == COLL_SUB_FORMCONTROLS;
        for (uint32_t i = 0; i < len; ++i) {
            JSValue item = coll_read_raw(ctx, co, (int64_t)i, JS_UNDEFINED);
            if (JS_IsException(item)) goto fail;
            AsterNode *n = script_node(ctx, item);
            JS_FreeValue(ctx, item);
            if (!n) continue;
            AsterStringView attrs[2];
            int nattrs = 0;
            AsterStringView id = dom_control_attr(n, "id", NULL);
            if (id.length) attrs[nattrs++] = id;
            if (n->type == ASTER_NODE_ELEMENT && n->ns == ASTER_NS_HTML) {
                AsterStringView nm = dom_control_attr(n, "name", NULL);
                if (nm.length) attrs[nattrs++] = nm;
            }
            for (int k = 0; k < nattrs; ++k) {
                JSAtom a = JS_NewAtomLen(ctx, attrs[k].data, attrs[k].length);
                if (a == JS_ATOM_NULL) goto fail;
                bool skip = coll_has_proto_prop(ctx, obj, a);
                for (uint32_t j = 0; !skip && j < count; ++j)
                    if (tab[j].atom == a) skip = true;
                if (skip) { JS_FreeAtom(ctx, a); continue; }
                if (count == cap) {
                    uint32_t ncap = cap * 2;
                    JSPropertyEnum *ntab = js_realloc(ctx, tab, (size_t)ncap * sizeof(*ntab));
                    if (!ntab) { JS_FreeAtom(ctx, a); goto fail; }
                    tab = ntab; cap = ncap;
                }
                tab[count++] = (JSPropertyEnum){.is_enumerable = named_enum, .atom = a};
            }
        }
    }
    *out = tab;
    *plen = count;
    return 0;
fail:
    for (uint32_t j = 0; j < count; ++j) JS_FreeAtom(ctx, tab[j].atom);
    js_free(ctx, tab);
    return -1;
}

static int coll_set_prop(JSContext *ctx, JSValueConst obj, JSAtom prop, JSValueConst val,
                         JSValueConst receiver, int flags)
{
    CollectionObject *co = JS_GetOpaque(obj, collection_class);
    if (!co) return -1;
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    if (is_idx) {
        if (co->subtype == COLL_SUB_OPTIONS && JS_IsFunction(ctx, co->write_fn)) {
            JSValue args[2] = { JS_NewUint32(ctx, idx), val };
            JSValue res = JS_Call(ctx, co->write_fn, co->root, 2, args);
            if (JS_IsException(res)) return -1;
            JS_FreeValue(ctx, res);
            return 1;
        }
        return aster_qjs_readonly_property(ctx, flags, prop);
    }
    if (co->elements) {
        JSValue named = coll_named_lookup(ctx, co, obj, prop);
        if (JS_IsException(named)) return -1;
        bool has_named = !JS_IsNull(named) && !JS_IsUndefined(named);
        JS_FreeValue(ctx, named);
        if (has_named) return aster_qjs_readonly_property(ctx, flags, prop);
    }
    /* Check prototype setter (e.g. RadioNodeList.value, HTMLOptionsCollection.length/selectedIndex) */
    JSValue proto = JS_GetPrototype(ctx, obj);
    while (JS_IsObject(proto)) {
        JSPropertyDescriptor pdesc;
        int has = JS_GetOwnProperty(ctx, &pdesc, proto, prop);
        if (has < 0) { JS_FreeValue(ctx, proto); return -1; }
        if (has) {
            JS_FreeValue(ctx, proto);
            if (pdesc.flags & JS_PROP_GETSET) {
                JSValue setter = pdesc.setter;
                JS_FreeValue(ctx, pdesc.getter);
                if (JS_IsUndefined(setter)) return aster_qjs_readonly_property(ctx, flags, prop);
                JSValue r = JS_Call(ctx, setter, receiver, 1, &val);
                JS_FreeValue(ctx, setter);
                if (JS_IsException(r)) return -1;
                JS_FreeValue(ctx, r);
                return 1;
            }
            bool writable = (pdesc.flags & JS_PROP_WRITABLE) != 0;
            JS_FreeValue(ctx, pdesc.value);
            if (!writable) return aster_qjs_readonly_property(ctx, flags, prop);
            break;
        }
        JSValue next = JS_GetPrototype(ctx, proto);
        JS_FreeValue(ctx, proto);
        proto = next;
    }
    return JS_DefineProperty(ctx, receiver, prop, val, JS_UNDEFINED, JS_UNDEFINED,
                             JS_PROP_HAS_VALUE | JS_PROP_HAS_WRITABLE | JS_PROP_HAS_ENUMERABLE |
                             JS_PROP_HAS_CONFIGURABLE | JS_PROP_C_W_E | JS_PROP_NO_EXOTIC | (flags & JS_PROP_THROW));
}

static int coll_define(JSContext *ctx, JSValueConst obj, JSAtom prop, JSValueConst val,
                       JSValueConst getter, JSValueConst setter, int flags)
{
    CollectionObject *co = JS_GetOpaque(obj, collection_class);
    if (!co) return -1;
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    if (is_idx) {
        if (co->subtype == COLL_SUB_OPTIONS && JS_IsFunction(ctx, co->write_fn)) {
            if (flags & (JS_PROP_HAS_GET | JS_PROP_HAS_SET)) return aster_qjs_readonly_property(ctx, flags, prop);
            JSValue v = (flags & JS_PROP_HAS_VALUE) ? val : JS_UNDEFINED;
            JSValue args[2] = { JS_NewUint32(ctx, idx), v };
            JSValue res = JS_Call(ctx, co->write_fn, co->root, 2, args);
            if (JS_IsException(res)) return -1;
            JS_FreeValue(ctx, res);
            return 1;
        }
        return aster_qjs_readonly_property(ctx, flags, prop);
    }
    if (co->elements) {
        JSValue named = coll_named_lookup(ctx, co, obj, prop);
        if (JS_IsException(named)) return -1;
        bool has_named = !JS_IsNull(named) && !JS_IsUndefined(named);
        JS_FreeValue(ctx, named);
        if (has_named) return aster_qjs_readonly_property(ctx, flags, prop);
    }
    return JS_DefineProperty(ctx, obj, prop, val, getter, setter, flags | JS_PROP_NO_EXOTIC);
}

static int coll_delete(JSContext *ctx, JSValueConst obj, JSAtom prop)
{
    CollectionObject *co = JS_GetOpaque(obj, collection_class);
    if (!co) return 1;
    uint32_t idx;
    int is_idx = aster_qjs_atom_array_index(ctx, prop, &idx);
    if (is_idx < 0) return -1;
    if (is_idx) {
        JSValue val = coll_read_raw(ctx, co, (int64_t)idx, JS_UNDEFINED);
        if (JS_IsException(val)) return -1;
        bool has = !JS_IsNull(val) && !JS_IsUndefined(val);
        JS_FreeValue(ctx, val);
        return !has;
    }
    if (co->elements) {
        JSValue named = coll_named_lookup(ctx, co, obj, prop);
        if (JS_IsException(named)) return -1;
        bool has = !JS_IsNull(named) && !JS_IsUndefined(named);
        JS_FreeValue(ctx, named);
        return !has;
    }
    return 1;
}

static int coll_prevent_extensions(JSContext *ctx, JSValueConst obj)
{
    (void)ctx; (void)obj;
    return 0;
}

static JSClassExoticMethods coll_exotic = {
    .get_own_property = coll_get_own,
    .get_own_property_names = coll_own_names,
    .set_property = coll_set_prop,
    .define_own_property = coll_define,
    .delete_property = coll_delete,
    .prevent_extensions = coll_prevent_extensions
};

static JSValue coll_length_get(JSContext *ctx, JSValueConst self)
{
    CollectionObject *co = JS_GetOpaque2(ctx, self, collection_class);
    if (!co) return JS_EXCEPTION;
    return coll_read_raw(ctx, co, -1, JS_UNDEFINED);
}

static JSValue coll_item(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    CollectionObject *co = JS_GetOpaque2(ctx, self, collection_class);
    if (!co) return JS_EXCEPTION;
    if (!argc) return JS_ThrowTypeError(ctx, "Index required");
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0) return JS_EXCEPTION;
    return coll_read_raw(ctx, co, (int64_t)idx, JS_UNDEFINED);
}

static JSValue coll_named_item(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int form_controls)
{
    CollectionObject *co = JS_GetOpaque2(ctx, self, collection_class);
    if (!co) return JS_EXCEPTION;
    if (form_controls && co->subtype != COLL_SUB_FORMCONTROLS)
        return JS_ThrowTypeError(ctx, "Illegal collection receiver");
    if (!argc) return JS_ThrowTypeError(ctx, "Name required");
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!s) return JS_EXCEPTION;
    if (!len) { JS_FreeCString(ctx, s); return JS_NULL; }
    JSValue key = JS_NewStringLen(ctx, s, len);
    JS_FreeCString(ctx, s);
    if (JS_IsException(key)) return key;
    int64_t op = (!form_controls && co->subtype == COLL_SUB_FORMCONTROLS) ? -5 : -2;
    JSValue res = coll_read_raw(ctx, co, op, key);
    JS_FreeValue(ctx, key);
    return res;
}

static JSValue radio_value_get(JSContext *ctx, JSValueConst self)
{
    CollectionObject *co = JS_GetOpaque2(ctx, self, collection_class);
    if (!co || co->subtype != COLL_SUB_RADIONODELIST)
        return JS_ThrowTypeError(ctx, "Illegal collection receiver");
    return coll_read_raw(ctx, co, -3, JS_UNDEFINED);
}

static JSValue radio_value_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    CollectionObject *co = JS_GetOpaque2(ctx, self, collection_class);
    if (!co || co->subtype != COLL_SUB_RADIONODELIST)
        return JS_ThrowTypeError(ctx, "Illegal collection receiver");
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, val);
    if (!s) return JS_EXCEPTION;
    JSValue str = JS_NewStringLen(ctx, s, len);
    JS_FreeCString(ctx, s);
    if (JS_IsException(str)) return str;
    JSValue res = coll_read_raw(ctx, co, -4, str);
    JS_FreeValue(ctx, str);
    return res;
}

static JSValue create_coll_obj(JSContext *ctx, JSValueConst proto, CollMode mode, CollSubtype subtype, bool elements)
{
    JSValue obj = JS_NewObjectProtoClass(ctx, proto, collection_class);
    if (JS_IsException(obj)) return obj;
    CollectionObject *co = js_mallocz(ctx, sizeof(*co));
    if (!co) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    co->mode = mode;
    co->subtype = subtype;
    co->elements = elements;
    co->root = JS_UNDEFINED;
    co->key = JS_UNDEFINED;
    co->uri = JS_UNDEFINED;
    co->read_fn = JS_UNDEFINED;
    co->write_fn = JS_UNDEFINED;
    JS_SetOpaque(obj, co);
    return obj;
}

JSValue script_nodelist_snapshot(JSContext *ctx, JSValue *items, uint32_t count)
{
    AsterScript *s = script_context(ctx);
    JSValue obj = create_coll_obj(ctx, s->nodelist_proto, COLL_SNAPSHOT, COLL_SUB_NODELIST, false);
    if (JS_IsException(obj)) {
        for (uint32_t i = 0; i < count; ++i) JS_FreeValue(ctx, items[i]);
        js_free(ctx, items);
        return obj;
    }
    CollectionObject *co = JS_GetOpaque(obj, collection_class);
    co->items = items;
    co->count = count;
    return obj;
}

static JSValue create_live_coll(JSContext *ctx, JSValueConst proto, CollSubtype subtype, bool elements,
                                JSValueConst root, int kind, JSValueConst key, JSValueConst uri)
{
    JSValue obj = create_coll_obj(ctx, proto, COLL_LIVE, subtype, elements);
    if (JS_IsException(obj)) return obj;
    CollectionObject *co = JS_GetOpaque(obj, collection_class);
    co->kind = kind;
    co->root = JS_DupValue(ctx, root);
    co->key = JS_DupValue(ctx, key);
    co->uri = JS_DupValue(ctx, uri);
    return obj;
}

/* Native bridge for web.js / select.js / controls.js: collection(read, elements, custom, prototype) */
static JSValue native_collection_factory(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    if (argc < 1) return JS_ThrowTypeError(ctx, "Collection reader required");
    bool elements = argc > 1 && JS_ToBool(ctx, argv[1]);
    JSValueConst custom = argc > 2 && JS_IsObject(argv[2]) ? argv[2] : JS_UNDEFINED;
    JSValueConst proto_arg = argc > 3 && JS_IsObject(argv[3]) ? argv[3] : JS_UNDEFINED;

    JSValue proto = JS_UNDEFINED;
    CollSubtype subtype = elements ? COLL_SUB_HTMLCOLLECTION : COLL_SUB_NODELIST;
    if (!JS_IsUndefined(proto_arg)) {
        proto = JS_DupValue(ctx, proto_arg);
        if (JS_StrictEq(ctx, proto, s->radio_proto)) subtype = COLL_SUB_RADIONODELIST;
        else if (JS_StrictEq(ctx, proto, s->form_controls_proto)) subtype = COLL_SUB_FORMCONTROLS;
    } else if (!JS_IsUndefined(custom)) {
        proto = JS_GetPropertyStr(ctx, custom, "prototype");
        if (JS_IsException(proto)) return proto;
        subtype = COLL_SUB_OPTIONS;
    } else {
        proto = JS_DupValue(ctx, elements ? s->htmlcoll_proto : s->nodelist_proto);
    }

    JSValue obj = create_coll_obj(ctx, proto, COLL_CALLBACK, subtype, elements);
    JS_FreeValue(ctx, proto);
    if (JS_IsException(obj)) return obj;
    CollectionObject *co = JS_GetOpaque(obj, collection_class);
    co->read_fn = JS_DupValue(ctx, argv[0]);
    if (!JS_IsUndefined(custom)) {
        co->root = JS_GetPropertyStr(ctx, custom, "root");
        co->write_fn = JS_GetPropertyStr(ctx, custom, "write");
        if (JS_IsException(co->root) || JS_IsException(co->write_fn)) {
            JS_FreeValue(ctx, obj);
            return JS_EXCEPTION;
        }
    }
    return obj;
}

static JSValue native_snapshot_list(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (!argc) return script_nodelist_snapshot(ctx, NULL, 0);
    JSValue len_v = JS_GetPropertyStr(ctx, argv[0], "length");
    if (JS_IsException(len_v)) return JS_EXCEPTION;
    uint32_t len = 0;
    int ok = JS_ToUint32(ctx, &len, len_v);
    JS_FreeValue(ctx, len_v);
    if (ok < 0) return JS_EXCEPTION;
    JSValue *items = len ? js_malloc(ctx, (size_t)len * sizeof(*items)) : NULL;
    if (len && !items) return JS_EXCEPTION;
    for (uint32_t i = 0; i < len; ++i) {
        items[i] = JS_GetPropertyUint32(ctx, argv[0], i);
        if (JS_IsException(items[i])) {
            for (uint32_t j = 0; j < i; ++j) JS_FreeValue(ctx, items[j]);
            js_free(ctx, items);
            return JS_EXCEPTION;
        }
    }
    return script_nodelist_snapshot(ctx, items, len);
}

static JSValue native_collection_root(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    CollectionObject *co = argc ? JS_GetOpaque(argv[0], collection_class) : NULL;
    if (!co || co->subtype != COLL_SUB_OPTIONS)
        return JS_ThrowTypeError(ctx, "Illegal options receiver");
    return JS_DupValue(ctx, co->root);
}

JSValue script_options_collection_root(JSContext *ctx, JSValueConst self)
{
    CollectionObject *co = JS_GetOpaque(self, collection_class);
    if (!co || co->subtype != COLL_SUB_OPTIONS)
        return JS_ThrowTypeError(ctx, "Illegal options receiver");
    return JS_DupValue(ctx, co->root);
}

JSValue script_create_options_collection(AsterScript *s, JSValueConst select_obj, bool all_options)
{
    JSContext *ctx = s->context;
    JSValue obj = create_live_coll(ctx, all_options ? s->options_coll_proto : s->htmlcoll_proto,
                                   all_options ? COLL_SUB_OPTIONS : COLL_SUB_HTMLCOLLECTION,
                                   true, select_obj, all_options ? 3 : 4, JS_NULL, JS_UNDEFINED);
    if (!JS_IsException(obj) && all_options) {
        CollectionObject *co = JS_GetOpaque(obj, collection_class);
        co->write_fn = JS_DupValue(ctx, s->options_write_fn);
    }
    return obj;
}

/* Direct C DOM collection properties & methods */
static JSValue node_child_nodes_get(JSContext *ctx, JSValueConst self)
{
    AsterScript *s = script_context(ctx);
    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return JS_EXCEPTION;
    if (!JS_IsUndefined(b->child_nodes)) return JS_DupValue(ctx, b->child_nodes);
    JSValue obj = create_live_coll(ctx, s->nodelist_proto, COLL_SUB_NODELIST, false, self, 0, JS_NULL, JS_UNDEFINED);
    if (JS_IsException(obj)) return obj;
    b->child_nodes = obj;
    return JS_DupValue(ctx, obj);
}

static JSValue parent_children_get(JSContext *ctx, JSValueConst self)
{
    AsterScript *s = script_context(ctx);
    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return JS_EXCEPTION;
    if (!JS_IsUndefined(b->children)) return JS_DupValue(ctx, b->children);
    JSValue obj = create_live_coll(ctx, s->htmlcoll_proto, COLL_SUB_HTMLCOLLECTION, true, self, 1, JS_NULL, JS_UNDEFINED);
    if (JS_IsException(obj)) return obj;
    b->children = obj;
    return JS_DupValue(ctx, obj);
}

static JSValue get_elements_by_tag(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterScript *s = script_context(ctx);
    if (!argc) return JS_ThrowTypeError(ctx, "Name required");
    if (!script_binding2(ctx, self)) return JS_EXCEPTION;
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!text) return JS_EXCEPTION;
    JSValue name = JS_NewStringLen(ctx, text, len);
    JS_FreeCString(ctx, text);
    if (JS_IsException(name)) return name;
    JSValue obj = create_live_coll(ctx, s->htmlcoll_proto, COLL_SUB_HTMLCOLLECTION, true, self, 2, name, JS_UNDEFINED);
    JS_FreeValue(ctx, name);
    return obj;
}

static JSValue get_elements_by_tag_ns(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int expected_type)
{
    AsterScript *s = script_context(ctx);
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if ((int)n->type != expected_type || argc < 2)
        return JS_ThrowTypeError(ctx, "Namespace and local name required");
    JSValue uri = JS_IsNull(argv[0]) || JS_IsUndefined(argv[0]) ? JS_NewString(ctx, "") : JS_ToString(ctx, argv[0]);
    if (JS_IsException(uri)) return uri;
    JSValue local = JS_ToString(ctx, argv[1]);
    if (JS_IsException(local)) { JS_FreeValue(ctx, uri); return local; }
    JSValue obj = create_live_coll(ctx, s->htmlcoll_proto, COLL_SUB_HTMLCOLLECTION, true, self, COLLECTION_BY_NS, local, uri);
    JS_FreeValue(ctx, local);
    JS_FreeValue(ctx, uri);
    return obj;
}

static JSValue get_elements_by_class(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int expected_type)
{
    AsterScript *s = script_context(ctx);
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if ((int)n->type != expected_type) return JS_ThrowTypeError(ctx, "Illegal receiver");
    if (!argc) return JS_ThrowTypeError(ctx, "Class names required");
    JSValue names = JS_ToString(ctx, argv[0]);
    if (JS_IsException(names)) return names;
    JSValue obj = create_live_coll(ctx, s->htmlcoll_proto, COLL_SUB_HTMLCOLLECTION, true, self, 5, names, JS_UNDEFINED);
    JS_FreeValue(ctx, names);
    return obj;
}

static JSValue doc_get_elements_by_name(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterScript *s = script_context(ctx);
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_DOCUMENT || !argc) return JS_ThrowTypeError(ctx, "Document and name required");
    JSValue name = JS_ToString(ctx, argv[0]);
    if (JS_IsException(name)) return name;
    JSValue obj = create_live_coll(ctx, s->nodelist_proto, COLL_SUB_NODELIST, false, self, COLLECTION_BY_NAME, name, JS_UNDEFINED);
    JS_FreeValue(ctx, name);
    return obj;
}

static JSValue doc_list_get(JSContext *ctx, JSValueConst self, int kind)
{
    AsterScript *s = script_context(ctx);
    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return JS_EXCEPTION;
    if (b->node->type != ASTER_NODE_DOCUMENT) return JS_ThrowTypeError(ctx, "Document required");
    if (JS_IsUndefined(b->state)) {
        b->state = JS_NewArray(ctx);
        if (JS_IsException(b->state)) { b->state = JS_UNDEFINED; return JS_EXCEPTION; }
    }
    const char *key = kind == COLLECTION_FORMS ? "_dl_forms" :
                      kind == COLLECTION_IMAGES ? "_dl_images" :
                      kind == COLLECTION_EMBEDS ? "_dl_embeds" :
                      kind == COLLECTION_LINKS ? "_dl_links" : "_dl_scripts";
    JSValue cached = JS_GetPropertyStr(ctx, b->state, key);
    if (!JS_IsUndefined(cached)) return cached;
    JSValue obj = create_live_coll(ctx, s->htmlcoll_proto, COLL_SUB_HTMLCOLLECTION, true, self, kind, JS_NULL, JS_UNDEFINED);
    if (JS_IsException(obj)) return obj;
    if (JS_SetPropertyStr(ctx, b->state, key, JS_DupValue(ctx, obj)) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue illegal_coll_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static int init_collections_and_tokens(AsterScript *s, JSValue *out_factory, JSValue *out_snapshot, JSValue *out_root)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&list_iter_class);
    JS_NewClassID(&collection_class);
    JS_NewClassID(&token_list_class);

    JSClassDef iter_def = {.class_name = "ListIterator", .finalizer = list_iter_finalize, .gc_mark = list_iter_mark};
    JSClassDef coll_def = {.class_name = "Collection", .finalizer = coll_finalize, .gc_mark = coll_mark, .exotic = &coll_exotic};
    JSClassDef tl_def = {.class_name = "DOMTokenList", .finalizer = token_list_finalize, .gc_mark = token_list_mark, .exotic = &token_list_exotic};
    if (script_ensure_class(s->runtime, list_iter_class, &iter_def) < 0 ||
        script_ensure_class(s->runtime, collection_class, &coll_def) < 0 ||
        script_ensure_class(s->runtime, token_list_class, &tl_def) < 0)
        return -1;
    aster_qjs_set_index_only_exotic(s->runtime, token_list_class);

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue iter_proto = JS_NewObject(ctx);
    JSValue nl_proto = JS_NewObject(ctx);
    JSValue nl_ctor = JS_NewCFunction2(ctx, illegal_coll_ctor, "NodeList", 0, JS_CFUNC_constructor, 0);
    JSValue hc_proto = JS_NewObject(ctx);
    JSValue hc_ctor = JS_NewCFunction2(ctx, illegal_coll_ctor, "HTMLCollection", 0, JS_CFUNC_constructor, 0);
    JSValue rn_proto = JS_IsException(nl_proto) ? JS_EXCEPTION : JS_NewObjectProto(ctx, nl_proto);
    JSValue rn_ctor = JS_NewCFunction2(ctx, illegal_coll_ctor, "RadioNodeList", 0, JS_CFUNC_constructor, 0);
    JSValue fc_proto = JS_IsException(hc_proto) ? JS_EXCEPTION : JS_NewObjectProto(ctx, hc_proto);
    JSValue fc_ctor = JS_NewCFunction2(ctx, illegal_coll_ctor, "HTMLFormControlsCollection", 0, JS_CFUNC_constructor, 0);
    JSValue tl_proto = JS_NewObject(ctx);
    JSValue tl_ctor = JS_NewCFunction2(ctx, illegal_coll_ctor, "DOMTokenList", 0, JS_CFUNC_constructor, 0);
    int error = -1;

    if (JS_IsException(global) || JS_IsException(iter_proto) ||
        JS_IsException(nl_proto) || JS_IsException(nl_ctor) ||
        JS_IsException(hc_proto) || JS_IsException(hc_ctor) ||
        JS_IsException(rn_proto) || JS_IsException(rn_ctor) ||
        JS_IsException(fc_proto) || JS_IsException(fc_ctor) ||
        JS_IsException(tl_proto) || JS_IsException(tl_ctor))
        goto done;

    JSValue sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
    JSValue sym_iter = JS_IsException(sym_ctor) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, sym_ctor, "iterator");
    JS_FreeValue(ctx, sym_ctor);
    JSAtom iter_atom = JS_IsException(sym_iter) ? JS_ATOM_NULL : JS_ValueToAtom(ctx, sym_iter);
    JS_FreeValue(ctx, sym_iter);
    if (iter_atom == JS_ATOM_NULL) goto done;

    static const JSCFunctionListEntry iter_members[] = {
        {"next", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = list_iter_next}}}
    };
    JSValue iter_self_fn = JS_NewCFunction(ctx, list_iter_self, "[Symbol.iterator]", 0);
    if (JS_SetPropertyFunctionList(ctx, iter_proto, iter_members, 1) < 0 ||
        JS_IsException(iter_self_fn) ||
        JS_DefinePropertyValue(ctx, iter_proto, iter_atom, iter_self_fn, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0) {
        JS_FreeAtom(ctx, iter_atom);
        goto done;
    }
    JS_SetClassProto(ctx, list_iter_class, JS_DupValue(ctx, iter_proto));

    static const JSCFunctionListEntry nl_members[] = {
        {"length", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = {.get.getter = coll_length_get}},
        {"item", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = coll_item}}},
        {"keys", JS_PROP_C_W_E, JS_DEF_CFUNC, LIST_ITER_KEYS, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = generic_list_iter}}},
        {"values", JS_PROP_C_W_E, JS_DEF_CFUNC, LIST_ITER_VALUES, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = generic_list_iter}}},
        {"entries", JS_PROP_C_W_E, JS_DEF_CFUNC, LIST_ITER_ENTRIES, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = generic_list_iter}}},
        {"forEach", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = generic_list_foreach}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "NodeList", JS_PROP_CONFIGURABLE)
    };
    JSValue nl_values = JS_UNDEFINED;
    if (JS_SetPropertyFunctionList(ctx, nl_proto, nl_members, sizeof(nl_members) / sizeof(*nl_members)) < 0) {
        JS_FreeAtom(ctx, iter_atom); goto done;
    }
    nl_values = JS_GetPropertyStr(ctx, nl_proto, "values");
    if (JS_IsException(nl_values) ||
        JS_DefinePropertyValue(ctx, nl_proto, iter_atom, nl_values, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0) {
        JS_FreeAtom(ctx, iter_atom); goto done;
    }

    static const JSCFunctionListEntry hc_members[] = {
        {"length", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = {.get.getter = coll_length_get}},
        {"item", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = coll_item}}},
        {"namedItem", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = coll_named_item}}},
        JS_ALIAS_BASE_DEF("[Symbol.iterator]", "values", 1),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLCollection", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry rn_members[] = {
        {"value", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0,
         .u.getset = {.get.getter = radio_value_get, .set.setter = radio_value_set}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "RadioNodeList", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry fc_members[] = {
        {"namedItem", JS_PROP_C_W_E, JS_DEF_CFUNC, 1, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = coll_named_item}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLFormControlsCollection", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry tl_members[] = {
        {"value", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0,
         .u.getset = {.get.getter = token_list_value_get, .set.setter = token_list_value_set}},
        {"length", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = {.get.getter = token_list_length_get}},
        {"item", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = token_list_item}}},
        {"contains", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = token_list_contains}}},
        {"add", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = token_list_add}}},
        {"remove", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = token_list_remove}}},
        {"toggle", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = token_list_toggle}}},
        {"replace", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {2, JS_CFUNC_generic, {.generic = token_list_replace}}},
        {"supports", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = token_list_supports}}},
        {"keys", JS_PROP_C_W_E, JS_DEF_CFUNC, LIST_ITER_KEYS, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = generic_list_iter}}},
        {"values", JS_PROP_C_W_E, JS_DEF_CFUNC, LIST_ITER_VALUES, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = generic_list_iter}}},
        {"entries", JS_PROP_C_W_E, JS_DEF_CFUNC, LIST_ITER_ENTRIES, .u.func = {0, JS_CFUNC_generic_magic, {.generic_magic = generic_list_iter}}},
        {"forEach", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = generic_list_foreach}}},
        {"toString", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {0, JS_CFUNC_generic, {.generic = token_list_to_string}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMTokenList", JS_PROP_CONFIGURABLE)
    };

    if (JS_SetPropertyFunctionList(ctx, hc_proto, hc_members, sizeof(hc_members) / sizeof(*hc_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, rn_proto, rn_members, sizeof(rn_members) / sizeof(*rn_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, fc_proto, fc_members, sizeof(fc_members) / sizeof(*fc_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, tl_proto, tl_members, sizeof(tl_members) / sizeof(*tl_members)) < 0) {
        JS_FreeAtom(ctx, iter_atom); goto done;
    }
    JSValue tl_values = JS_GetPropertyStr(ctx, tl_proto, "values");
    int tl_it_ok = JS_IsException(tl_values) ? -1 :
        JS_DefinePropertyValue(ctx, tl_proto, iter_atom, tl_values, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
    JS_FreeAtom(ctx, iter_atom);
    if (tl_it_ok < 0) goto done;

    if (JS_SetConstructor(ctx, nl_ctor, nl_proto) < 0 ||
        JS_SetConstructor(ctx, hc_ctor, hc_proto) < 0 ||
        JS_SetConstructor(ctx, rn_ctor, rn_proto) < 0 ||
        JS_SetPrototype(ctx, rn_ctor, nl_ctor) < 0 ||
        JS_SetConstructor(ctx, fc_ctor, fc_proto) < 0 ||
        JS_SetPrototype(ctx, fc_ctor, hc_ctor) < 0 ||
        JS_SetConstructor(ctx, tl_ctor, tl_proto) < 0)
        goto done;

    JS_SetClassProto(ctx, token_list_class, JS_DupValue(ctx, tl_proto));
    s->nodelist_proto = JS_DupValue(ctx, nl_proto);
    s->htmlcoll_proto = JS_DupValue(ctx, hc_proto);
    s->radio_proto = JS_DupValue(ctx, rn_proto);
    s->form_controls_proto = JS_DupValue(ctx, fc_proto);

    if (JS_DefinePropertyValueStr(ctx, global, "NodeList", JS_DupValue(ctx, nl_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "HTMLCollection", JS_DupValue(ctx, hc_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "RadioNodeList", JS_DupValue(ctx, rn_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "HTMLFormControlsCollection", JS_DupValue(ctx, fc_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMTokenList", JS_DupValue(ctx, tl_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;

    /* Install DOMTokenList properties on Element / HTML* prototypes */
    static const JSCFunctionListEntry elem_tl[] = {
        {"classList", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, TL_CLASSLIST,
         .u.getset = {.get.getter_magic = element_token_list_get, .set.setter_magic = element_token_list_set}},
        {"part", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, TL_PART,
         .u.getset = {.get.getter_magic = element_token_list_get, .set.setter_magic = element_token_list_set}}
    };
    static const JSCFunctionListEntry anchor_tl[] = {
        {"relList", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, TL_ANCHOR_REL,
         .u.getset = {.get.getter_magic = element_token_list_get, .set.setter_magic = element_token_list_set}}
    };
    static const JSCFunctionListEntry area_tl[] = {
        {"relList", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, TL_AREA_REL,
         .u.getset = {.get.getter_magic = element_token_list_get, .set.setter_magic = element_token_list_set}}
    };
    static const JSCFunctionListEntry link_tl[] = {
        {"relList", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, TL_LINK_REL,
         .u.getset = {.get.getter_magic = element_token_list_get, .set.setter_magic = element_token_list_set}},
        {"sizes", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, TL_LINK_SIZES,
         .u.getset = {.get.getter_magic = element_token_list_get, .set.setter_magic = element_token_list_set}},
        {"blocking", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, TL_LINK_BLOCKING,
         .u.getset = {.get.getter_magic = element_token_list_get, .set.setter_magic = element_token_list_set}}
    };
    static const JSCFunctionListEntry script_tl[] = {
        {"blocking", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, TL_SCRIPT_BLOCKING,
         .u.getset = {.get.getter_magic = element_token_list_get, .set.setter_magic = element_token_list_set}}
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[3], elem_tl, 2) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_ANCHOR], anchor_tl, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_AREA], area_tl, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_LINK], link_tl, 3) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_SCRIPT], script_tl, 1) < 0)
        goto done;

    /* Install direct C NodeList/HTMLCollection getters & methods */
    static const JSCFunctionListEntry node_cn[] = {
        {"childNodes", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = {.get.getter = node_child_nodes_get}}
    };
    static const JSCFunctionListEntry parent_ch[] = {
        {"children", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = {.get.getter = parent_children_get}}
    };
    static const JSCFunctionListEntry doc_coll[] = {
        {"getElementsByTagName", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = get_elements_by_tag}}},
        {"getElementsByTagNameNS", JS_PROP_C_W_E, JS_DEF_CFUNC, ASTER_NODE_DOCUMENT, .u.func = {2, JS_CFUNC_generic_magic, {.generic_magic = get_elements_by_tag_ns}}},
        {"getElementsByClassName", JS_PROP_C_W_E, JS_DEF_CFUNC, ASTER_NODE_DOCUMENT, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = get_elements_by_class}}},
        {"getElementsByName", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = doc_get_elements_by_name}}},
        {"forms", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, COLLECTION_FORMS, .u.getset = {.get.getter_magic = doc_list_get}},
        {"images", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, COLLECTION_IMAGES, .u.getset = {.get.getter_magic = doc_list_get}},
        {"embeds", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, COLLECTION_EMBEDS, .u.getset = {.get.getter_magic = doc_list_get}},
        {"plugins", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, COLLECTION_EMBEDS, .u.getset = {.get.getter_magic = doc_list_get}},
        {"links", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, COLLECTION_LINKS, .u.getset = {.get.getter_magic = doc_list_get}},
        {"scripts", JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, COLLECTION_SCRIPTS, .u.getset = {.get.getter_magic = doc_list_get}}
    };
    static const JSCFunctionListEntry elem_coll[] = {
        {"getElementsByTagName", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = {1, JS_CFUNC_generic, {.generic = get_elements_by_tag}}},
        {"getElementsByTagNameNS", JS_PROP_C_W_E, JS_DEF_CFUNC, ASTER_NODE_ELEMENT, .u.func = {2, JS_CFUNC_generic_magic, {.generic_magic = get_elements_by_tag_ns}}},
        {"getElementsByClassName", JS_PROP_C_W_E, JS_DEF_CFUNC, ASTER_NODE_ELEMENT, .u.func = {1, JS_CFUNC_generic_magic, {.generic_magic = get_elements_by_class}}}
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[0], node_cn, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[1], parent_ch, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[2], parent_ch, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[3], parent_ch, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[1], doc_coll, sizeof(doc_coll) / sizeof(*doc_coll)) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[3], elem_coll, sizeof(elem_coll) / sizeof(*elem_coll)) < 0)
        goto done;

    *out_factory = JS_NewCFunction(ctx, native_collection_factory, "collection", 4);
    *out_snapshot = JS_NewCFunction(ctx, native_snapshot_list, "snapshotList", 1);
    *out_root = JS_NewCFunction(ctx, native_collection_root, "collectionRoot", 1);
    if (JS_IsException(*out_factory) || JS_IsException(*out_snapshot) || JS_IsException(*out_root)) goto done;

    error = 0;
done:
    JS_FreeValue(ctx, tl_ctor);
    JS_FreeValue(ctx, tl_proto);
    JS_FreeValue(ctx, fc_ctor);
    JS_FreeValue(ctx, fc_proto);
    JS_FreeValue(ctx, rn_ctor);
    JS_FreeValue(ctx, rn_proto);
    JS_FreeValue(ctx, hc_ctor);
    JS_FreeValue(ctx, hc_proto);
    JS_FreeValue(ctx, nl_ctor);
    JS_FreeValue(ctx, nl_proto);
    JS_FreeValue(ctx, iter_proto);
    JS_FreeValue(ctx, global);
    return error;
}
