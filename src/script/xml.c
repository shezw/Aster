/* Aster | A S T E R | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "tree_internal.h"
#include <string.h>

static JSClassID dom_parser_class, xml_serializer_class;

static JSValue finish(AsterScript *s, AsterDocument *d, AsterStatus status)
{
    if (status != ASTER_OK) {
        if (!d->script_created) dom_document_destroy(d);
        return script_status(s->context, status);
    }
    d->script_created = true;
    d->ready_state = 2;
    d->binding_owner = s;
    return script_wrap(s, d->root);
}

/* Expat sees UTF-8 exported from a JS string. An encoding declaration does not
 * reinterpret that already-decoded string (the parser encoding is explicit). */
static JSValue parse_text(AsterScript *s, const char *text, size_t length, unsigned kind)
{
    JSContext *ctx = s->context;
    AsterDocument *d = NULL;
    AsterStatus status = aster_document_create(s->owner, &d);
    if (status != ASTER_OK) return script_status(ctx, status);
    if (s->document->address)
        status = dom_address_install(d, s->document->address, dom_address_fragment(s->document));
    if (status == ASTER_OK) status = dom_inherit_origin(d, s->document);
    if (status != ASTER_OK) {
        dom_document_destroy(d);
        return script_status(ctx, status);
    }
    d->xml_kind = kind;
    if (!kind) {
        d->script_created = true;
        d->binding_owner = s;
        d->toggle_or_close_task = script_toggle_or_close_task;
        AsterHTMLParser *parser = NULL;
        AsterHTMLOptions options = {.scripting = false};
        status = aster_html_parser_create(d, NULL, &options, &parser);
        if (parser) parser->allow_declarative_shadow = false;
        /* Preserve DOMString's unpaired surrogates, as innerHTML does. */
        uint32_t points[128];
        size_t count = 0;
        for (size_t i = 0; i < length && status == ASTER_OK;) {
            uint32_t c = (unsigned char)text[i++];
            unsigned extra = 0;
            if (c >= 0xf0) { c &= 7; extra = 3; }
            else if (c >= 0xe0) { c &= 15; extra = 2; }
            else if (c >= 0xc0) { c &= 31; extra = 1; }
            while (extra-- && i < length) c = (c << 6) | ((unsigned char)text[i++] & 63);
            points[count++] = c;
            if (count == 128) {
                status = html_tokenizer_codepoints(&parser->tokenizer, points, count, false);
                count = 0;
            }
        }
        if (status == ASTER_OK)
            status = html_tokenizer_codepoints(&parser->tokenizer, points, count, true);
        if (parser) aster_html_parser_destroy(parser);
    } else {
        AsterNode *fragment = NULL;
        status = dom_xml_parse(d, NULL, text, length, &fragment);
        if (status == ASTER_OK) {
            status = aster_node_insert(d->root, fragment, NULL);
            dom_discard(fragment);
        }
        if (status == ASTER_CORRUPT) {
            /* DOMParser reports malformed XML as an error document. Error
             * text/markup is implementation-defined; no partial source tree. */
            while (d->root->first) dom_discard(d->root->first);
            AsterNamespace ns;
            const char *uri = "http://www.mozilla.org/newlayout/xml/parsererror.xml";
            status = dom_namespace(d, uri, strlen(uri), true, &ns);
            AsterNode *error = NULL, *message = NULL;
            if (status == ASTER_OK) {
                error = dom_new(d, ASTER_NODE_ELEMENT, ns, "parsererror", NULL, 0);
                message = dom_new(d, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, "Malformed XML", 13);
                if (!error || !message) status = ASTER_NOMEM;
                else { dom_insert(d->root, error, NULL); dom_insert(error, message, NULL); }
            }
        }
    }
    return finish(s, d, status);
}

JSValue script_xml_factory(AsterScript *s, AsterDocument *owner, int argc, JSValueConst *argv, bool doctype)
{
    JSContext *ctx = s->context;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Document factory arguments required");
    size_t al, bl, cl = 0;
    const char *a = JS_ToCStringLen(ctx, &al, argv[0]), *b = NULL, *c = NULL;
    if (!a) return JS_EXCEPTION;
    b = JS_ToCStringLen(ctx, &bl, argv[1]);
    if (doctype && b) c = JS_ToCStringLen(ctx, &cl, argv[2]);
    JSValue result = JS_EXCEPTION;
    AsterDocument *d = NULL;
    AsterNode *type = NULL;
    if (!b || (doctype && !c)) goto done;
    if (doctype) {
        for (size_t i = 0; i < al; ++i) {
            if (!a[i] || html_space((unsigned char)a[i]) || a[i] == '>') {
                result = script_dom_error(ctx, "InvalidCharacterError", "Invalid doctype name");
                goto done;
            }
        }
        AsterNode *n = dom_new(owner, ASTER_NODE_DOCTYPE, ASTER_NS_NONE, a, NULL, 0);
        if (!n) { result = JS_ThrowOutOfMemory(ctx); goto done; }
        DomDocumentType *dt = (DomDocumentType *)n;
        if (!html_buffer_append(s->owner, &dt->public_id, b, bl) ||
            !html_buffer_append(s->owner, &dt->system_id, c, cl)) {
            dom_discard(n);
            result = JS_ThrowOutOfMemory(ctx);
            goto done;
        }
        result = script_wrap(s, n);
        goto done;
    }
    if (!JS_IsNull(argv[2])) {
        type = script_node(ctx, argv[2]);
        if (!type) goto done;
        if (type->type != ASTER_NODE_DOCTYPE) {
            result = JS_ThrowTypeError(ctx, "DocumentType required");
            goto done;
        }
    }
    size_t prefix = 0;
    if (bl && !dom_api_qname(b, bl, false, &prefix)) {
        result = script_dom_error(ctx, "InvalidCharacterError", "Invalid qualified name");
        goto done;
    }
    bool xml = prefix == 3 && !memcmp(b, "xml", 3);
    bool xmlns = (prefix == 5 && !memcmp(b, "xmlns", 5)) || (bl == 5 && !memcmp(b, "xmlns", 5));
    bool xml_uri = !strcmp(a, "http://www.w3.org/XML/1998/namespace");
    bool xmlns_uri = !strcmp(a, "http://www.w3.org/2000/xmlns/");
    if (bl && ((prefix && !al) || (xml && !xml_uri) || (xmlns && !xmlns_uri) || (xmlns_uri && !xmlns))) {
        result = script_dom_error(ctx, "NamespaceError", "Qualified name does not match namespace");
        goto done;
    }
    AsterStatus status = dom_derived_document(owner, &d);
    if (status != ASTER_OK) { result = script_status(ctx, status); goto done; }
    d->xml_interface = true;
    d->xml_kind = !strcmp(a, "http://www.w3.org/1999/xhtml") ? 3 :
                  !strcmp(a, "http://www.w3.org/2000/svg") ? 4 : 1;
    AsterNode *element = NULL;
    if (bl) {
        AsterNamespace ns;
        status = dom_namespace(d, a, al, true, &ns);
        if (status == ASTER_OK) {
            element = dom_new(d, ASTER_NODE_ELEMENT, ns, b + (prefix ? prefix + 1 : 0), NULL, 0);
            if (!element) status = ASTER_NOMEM;
            else if (prefix) {
                element->prefix = aster_allocate(s->owner, prefix + 1);
                if (!element->prefix) status = ASTER_NOMEM;
                else { memcpy(element->prefix, b, prefix); element->prefix[prefix] = 0; }
            }
        }
    }
    if (status == ASTER_OK && type) status = aster_node_insert(d->root, type, NULL);
    if (status == ASTER_OK && element) dom_insert(d->root, element, NULL);
    result = finish(s, d, status);
done:
    JS_FreeCString(ctx, a);
    JS_FreeCString(ctx, b);
    JS_FreeCString(ctx, c);
    return result;
}

static JSValue xml_tool_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv, int is_ser)
{
    (void)argc; (void)argv;
    JSClassID cls = is_ser ? xml_serializer_class : dom_parser_class;
    JSValue proto = JS_GetPropertyStr(ctx, new_target, "prototype");
    if (JS_IsException(proto)) return JS_EXCEPTION;
    JSValue obj = JS_IsObject(proto)
        ? JS_NewObjectProtoClass(ctx, proto, cls)
        : JS_NewObjectClass(ctx, cls);
    JS_FreeValue(ctx, proto);
    if (!JS_IsException(obj)) JS_SetOpaque(obj, (void *)(uintptr_t)1);
    return obj;
}

static JSValue dom_parser_parse(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    if (!JS_GetOpaque2(ctx, self, dom_parser_class)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Source and type required");
    size_t src_len = 0, type_len = 0;
    const char *src = JS_ToCStringLen(ctx, &src_len, argv[0]);
    if (!src) return JS_EXCEPTION;
    const char *type = JS_ToCStringLen(ctx, &type_len, argv[1]);
    if (!type) { JS_FreeCString(ctx, src); return JS_EXCEPTION; }

    static const char *const types[] = {
        "text/html", "application/xml", "text/xml", "application/xhtml+xml", "image/svg+xml"
    };
    int kind = -1;
    for (int i = 0; i < 5; ++i) {
        if (strlen(types[i]) == type_len && !memcmp(types[i], type, type_len)) {
            kind = i;
            break;
        }
    }
    JS_FreeCString(ctx, type);
    if (kind < 0) {
        JS_FreeCString(ctx, src);
        return JS_ThrowTypeError(ctx, "Unsupported document type");
    }

    AsterScript *s = script_context(ctx);
    AsterStringView sv = {src, src_len};
    HtmlBuffer copy = {0};
    if (kind != 0) {
        /* XML parses UTF-8 bytes: replace unpaired UTF-16 surrogates with U+FFFD. */
        AsterStatus st = script_scalar_string(s->owner, &sv, &copy);
        if (st != ASTER_OK) {
            JS_FreeCString(ctx, src);
            return script_status(ctx, st);
        }
    }
    JSValue res = parse_text(s, sv.data, sv.length, (unsigned)kind);
    html_buffer_free(s->owner, &copy);
    JS_FreeCString(ctx, src);
    return res;
}

static JSValue xml_serializer_serialize(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    if (!JS_GetOpaque2(ctx, self, xml_serializer_class)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Node required");
    AsterNode *n = script_node(ctx, argv[0]);
    if (!n) return JS_EXCEPTION;
    AsterScript *s = script_context(ctx);
    HtmlBuffer output = {0};
    AsterStatus status = dom_xml_serialize(n, true, false, &output);
    JSValue result = status == ASTER_OK
        ? JS_NewStringLen(ctx, html_string(&output), output.length)
        : status == ASTER_CORRUPT
            ? script_dom_error(ctx, "InvalidStateError", "Cannot serialize XML")
            : script_status(ctx, status);
    html_buffer_free(s->owner, &output);
    return result;
}

static JSValue doc_create_xml_node(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_pi)
{
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_DOCUMENT) return JS_ThrowTypeError(ctx, "Document required");
    if (argc < (is_pi ? 2 : 1))
        return JS_ThrowTypeError(ctx, is_pi ? "Target and data required" : "Data required");

    size_t target_len = 0, text_len = 0;
    const char *target = NULL, *text = NULL;
    if (is_pi) {
        target = JS_ToCStringLen(ctx, &target_len, argv[0]);
        if (!target) return JS_EXCEPTION;
    }
    text = JS_ToCStringLen(ctx, &text_len, argv[is_pi ? 1 : 0]);
    if (!text) { JS_FreeCString(ctx, target); return JS_EXCEPTION; }

    JSValue result;
    if (!is_pi && !n->document->xml_kind) {
        result = script_dom_error(ctx, "NotSupportedError", "CDATA requires an XML document");
        goto done;
    }
    if ((is_pi && (!dom_xml_name(target, target_len) || strstr(text, "?>"))) ||
        (!is_pi && strstr(text, "]]>"))) {
        result = script_dom_error(ctx, "InvalidCharacterError", "Invalid XML node data");
        goto done;
    }
    {
        AsterScript *s = script_context(ctx);
        AsterNode *created = dom_new(n->document, is_pi ? ASTER_NODE_PI : ASTER_NODE_CDATA,
                                     ASTER_NS_NONE, target, text, text_len);
        result = created ? script_wrap(s, created) : JS_ThrowOutOfMemory(ctx);
    }
done:
    JS_FreeCString(ctx, target);
    JS_FreeCString(ctx, text);
    return result;
}

int script_xml_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&dom_parser_class);
    JS_NewClassID(&xml_serializer_class);
    static const JSClassDef parser_def = {.class_name = "DOMParser"};
    static const JSClassDef ser_def = {.class_name = "XMLSerializer"};
    if (script_ensure_class(s->runtime, dom_parser_class, &parser_def) < 0 ||
        script_ensure_class(s->runtime, xml_serializer_class, &ser_def) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue parser_proto = JS_NewObject(ctx);
    JSValue parser_ctor = JS_NewCFunctionMagic(ctx, xml_tool_ctor, "DOMParser", 0, JS_CFUNC_constructor_magic, 0);
    JSValue ser_proto = JS_NewObject(ctx);
    JSValue ser_ctor = JS_NewCFunctionMagic(ctx, xml_tool_ctor, "XMLSerializer", 0, JS_CFUNC_constructor_magic, 1);
    int err = -1;

    if (JS_IsException(global) || JS_IsException(parser_proto) || JS_IsException(parser_ctor) ||
        JS_IsException(ser_proto) || JS_IsException(ser_ctor))
        goto done;

    static const JSCFunctionListEntry parser_entries[] = {
        SCRIPT_IDL_METHOD("parseFromString", 2, dom_parser_parse),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "DOMParser", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry ser_entries[] = {
        SCRIPT_IDL_METHOD("serializeToString", 1, xml_serializer_serialize),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "XMLSerializer", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry doc_entries[] = {
        SCRIPT_IDL_METHOD_MAGIC("createCDATASection", 1, doc_create_xml_node, 0),
        SCRIPT_IDL_METHOD_MAGIC("createProcessingInstruction", 2, doc_create_xml_node, 1)
    };
    static const JSCFunctionListEntry xmldoc_tag[] = {
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "XMLDocument", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry cdata_tag[] = {
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "CDATASection", JS_PROP_CONFIGURABLE)
    };

    if (JS_SetPropertyFunctionList(ctx, parser_proto, parser_entries, 2) < 0 ||
        JS_SetPropertyFunctionList(ctx, ser_proto, ser_entries, 2) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[1], doc_entries, 2) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[13], xmldoc_tag, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[14], cdata_tag, 1) < 0)
        goto done;

    JS_SetClassProto(ctx, dom_parser_class, JS_DupValue(ctx, parser_proto));
    JS_SetClassProto(ctx, xml_serializer_class, JS_DupValue(ctx, ser_proto));
    if (JS_SetConstructor(ctx, parser_ctor, parser_proto) < 0 ||
        JS_SetConstructor(ctx, ser_ctor, ser_proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "DOMParser", JS_DupValue(ctx, parser_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "XMLSerializer", JS_DupValue(ctx, ser_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;

    err = 0;
done:
    JS_FreeValue(ctx, ser_ctor);
    JS_FreeValue(ctx, ser_proto);
    JS_FreeValue(ctx, parser_ctor);
    JS_FreeValue(ctx, parser_proto);
    JS_FreeValue(ctx, global);
    return err;
}
