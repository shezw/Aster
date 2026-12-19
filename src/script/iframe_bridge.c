/* Aster | A S T E R | L2 iframe JS bridge, postMessage & WindowProxy | 2026-12-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#if ENABLE_IFRAME
#include "qjs_modules.h"
#include "../dom/iframe.h"
#include <string.h>

typedef struct ScriptPostMsg {
    struct ScriptPostMsg *next;
    uint32_t source_frame_id;
    bool source_is_top;
    char *source_origin;
    char *target_origin;
    uint8_t *payload;
    size_t payload_len;
} ScriptPostMsg;

static void free_post_msg(Aster *a, ScriptPostMsg *m)
{
    if (!m) return;
    aster_free(a, m->source_origin);
    aster_free(a, m->target_origin);
    aster_free(a, m->payload);
    aster_free(a, m);
}

/* Resolve a document from a frame target_id (0 = top document, >0 = DomIframe.frame_id). */
static AsterDocument *resolve_doc_by_id(AsterDocument *any_doc, int64_t id)
{
    if (!any_doc) return NULL;
    if (id < 0) return any_doc;
    if (id == 0) return dom_iframe_top_document(any_doc);
    DomIframe *f = dom_iframe_find_by_id(any_doc, (uint32_t)id);
    return (f && !f->detaching) ? f->child_doc : NULL;
}

static uint32_t doc_frame_id(const AsterDocument *d, bool *is_top)
{
    if (is_top) *is_top = (!d || !d->host_iframe);
    return (d && d->host_iframe) ? d->host_iframe->frame_id : 0u;
}

/* Produce a JS value representing target_doc's Window in caller's realm s:
 * - Same document -> caller's own global
 * - Same-origin & same JSRuntime -> target's real global object
 * - Cross-origin (or isolated runtime) -> cached Cross-Origin WindowProxy via iframe_wrap_xorigin */
static JSValue window_for_xorigin_id(AsterScript *s, uint32_t id)
{
    if (!s || !s->context || !JS_IsFunction(s->context, s->iframe_wrap_xorigin)) return JS_NULL;
    JSValue arg = JS_NewUint32(s->context, id);
    JSValue proxy = JS_Call(s->context, s->iframe_wrap_xorigin, JS_UNDEFINED, 1, &arg);
    JS_FreeValue(s->context, arg);
    return proxy;
}

static JSValue window_for_document(AsterScript *s, AsterDocument *target_doc)
{
    if (!s || !target_doc || !target_doc->script) return JS_NULL;
    if (target_doc == s->document) return JS_GetGlobalObject(s->context);
    AsterScript *target_s = (AsterScript *)target_doc->script;
    if (target_s->runtime == s->runtime &&
        dom_iframe_document_same_origin(s->document, target_doc)) {
        return JS_GetGlobalObject(target_s->context);
    }
    bool is_top = false;
    uint32_t id = doc_frame_id(target_doc, &is_top);
    return window_for_xorigin_id(s, is_top ? 0u : id);
}

/* ---------------- Async postMessage delivery on target realm ---------------- */

static void deliver_post_msgs(Aster *owner, void *context)
{
    (void)owner;
    AsterScript *s = context;
    if (!s || s->closing || s->owner->closed) return;
    while (s->post_msgs && !s->closing && !s->owner->closed) {
        ScriptPostMsg *m = s->post_msgs;
        s->post_msgs = m->next;
        if (!s->post_msgs) s->post_msgs_tail = NULL;

        /* Verify targetOrigin against target document's CURRENT origin right before delivery! */
        bool origin_ok = false;
        if (m->target_origin && strcmp(m->target_origin, "*") == 0) {
            origin_ok = true;
        } else if (m->target_origin) {
            HtmlBuffer cur_origin = {0};
            if (dom_iframe_document_origin(s->document, &cur_origin) == ASTER_OK) {
                origin_ok = (strcmp(html_string(&cur_origin), m->target_origin) == 0);
            }
            html_buffer_free(s->owner, &cur_origin);
        }

        if (origin_ok && JS_IsFunction(s->context, s->iframe_dispatch_msg)) {
            script_enter(s);
            JSValue data = JS_UNDEFINED;
            if (m->payload && m->payload_len) {
                data = JS_ReadObject(s->context, m->payload, m->payload_len,
                                     JS_READ_OBJ_REFERENCE | ASTER_QJS_READ_STORAGE);
            }
            if (!JS_IsException(data)) {
                JSValue origin = JS_NewString(s->context, m->source_origin ? m->source_origin : "null");
                AsterDocument *src_doc = resolve_doc_by_id(s->document,
                    m->source_is_top ? 0 : (int64_t)m->source_frame_id);
                JSValue source = src_doc ? window_for_document(s, src_doc) : JS_NULL;
                JSValue argv[3] = { data, origin, source };
                JSValue res = JS_Call(s->context, s->iframe_dispatch_msg, JS_UNDEFINED, 3, argv);
                if (JS_IsException(res)) script_report_exception(s);
                JS_FreeValue(s->context, res);
                JS_FreeValue(s->context, source);
                JS_FreeValue(s->context, origin);
            } else {
                script_report_exception(s);
            }
            JS_FreeValue(s->context, data);
            script_leave(s);
            (void)script_checkpoint_turn(s);
        }
        free_post_msg(s->owner, m);
    }
}

static AsterStatus enqueue_post_message(void *target_script_opaque, uint32_t source_frame_id, bool source_is_top,
                                        const char *source_origin, const char *target_origin,
                                        const uint8_t *payload, size_t payload_len)
{
    AsterScript *ts = target_script_opaque;
    if (!ts || ts->closing || ts->owner->closed) return ASTER_OK;
    Aster *a = ts->owner;
    ScriptPostMsg *m = aster_allocate(a, sizeof(*m));
    if (!m) return ASTER_NOMEM;
    *m = (ScriptPostMsg){ .source_frame_id = source_frame_id, .source_is_top = source_is_top };
    if (source_origin) {
        size_t n = strlen(source_origin) + 1;
        m->source_origin = aster_allocate(a, n);
        if (!m->source_origin) { free_post_msg(a, m); return ASTER_NOMEM; }
        memcpy(m->source_origin, source_origin, n);
    }
    if (target_origin) {
        size_t n = strlen(target_origin) + 1;
        m->target_origin = aster_allocate(a, n);
        if (!m->target_origin) { free_post_msg(a, m); return ASTER_NOMEM; }
        memcpy(m->target_origin, target_origin, n);
    }
    if (payload && payload_len) {
        m->payload = aster_allocate(a, payload_len);
        if (!m->payload) { free_post_msg(a, m); return ASTER_NOMEM; }
        memcpy(m->payload, payload, payload_len);
        m->payload_len = payload_len;
    }
    if (ts->post_msgs_tail) ts->post_msgs_tail->next = m;
    else ts->post_msgs = m;
    ts->post_msgs_tail = m;
    return aster_defer(a, &ts->post_msg_defer, deliver_post_msgs, ts);
}

/* ---------------- Script factory hooks installed on AsterDocument ---------------- */

static AsterStatus script_iframe_attach_hook(void *parent_script_opaque, AsterDocument *child_doc,
                                             bool same_origin, void **out_child_script)
{
    AsterScript *ps = parent_script_opaque;
    if (!ps || !child_doc || !out_child_script) return ASTER_INVALID;
    *out_child_script = NULL;

    /* Per user decision #6: child console does NOT bubble to parent (log = NULL). */
    AsterScriptConfig cfg = ps->config;
    cfg.log = NULL;
    cfg.context = NULL;

    AsterScript *child_s = NULL;
    JSRuntime *shared_rt = same_origin ? ps->runtime : NULL;
    AsterStatus st = script_create_with_runtime(child_doc, &cfg, shared_rt, &child_s);
    if (st != ASTER_OK) return st;
    *out_child_script = child_s;
    return ASTER_OK;
}

static AsterStatus script_iframe_destroy_hook(void *child_script_opaque)
{
    if (!child_script_opaque) return ASTER_OK;
    return aster_script_destroy((AsterScript *)child_script_opaque);
}

void script_iframe_install_hooks(AsterScript *s)
{
    if (!s || !s->document) return;
    s->document->script_attach_iframe = script_iframe_attach_hook;
    s->document->script_destroy_iframe = script_iframe_destroy_hook;
    s->document->script_post_message = enqueue_post_message;
}

void script_iframe_destroy_state(AsterScript *s)
{
    if (!s) return;
    aster_deferred_cancel(s->owner, &s->post_msg_defer);
    while (s->post_msgs) {
        ScriptPostMsg *m = s->post_msgs;
        s->post_msgs = m->next;
        free_post_msg(s->owner, m);
    }
    s->post_msgs_tail = NULL;
    if (s->context) {
        JS_FreeValue(s->context, s->iframe_dispatch_msg);
        JS_FreeValue(s->context, s->iframe_wrap_xorigin);
        s->iframe_dispatch_msg = JS_UNDEFINED;
        s->iframe_wrap_xorigin = JS_UNDEFINED;
    }
}

/* ---------------- HTMLIFrameElement.contentWindow / contentDocument ---------------- */

JSValue script_iframe_content_window(AsterScript *s, AsterNode *node)
{
    if (!s || !node || !dom_is(node, "iframe")) return JS_NULL;
    DomIframe *f = dom_iframe_ensure_record(node);
    if (!f || f->detaching) return JS_NULL;
    if (f->child_doc && f->child_script) return window_for_document(s, f->child_doc);
    if (dom_iframe_is_pending_cross_origin(f) || f->loading)
        return window_for_xorigin_id(s, f->frame_id);
    f = dom_iframe_ensure(node);
    if (!f || !f->child_doc || !f->child_script) return JS_NULL;
    return window_for_document(s, f->child_doc);
}

JSValue script_iframe_content_document(AsterScript *s, AsterNode *node)
{
    if (!s || !node || !dom_is(node, "iframe")) return JS_NULL;
    DomIframe *f = dom_iframe_ensure(node);
    if (!f || !f->child_doc || !f->child_script) return JS_NULL;
    AsterScript *cs = (AsterScript *)f->child_script;
    if (cs->runtime != s->runtime || !dom_iframe_document_same_origin(s->document, f->child_doc))
        return JS_NULL;
    return script_wrap(cs, f->child_doc->root);
}

/* Find which AsterDocument owns a same-runtime global JS object (for same-origin postMessage). */
static AsterDocument *find_doc_by_global_rec(AsterDocument *doc, void *ptr)
{
    if (!doc) return NULL;
    if (doc->script) {
        AsterScript *ds = (AsterScript *)doc->script;
        JSValue g = JS_GetGlobalObject(ds->context);
        bool hit = JS_IsObject(g) && JS_VALUE_GET_PTR(g) == ptr;
        JS_FreeValue(ds->context, g);
        if (hit) return doc;
    }
    for (DomIframe *f = doc->iframes; f; f = f->next) {
        if (f->detaching || !f->child_doc) continue;
        AsterDocument *hit = find_doc_by_global_rec(f->child_doc, ptr);
        if (hit) return hit;
    }
    return NULL;
}

/* ---------------- Native frameBridge(op, a, b, c) for window.js ---------------- */

JSValue script_iframe_bridge(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    if (!s || s->closing || !s->owner || s->owner->closed) return JS_NULL;
    int32_t op = -1;
    if (argc < 1 || JS_ToInt32(ctx, &op, argv[0]) < 0) return JS_EXCEPTION;

    switch (op) {
    case 0: /* TOP */
        return window_for_document(s, dom_iframe_top_document(s->document));

    case 1: /* PARENT */
        return window_for_document(s, dom_iframe_parent_document(s->document));

    case 2: /* FRAME_ELEMENT */ {
        DomIframe *host = s->document->host_iframe;
        if (!host || !host->element || !host->parent_doc || !host->parent_doc->script) return JS_NULL;
        AsterScript *ps = (AsterScript *)host->parent_doc->script;
        if (ps->runtime != s->runtime || !dom_iframe_document_same_origin(s->document, host->parent_doc))
            return JS_NULL;
        return script_wrap(ps, host->element);
    }

    case 3: /* LENGTH (arg1 = target_id, -1 for self) */ {
        int64_t tid = -1;
        if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToInt64(ctx, &tid, argv[1]) < 0) return JS_EXCEPTION;
        AsterDocument *td = resolve_doc_by_id(s->document, tid);
        return JS_NewUint32(ctx, td ? dom_iframe_count(td) : 0u);
    }

    case 4: /* CHILD_AT (arg1 = target_id/-1, arg2 = index) */ {
        int64_t tid = -1;
        uint32_t idx = 0;
        if (argc < 3 || JS_ToInt64(ctx, &tid, argv[1]) < 0 || JS_ToUint32(ctx, &idx, argv[2]) < 0)
            return JS_EXCEPTION;
        AsterDocument *td = resolve_doc_by_id(s->document, tid);
        DomIframe *child = td ? dom_iframe_at(td, idx) : NULL;
        if (!child || !child->element) return JS_UNDEFINED;
        child = dom_iframe_ensure(child->element);
        return (child && child->child_doc) ? window_for_document(s, child->child_doc) : JS_UNDEFINED;
    }

    case 5: /* CHILD_NAMED (arg1 = name) */ {
        if (argc < 2) return JS_UNDEFINED;
        size_t len = 0;
        const char *name = JS_ToCStringLen(ctx, &len, argv[1]);
        if (!name) return JS_EXCEPTION;
        DomIframe *child = dom_iframe_named_child(s->document, (AsterStringView){name, len});
        JS_FreeCString(ctx, name);
        if (!child || !child->element) return JS_UNDEFINED;
        child = dom_iframe_ensure(child->element);
        return (child && child->child_doc) ? window_for_document(s, child->child_doc) : JS_UNDEFINED;
    }

    case 6: /* POST_MESSAGE (arg1 = target_id or Window object, arg2 = message, arg3 = targetOrigin) */ {
        if (argc < 3) return JS_ThrowTypeError(ctx, "postMessage requires message and targetOrigin");
        AsterDocument *target_doc = NULL;
        if (JS_IsNumber(argv[1])) {
            int64_t tid = -1;
            if (JS_ToInt64(ctx, &tid, argv[1]) < 0) return JS_EXCEPTION;
            target_doc = resolve_doc_by_id(s->document, tid);
        } else if (JS_IsObject(argv[1])) {
            target_doc = find_doc_by_global_rec(dom_iframe_top_document(s->document), JS_VALUE_GET_PTR(argv[1]));
        }
        const char *raw_to = JS_ToCString(ctx, argv[3]);
        if (!raw_to) return JS_EXCEPTION;

        HtmlBuffer src_origin = {0};
        AsterStatus ost = dom_iframe_document_origin(s->document, &src_origin);
        if (ost != ASTER_OK) {
            JS_FreeCString(ctx, raw_to);
            html_buffer_free(s->owner, &src_origin);
            return script_status(ctx, ost);
        }

        const char *effective_to = raw_to;
        if (strcmp(raw_to, "/") == 0) {
            effective_to = html_string(&src_origin);
        } else if (strcmp(raw_to, "*") != 0) {
            /* Validate targetOrigin syntax: must be http(s)://... or "null" (reject invalid syntax). */
            if (strncmp(raw_to, "http://", 7) != 0 && strncmp(raw_to, "https://", 8) != 0 &&
                strcmp(raw_to, "null") != 0) {
                JS_FreeCString(ctx, raw_to);
                html_buffer_free(s->owner, &src_origin);
                return script_dom_error(ctx, "SyntaxError", "Invalid targetOrigin");
            }
        }

        int uncloneable = 0;
        size_t payload_len = 0;
        uint8_t *payload = aster_qjs_write_storage(ctx, &payload_len, argv[2], &uncloneable);
        if (uncloneable || (!payload && JS_HasException(ctx))) {
            js_free(ctx, payload);
            JS_FreeCString(ctx, raw_to);
            html_buffer_free(s->owner, &src_origin);
            if (uncloneable) return script_dom_error(ctx, "DataCloneError", "Message could not be cloned");
            return JS_EXCEPTION;
        }

        if (target_doc && target_doc->script && target_doc->script_post_message) {
            bool src_is_top = false;
            uint32_t src_id = doc_frame_id(s->document, &src_is_top);
            (void)target_doc->script_post_message(target_doc->script, src_id, src_is_top,
                                                  html_string(&src_origin), effective_to,
                                                  payload, payload_len);
        }
        js_free(ctx, payload);
        JS_FreeCString(ctx, raw_to);
        html_buffer_free(s->owner, &src_origin);
        return JS_UNDEFINED;
    }

    case 7: /* IS_CLOSED (arg1 = target_id) */ {
        int64_t tid = 0;
        if (argc < 2 || JS_ToInt64(ctx, &tid, argv[1]) < 0) return JS_EXCEPTION;
        AsterDocument *td = resolve_doc_by_id(s->document, tid);
        return JS_NewBool(ctx, !td || td->destroying || !td->script || td->owner->closed);
    }

    case 8: /* NAVIGATE_LOCATION (arg1 = target_id, arg2 = url, arg3 = replace) */ {
        int64_t tid = 0;
        if (argc < 3 || JS_ToInt64(ctx, &tid, argv[1]) < 0) return JS_EXCEPTION;
        bool replace = argc > 3 && JS_ToBool(ctx, argv[3]) > 0;
        const char *url = JS_ToCString(ctx, argv[2]);
        if (!url) return JS_EXCEPTION;

        /* Resolve relative to caller document base URL! */
        HtmlBuffer resolved = {0};
        AsterStatus st = ASTER_OK;
        if (!strncmp(url, "data:", 5) || !strcmp(url, "about:blank")) {
            if (!html_buffer_append(s->owner, &resolved, url, strlen(url))) st = ASTER_NOMEM;
        } else {
            HtmlBuffer base_buf = {0};
            st = dom_address_base(s->document, &base_buf);
            if (st == ASTER_OK) {
                const char *b = base_buf.length ? html_string(&base_buf) : "about:blank";
                st = dom_address_resolve(s->document, b, url, true, &resolved);
            }
            html_buffer_free(s->owner, &base_buf);
        }
        JS_FreeCString(ctx, url);
        if (st != ASTER_OK) {
            html_buffer_free(s->owner, &resolved);
            return script_dom_error(ctx, "SyntaxError", "Invalid URL");
        }
        const char *dest = html_string(&resolved);
        if (tid == 0) {
            AsterStatus rst = ASTER_OK;
            if (!dom_iframe_route_navigation(s->document, dest, false, (AsterStringView){"_top", 4}, NULL, false, &rst)) {
                rst = dom_address_navigate(s->document, dest, replace, false, false);
            }
            html_buffer_free(s->owner, &resolved);
            if (rst == ASTER_DENIED) return script_dom_error(ctx, "SecurityError", "Top navigation blocked by sandbox");
            return JS_UNDEFINED;
        }
        DomIframe *target = dom_iframe_find_by_id(s->document, (uint32_t)tid);
        if (target && !target->detaching) {
            (void)dom_iframe_navigate(target, dest, false, NULL, 0, replace);
        }
        html_buffer_free(s->owner, &resolved);
        return JS_UNDEFINED;
    }

    case 9: /* XORIGIN_PARENT (arg1 = target_id) */ {
        int64_t tid = 0;
        if (argc < 2 || JS_ToInt64(ctx, &tid, argv[1]) < 0) return JS_EXCEPTION;
        AsterDocument *td = resolve_doc_by_id(s->document, tid);
        return td ? window_for_document(s, dom_iframe_parent_document(td)) : JS_NULL;
    }

    case 10: /* XORIGIN_TOP (arg1 = target_id) */
        return window_for_document(s, dom_iframe_top_document(s->document));

    case 11: /* REGISTER_HELPERS (arg1 = dispatchMessage, arg2 = wrapCrossOrigin) */ {
        if (argc < 3) return JS_UNDEFINED;
        JS_FreeValue(ctx, s->iframe_dispatch_msg);
        JS_FreeValue(ctx, s->iframe_wrap_xorigin);
        s->iframe_dispatch_msg = JS_DupValue(ctx, argv[1]);
        s->iframe_wrap_xorigin = JS_DupValue(ctx, argv[2]);
        return JS_UNDEFINED;
    }

    default:
        return JS_UNDEFINED;
    }
}

/* ---------------- HTMLIFrameElement reflected IDL properties ---------------- */

enum {
    IFRAME_ATTR_SRC = 0,
    IFRAME_ATTR_SRCDOC,
    IFRAME_ATTR_WIDTH,
    IFRAME_ATTR_HEIGHT,
    IFRAME_ATTR_ALLOW,
    IFRAME_ATTR_REFERRER_POLICY,
    IFRAME_ATTR_LOADING,
    IFRAME_ATTR_SANDBOX,
    IFRAME_ATTR_FRAMEBORDER,
    IFRAME_ATTR_SCROLLING,
    IFRAME_ATTR_ALLOWFULLSCREEN
};

static const char *const iframe_attr_names[] = {
    "src", "srcdoc", "width", "height", "allow", "referrerpolicy",
    "loading", "sandbox", "frameborder", "scrolling", "allowfullscreen"
};

static JSValue iframe_attr_get(JSContext *ctx, JSValueConst self, int magic)
{
    AsterNode *n = script_node(ctx, self);
    if (!n || !dom_is(n, "iframe")) return JS_ThrowTypeError(ctx, "HTMLIFrameElement required");
    if (magic == IFRAME_ATTR_ALLOWFULLSCREEN) {
        bool present = false;
        (void)aster_node_attribute(n, "allowfullscreen", &present);
        return JS_NewBool(ctx, present);
    }
    bool present = false;
    AsterStringView v = aster_node_attribute(n, iframe_attr_names[magic], &present);
    if (!present) return JS_NewString(ctx, "");
    if (magic == IFRAME_ATTR_SRC && v.length) {
        HtmlBuffer resolved = {0};
        if (dom_address_resolve(n->document, NULL, v.data, true, &resolved) == ASTER_OK && resolved.length) {
            JSValue out = JS_NewStringLen(ctx, html_string(&resolved), resolved.length);
            html_buffer_free(n->document->owner, &resolved);
            return out;
        }
        html_buffer_free(n->document->owner, &resolved);
    }
    return JS_NewStringLen(ctx, v.data ? v.data : "", v.length);
}

static JSValue iframe_attr_set(JSContext *ctx, JSValueConst self, JSValueConst value, int magic)
{
    AsterNode *n = script_node(ctx, self);
    if (!n || !dom_is(n, "iframe")) return JS_ThrowTypeError(ctx, "HTMLIFrameElement required");
    if (magic == IFRAME_ATTR_ALLOWFULLSCREEN) {
        int b = JS_ToBool(ctx, value);
        if (b < 0) return JS_EXCEPTION;
        AsterStatus st = b ? aster_node_set_attribute(n, "allowfullscreen", "", 0)
                           : aster_node_remove_attribute(n, "allowfullscreen");
        return st == ASTER_OK ? JS_UNDEFINED : script_status(ctx, st);
    }
    size_t len = 0;
    const char *str = JS_ToCStringLen(ctx, &len, value);
    if (!str) return JS_EXCEPTION;
    AsterStatus st = aster_node_set_attribute(n, iframe_attr_names[magic], str, len);
    JS_FreeCString(ctx, str);
    return st == ASTER_OK ? JS_UNDEFINED : script_status(ctx, st);
}

int script_iframe_dom_init(AsterScript *s)
{
    if (!s || !s->context) return -1;
    static const JSCFunctionListEntry props[] = {
        JS_CGETSET_MAGIC_DEF("src", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_SRC),
        JS_CGETSET_MAGIC_DEF("srcdoc", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_SRCDOC),
        JS_CGETSET_MAGIC_DEF("width", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_WIDTH),
        JS_CGETSET_MAGIC_DEF("height", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_HEIGHT),
        JS_CGETSET_MAGIC_DEF("allow", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_ALLOW),
        JS_CGETSET_MAGIC_DEF("referrerPolicy", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_REFERRER_POLICY),
        JS_CGETSET_MAGIC_DEF("loading", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_LOADING),
        JS_CGETSET_MAGIC_DEF("sandbox", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_SANDBOX),
        JS_CGETSET_MAGIC_DEF("frameBorder", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_FRAMEBORDER),
        JS_CGETSET_MAGIC_DEF("scrolling", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_SCROLLING),
        JS_CGETSET_MAGIC_DEF("allowFullscreen", iframe_attr_get, iframe_attr_set, IFRAME_ATTR_ALLOWFULLSCREEN)
    };
    return JS_SetPropertyFunctionList(s->context, s->prototypes[SCRIPT_IFRAME],
                                      props, sizeof(props) / sizeof(props[0]));
}

#endif
