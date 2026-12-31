/* Aster | A S T E R | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"

typedef struct {
    JSValue doc;
} DomImplObject;

static JSClassID dom_impl_class;

static void dom_impl_finalize(JSRuntime *rt, JSValue val)
{
    DomImplObject *impl = JS_GetOpaque(val, dom_impl_class);
    if (!impl) return;
    JS_FreeValueRT(rt, impl->doc);
    js_free_rt(rt, impl);
}

static void dom_impl_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    DomImplObject *impl = JS_GetOpaque(val, dom_impl_class);
    if (impl) JS_MarkValue(rt, impl->doc, mark);
}

static AsterNode *child(AsterNode *parent, const char *name)
{
    for (AsterNode *n = parent ? parent->first : NULL; n; n = n->next)
        if (dom_is(n, name)) return n;
    return NULL;
}

static AsterNode *title_element(AsterDocument *d)
{
    for (AsterNode *n = d->root->first; n;) {
        if (dom_is(n, "title")) return n;
        if (n->first) { n = n->first; continue; }
        while (n != d->root && !n->next) n = n->parent;
        n = n == d->root ? NULL : n->next;
    }
    return NULL;
}

static AsterNode *append_new(AsterDocument *d, AsterNode *parent, AsterNodeType type,
                             const char *name, const char *text, size_t length)
{
    AsterNode *n = dom_new(d, type, type == ASTER_NODE_ELEMENT ? ASTER_NS_HTML : ASTER_NS_NONE, name, text, length);
    if (n) dom_insert(parent, n, NULL);
    return n;
}

static JSValue create_html(AsterScript *s, AsterDocument *creator, bool given, const char *title, size_t length)
{
    AsterDocument *d = NULL;
    AsterStatus status = dom_derived_document(creator, &d);
    if (status != ASTER_OK) return script_status(s->context, status);
    d->ready_state = 2;
    d->script_created = true;
    d->binding_owner = s;
    AsterNode *html = NULL, *head = NULL;
    if (!append_new(d, d->root, ASTER_NODE_DOCTYPE, "html", NULL, 0) ||
        !(html = append_new(d, d->root, ASTER_NODE_ELEMENT, "html", NULL, 0)) ||
        !(head = append_new(d, html, ASTER_NODE_ELEMENT, "head", NULL, 0)))
        goto fail;
    if (given) {
        AsterNode *element = append_new(d, head, ASTER_NODE_ELEMENT, "title", NULL, 0);
        if (!element || !append_new(d, element, ASTER_NODE_TEXT, NULL, title, length))
            goto fail;
    }
    if (!append_new(d, html, ASTER_NODE_ELEMENT, "body", NULL, 0))
        goto fail;
    return script_wrap(s, d->root);
fail:
    dom_document_destroy(d);
    return JS_ThrowOutOfMemory(s->context);
}

static JSValue title_get(AsterScript *s, AsterDocument *d)
{
    AsterNode *title = title_element(d);
    HtmlBuffer text = {0};
    bool pending = false;
    AsterStatus status = ASTER_OK;
    for (AsterNode *n = title ? title->first : NULL; n && status == ASTER_OK; n = n->next) {
        if (n->type == ASTER_NODE_TEXT || n->type == ASTER_NODE_CDATA) {
            for (size_t i = 0; i < n->data.length; ++i) {
                unsigned char c = (unsigned char)n->data.data[i];
                if (html_space(c)) { pending = text.length != 0; continue; }
                if ((pending && !html_buffer_cp(s->owner, &text, ' ')) ||
                    !html_buffer_append(s->owner, &text, n->data.data + i, 1)) {
                    status = ASTER_NOMEM;
                    break;
                }
                pending = false;
            }
        }
    }
    JSValue result = status == ASTER_OK
        ? JS_NewStringLen(s->context, html_string(&text), text.length)
        : script_status(s->context, status);
    html_buffer_free(s->owner, &text);
    return result;
}

static AsterStatus title_set(AsterDocument *d, const char *text, size_t length)
{
    AsterNode *title = title_element(d), *head = child(child(d->root, "html"), "head");
    if (!title && !head) return ASTER_OK;
    AsterNode *replacement = length ? dom_new(d, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, text, length) : NULL;
    if (length && !replacement) return ASTER_NOMEM;
    if (!title) {
        title = dom_new(d, ASTER_NODE_ELEMENT, ASTER_NS_HTML, "title", NULL, 0);
        if (!title) { dom_discard(replacement); return ASTER_NOMEM; }
        dom_insert(head, title, NULL);
    }
    return dom_replace_all(title, replacement);
}

static AsterDocument *impl_owner_doc(JSContext *ctx, JSValueConst self)
{
    DomImplObject *impl = JS_GetOpaque2(ctx, self, dom_impl_class);
    if (!impl) return NULL;
    AsterNode *n = script_node(ctx, impl->doc);
    return n ? n->document : NULL;
}

static JSValue impl_create_html(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterDocument *doc = impl_owner_doc(ctx, self);
    if (!doc) return JS_EXCEPTION;
    bool given = argc > 0 && !JS_IsUndefined(argv[0]);
    size_t len = 0;
    const char *title = NULL;
    if (given) {
        title = JS_ToCStringLen(ctx, &len, argv[0]);
        if (!title) return JS_EXCEPTION;
    }
    JSValue res = create_html(script_context(ctx), doc, given, title, len);
    JS_FreeCString(ctx, title);
    return res;
}

static JSValue impl_has_feature(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    if (!impl_owner_doc(ctx, self)) return JS_EXCEPTION;
    return JS_TRUE;
}

#if XML_ENABLE
static JSValue impl_create_doc(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterDocument *doc = impl_owner_doc(ctx, self);
    if (!doc) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Namespace and qualified name required");
    JSValue ns_str = (JS_IsNull(argv[0]) || JS_IsUndefined(argv[0]))
        ? JS_NewString(ctx, "")
        : JS_ToString(ctx, argv[0]);
    if (JS_IsException(ns_str)) return JS_EXCEPTION;
    JSValue qn_str = JS_IsNull(argv[1])
        ? JS_NewString(ctx, "")
        : JS_ToString(ctx, argv[1]);
    if (JS_IsException(qn_str)) {
        JS_FreeValue(ctx, ns_str);
        return JS_EXCEPTION;
    }
    JSValue dt = (argc > 2 && !JS_IsUndefined(argv[2])) ? argv[2] : JS_NULL;
    JSValue args[3] = {ns_str, qn_str, dt};
    JSValue res = script_xml_factory(script_context(ctx), doc, 3, args, false);
    JS_FreeValue(ctx, qn_str);
    JS_FreeValue(ctx, ns_str);
    return res;
}

static JSValue impl_create_doctype(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterDocument *doc = impl_owner_doc(ctx, self);
    if (!doc) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Name and identifiers required");
    JSValue s0 = JS_ToString(ctx, argv[0]);
    if (JS_IsException(s0)) return JS_EXCEPTION;
    JSValue s1 = JS_ToString(ctx, argv[1]);
    if (JS_IsException(s1)) { JS_FreeValue(ctx, s0); return JS_EXCEPTION; }
    JSValue s2 = JS_ToString(ctx, argv[2]);
    if (JS_IsException(s2)) { JS_FreeValue(ctx, s1); JS_FreeValue(ctx, s0); return JS_EXCEPTION; }
    JSValue args[3] = {s0, s1, s2};
    JSValue res = script_xml_factory(script_context(ctx), doc, 3, args, true);
    JS_FreeValue(ctx, s2);
    JS_FreeValue(ctx, s1);
    JS_FreeValue(ctx, s0);
    return res;
}
#endif

static JSValue doc_implementation_get(JSContext *ctx, JSValueConst self)
{
    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return JS_EXCEPTION;
    if (b->node->type != ASTER_NODE_DOCUMENT)
        return JS_ThrowTypeError(ctx, "Invalid document receiver");
    if (JS_IsUndefined(b->state)) {
        b->state = JS_NewArray(ctx);
        if (JS_IsException(b->state)) { b->state = JS_UNDEFINED; return JS_EXCEPTION; }
    }
    JSValue cached = JS_GetPropertyUint32(ctx, b->state, 4);
    if (!JS_IsUndefined(cached)) return cached;

    JSValue obj = JS_NewObjectClass(ctx, dom_impl_class);
    if (JS_IsException(obj)) return obj;
    DomImplObject *impl = js_malloc(ctx, sizeof(*impl));
    if (!impl) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    impl->doc = JS_DupValue(ctx, self);
    JS_SetOpaque(obj, impl);
    if (JS_SetPropertyUint32(ctx, b->state, 4, JS_DupValue(ctx, obj)) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue doc_adopt_import(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_import)
{
    AsterScript *s = script_context(ctx);
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_DOCUMENT)
        return JS_ThrowTypeError(ctx, "Invalid document receiver");
    if (argc < 1) return JS_ThrowTypeError(ctx, "Node required");
    AsterNode *source = script_node(ctx, argv[0]);
    if (!source) return JS_EXCEPTION;

    bool deep = false;
    if (is_import && argc > 1 && !JS_IsUndefined(argv[1])) {
        JSValueConst opt = argv[1];
        if (JS_IsNull(opt)) {
            deep = true;
        } else if (JS_IsObject(opt) || JS_IsFunction(ctx, opt)) {
            JSValue reg = JS_GetPropertyStr(ctx, opt, "customElementRegistry");
            if (JS_IsException(reg)) return JS_EXCEPTION;
            bool has_reg = !JS_IsUndefined(reg);
            JS_FreeValue(ctx, reg);
            if (has_reg) return JS_ThrowTypeError(ctx, "CustomElementRegistry is not supported");
            JSValue self_only = JS_GetPropertyStr(ctx, opt, "selfOnly");
            if (JS_IsException(self_only)) return JS_EXCEPTION;
            deep = !JS_ToBool(ctx, self_only);
            JS_FreeValue(ctx, self_only);
        } else {
            deep = JS_ToBool(ctx, opt) != 0;
        }
    }

    if (source->type == ASTER_NODE_DOCUMENT)
        return script_dom_error(ctx, "NotSupportedError", "A document cannot be adopted or imported");
    if (dom_shadow_host(source))
        return script_dom_error(ctx, is_import ? "NotSupportedError" : "HierarchyRequestError",
                                "Shadow root is attached to its host");
    AsterNode *result = source;
    AsterStatus status = is_import ? dom_copy(n->document, source, deep, &result) : dom_adopt(n->document, source);
    if (status == ASTER_OK && s->definitions) {
        if (is_import) script_custom_candidates(s, result);
        script_custom_flush(s);
    }
    return status == ASTER_OK ? script_wrap(s, result) : script_status(ctx, status);
}

static JSValue doc_info_get(JSContext *ctx, JSValueConst self, int field)
{
    AsterScript *s = script_context(ctx);
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_DOCUMENT)
        return JS_ThrowTypeError(ctx, "Invalid document receiver");
    AsterDocument *d = n->document;
    switch (field) {
    case 0:
        for (AsterNode *c = d->root->first; c; c = c->next)
            if (c->type == ASTER_NODE_DOCTYPE) return script_wrap(s, c);
        return JS_NULL;
    case 1:
        return title_get(s, d);
    case 2:
        return JS_NewString(ctx, d->mode == ASTER_QUIRKS ? "BackCompat" : "CSS1Compat");
    case 3: {
        static const char *const types[] = {
            "text/html", "application/xml", "text/xml", "application/xhtml+xml", "image/svg+xml"
        };
        return JS_NewString(ctx, d->plain_text_document ? "text/plain" : types[d->xml_kind]);
    }
    default:
        return JS_NewString(ctx, "UTF-8");
    }
}

static JSValue doc_title_set(JSContext *ctx, JSValueConst self, JSValueConst value, int magic)
{
    (void)magic;
    AsterScript *s = script_context(ctx);
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_DOCUMENT)
        return JS_ThrowTypeError(ctx, "Invalid document receiver");
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, value);
    if (!text) return JS_EXCEPTION;
    JSValue res = script_status(ctx, title_set(n->document, text, len));
    JS_FreeCString(ctx, text);
    if (!JS_IsException(res) && script_sync(s) != ASTER_OK) {
        JS_FreeValue(ctx, res);
        return JS_EXCEPTION;
    }
    return res;
}

static JSValue doctype_info_get(JSContext *ctx, JSValueConst self, int field)
{
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_DOCTYPE)
        return JS_ThrowTypeError(ctx, "Invalid document receiver");
    DomDocumentType *type = (DomDocumentType *)n;
    HtmlBuffer *text = field == 0 ? &n->name : field == 1 ? &type->public_id : &type->system_id;
    return JS_NewStringLen(ctx, html_string(text), text->length);
}

static JSValue illegal_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

int script_documents_init(AsterScript *s, JSValueConst state)
{
    (void)state;
    if (script_editor_commands_init(s) < 0) return -1;
    JSContext *ctx = s->context;
    JS_NewClassID(&dom_impl_class);
    static const JSClassDef impl_def = {
        .class_name = "DOMImplementation",
        .finalizer = dom_impl_finalize,
        .gc_mark = dom_impl_mark
    };
    if (script_ensure_class(s->runtime, dom_impl_class, &impl_def) < 0) return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue impl_proto = JS_NewObject(ctx);
    JSValue impl_ctor = JS_NewCFunction2(ctx, illegal_ctor, "DOMImplementation", 0, JS_CFUNC_constructor, 0);
    int err = -1;
    if (JS_IsException(global) || JS_IsException(impl_proto) || JS_IsException(impl_ctor))
        goto done;

    static const JSCFunctionListEntry impl_entries[] = {
        SCRIPT_IDL_METHOD("createHTMLDocument", 0, impl_create_html),
#if XML_ENABLE
        SCRIPT_IDL_METHOD("createDocument", 2, impl_create_doc),
        SCRIPT_IDL_METHOD("createDocumentType", 3, impl_create_doctype),
#endif
        SCRIPT_IDL_METHOD("hasFeature", 0, impl_has_feature),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMImplementation", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry doc_entries[] = {
        SCRIPT_IDL_GETTER("implementation", doc_implementation_get),
        SCRIPT_IDL_METHOD_MAGIC("adoptNode", 1, doc_adopt_import, 0),
        SCRIPT_IDL_METHOD_MAGIC("importNode", 1, doc_adopt_import, 1),
        SCRIPT_IDL_GETTER_MAGIC("doctype", doc_info_get, 0),
        SCRIPT_IDL_GETSET_MAGIC("title", doc_info_get, doc_title_set, 1),
        SCRIPT_IDL_GETTER_MAGIC("compatMode", doc_info_get, 2),
        SCRIPT_IDL_GETTER_MAGIC("contentType", doc_info_get, 3),
        SCRIPT_IDL_GETTER_MAGIC("characterSet", doc_info_get, 4),
        SCRIPT_IDL_GETTER_MAGIC("charset", doc_info_get, 4),
        SCRIPT_IDL_GETTER_MAGIC("inputEncoding", doc_info_get, 4)
    };
    static const JSCFunctionListEntry doctype_entries[] = {
        SCRIPT_IDL_GETTER_MAGIC("name", doctype_info_get, 0),
        SCRIPT_IDL_GETTER_MAGIC("publicId", doctype_info_get, 1),
        SCRIPT_IDL_GETTER_MAGIC("systemId", doctype_info_get, 2)
    };

    if (JS_SetPropertyFunctionList(ctx, impl_proto, impl_entries, sizeof(impl_entries) / sizeof(*impl_entries)) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[1], doc_entries, sizeof(doc_entries) / sizeof(*doc_entries)) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[12], doctype_entries, 3) < 0)
        goto done;

    JS_SetClassProto(ctx, dom_impl_class, JS_DupValue(ctx, impl_proto));
    if (JS_SetConstructor(ctx, impl_ctor, impl_proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMImplementation", JS_DupValue(ctx, impl_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;

    err = 0;
done:
    JS_FreeValue(ctx, impl_ctor);
    JS_FreeValue(ctx, impl_proto);
    JS_FreeValue(ctx, global);
    return err;
}
