/* Aster | Native C11 UI/Input events, focus, hit-testing & pointer capture | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include <inttypes.h>
#include "script_internal.h"
#include "../dom/editor_commands.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static AsterNode *fallback(AsterDocument *d)
{
    AsterNode *root = d->root->first;
    while (root && root->type != ASTER_NODE_ELEMENT) root = root->next;
    if (root && dom_is(root, "html"))
        for (AsterNode *n = root->first; n; n = n->next)
            if (dom_name_in(n, "body frameset")) return n;
    return root;
}

static AsterNode *check_focus_receiver(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = script_node(ctx, self);
    if (!n) return NULL;
    bool focus_ns = n->ns == ASTER_NS_HTML;
#if SVG_ENABLE
    focus_ns |= n->ns == ASTER_NS_SVG;
#endif
    if (n->type != ASTER_NODE_ELEMENT || !focus_ns) {
        JS_ThrowTypeError(ctx, "Illegal focus receiver");
        return NULL;
    }
    return n;
}

static AsterNode *check_doc_or_shadow(JSContext *ctx, JSValueConst self, bool allow_shadow)
{
    AsterNode *n = script_node(ctx, self);
    if (!n) return NULL;
    if (n->type != ASTER_NODE_DOCUMENT && !(allow_shadow && dom_shadow_host(n))) {
        JS_ThrowTypeError(ctx, "Illegal focus receiver");
        return NULL;
    }
    return n;
}

static JSValue html_focus(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterNode *n = check_focus_receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    bool prevent = false;
    int32_t visible = -1;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && !JS_IsNull(argv[0])) {
        JSValueConst opts = argv[0];
        if (!JS_IsObject(opts) && !JS_IsFunction(ctx, opts))
            return JS_ThrowTypeError(ctx, "FocusOptions required");
        JSValue vis_v = JS_GetPropertyStr(ctx, opts, "focusVisible");
        if (JS_IsException(vis_v)) return JS_EXCEPTION;
        JSValue prev_v = JS_GetPropertyStr(ctx, opts, "preventScroll");
        if (JS_IsException(prev_v)) { JS_FreeValue(ctx, vis_v); return JS_EXCEPTION; }
        prevent = JS_ToBool(ctx, prev_v) != 0;
        if (!JS_IsUndefined(vis_v)) visible = JS_ToBool(ctx, vis_v) ? 1 : 0;
        JS_FreeValue(ctx, prev_v);
        JS_FreeValue(ctx, vis_v);
    }
    AsterDocument *d = n->document;
    AsterStatus status = d->view_focus ? d->view_focus(d->view, n, prevent, visible) : ASTER_OK;
    return script_status(ctx, status);
}

static JSValue html_blur(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterNode *n = check_focus_receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    AsterDocument *d = n->document;
    AsterStatus status = ASTER_OK;
    if (d->view_focus && d->view_active && d->view_active(d->view) == n)
        status = d->view_focus(d->view, NULL, true, -1);
    return script_status(ctx, status);
}

static JSValue html_tab_index_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = check_focus_receiver(ctx, self);
    return n ? JS_NewInt32(ctx, dom_tab_index(n)) : JS_EXCEPTION;
}

static JSValue html_tab_index_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    int32_t idx = 0;
    if (JS_ToInt32(ctx, &idx, val) < 0) return JS_EXCEPTION;
    AsterNode *n = check_focus_receiver(ctx, self);
    if (!n) return JS_EXCEPTION;
    char text[16];
    int length = snprintf(text, sizeof(text), "%" PRId32, idx);
    return script_status(ctx, aster_node_set_attribute(n, "tabindex", text, (size_t)length));
}

static JSValue doc_active_element_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = check_doc_or_shadow(ctx, self, true);
    if (!n) return JS_EXCEPTION;
    AsterDocument *d = n->document;
    AsterNode *node = d->view_active ? d->view_active(d->view) : NULL;
    if (node && d->shadow_count) node = dom_retarget(node, n);
    if (dom_shadow_host(n) && (!node || dom_tree_root(node, false) != n)) return JS_NULL;
    return script_wrap(script_context(ctx), node ? node : fallback(d));
}

static JSValue doc_has_focus(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterNode *n = check_doc_or_shadow(ctx, self, false);
    if (!n) return JS_EXCEPTION;
    AsterDocument *d = n->document;
    return JS_NewBool(ctx, d->view_has_focus && d->view_has_focus(d->view));
}

typedef struct {
    AsterScript *script;
    JSValue value;
    uint32_t count;
    bool all, error;
    AsterNode *scope, *previous;
} HitSink;

static bool hit_result(void *opaque, AsterNode *n)
{
    HitSink *sink = opaque;
    JSContext *ctx = sink->script->context;
    if (n->document->shadow_count) n = dom_retarget(n, sink->scope);
    if (n == sink->previous) return true;
    sink->previous = n;
    JSValue value = script_wrap(sink->script, n);
    if (JS_IsException(value)) { sink->error = true; return false; }
    if (!sink->all) { sink->value = value; return false; }
    if (JS_SetPropertyUint32(ctx, sink->value, sink->count++, value) < 0) { sink->error = true; return false; }
    return true;
}

static JSValue doc_elements_from_point(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int all)
{
    AsterNode *n = check_doc_or_shadow(ctx, self, true);
    if (!n) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Two coordinates required");
    double x, y;
    if (JS_ToFloat64(ctx, &x, argv[0]) < 0) return JS_EXCEPTION;
    if (!isfinite(x)) return JS_ThrowTypeError(ctx, "Finite number required");
    if (JS_ToFloat64(ctx, &y, argv[1]) < 0) return JS_EXCEPTION;
    if (!isfinite(y)) return JS_ThrowTypeError(ctx, "Finite number required");

    HitSink sink = {.scope = n, .script = script_context(ctx), .all = all != 0};
    sink.value = sink.all ? JS_NewArray(ctx) : JS_NULL;
    if (JS_IsException(sink.value)) return sink.value;
    AsterDocument *d = n->document;
    AsterStatus status = d->view_hit ? d->view_hit(d->view, x, y, hit_result, &sink) : ASTER_OK;
    if (sink.error || status != ASTER_OK) {
        JS_FreeValue(ctx, sink.value);
        return sink.error ? JS_EXCEPTION : script_status(ctx, status);
    }
    return sink.value;
}

static JSValue elem_pointer_capture(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int mode)
{
    AsterNode *n = script_node(ctx, self);
    if (!n) return JS_EXCEPTION;
    if (n->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Element required");
    if (argc < 1) return JS_ThrowTypeError(ctx, "Pointer id required");
    int32_t id = 0;
    if (JS_ToInt32(ctx, &id, argv[0]) < 0) return JS_EXCEPTION;
    AsterDocument *d = n->document;
    bool has = false;
    AsterStatus status = d->view_capture ? d->view_capture(d->view, n, id, (uint32_t)mode, &has) :
        (mode == 0 ? ASTER_OK : ASTER_NOT_FOUND);
    if (status == ASTER_NOT_FOUND) return script_dom_error(ctx, "NotFoundError", "Pointer is not active");
    if (status == ASTER_INVALID) return script_dom_error(ctx, "InvalidStateError", "Capture target is disconnected");
    if (status != ASTER_OK) return script_status(ctx, status);
    return mode == 0 ? JS_NewBool(ctx, has) : JS_UNDEFINED;
}

static JSValue doc_create_event(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    if (!check_doc_or_shadow(ctx, self, false)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Document.createEvent requires an event interface");
    size_t len = 0;
    const char *raw = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!raw) return JS_EXCEPTION;

    char lower[32];
    const char *ctor_name = NULL;
    bool fallback_event = false;
    if (len > 0 && len < sizeof(lower)) {
        for (size_t i = 0; i < len; ++i) {
            unsigned char c = (unsigned char)raw[i];
            lower[i] = (char)(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
        }
        lower[len] = '\0';
        if (!strcmp(lower, "event") || !strcmp(lower, "events") || !strcmp(lower, "htmlevents") ||
            !strcmp(lower, "svgevents") || !strcmp(lower, "beforeunloadevent")) ctor_name = "Event";
        else if (!strcmp(lower, "customevent")) ctor_name = "CustomEvent";
        else if (!strcmp(lower, "uievent") || !strcmp(lower, "uievents")) ctor_name = "UIEvent";
        else if (!strcmp(lower, "mouseevent") || !strcmp(lower, "mouseevents")) ctor_name = "MouseEvent";
        else if (!strcmp(lower, "keyboardevent")) ctor_name = "KeyboardEvent";
        else if (!strcmp(lower, "compositionevent") || !strcmp(lower, "textevent")) ctor_name = "CompositionEvent";
        else if (!strcmp(lower, "focusevent")) ctor_name = "FocusEvent";
        else if (!strcmp(lower, "hashchangeevent")) ctor_name = "HashChangeEvent";
        else if (!strcmp(lower, "inputevent")) ctor_name = "InputEvent";
        else if (!strcmp(lower, "popstateevent")) ctor_name = "PopStateEvent";
        else if (!strcmp(lower, "messageevent")) { ctor_name = "MessageEvent"; fallback_event = true; }
        else if (!strcmp(lower, "progressevent")) { ctor_name = "ProgressEvent"; fallback_event = true; }
    }

    if (!ctor_name) {
        Aster *a = script_context(ctx)->owner;
        HtmlBuffer msg = {0};
        bool ok = html_buffer_append(a, &msg, "The provided event type ('", 26) &&
                  html_buffer_append(a, &msg, raw, len) &&
                  html_buffer_append(a, &msg, "') is invalid.", 14);
        JS_FreeCString(ctx, raw);
        JSValue err = ok ? script_dom_error(ctx, "NotSupportedError", html_string(&msg)) : JS_ThrowOutOfMemory(ctx);
        html_buffer_free(a, &msg);
        return err;
    }
    JS_FreeCString(ctx, raw);

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, ctor_name);
    if (!JS_IsException(ctor) && fallback_event && !JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        ctor = JS_GetPropertyStr(ctx, global, "Event");
    }
    JS_FreeValue(ctx, global);
    if (JS_IsException(ctor)) return JS_EXCEPTION;
    JSValue empty = JS_NewString(ctx, "");
    JSValue res = JS_IsException(empty) ? JS_EXCEPTION : JS_CallConstructor(ctx, ctor, 1, &empty);
    JS_FreeValue(ctx, empty);
    JS_FreeValue(ctx, ctor);
    return res;
}

/* Native UI Event Constructors & Methods */
static JSValue ui_event_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv, int kind)
{
    return script_ui_from_init(ctx, new_target, kind, argc, argv);
}

static JSValue legacy_init_ui_event(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    if (argc < 1) {
        const char *m = kind == DOM_UI_MOUSE ? "MouseEvent.initMouseEvent" :
                        kind == DOM_UI_KEYBOARD ? "KeyboardEvent.initKeyboardEvent" : "UIEvent.initUIEvent";
        return JS_ThrowTypeError(ctx, "%s requires a type", m);
    }
    if (!script_ui_check_kind(ctx, self, kind)) return JS_EXCEPTION;
    JSValue phase_v = JS_GetPropertyStr(ctx, self, "eventPhase");
    if (JS_IsException(phase_v)) return JS_EXCEPTION;
    int32_t phase = 0;
    int rc = JS_ToInt32(ctx, &phase, phase_v);
    JS_FreeValue(ctx, phase_v);
    if (rc < 0) return JS_EXCEPTION;
    if (phase != 0) return JS_UNDEFINED;

    JSValue fn = JS_GetPropertyStr(ctx, self, "initEvent");
    if (JS_IsException(fn)) return JS_EXCEPTION;
    JSValueConst call_args[3] = {
        argv[0],
        argc > 1 ? JS_NewBool(ctx, JS_ToBool(ctx, argv[1]) != 0) : JS_FALSE,
        argc > 2 ? JS_NewBool(ctx, JS_ToBool(ctx, argv[2]) != 0) : JS_FALSE
    };
    JSValue res = JS_Call(ctx, fn, self, 3, call_args);
    JS_FreeValue(ctx, fn);
    if (JS_IsException(res)) return JS_EXCEPTION;
    JS_FreeValue(ctx, res);
    return JS_UNDEFINED;
}

static JSValue ui_get_modifier_state(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    return script_ui_modifier_state(ctx, self, kind, argc ? argv[0] : JS_UNDEFINED);
}

static JSValue ui_empty_array_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    (void)argc; (void)argv;
    if (!script_ui_check_kind(ctx, self, kind)) return JS_EXCEPTION;
    return JS_NewArray(ctx);
}

typedef struct {
    int kind;
    int parent_kind; /* 7 = Event, 10 = UIEvent, 0 = MouseEvent */
    const char *name;
} UIEventClassSpec;

/* Order ensures parent classes are created before subclasses */
static const UIEventClassSpec k_event_specs[] = {
    {10, 7,  "UIEvent"},
    {0,  10, "MouseEvent"},
    {1,  0,  "PointerEvent"},
    {2,  10, "KeyboardEvent"},
    {3,  10, "FocusEvent"},
    {4,  0,  "WheelEvent"},
    {5,  10, "CompositionEvent"},
    {6,  10, "InputEvent"},
    {8,  7,  "TransitionEvent"},
    {9,  7,  "AnimationEvent"},
    {11, 7,  "SubmitEvent"},
    {12, 7,  "HashChangeEvent"},
    {13, 7,  "PopStateEvent"},
    {14, 7,  "ToggleEvent"},
    {15, 7,  "ClipboardEvent"},
    {16, 7,  "PromiseRejectionEvent"},
    {17, 7,  "ErrorEvent"}
};

static int define_const_pair(JSContext *ctx, JSValueConst ctor, JSValueConst proto, const char *name, int32_t val)
{
    if (JS_DefinePropertyValueStr(ctx, ctor, name, JS_NewInt32(ctx, val), JS_PROP_ENUMERABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, proto, name, JS_NewInt32(ctx, val), JS_PROP_ENUMERABLE) < 0)
        return -1;
    return 0;
}

int script_input_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JSValue global = JS_GetGlobalObject(ctx);
    if (JS_IsException(global)) return -1;

    JSValue ctors[18];
    JSValue protos[18];
    for (int i = 0; i < 18; ++i) { ctors[i] = JS_UNDEFINED; protos[i] = JS_UNDEFINED; }
    JSValue proto_arr = JS_NewArray(ctx);
    JSValue focus_fn = JS_NewCFunction(ctx, html_focus, "focus", 0);
    JSValue blur_fn = JS_NewCFunction(ctx, html_blur, "blur", 0);
    JSValue el_pt_fn = JS_NewCFunctionMagic(ctx, doc_elements_from_point, "elementFromPoint", 2, JS_CFUNC_generic_magic, 0);
    JSValue els_pt_fn = JS_NewCFunctionMagic(ctx, doc_elements_from_point, "elementsFromPoint", 2, JS_CFUNC_generic_magic, 1);
    int err = -1;

    ctors[7] = JS_GetPropertyStr(ctx, global, "Event");
    protos[7] = JS_IsException(ctors[7]) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, ctors[7], "prototype");
    if (JS_IsException(protos[7]) || JS_IsException(proto_arr) ||
        JS_IsException(focus_fn) || JS_IsException(blur_fn) ||
        JS_IsException(el_pt_fn) || JS_IsException(els_pt_fn))
        goto done;

    for (size_t i = 0; i < sizeof(k_event_specs) / sizeof(*k_event_specs); ++i) {
        int kind = k_event_specs[i].kind;
        int pkind = k_event_specs[i].parent_kind;
        const char *name = k_event_specs[i].name;

        JSValue proto = JS_NewObjectProto(ctx, protos[pkind]);
        JSValue ctor = JS_NewCFunctionMagic(ctx, ui_event_ctor, name, kind == 16 ? 2 : 1, JS_CFUNC_constructor_magic, kind);
        protos[kind] = proto;
        ctors[kind] = ctor;
        if (JS_IsException(proto) || JS_IsException(ctor)) goto done;

        if (script_ui_install_proto(ctx, proto, kind) < 0) goto done;

        if (kind == 10) {
            static const JSCFunctionListEntry m[] = {
                SCRIPT_IDL_METHOD_MAGIC("initUIEvent", 1, legacy_init_ui_event, 10)
            };
            if (JS_SetPropertyFunctionList(ctx, proto, m, 1) < 0) goto done;
        } else if (kind == 0) {
            static const JSCFunctionListEntry m[] = {
                SCRIPT_IDL_METHOD_MAGIC("getModifierState", 1, ui_get_modifier_state, 0),
                SCRIPT_IDL_METHOD_MAGIC("initMouseEvent", 1, legacy_init_ui_event, 0)
            };
            if (JS_SetPropertyFunctionList(ctx, proto, m, 2) < 0) goto done;
        } else if (kind == 1) {
            static const JSCFunctionListEntry m[] = {
                SCRIPT_IDL_METHOD_MAGIC("getCoalescedEvents", 0, ui_empty_array_method, 1),
                SCRIPT_IDL_METHOD_MAGIC("getPredictedEvents", 0, ui_empty_array_method, 1)
            };
            if (JS_SetPropertyFunctionList(ctx, proto, m, 2) < 0) goto done;
        } else if (kind == 2) {
            static const JSCFunctionListEntry m[] = {
                SCRIPT_IDL_METHOD_MAGIC("getModifierState", 1, ui_get_modifier_state, 2),
                SCRIPT_IDL_METHOD_MAGIC("initKeyboardEvent", 1, legacy_init_ui_event, 2)
            };
            if (JS_SetPropertyFunctionList(ctx, proto, m, 2) < 0 ||
                define_const_pair(ctx, ctor, proto, "DOM_KEY_LOCATION_STANDARD", 0) < 0 ||
                define_const_pair(ctx, ctor, proto, "DOM_KEY_LOCATION_LEFT", 1) < 0 ||
                define_const_pair(ctx, ctor, proto, "DOM_KEY_LOCATION_RIGHT", 2) < 0 ||
                define_const_pair(ctx, ctor, proto, "DOM_KEY_LOCATION_NUMPAD", 3) < 0)
                goto done;
        } else if (kind == 4) {
            if (define_const_pair(ctx, ctor, proto, "DOM_DELTA_PIXEL", 0) < 0 ||
                define_const_pair(ctx, ctor, proto, "DOM_DELTA_LINE", 1) < 0 ||
                define_const_pair(ctx, ctor, proto, "DOM_DELTA_PAGE", 2) < 0)
                goto done;
        } else if (kind == 6) {
            static const JSCFunctionListEntry m[] = {
                SCRIPT_IDL_METHOD_MAGIC("getTargetRanges", 0, ui_empty_array_method, 6)
            };
            if (JS_SetPropertyFunctionList(ctx, proto, m, 1) < 0) goto done;
        }

        const JSCFunctionListEntry tag_entry = JS_PROP_STRING_DEF("[Symbol.toStringTag]", name, JS_PROP_CONFIGURABLE);
        if (JS_SetPropertyFunctionList(ctx, proto, &tag_entry, 1) < 0 ||
            JS_SetConstructor(ctx, ctor, proto) < 0 ||
            JS_SetPrototype(ctx, ctor, ctors[pkind]) < 0 ||
            JS_DefinePropertyValueStr(ctx, global, name, JS_DupValue(ctx, ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
            goto done;
    }

    for (uint32_t k = 0; k < 18; ++k) {
        if (JS_DefinePropertyValueUint32(ctx, proto_arr, k, JS_DupValue(ctx, protos[k]), JS_PROP_C_W_E) < 0)
            goto done;
    }
    if (JS_SetPropertyStr(ctx, s->helpers, "eventPrototypes", JS_DupValue(ctx, proto_arr)) < 0)
        goto done;

    /* Install focus/blur/tabIndex on HTMLElement.prototype (4) and SVGElement.prototype (5) */
    static const JSCFunctionListEntry tab_entries[] = {
        SCRIPT_IDL_GETSET("tabIndex", html_tab_index_get, html_tab_index_set)
    };
    for (int idx = 4; idx <= 5; ++idx) {
        if (JS_DefinePropertyValueStr(ctx, s->prototypes[idx], "focus", JS_DupValue(ctx, focus_fn), JS_PROP_C_W_E) < 0 ||
            JS_DefinePropertyValueStr(ctx, s->prototypes[idx], "blur", JS_DupValue(ctx, blur_fn), JS_PROP_C_W_E) < 0 ||
            JS_SetPropertyFunctionList(ctx, s->prototypes[idx], tab_entries, 1) < 0)
            goto done;
    }

    /* Install activeElement & element(s)FromPoint on Document.prototype (1) & ShadowRoot.prototype */
    static const JSCFunctionListEntry active_entries[] = {
        SCRIPT_IDL_GETTER("activeElement", doc_active_element_get)
    };
    const int roots[2] = {1, SCRIPT_SHADOW_ROOT};
    for (int i = 0; i < 2; ++i) {
        JSValueConst rp = s->prototypes[roots[i]];
        if (JS_SetPropertyFunctionList(ctx, rp, active_entries, 1) < 0 ||
            JS_DefinePropertyValueStr(ctx, rp, "elementFromPoint", JS_DupValue(ctx, el_pt_fn), JS_PROP_C_W_E) < 0 ||
            JS_DefinePropertyValueStr(ctx, rp, "elementsFromPoint", JS_DupValue(ctx, els_pt_fn), JS_PROP_C_W_E) < 0)
            goto done;
    }

    static const JSCFunctionListEntry doc_entries[] = {
        SCRIPT_IDL_METHOD("hasFocus", 0, doc_has_focus),
        SCRIPT_IDL_METHOD("createEvent", 1, doc_create_event)
    };
    static const JSCFunctionListEntry elem_capture[] = {
        SCRIPT_IDL_METHOD_MAGIC("hasPointerCapture", 1, elem_pointer_capture, 0),
        SCRIPT_IDL_METHOD_MAGIC("setPointerCapture", 1, elem_pointer_capture, 1),
        SCRIPT_IDL_METHOD_MAGIC("releasePointerCapture", 1, elem_pointer_capture, 2)
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[1], doc_entries, 2) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[3], elem_capture, 3) < 0)
        goto done;

    err = 0;

done:
    JS_FreeValue(ctx, els_pt_fn);
    JS_FreeValue(ctx, el_pt_fn);
    JS_FreeValue(ctx, blur_fn);
    JS_FreeValue(ctx, focus_fn);
    JS_FreeValue(ctx, proto_arr);
    for (int i = 0; i < 18; ++i) {
        JS_FreeValue(ctx, ctors[i]);
        JS_FreeValue(ctx, protos[i]);
    }
    JS_FreeValue(ctx, global);
    return err;
}

AsterStatus script_ui_event(void *opaque, AsterNode *node, const char *type, const DomUIEvent *event, bool *cancelled)
{
    AsterScript *s = opaque;
    JSContext *ctx = s->context;
    if (cancelled) *cancelled = false;
    if (s->owner->closed) return ASTER_CLOSED;
    bool dom_observed = true;
    {
        JSValue table = JS_GetPropertyStr(ctx, s->helpers, "nativeUIObserved");
        JSValue observed = JS_IsException(table) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, table, type);
        JS_FreeValue(ctx, table);
        bool failed = JS_IsException(observed);
        if (!failed && JS_IsBool(observed)) dom_observed = JS_ToBool(ctx, observed) != 0;
        JS_FreeValue(ctx, observed);
        if (failed) { script_report_exception(s); return ASTER_NOMEM; }
    }
    if (s->slot && node && !dom_observed) {
        bool slot_handled = false;
        if (script_slot_dispatch_ui_event(s, node, type, event, &slot_handled) && slot_handled)
            return s->owner->closed ? ASTER_CLOSED : ASTER_OK;
    }
    /* Click also runs HTML activation. Other native UI events have no JS
       side effects before the first listener of that type is registered. */
    if (!dom_observed && strcmp(type, "click")) return ASTER_OK;
    uint64_t failures = s->owner->memory.allocation_failures;
    AsterStatus previous = s->native_event_status;
    s->native_event_status = ASTER_OK;
    script_enter(s);
    uint64_t hp_m0 = s->hotpath_enabled ? aster_now_ns(s->owner) : 0;
    JSValue object = script_new_ui_event(s, type, event);
    JSValue target = node ? script_wrap(s, node) : JS_GetGlobalObject(ctx);
    uint64_t hp_d0 = hp_m0 ? aster_now_ns(s->owner) : 0;
    if (hp_m0) { ++s->hotpath.event_disp_cnt; s->hotpath.event_marshal_ns += hp_d0 - hp_m0; }
    JSValue result = JS_IsException(object) || JS_IsException(target) ? JS_EXCEPTION :
        script_dispatch(s, target, object, true, !event->script_initiated);
    if (hp_d0) s->hotpath.event_disp_ns += aster_now_ns(s->owner) - hp_d0;
    AsterStatus status = JS_IsException(result) ? (s->owner->memory.allocation_failures != failures ? ASTER_NOMEM : ASTER_INVALID) : ASTER_OK;
    if (s->native_event_status != ASTER_OK) status = s->native_event_status;
    s->native_event_status = previous;
    if (JS_IsException(result)) {
        if (s->owner->closed) JS_FreeValue(ctx, JS_GetException(ctx));
        else script_report_exception(s);
    } else if (cancelled && status == ASTER_OK) {
        *cancelled = !JS_ToBool(ctx, result);
    }
    if (event->kind == DOM_UI_CLIPBOARD && !JS_IsException(object)) {
        bool capture = status == ASTER_OK && !s->owner->closed && cancelled && *cancelled &&
            !(event->clipboard && event->clipboard->read_only);
        AsterStatus finish = script_clipboard_event_finish(s, object, event->clipboard, capture);
        if (status == ASTER_OK) status = finish;
    }
    bool stopped = !JS_IsException(object) && script_event_stopped(object);
    JS_FreeValue(ctx, result);
    JS_FreeValue(ctx, target);
    JS_FreeValue(ctx, object);
    script_leave(s);
    if (s->slot && node && dom_observed && status == ASTER_OK && !s->owner->closed && !stopped) {
        bool slot_handled = false;
        (void)script_slot_dispatch_ui_event(s, node, type, event, &slot_handled);
    }
    return s->owner->closed ? ASTER_CLOSED : status;
}
