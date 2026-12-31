/* Aster | Native C11 form controls, ValidityState, progress & HTML activation | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../dom/validation.h"
#include "number.h"
#include <math.h>
#include <string.h>

typedef enum { CHANGE_SELECTION, SELECT_TEXT, ELEMENT_TOGGLE, DIALOG_CLOSE } ControlEventKind;
enum { CTRL_GUARD_CLICK = 1u, CTRL_GUARD_RESET = 2u };

struct ScriptControlEvent {
    ScriptControlEvent *next;
    AsterScript *script;
    AsterNode *node;
    JSValue target;
    uint64_t timer;
    ControlEventKind kind;
    bool old_open, new_open;
};

typedef struct {
    JSValue element;
    int kind;
} ScriptValidity;

typedef struct {
    JSValue n, previous, point_event;
    bool checkpoints, trusted, checked, indeterminate;
} ScriptActivationRecord;

static JSClassID validity_class, activation_record_class;

static JSValue illegal_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static void free_event(ScriptControlEvent *e)
{
    AsterScript *s = e->script;
    ScriptControlEvent **p = &s->control_events;
    while (*p && *p != e) p = &(*p)->next;
    if (*p) *p = e->next;
    JS_FreeValue(s->context, e->target);
    aster_free(s->owner, e);
}

static void fire_control(Aster *owner, void *opaque)
{
    (void)owner;
    ScriptControlEvent *e = opaque;
    AsterScript *s = e->script;
    AsterNode *n = e->node;
    ControlEventKind kind = e->kind;
    bool old = e->old_open, opened = e->new_open;
    JSValue hold = JS_DupValue(s->context, e->target);
    free_event(e);
    if (kind == ELEMENT_TOGGLE) {
        DomUIEvent event = {
            .kind = DOM_UI_TOGGLE,
            .old_url = old ? (AsterStringView){"open", 4} : (AsterStringView){"closed", 6},
            .new_url = opened ? "open" : "closed"
        };
        script_ui_event(s, n, "toggle", &event, NULL);
    } else if (kind == DIALOG_CLOSE) {
        script_native_event(s, n, "close", false);
    } else {
        script_native_event(s, n, kind == SELECT_TEXT ? "select" : "selectionchange", n->type != ASTER_NODE_DOCUMENT);
    }
    JS_FreeValue(s->context, hold);
}

static AsterStatus queue_control(AsterScript *s, AsterNode *n, ControlEventKind kind, bool opening)
{
    bool old_open = !opening;
    ScriptControlEvent *superseded = NULL;
    for (ScriptControlEvent *e = s->control_events; e; e = e->next) {
        if (e->node != n || e->kind != kind) continue;
        if (kind == CHANGE_SELECTION) return ASTER_OK;
        if (kind == ELEMENT_TOGGLE) {
            old_open = e->old_open;
            superseded = e;
            break;
        }
    }
    ScriptNode *b = n->binding;
    if (!b && kind != ELEMENT_TOGGLE) return ASTER_OK;
    ScriptControlEvent *e = aster_allocate(s->owner, sizeof(*e));
    if (!e) return ASTER_NOMEM;
    JSValue target = b ? JS_DupValue(s->context, b->weak) : script_wrap(s, n);
    if (JS_IsException(target)) { aster_free(s->owner, e); return ASTER_NOMEM; }
    *e = (ScriptControlEvent){
        .script = s, .node = n, .target = target, .kind = kind,
        .old_open = old_open, .new_open = opening, .next = s->control_events
    };
    s->control_events = e;
    AsterStatus status = aster_timer_start(s->owner, 0, 0, fire_control, e, &e->timer);
    if (status != ASTER_OK) free_event(e);
    else if (superseded) { aster_timer_cancel(s->owner, superseded->timer); free_event(superseded); }
    return status;
}

AsterStatus script_toggle_or_close_task(AsterNode *n, bool close, bool opening)
{
    AsterScript *s = n->document->script ? n->document->script : n->document->binding_owner;
    if (!s || s->closing || s->owner->closed) return ASTER_OK;
    return queue_control(s, n, close ? DIALOG_CLOSE : ELEMENT_TOGGLE, opening);
}

void script_control_selection(AsterNode *n, bool select)
{
    AsterScript *s = n->document->binding_owner;
    if (!s || s->closing || s->owner->closed) return;
    AsterStatus status = queue_control(s, n, CHANGE_SELECTION, false);
    if (status == ASTER_OK && select) status = queue_control(s, n, SELECT_TEXT, false);
    if (status != ASTER_OK) s->control_error = status;
}

void script_controls_destroy(AsterScript *s)
{
    while (s->control_events) {
        ScriptControlEvent *e = s->control_events;
        aster_timer_cancel(s->owner, e->timer);
        free_event(e);
    }
}

static JSValue flush_control_error(JSContext *ctx, JSValue result)
{
    AsterScript *s = script_context(ctx);
    if (s->control_error != ASTER_OK && !JS_IsException(result)) {
        AsterStatus err = s->control_error;
        s->control_error = ASTER_OK;
        JS_FreeValue(ctx, result);
        return script_status(ctx, err);
    }
    return result;
}

static AsterNode *check_control(JSContext *ctx, JSValueConst val, int kind)
{
    AsterScript *s = script_context(ctx);
    AsterNode *n = script_node(ctx, val);
    if (!n) return NULL;
    static const char *const kinds[] = {
        "input", "textarea", NULL, "form", "button", "label",
        "progress", "fieldset", "select", "object", "output"
    };
    if (kind < 0 || (size_t)kind >= sizeof(kinds) / sizeof(*kinds) ||
        (kind == 2 ? (n->type != ASTER_NODE_ELEMENT || n->ns != ASTER_NS_HTML) : !dom_is(n, kinds[kind]))) {
        JS_ThrowTypeError(ctx, "Illegal form control receiver");
        return NULL;
    }
    if (s->owner->closed) {
        (void)script_status(ctx, ASTER_CLOSED);
        return NULL;
    }
    return n;
}

static bool has_attr_none(const AsterNode *n, const char *key)
{
    size_t klen = strlen(key);
    for (size_t i = 0; i < n->attribute_count; ++i) {
        const DomAttribute *a = &n->attributes[i];
        if (a->ns == ASTER_NS_NONE && a->name.length == klen && !memcmp(html_string(&a->name), key, klen))
            return true;
    }
    return false;
}

static AsterStringView get_attr_none(const AsterNode *n, const char *key)
{
    size_t klen = strlen(key);
    for (size_t i = 0; i < n->attribute_count; ++i) {
        const DomAttribute *a = &n->attributes[i];
        if (a->ns == ASTER_NS_NONE && a->name.length == klen && !memcmp(html_string(&a->name), key, klen))
            return (AsterStringView){html_string(&a->value), a->value.length};
    }
    return (AsterStringView){"", 0};
}

static JSValue set_attr_none(JSContext *ctx, AsterNode *n, const char *key, const char *val, size_t vlen)
{
    AsterScript *s = script_context(ctx);
    AsterStatus st = dom_attribute(n, ASTER_NS_NONE, "", key, val, vlen);
    if (st == ASTER_OK) st = script_sync(s);
    if (s->custom_head) script_custom_flush(s);
    return st == ASTER_OK ? JS_UNDEFINED : script_status(ctx, st);
}

static JSValue remove_attr_none(JSContext *ctx, AsterNode *n, const char *key)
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

static ScriptNode *ensure_node_state(JSContext *ctx, JSValueConst self)
{
    ScriptNode *b = script_binding2(ctx, self);
    if (!b) return NULL;
    if (JS_IsUndefined(b->state)) {
        b->state = JS_NewArray(ctx);
        if (JS_IsException(b->state)) { b->state = JS_UNDEFINED; return NULL; }
    }
    return b;
}

/* HTMLProgressElement */
static JSValue progress_get(JSContext *ctx, JSValueConst self, int index)
{
    AsterNode *n = check_control(ctx, self, 6);
    if (!n) return JS_EXCEPTION;
    if (index == 1) {
        double maximum;
        AsterStatus st = dom_progress_maximum(n, &maximum);
        return st == ASTER_OK ? JS_NewFloat64(ctx, maximum) : script_status(ctx, st);
    }
    DomProgress progress;
    AsterStatus st = dom_progress_values(n, &progress);
    if (st != ASTER_OK) return script_status(ctx, st);
    return JS_NewFloat64(ctx, index == 0 ? progress.value : progress.position);
}

static JSValue progress_set(JSContext *ctx, JSValueConst self, JSValueConst val, int is_max)
{
    AsterNode *n = check_control(ctx, self, 6);
    if (!n) return JS_EXCEPTION;
    double number = 0;
    if (JS_ToFloat64(ctx, &number, val) < 0) return JS_EXCEPTION;
    if (!isfinite(number)) return JS_ThrowTypeError(ctx, "Expected a finite number");
    if (!is_max || number > 0) {
        JSValue num_v = JS_NewFloat64(ctx, number);
        size_t len = 0;
        const char *str = JS_ToCStringLen(ctx, &len, num_v);
        JS_FreeValue(ctx, num_v);
        if (!str) return JS_EXCEPTION;
        JSValue res = set_attr_none(ctx, n, is_max ? "max" : "value", str, len);
        JS_FreeCString(ctx, str);
        return flush_control_error(ctx, res);
    }
    return JS_UNDEFINED;
}

static JSValue progress_labels_read(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv,
                                    int magic, JSValue *data)
{
    (void)self; (void)magic;
    AsterNode *n = check_control(ctx, data[0], 6);
    if (!n) return JS_EXCEPTION;
    int64_t index = -1, count = 0;
    if (argc > 0 && JS_ToInt64(ctx, &index, argv[0]) < 0) return JS_EXCEPTION;
    AsterNode *label = dom_label_at(n, index, &count);
    return index < 0 ? JS_NewInt64(ctx, count) : script_wrap(script_context(ctx), label);
}

static JSValue progress_labels_get(JSContext *ctx, JSValueConst self)
{
    if (!check_control(ctx, self, 6)) return JS_EXCEPTION;
    ScriptNode *b = ensure_node_state(ctx, self);
    if (!b) return JS_EXCEPTION;
    JSValue cached = JS_GetPropertyStr(ctx, b->state, "_progress_labels");
    if (!JS_IsUndefined(cached)) return cached;

    AsterScript *s = script_context(ctx);
    JSValue coll_fn = JS_GetPropertyStr(ctx, s->helpers, "collection");
    JSValue self_dup = JS_DupValue(ctx, self);
    JSValue read_fn = JS_NewCFunctionData(ctx, progress_labels_read, 1, 0, 1, &self_dup);
    JS_FreeValue(ctx, self_dup);
    JSValue args[2] = {read_fn, JS_FALSE};
    JSValue list = (JS_IsException(coll_fn) || JS_IsException(read_fn)) ? JS_EXCEPTION :
        JS_Call(ctx, coll_fn, JS_UNDEFINED, 2, args);
    JS_FreeValue(ctx, read_fn);
    JS_FreeValue(ctx, coll_fn);
    if (JS_IsException(list)) return list;
    if (JS_SetPropertyStr(ctx, b->state, "_progress_labels", JS_DupValue(ctx, list)) < 0) {
        JS_FreeValue(ctx, list);
        return JS_EXCEPTION;
    }
    return list;
}

/* ValidityState */
static void validity_finalize(JSRuntime *rt, JSValue val)
{
    ScriptValidity *v = JS_GetOpaque(val, validity_class);
    if (v) { JS_FreeValueRT(rt, v->element); js_free_rt(rt, v); }
}

static void validity_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    ScriptValidity *v = JS_GetOpaque(val, validity_class);
    if (v) JS_MarkValue(rt, v->element, mark);
}

static JSValue validity_flag_get(JSContext *ctx, JSValueConst self, int bit_or_valid)
{
    ScriptValidity *v = JS_GetOpaque(self, validity_class);
    if (!v) return JS_ThrowTypeError(ctx, "Illegal ValidityState receiver");
    AsterNode *n = check_control(ctx, v->element, v->kind);
    if (!n) return JS_EXCEPTION;
    uint32_t mask = bit_or_valid == 0 ? 0xffffffffu : (uint32_t)bit_or_valid;
    unsigned flags = 0;
    AsterStatus st = dom_control_flags(n, mask, &flags);
    if (st != ASTER_OK) return script_status(ctx, st);
    return JS_NewBool(ctx, bit_or_valid == 0 ? (flags == 0) : (flags != 0));
}

static JSValue ctrl_check_validity(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int magic)
{
    (void)argc; (void)argv;
    int kind = magic & 0x1f;
    bool report = (magic & 0x20) != 0;
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    bool valid = false;
    AsterStatus st = dom_check_validity(n, report, false, &valid);
    return flush_control_error(ctx, st == ASTER_OK ? JS_NewBool(ctx, valid) : script_status(ctx, st));
}

static JSValue ctrl_set_custom_validity(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Missing error message");
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, argv[0]);
    if (!text) return JS_EXCEPTION;
    AsterStatus st = dom_control_set_error(n, (AsterStringView){text, len});
    JS_FreeCString(ctx, text);
    return flush_control_error(ctx, script_status(ctx, st));
}

static JSValue ctrl_validation_msg_get(JSContext *ctx, JSValueConst self, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    AsterStringView text;
    AsterStatus st = dom_validation_message(n, &text);
    return st == ASTER_OK ? JS_NewStringLen(ctx, text.data, text.length) : script_status(ctx, st);
}

static JSValue ctrl_will_validate_get(JSContext *ctx, JSValueConst self, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    return JS_NewBool(ctx, dom_control_will_validate(n));
}

static JSValue ctrl_validity_get(JSContext *ctx, JSValueConst self, int kind)
{
    if (!check_control(ctx, self, kind)) return JS_EXCEPTION;
    ScriptNode *b = ensure_node_state(ctx, self);
    if (!b) return JS_EXCEPTION;
    JSValue cached = JS_GetPropertyStr(ctx, b->state, "_validity");
    if (!JS_IsUndefined(cached)) return cached;

    JSValue obj = JS_NewObjectClass(ctx, validity_class);
    if (JS_IsException(obj)) return obj;
    ScriptValidity *v = js_malloc(ctx, sizeof(*v));
    if (!v) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *v = (ScriptValidity){.element = JS_DupValue(ctx, self), .kind = kind};
    JS_SetOpaque(obj, v);
    if (JS_SetPropertyStr(ctx, b->state, "_validity", JS_DupValue(ctx, obj)) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue ctrl_show_picker(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    (void)argc; (void)argv;
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    AsterStatus status = dom_show_picker(n, script_context(ctx)->document);
    if (status == ASTER_INVALID) return script_dom_error(ctx, "InvalidStateError", "The control is not mutable");
    if (status == ASTER_DENIED) return script_dom_error(ctx, "NotAllowedError", "User activation required");
    if (status == ASTER_UNSUPPORTED) return script_dom_error(ctx, "NotSupportedError", "Select is not rendered");
    return flush_control_error(ctx, script_status(ctx, status));
}

/* Reflected string & boolean attributes parameterized by (kind << 8) | attr_id */
static const char *const k_refl_attrs[] = {
    "type", "min", "max", "step", "pattern", "checked",
    "disabled", "readonly", "required", "multiple",
    "name", "placeholder", "for", "value", "popovertargetaction"
};
enum {
    RA_TYPE = 0, RA_MIN, RA_MAX, RA_STEP, RA_PATTERN, RA_CHECKED,
    RA_DISABLED, RA_READONLY, RA_REQUIRED, RA_MULTIPLE,
    RA_NAME, RA_PLACEHOLDER, RA_FOR, RA_VALUE, RA_POPOVER_ACTION
};

static JSValue ctrl_refl_str_get(JSContext *ctx, JSValueConst self, int magic)
{
    AsterNode *n = check_control(ctx, self, magic >> 8);
    if (!n) return JS_EXCEPTION;
    AsterStringView v = get_attr_none(n, k_refl_attrs[magic & 0xff]);
    return JS_NewStringLen(ctx, v.data, v.length);
}

static JSValue ctrl_refl_str_set(JSContext *ctx, JSValueConst self, JSValueConst val, int magic)
{
    AsterNode *n = check_control(ctx, self, magic >> 8);
    if (!n) return JS_EXCEPTION;
    size_t len = 0;
    const char *s = JS_ToCStringLen(ctx, &len, val);
    if (!s) return JS_EXCEPTION;
    JSValue res = set_attr_none(ctx, n, k_refl_attrs[magic & 0xff], s, len);
    JS_FreeCString(ctx, s);
    return flush_control_error(ctx, res);
}

static JSValue ctrl_refl_bool_get(JSContext *ctx, JSValueConst self, int magic)
{
    AsterNode *n = check_control(ctx, self, magic >> 8);
    if (!n) return JS_EXCEPTION;
    return JS_NewBool(ctx, has_attr_none(n, k_refl_attrs[magic & 0xff]));
}

static JSValue ctrl_refl_bool_set(JSContext *ctx, JSValueConst self, JSValueConst val, int magic)
{
    AsterNode *n = check_control(ctx, self, magic >> 8);
    if (!n) return JS_EXCEPTION;
    const char *attr = k_refl_attrs[magic & 0xff];
    JSValue res = JS_ToBool(ctx, val) ? set_attr_none(ctx, n, attr, "", 0) : remove_attr_none(ctx, n, attr);
    return flush_control_error(ctx, res);
}

static JSValue ctrl_form_get(JSContext *ctx, JSValueConst self, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    AsterNode *c = kind == 5 ? dom_label_control(n) : n;
    return script_wrap(script_context(ctx), c ? c->form_owner : NULL);
}

/* HTMLInputElement & HTMLTextAreaElement */
static JSValue edit_type_get(JSContext *ctx, JSValueConst self, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    return n ? JS_NewString(ctx, dom_input_type_name(dom_input_type(n))) : JS_EXCEPTION;
}

static JSValue edit_value_get(JSContext *ctx, JSValueConst self, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    AsterStringView v;
    AsterStatus st = dom_edit_get(n, &v);
    return st == ASTER_OK ? JS_NewStringLen(ctx, v.data, v.length) : script_status(ctx, st);
}

static JSValue edit_value_set(JSContext *ctx, JSValueConst self, JSValueConst val, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    const char *text = "";
    size_t len = 0;
    const char *cstr = NULL;
    if (!JS_IsNull(val)) {
        cstr = JS_ToCStringLen(ctx, &len, val);
        if (!cstr) return JS_EXCEPTION;
        text = cstr;
    }
    AsterStatus st = dom_edit_set(n, text, len);
    if (cstr) JS_FreeCString(ctx, cstr);
    if (st == ASTER_INVALID)
        return script_dom_error(ctx, "InvalidStateError", "A file input value can only be cleared");
    return flush_control_error(ctx, script_status(ctx, st));
}

static JSValue edit_default_value_get(JSContext *ctx, JSValueConst self, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    AsterScript *s = script_context(ctx);
    HtmlBuffer b = {0};
    AsterStatus st = dom_edit_default(n, &b);
    JSValue res = st == ASTER_OK ? JS_NewStringLen(ctx, html_string(&b), b.length) : script_status(ctx, st);
    html_buffer_free(s->owner, &b);
    return res;
}

static JSValue edit_default_value_set(JSContext *ctx, JSValueConst self, JSValueConst val, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, val);
    if (!text) return JS_EXCEPTION;
    AsterScript *s = script_context(ctx);
    AsterStatus st;
    if (!kind) {
        st = dom_attribute(n, ASTER_NS_NONE, NULL, "value", text, len);
        if (st == ASTER_OK) st = script_sync(s);
        if (s->custom_head) script_custom_flush(s);
    } else {
        AsterNode *child = len ? dom_new(n->document, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, text, len) : NULL;
        st = (len && !child) ? ASTER_NOMEM : ASTER_OK;
        if (st == ASTER_OK) {
            while (n->first) dom_unlink(n->first);
            if (child) dom_insert(n, child, NULL);
            st = script_sync(s);
        }
    }
    JS_FreeCString(ctx, text);
    return flush_control_error(ctx, script_status(ctx, st));
}

static JSValue textarea_text_length_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = check_control(ctx, self, 1);
    if (!n) return JS_EXCEPTION;
    AsterStringView v;
    AsterStatus st = dom_edit_get(n, &v);
    return st == ASTER_OK ? JS_NewUint32(ctx, dom_string_units(v.data, v.length)) : script_status(ctx, st);
}

static JSValue input_checked_get(JSContext *ctx, JSValueConst self, int indet)
{
    AsterNode *n = check_control(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    return JS_NewBool(ctx, indet ? n->indeterminate : n->checked);
}

static JSValue input_checked_set(JSContext *ctx, JSValueConst self, JSValueConst val, int indet)
{
    AsterNode *n = check_control(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    bool b = JS_ToBool(ctx, val) != 0;
    if (indet) { n->indeterminate = b; dom_changed(n->document); }
    else dom_checked_set(n, b, true);
    return flush_control_error(ctx, JS_UNDEFINED);
}

static JSValue input_value_as_date_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = check_control(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    DomInputType type = dom_input_type(n);
    double value;
    AsterStatus st = dom_temporal_get(n, type, true, &value);
    if (st == ASTER_UNSUPPORTED || (st == ASTER_OK && isnan(value))) return JS_NULL;
    return st == ASTER_OK ? JS_NewDate(ctx, value) : script_status(ctx, st);
}

static JSValue input_value_as_date_set(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv,
                                       int magic, JSValue *data)
{
    (void)magic;
    AsterNode *n = check_control(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    JSValueConst val = argc ? argv[0] : JS_UNDEFINED;
    bool clear = JS_IsNull(val) || JS_IsUndefined(val);
    if (!clear && !JS_IsObject(val) && !JS_IsFunction(ctx, val))
        return JS_ThrowTypeError(ctx, "Date object required");
    DomInputType type = dom_input_type(n);
    if (type < DOM_INPUT_DATE || type > DOM_INPUT_TIME)
        return script_dom_error(ctx, "InvalidStateError", "Date does not apply");
    double ms = NAN;
    if (!clear) {
        JSValue stamp = JS_Call(ctx, data[0], val, 0, NULL);
        if (JS_IsException(stamp)) return stamp;
        int rc = JS_ToFloat64(ctx, &ms, stamp);
        JS_FreeValue(ctx, stamp);
        if (rc < 0) return JS_EXCEPTION;
    }
    return flush_control_error(ctx, script_status(ctx, dom_temporal_set(n, type, true, ms)));
}

static JSValue input_value_as_num_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = check_control(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    double value;
    AsterStatus st = dom_number_get(n, &value);
    return (st == ASTER_OK || st == ASTER_UNSUPPORTED) ? JS_NewFloat64(ctx, value) : script_status(ctx, st);
}

static JSValue input_value_as_num_set(JSContext *ctx, JSValueConst self, JSValueConst val)
{
    AsterNode *n = check_control(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    double value;
    if (JS_ToFloat64(ctx, &value, val) < 0) return JS_EXCEPTION;
    if (isinf(value)) return JS_ThrowTypeError(ctx, "Infinite valueAsNumber");
    AsterStatus st = dom_number_set(n, value);
    return flush_control_error(ctx, st == ASTER_UNSUPPORTED ?
        script_dom_error(ctx, "InvalidStateError", "Numeric operation does not apply") : script_status(ctx, st));
}

static JSValue input_step(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int down)
{
    AsterNode *n = check_control(ctx, self, 0);
    if (!n) return JS_EXCEPTION;
    int32_t count = 1;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && JS_ToInt32(ctx, &count, argv[0]) < 0)
        return JS_EXCEPTION;
    AsterStatus st = dom_number_step(n, count, down != 0);
    return flush_control_error(ctx, st == ASTER_UNSUPPORTED ?
        script_dom_error(ctx, "InvalidStateError", "Numeric operation does not apply") : script_status(ctx, st));
}

static int read_selection_state(JSContext *ctx, AsterNode *n, uint32_t *s, uint32_t *e, uint32_t *d)
{
    if (!dom_edit_selectable(n)) return 0;
    AsterStringView v;
    AsterStatus st = dom_edit_get(n, &v);
    if (st != ASTER_OK) { (void)script_status(ctx, st); return -1; }
    *s = n->edit->start;
    *e = n->edit->end;
    *d = n->edit->direction;
    return 1;
}

static uint32_t parse_sel_dir(const char *s, size_t len)
{
    if (len == 7 && !memcmp(s, "forward", 7)) return 1u;
    if (len == 8 && !memcmp(s, "backward", 8)) return 2u;
    return 0u;
}

/* magic: (kind << 4) | (0=start, 1=end, 2=direction) */
static JSValue edit_selection_get(JSContext *ctx, JSValueConst self, int magic)
{
    AsterNode *n = check_control(ctx, self, magic >> 4);
    if (!n) return JS_EXCEPTION;
    uint32_t s = 0, e = 0, d = 0;
    int ok = read_selection_state(ctx, n, &s, &e, &d);
    if (ok < 0) return JS_EXCEPTION;
    if (!ok) return JS_NULL;
    int field = magic & 0xf;
    if (field == 0) return JS_NewUint32(ctx, s);
    if (field == 1) return JS_NewUint32(ctx, e);
    static const char *const dirs[3] = {"none", "forward", "backward"};
    return JS_NewString(ctx, dirs[d < 3 ? d : 0]);
}

static JSValue edit_selection_set(JSContext *ctx, JSValueConst self, JSValueConst val, int magic)
{
    AsterNode *n = check_control(ctx, self, magic >> 4);
    if (!n) return JS_EXCEPTION;
    int field = magic & 0xf;
    uint32_t v_u32 = 0, dir_new = 0;
    if (field < 2) {
        if (JS_ToUint32(ctx, &v_u32, val) < 0) return JS_EXCEPTION;
    } else {
        size_t len = 0;
        const char *str = JS_ToCStringLen(ctx, &len, val);
        if (!str) return JS_EXCEPTION;
        dir_new = parse_sel_dir(str, len);
        JS_FreeCString(ctx, str);
    }
    uint32_t s = 0, e = 0, d = 0;
    int ok = read_selection_state(ctx, n, &s, &e, &d);
    if (ok < 0) return JS_EXCEPTION;
    if (!ok) return script_dom_error(ctx, "InvalidStateError", "This control has no text selection API");
    if (field == 0) { s = v_u32; if (e < v_u32) e = v_u32; }
    else if (field == 1) { e = v_u32; }
    else { d = dir_new; }
    bool changed = false;
    return flush_control_error(ctx, script_status(ctx, dom_edit_selection(n, s, e, d, &changed)));
}

static JSValue edit_set_selection_range(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Two range arguments required");
    uint32_t start = 0, end = 0, dir = 0;
    if (JS_ToUint32(ctx, &start, argv[0]) < 0 || JS_ToUint32(ctx, &end, argv[1]) < 0)
        return JS_EXCEPTION;
    if (argc > 2 && !JS_IsUndefined(argv[2])) {
        size_t len = 0;
        const char *s = JS_ToCStringLen(ctx, &len, argv[2]);
        if (!s) return JS_EXCEPTION;
        dir = parse_sel_dir(s, len);
        JS_FreeCString(ctx, s);
    }
    uint32_t cs = 0, ce = 0, cd = 0;
    int ok = read_selection_state(ctx, n, &cs, &ce, &cd);
    if (ok < 0) return JS_EXCEPTION;
    if (!ok) return script_dom_error(ctx, "InvalidStateError", "This control has no text selection API");
    bool changed = false;
    return flush_control_error(ctx, script_status(ctx, dom_edit_selection(n, start, end, dir, &changed)));
}

static JSValue edit_select(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    (void)argc; (void)argv;
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    if (!dom_edit_text_field(n)) return JS_UNDEFINED;
    return flush_control_error(ctx, script_status(ctx, dom_edit_selection(n, 0, UINT32_MAX, 0, NULL)));
}

static JSValue edit_set_range_text(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    if (argc == 0 || argc == 2) return JS_ThrowTypeError(ctx, "One or three arguments required");
    size_t rlen = 0;
    const char *repl = JS_ToCStringLen(ctx, &rlen, argv[0]);
    if (!repl) return JS_EXCEPTION;

    uint32_t start = 0, end = 0, cd = 0;
    if (argc == 1) {
        int ok = read_selection_state(ctx, n, &start, &end, &cd);
        if (ok < 0) { JS_FreeCString(ctx, repl); return JS_EXCEPTION; }
    } else {
        if (JS_ToUint32(ctx, &start, argv[1]) < 0 || JS_ToUint32(ctx, &end, argv[2]) < 0) {
            JS_FreeCString(ctx, repl);
            return JS_EXCEPTION;
        }
    }

    uint32_t mode = 3; /* preserve */
    if (argc > 3 && !JS_IsUndefined(argv[3])) {
        size_t mlen = 0;
        const char *ms = JS_ToCStringLen(ctx, &mlen, argv[3]);
        if (!ms) { JS_FreeCString(ctx, repl); return JS_EXCEPTION; }
        int idx = (mlen == 6 && !memcmp(ms, "select", 6)) ? 0 :
                  (mlen == 5 && !memcmp(ms, "start", 5)) ? 1 :
                  (mlen == 3 && !memcmp(ms, "end", 3)) ? 2 :
                  (mlen == 8 && !memcmp(ms, "preserve", 8)) ? 3 : -1;
        JS_FreeCString(ctx, ms);
        if (idx < 0) {
            JS_FreeCString(ctx, repl);
            return JS_ThrowTypeError(ctx, "Invalid SelectionMode");
        }
        mode = (uint32_t)idx;
    }

    uint32_t cs = 0, ce = 0;
    int sel_ok = read_selection_state(ctx, n, &cs, &ce, &cd);
    if (sel_ok < 0) { JS_FreeCString(ctx, repl); return JS_EXCEPTION; }
    if (!sel_ok) {
        JS_FreeCString(ctx, repl);
        return script_dom_error(ctx, "InvalidStateError", "This control has no text selection API");
    }
    if (start > end) {
        n->edit->dirty = true;
        JS_FreeCString(ctx, repl);
        return script_dom_error(ctx, "IndexSizeError", "The start exceeds the end of the replacement range");
    }
    bool changed = false;
    AsterStatus st = dom_edit_replace(n, repl, rlen, start, end, mode, &changed);
    JS_FreeCString(ctx, repl);
    if (st == ASTER_INVALID)
        return script_dom_error(ctx, "IndexSizeError", "The start exceeds the end of the replacement range");
    return flush_control_error(ctx, script_status(ctx, st));
}

/* Popover target properties on HTMLButtonElement (4) & HTMLInputElement (0) */
static JSValue popover_action_get(JSContext *ctx, JSValueConst self, int magic)
{
    AsterNode *n = check_control(ctx, self, magic >> 8);
    if (!n) return JS_EXCEPTION;
    AsterStringView raw = get_attr_none(n, "popovertargetaction");
    if (raw.length == 4) {
        char low[4];
        for (int i = 0; i < 4; ++i) {
            unsigned char c = (unsigned char)raw.data[i];
            low[i] = (char)(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
        }
        if (!memcmp(low, "show", 4)) return JS_NewString(ctx, "show");
        if (!memcmp(low, "hide", 4)) return JS_NewString(ctx, "hide");
    }
    return JS_NewString(ctx, "toggle");
}

static JSValue popover_elem_get(JSContext *ctx, JSValueConst self, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    return n ? script_wrap(script_context(ctx), dom_popover_target_get(n, true)) : JS_EXCEPTION;
}

static JSValue popover_elem_set(JSContext *ctx, JSValueConst self, JSValueConst val, int kind)
{
    AsterNode *n = check_control(ctx, self, kind);
    if (!n) return JS_EXCEPTION;
    if (JS_IsNull(val)) {
        AsterStatus st = dom_popover_target_set(n, NULL);
        if (st != ASTER_OK) return script_status(ctx, st);
        return flush_control_error(ctx, remove_attr_none(ctx, n, "popovertarget"));
    }
    AsterNode *target = script_node(ctx, val);
    if (!target) return JS_EXCEPTION;
    if (target->type != ASTER_NODE_ELEMENT)
        return JS_ThrowTypeError(ctx, "Expected an Element or null");
    AsterStatus st = dom_popover_target_set(n, target);
    if (st != ASTER_OK) return script_status(ctx, st);
    AsterStringView id = get_attr_none(target, "id");
    if (id.length)
        return flush_control_error(ctx, set_attr_none(ctx, n, "popovertarget", id.data, id.length));
    return flush_control_error(ctx, JS_UNDEFINED);
}

/* HTMLButtonElement, HTMLLabelElement, HTMLFormElement, HTMLElement.click & Activation */
static JSValue button_type_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = check_control(ctx, self, 4);
    return n ? JS_NewString(ctx, dom_button_type(n)) : JS_EXCEPTION;
}

static JSValue label_control_get(JSContext *ctx, JSValueConst self)
{
    AsterNode *n = check_control(ctx, self, 5);
    return n ? script_wrap(script_context(ctx), dom_label_control(n)) : JS_EXCEPTION;
}

static JSValue new_plain_event(AsterScript *s, const char *type, bool bubbles, bool cancelable, bool composed)
{
    DomUIEvent ev = {.kind = DOM_UI_EVENT, .bubbles = bubbles, .cancelable = cancelable, .composed = composed};
    return script_new_ui_event(s, type, &ev);
}

static JSValue click_element_internal(JSContext *ctx, AsterNode *n, JSValueConst js_el, bool trusted, bool checkpoints)
{
    AsterScript *s = script_context(ctx);
    ScriptNode *b = script_binding(s, js_el);
    if (!b || dom_control_disabled(n) || (b->control_guard & CTRL_GUARD_CLICK))
        return JS_UNDEFINED;
    b->control_guard |= CTRL_GUARD_CLICK;

    JSValue opts = JS_NewObject(ctx);
    JSValue event = JS_EXCEPTION;
    if (!JS_IsException(opts)) {
        JS_DefinePropertyValueStr(ctx, opts, "bubbles", JS_TRUE, JS_PROP_C_W_E);
        JS_DefinePropertyValueStr(ctx, opts, "cancelable", JS_TRUE, JS_PROP_C_W_E);
        JS_DefinePropertyValueStr(ctx, opts, "composed", JS_TRUE, JS_PROP_C_W_E);
        JSValue type_str = JS_NewString(ctx, "click");
        JSValueConst cargs[2] = {type_str, opts};
        event = JS_IsException(type_str) ? JS_EXCEPTION :
            script_ui_from_init(ctx, JS_UNDEFINED, DOM_UI_POINTER, 2, cargs);
        JS_FreeValue(ctx, type_str);
        JS_FreeValue(ctx, opts);
    }

    JSValue res;
    if (JS_IsException(event)) {
        res = JS_EXCEPTION;
    } else if (trusted) {
        res = script_dispatch(s, js_el, event, true, checkpoints);
    } else {
        JSValue disp = JS_GetPropertyStr(ctx, js_el, "dispatchEvent");
        res = JS_IsException(disp) ? JS_EXCEPTION : JS_Call(ctx, disp, js_el, 1, &event);
        JS_FreeValue(ctx, disp);
    }
    JS_FreeValue(ctx, event);
    b->control_guard &= (uint8_t)~CTRL_GUARD_CLICK;
    return flush_control_error(ctx, res);
}

static JSValue html_click(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterNode *n = check_control(ctx, self, 2);
    if (!n) return JS_EXCEPTION;
    JSValue res = click_element_internal(ctx, n, self, false, false);
    if (JS_IsException(res)) return JS_EXCEPTION;
    JS_FreeValue(ctx, res);
    return JS_UNDEFINED;
}

static JSValue reset_form_internal(JSContext *ctx, AsterNode *form, JSValueConst js_form, bool checkpoints)
{
    AsterScript *s = script_context(ctx);
    ScriptNode *b = script_binding(s, js_form);
    if (!b || (b->control_guard & CTRL_GUARD_RESET)) return JS_UNDEFINED;
    b->control_guard |= CTRL_GUARD_RESET;

    JSValue event = new_plain_event(s, "reset", true, true, false);
    JSValue res = JS_IsException(event) ? JS_EXCEPTION :
        script_dispatch(s, js_form, event, true, checkpoints);
    JS_FreeValue(ctx, event);
    if (!JS_IsException(res)) {
        bool proceed = JS_ToBool(ctx, res) != 0;
        JS_FreeValue(ctx, res);
        res = proceed ? script_status(ctx, dom_form_reset(form)) : JS_UNDEFINED;
    }
    b->control_guard &= (uint8_t)~CTRL_GUARD_RESET;
    return flush_control_error(ctx, res);
}

static JSValue form_reset(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    AsterNode *n = check_control(ctx, self, 3);
    if (!n) return JS_EXCEPTION;
    return reset_form_internal(ctx, n, self, false);
}

static JSValue form_elements_get(JSContext *ctx, JSValueConst self)
{
    if (!check_control(ctx, self, 3)) return JS_EXCEPTION;
    AsterScript *s = script_context(ctx);
    JSValue fn = JS_GetPropertyStr(ctx, s->helpers, "formElements");
    JSValue res = JS_IsException(fn) ? JS_EXCEPTION : JS_Call(ctx, fn, JS_UNDEFINED, 1, &self);
    JS_FreeValue(ctx, fn);
    return res;
}

static JSValue form_length_get(JSContext *ctx, JSValueConst self)
{
    AsterScript *s = script_context(ctx);
    JSValue fn = JS_GetPropertyStr(ctx, s->helpers, "formLength");
    JSValue res = JS_IsException(fn) ? JS_EXCEPTION : JS_Call(ctx, fn, JS_UNDEFINED, 1, &self);
    JS_FreeValue(ctx, fn);
    return res;
}

static JSValue submit_form_internal(JSContext *ctx, AsterNode *form, JSValueConst submitter_val,
                                    bool scripted_submit, bool checkpoints, JSValueConst point_event)
{
    AsterNode *submitter = NULL;
    if (!JS_IsUndefined(submitter_val) && !JS_IsNull(submitter_val)) {
        submitter = script_node(ctx, submitter_val);
        if (!submitter) return JS_EXCEPTION;
        if (!dom_submit_button(submitter))
            return JS_ThrowTypeError(ctx, "Expected a submit button");
        if (submitter->form_owner != form)
            return script_dom_error(ctx, "NotFoundError", "Submitter is owned by another form");
        if (!JS_IsUndefined(point_event) && dom_is(submitter, "input") &&
            dom_input_type(submitter) == DOM_INPUT_IMAGE && form->document->view_image_position) {
            double x, y;
            if (!script_mouse_point(ctx, point_event, &x, &y)) return JS_EXCEPTION;
            AsterStatus st = form->document->view_image_position(form->document->view, submitter, x, y, &x, &y);
            if (st != ASTER_OK) return script_status(ctx, st);
            if (!submitter->edit) {
                submitter->edit = aster_allocate(form->document->owner, sizeof(*submitter->edit));
                if (!submitter->edit) return JS_ThrowOutOfMemory(ctx);
                *submitter->edit = (struct DomEdit){0};
            }
            submitter->edit->image_position[0] = (uint32_t)fmin(UINT32_MAX, fmax(0, x));
            submitter->edit->image_position[1] = (uint32_t)fmin(UINT32_MAX, fmax(0, y));
        }
    }
    return flush_control_error(ctx, script_status(ctx, dom_form_submit(form, submitter, scripted_submit, checkpoints)));
}

static JSValue form_submit(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_request)
{
    AsterNode *form = check_control(ctx, self, 3);
    if (!form) return JS_EXCEPTION;
    JSValueConst sub = (is_request && argc > 0) ? argv[0] : JS_UNDEFINED;
    return submit_form_internal(ctx, form, sub, !is_request, false, JS_UNDEFINED);
}

/* Activation Hooks */
static void act_rec_finalize(JSRuntime *rt, JSValue val)
{
    ScriptActivationRecord *r = JS_GetOpaque(val, activation_record_class);
    if (!r) return;
    JS_FreeValueRT(rt, r->n);
    JS_FreeValueRT(rt, r->previous);
    JS_FreeValueRT(rt, r->point_event);
    js_free_rt(rt, r);
}

static void act_rec_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    ScriptActivationRecord *r = JS_GetOpaque(val, activation_record_class);
    if (!r) return;
    JS_MarkValue(rt, r->n, mark);
    JS_MarkValue(rt, r->previous, mark);
    JS_MarkValue(rt, r->point_event, mark);
}

static JSValue activation_begin(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 4 || !script_is_mouse_event(ctx, argv[1])) return JS_UNDEFINED;
    AsterScript *s = script_context(ctx);
    bool bubbles = JS_ToBool(ctx, argv[2]) != 0;
    bool checkpoints = JS_ToBool(ctx, argv[3]) != 0;
    uint32_t limit = 1;
    if (bubbles) {
        JSValue len_v = JS_GetPropertyStr(ctx, argv[0], "length");
        if (JS_IsException(len_v)) return JS_EXCEPTION;
        int rc = JS_ToUint32(ctx, &limit, len_v);
        JS_FreeValue(ctx, len_v);
        if (rc < 0) return JS_EXCEPTION;
    }

    for (uint32_t i = 0; i < limit; ++i) {
        JSValue item = JS_GetPropertyUint32(ctx, argv[0], i);
        if (JS_IsException(item)) return JS_EXCEPTION;
        ScriptNode *b = script_binding(s, item);
        if (!b || b->node->type != ASTER_NODE_ELEMENT || b->node->ns != ASTER_NS_HTML) {
            JS_FreeValue(ctx, item);
            continue;
        }
        AsterNode *n = b->node;
        unsigned kind = dom_activation_kind(n);
        if (!kind) {
            JS_FreeValue(ctx, item);
            continue;
        }
        JSValue tr_v = JS_GetPropertyStr(ctx, argv[1], "isTrusted");
        if (JS_IsException(tr_v)) { JS_FreeValue(ctx, item); return JS_EXCEPTION; }
        bool trusted = JS_ToBool(ctx, tr_v) != 0;
        JS_FreeValue(ctx, tr_v);

        JSValue obj = JS_NewObjectClass(ctx, activation_record_class);
        if (JS_IsException(obj)) { JS_FreeValue(ctx, item); return JS_EXCEPTION; }
        ScriptActivationRecord *rec = js_malloc(ctx, sizeof(*rec));
        if (!rec) { JS_FreeValue(ctx, obj); JS_FreeValue(ctx, item); return JS_EXCEPTION; }

        JSValue prev = kind == 2 ? script_wrap(s, dom_radio_checked(n)) : JS_NULL;
        if (JS_IsException(prev)) {
            js_free(ctx, rec);
            JS_FreeValue(ctx, obj);
            JS_FreeValue(ctx, item);
            return JS_EXCEPTION;
        }
        *rec = (ScriptActivationRecord){
            .n = item,
            .previous = prev,
            .point_event = (kind == 6 && !(b->control_guard & CTRL_GUARD_CLICK)) ? JS_DupValue(ctx, argv[1]) : JS_UNDEFINED,
            .checkpoints = checkpoints,
            .trusted = trusted,
            .checked = kind < 3 ? n->checked : false,
            .indeterminate = kind < 3 ? n->indeterminate : false
        };
        JS_SetOpaque(obj, rec);

        if (kind == 1) {
            dom_checked_set(n, !rec->checked, true);
            n->indeterminate = false;
            dom_changed(n->document);
        } else if (kind == 2) {
            dom_checked_set(n, true, true);
        }
        return flush_control_error(ctx, obj);
    }
    return JS_UNDEFINED;
}

static JSValue activation_finish(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 2) return JS_UNDEFINED;
    ScriptActivationRecord *rec = JS_GetOpaque(argv[0], activation_record_class);
    if (!rec) return JS_UNDEFINED;
    AsterScript *s = script_context(ctx);
    ScriptNode *b = script_binding(s, rec->n);
    if (!b) return JS_UNDEFINED;
    AsterNode *n = b->node;
    unsigned kind = dom_activation_kind(n);
    bool cancelled = JS_ToBool(ctx, argv[1]) != 0;

    if (cancelled) {
        if (kind == 1) {
            dom_checked_set(n, rec->checked, true);
            n->indeterminate = rec->indeterminate;
            dom_changed(n->document);
        } else if (kind == 2) {
            ScriptNode *pb = !JS_IsNull(rec->previous) ? script_binding(s, rec->previous) : NULL;
            if (pb && dom_radio_group(n, pb->node)) dom_checked_set(pb->node, true, true);
            else dom_checked_set(n, false, true);
        }
        return flush_control_error(ctx, JS_UNDEFINED);
    }

    if (kind == 1 || kind == 2) {
        if ((kind == 2 && rec->checked) || dom_tree_root(n, true) != n->document->root)
            return JS_UNDEFINED;
        JSValue ev_in = new_plain_event(s, "input", true, false, true);
        JSValue r1 = JS_IsException(ev_in) ? JS_EXCEPTION : script_dispatch(s, rec->n, ev_in, true, rec->checkpoints);
        JS_FreeValue(ctx, ev_in);
        if (JS_IsException(r1)) return JS_EXCEPTION;
        JS_FreeValue(ctx, r1);

        JSValue ev_ch = new_plain_event(s, "change", true, false, false);
        JSValue r2 = JS_IsException(ev_ch) ? JS_EXCEPTION : script_dispatch(s, rec->n, ev_ch, true, rec->checkpoints);
        JS_FreeValue(ctx, ev_ch);
        if (JS_IsException(r2)) return JS_EXCEPTION;
        JS_FreeValue(ctx, r2);
        return flush_control_error(ctx, JS_UNDEFINED);
    }
    if (kind == 3 && !dom_control_disabled(n)) {
        if (n->form_owner) {
            JSValue fw = script_wrap(s, n->form_owner);
            if (JS_IsException(fw)) return JS_EXCEPTION;
            JSValue res = reset_form_internal(ctx, n->form_owner, fw, rec->checkpoints);
            JS_FreeValue(ctx, fw);
            return res;
        }
        return JS_UNDEFINED;
    }
    if (kind == 6 && !dom_control_disabled(n)) {
        if (n->form_owner)
            return submit_form_internal(ctx, n->form_owner, rec->n, false, rec->checkpoints, rec->point_event);
        return JS_UNDEFINED;
    }
    if (kind == 8) return flush_control_error(ctx, script_status(ctx, dom_details_activate(n)));
    if (kind == 9) return flush_control_error(ctx, script_status(ctx, dom_picker_if_applicable(n, s->document)));
    if (kind == 7) return flush_control_error(ctx, script_status(ctx, dom_follow_link(n, rec->checkpoints)));
    if (kind == 4) {
        AsterNode *ctrl = dom_label_control(n);
        if (ctrl) {
            if (rec->trusted && ctrl->document->view_focus) {
                AsterStatus st = ctrl->document->view_focus(ctrl->document->view, ctrl, false, -1);
                if (st != ASTER_OK) return script_status(ctx, st);
            }
            JSValue cw = script_wrap(s, ctrl);
            if (JS_IsException(cw)) return JS_EXCEPTION;
            JSValue res = click_element_internal(ctx, ctrl, cw, rec->trusted, rec->checkpoints);
            JS_FreeValue(ctx, cw);
            if (JS_IsException(res)) return JS_EXCEPTION;
            JS_FreeValue(ctx, res);
        }
    }
    return flush_control_error(ctx, JS_UNDEFINED);
}

static int install_validation_members(JSContext *ctx, JSValueConst proto, int kind)
{
    JSCFunctionListEntry check_entries[2] = {
        SCRIPT_IDL_METHOD_MAGIC("checkValidity", 0, ctrl_check_validity, (int16_t)kind),
        SCRIPT_IDL_METHOD_MAGIC("reportValidity", 0, ctrl_check_validity, (int16_t)(kind | 0x20))
    };
    if (JS_SetPropertyFunctionList(ctx, proto, check_entries, 2) < 0) return -1;
    if (kind == 3) return 0;
    JSCFunctionListEntry ctrl_entries[4] = {
        SCRIPT_IDL_METHOD_MAGIC("setCustomValidity", 1, ctrl_set_custom_validity, (int16_t)kind),
        SCRIPT_IDL_GETTER_MAGIC("validationMessage", ctrl_validation_msg_get, (int16_t)kind),
        SCRIPT_IDL_GETTER_MAGIC("validity", ctrl_validity_get, (int16_t)kind),
        SCRIPT_IDL_GETTER_MAGIC("willValidate", ctrl_will_validate_get, (int16_t)kind)
    };
    return JS_SetPropertyFunctionList(ctx, proto, ctrl_entries, 4);
}

int script_controls_init(AsterScript *s, JSValueConst node_state)
{
    (void)node_state;
    JSContext *ctx = s->context;
    JS_NewClassID(&validity_class);
    JS_NewClassID(&activation_record_class);
    JSClassDef val_cls = {.class_name = "ValidityState", .finalizer = validity_finalize, .gc_mark = validity_mark};
    JSClassDef act_cls = {.class_name = "AsterActivationRecord", .finalizer = act_rec_finalize, .gc_mark = act_rec_mark};
    if (script_ensure_class(s->runtime, validity_class, &val_cls) < 0 ||
        script_ensure_class(s->runtime, activation_record_class, &act_cls) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue val_proto = JS_NewObject(ctx);
    JSValue val_ctor = JS_NewCFunction2(ctx, illegal_ctor, "ValidityState", 0, JS_CFUNC_constructor, 0);
    JSValue date_ctor = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Date");
    JSValue date_proto = JS_IsException(date_ctor) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, date_ctor, "prototype");
    JSValue get_time_fn = JS_IsException(date_proto) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, date_proto, "getTime");
    JSValue hooks = JS_NewObject(ctx);
    int err = -1;

    if (JS_IsException(global) || JS_IsException(val_proto) || JS_IsException(val_ctor) ||
        JS_IsException(get_time_fn) || JS_IsException(hooks))
        goto done;

    /* HTMLProgressElement */
    static const JSCFunctionListEntry progress_entries[] = {
        SCRIPT_IDL_GETSET_MAGIC("value", progress_get, progress_set, 0),
        SCRIPT_IDL_GETSET_MAGIC("max", progress_get, progress_set, 1),
        SCRIPT_IDL_GETTER_MAGIC("position", progress_get, 2),
        SCRIPT_IDL_GETTER("labels", progress_labels_get),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLProgressElement", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_PROGRESS], progress_entries, 5) < 0)
        goto done;

    /* ValidityState */
    static const JSCFunctionListEntry validity_entries[] = {
        SCRIPT_IDL_GETTER_MAGIC("valueMissing", validity_flag_get, 1),
        SCRIPT_IDL_GETTER_MAGIC("customError", validity_flag_get, 2),
        SCRIPT_IDL_GETTER_MAGIC("typeMismatch", validity_flag_get, 4),
        SCRIPT_IDL_GETTER_MAGIC("rangeUnderflow", validity_flag_get, 8),
        SCRIPT_IDL_GETTER_MAGIC("rangeOverflow", validity_flag_get, 16),
        SCRIPT_IDL_GETTER_MAGIC("stepMismatch", validity_flag_get, 32),
        SCRIPT_IDL_GETTER_MAGIC("patternMismatch", validity_flag_get, 64),
        SCRIPT_IDL_GETTER_MAGIC("badInput", validity_flag_get, 128),
        SCRIPT_IDL_GETTER_MAGIC("valid", validity_flag_get, 0),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "ValidityState", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, val_proto, validity_entries, 10) < 0 ||
        JS_SetConstructor(ctx, val_ctor, val_proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "ValidityState", JS_DupValue(ctx, val_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;
    JS_SetClassProto(ctx, validity_class, JS_DupValue(ctx, val_proto));

    /* Constraint validation on all 8 prototypes */
    static const struct { int kind; int proto_idx; } k_val_targets[8] = {
        {0, 15}, {1, 16}, {4, 18}, {7, SCRIPT_FIELDSET},
        {8, 20}, {9, SCRIPT_OBJECT}, {10, SCRIPT_OUTPUT}, {3, 17}
    };
    for (int i = 0; i < 8; ++i) {
        if (install_validation_members(ctx, s->prototypes[k_val_targets[i].proto_idx], k_val_targets[i].kind) < 0)
            goto done;
    }

    /* HTMLInputElement (15) & HTMLSelectElement (20) showPicker */
    static const JSCFunctionListEntry input_picker[] = { SCRIPT_IDL_METHOD_MAGIC("showPicker", 0, ctrl_show_picker, 0) };
    static const JSCFunctionListEntry select_picker[] = { SCRIPT_IDL_METHOD_MAGIC("showPicker", 0, ctrl_show_picker, 8) };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[15], input_picker, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[20], select_picker, 1) < 0)
        goto done;

    /* HTMLInputElement (kind = 0, proto 15) */
    static const JSCFunctionListEntry input_entries[] = {
        SCRIPT_IDL_GETSET_MAGIC("type", edit_type_get, ctrl_refl_str_set, (0 << 8) | RA_TYPE),
        SCRIPT_IDL_GETSET_MAGIC("value", edit_value_get, edit_value_set, 0),
        SCRIPT_IDL_GETSET_MAGIC("min", ctrl_refl_str_get, ctrl_refl_str_set, (0 << 8) | RA_MIN),
        SCRIPT_IDL_GETSET_MAGIC("max", ctrl_refl_str_get, ctrl_refl_str_set, (0 << 8) | RA_MAX),
        SCRIPT_IDL_GETSET_MAGIC("step", ctrl_refl_str_get, ctrl_refl_str_set, (0 << 8) | RA_STEP),
        SCRIPT_IDL_GETSET_MAGIC("pattern", ctrl_refl_str_get, ctrl_refl_str_set, (0 << 8) | RA_PATTERN),
        SCRIPT_IDL_GETSET("valueAsNumber", input_value_as_num_get, input_value_as_num_set),
        SCRIPT_IDL_METHOD_MAGIC("stepUp", 0, input_step, 0),
        SCRIPT_IDL_METHOD_MAGIC("stepDown", 0, input_step, 1),
        SCRIPT_IDL_GETSET_MAGIC("checked", input_checked_get, input_checked_set, 0),
        SCRIPT_IDL_GETSET_MAGIC("indeterminate", input_checked_get, input_checked_set, 1),
        SCRIPT_IDL_GETSET_MAGIC("defaultChecked", ctrl_refl_bool_get, ctrl_refl_bool_set, (0 << 8) | RA_CHECKED),
        SCRIPT_IDL_GETTER_MAGIC("form", ctrl_form_get, 0),
        SCRIPT_IDL_GETSET_MAGIC("defaultValue", edit_default_value_get, edit_default_value_set, 0),
        SCRIPT_IDL_GETSET_MAGIC("disabled", ctrl_refl_bool_get, ctrl_refl_bool_set, (0 << 8) | RA_DISABLED),
        SCRIPT_IDL_GETSET_MAGIC("readOnly", ctrl_refl_bool_get, ctrl_refl_bool_set, (0 << 8) | RA_READONLY),
        SCRIPT_IDL_GETSET_MAGIC("required", ctrl_refl_bool_get, ctrl_refl_bool_set, (0 << 8) | RA_REQUIRED),
        SCRIPT_IDL_GETSET_MAGIC("multiple", ctrl_refl_bool_get, ctrl_refl_bool_set, (0 << 8) | RA_MULTIPLE),
        SCRIPT_IDL_GETSET_MAGIC("name", ctrl_refl_str_get, ctrl_refl_str_set, (0 << 8) | RA_NAME),
        SCRIPT_IDL_GETSET_MAGIC("placeholder", ctrl_refl_str_get, ctrl_refl_str_set, (0 << 8) | RA_PLACEHOLDER),
        SCRIPT_IDL_GETSET_MAGIC("selectionStart", edit_selection_get, edit_selection_set, (0 << 4) | 0),
        SCRIPT_IDL_GETSET_MAGIC("selectionEnd", edit_selection_get, edit_selection_set, (0 << 4) | 1),
        SCRIPT_IDL_GETSET_MAGIC("selectionDirection", edit_selection_get, edit_selection_set, (0 << 4) | 2),
        SCRIPT_IDL_METHOD_MAGIC("setSelectionRange", 2, edit_set_selection_range, 0),
        SCRIPT_IDL_METHOD_MAGIC("select", 0, edit_select, 0),
        SCRIPT_IDL_METHOD_MAGIC("setRangeText", 1, edit_set_range_text, 0),
        SCRIPT_IDL_GETSET_MAGIC("popoverTargetAction", popover_action_get, ctrl_refl_str_set, (0 << 8) | RA_POPOVER_ACTION),
        SCRIPT_IDL_GETSET_MAGIC("popoverTargetElement", popover_elem_get, popover_elem_set, 0),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLInputElement", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[15], input_entries, sizeof(input_entries) / sizeof(*input_entries)) < 0)
        goto done;

    /* valueAsDate getter/setter capturing intrinsic Date.prototype.getTime */
    {
        JSAtom vad_atom = JS_NewAtom(ctx, "valueAsDate");
        JSCFunctionType gt = {.getter = input_value_as_date_get};
        JSValue getter = JS_NewCFunction2(ctx, gt.generic, "get valueAsDate", 0, JS_CFUNC_getter, 0);
        JSValue setter = JS_NewCFunctionData(ctx, input_value_as_date_set, 1, 0, 1, &get_time_fn);
        int rc = (vad_atom == JS_ATOM_NULL || JS_IsException(getter) || JS_IsException(setter)) ? -1 :
            JS_DefinePropertyGetSet(ctx, s->prototypes[15], vad_atom, getter, setter,
                                    JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (vad_atom != JS_ATOM_NULL) JS_FreeAtom(ctx, vad_atom);
        if (rc < 0) {
            if (JS_IsException(getter)) JS_FreeValue(ctx, setter);
            else if (JS_IsException(setter)) JS_FreeValue(ctx, getter);
            goto done;
        }
    }

    /* HTMLTextAreaElement (kind = 1, proto 16) */
    static const JSCFunctionListEntry textarea_entries[] = {
        SCRIPT_IDL_GETTER_MAGIC("type", edit_type_get, 1),
        SCRIPT_IDL_GETSET_MAGIC("value", edit_value_get, edit_value_set, 1),
        SCRIPT_IDL_GETTER_MAGIC("form", ctrl_form_get, 1),
        SCRIPT_IDL_GETSET_MAGIC("defaultValue", edit_default_value_get, edit_default_value_set, 1),
        SCRIPT_IDL_GETTER("textLength", textarea_text_length_get),
        SCRIPT_IDL_GETSET_MAGIC("disabled", ctrl_refl_bool_get, ctrl_refl_bool_set, (1 << 8) | RA_DISABLED),
        SCRIPT_IDL_GETSET_MAGIC("readOnly", ctrl_refl_bool_get, ctrl_refl_bool_set, (1 << 8) | RA_READONLY),
        SCRIPT_IDL_GETSET_MAGIC("required", ctrl_refl_bool_get, ctrl_refl_bool_set, (1 << 8) | RA_REQUIRED),
        SCRIPT_IDL_GETSET_MAGIC("name", ctrl_refl_str_get, ctrl_refl_str_set, (1 << 8) | RA_NAME),
        SCRIPT_IDL_GETSET_MAGIC("placeholder", ctrl_refl_str_get, ctrl_refl_str_set, (1 << 8) | RA_PLACEHOLDER),
        SCRIPT_IDL_GETSET_MAGIC("selectionStart", edit_selection_get, edit_selection_set, (1 << 4) | 0),
        SCRIPT_IDL_GETSET_MAGIC("selectionEnd", edit_selection_get, edit_selection_set, (1 << 4) | 1),
        SCRIPT_IDL_GETSET_MAGIC("selectionDirection", edit_selection_get, edit_selection_set, (1 << 4) | 2),
        SCRIPT_IDL_METHOD_MAGIC("setSelectionRange", 2, edit_set_selection_range, 1),
        SCRIPT_IDL_METHOD_MAGIC("select", 0, edit_select, 1),
        SCRIPT_IDL_METHOD_MAGIC("setRangeText", 1, edit_set_range_text, 1),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLTextAreaElement", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[16], textarea_entries, sizeof(textarea_entries) / sizeof(*textarea_entries)) < 0)
        goto done;

    /* HTMLElement.click, HTMLFormElement, HTMLButtonElement, HTMLLabelElement, HTMLFieldSetElement */
    static const JSCFunctionListEntry html_click_entry[] = {
        SCRIPT_IDL_METHOD("click", 0, html_click)
    };
    static const JSCFunctionListEntry form_entries[] = {
        SCRIPT_IDL_METHOD("reset", 0, form_reset),
        SCRIPT_IDL_GETTER("elements", form_elements_get),
        SCRIPT_IDL_GETTER("length", form_length_get),
        SCRIPT_IDL_METHOD_MAGIC("submit", 0, form_submit, 0),
        SCRIPT_IDL_METHOD_MAGIC("requestSubmit", 0, form_submit, 1),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLFormElement", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry button_entries[] = {
        SCRIPT_IDL_GETTER_MAGIC("form", ctrl_form_get, 4),
        SCRIPT_IDL_GETSET_MAGIC("name", ctrl_refl_str_get, ctrl_refl_str_set, (4 << 8) | RA_NAME),
        SCRIPT_IDL_GETSET_MAGIC("value", ctrl_refl_str_get, ctrl_refl_str_set, (4 << 8) | RA_VALUE),
        SCRIPT_IDL_GETSET_MAGIC("disabled", ctrl_refl_bool_get, ctrl_refl_bool_set, (4 << 8) | RA_DISABLED),
        SCRIPT_IDL_GETSET_MAGIC("popoverTargetAction", popover_action_get, ctrl_refl_str_set, (4 << 8) | RA_POPOVER_ACTION),
        SCRIPT_IDL_GETSET_MAGIC("popoverTargetElement", popover_elem_get, popover_elem_set, 4),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLButtonElement", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry label_entries[] = {
        SCRIPT_IDL_GETTER_MAGIC("form", ctrl_form_get, 5),
        SCRIPT_IDL_GETTER("control", label_control_get),
        SCRIPT_IDL_GETSET_MAGIC("htmlFor", ctrl_refl_str_get, ctrl_refl_str_set, (5 << 8) | RA_FOR),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLLabelElement", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry fieldset_entries[] = {
        SCRIPT_IDL_GETTER_MAGIC("form", ctrl_form_get, 7),
        SCRIPT_IDL_GETSET_MAGIC("name", ctrl_refl_str_get, ctrl_refl_str_set, (7 << 8) | RA_NAME),
        SCRIPT_IDL_GETSET_MAGIC("disabled", ctrl_refl_bool_get, ctrl_refl_bool_set, (7 << 8) | RA_DISABLED),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "HTMLFieldSetElement", JS_PROP_CONFIGURABLE)
    };
    if (JS_SetPropertyFunctionList(ctx, s->prototypes[4], html_click_entry, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[17], form_entries, sizeof(form_entries) / sizeof(*form_entries)) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[18], button_entries, sizeof(button_entries) / sizeof(*button_entries)) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[19], label_entries, sizeof(label_entries) / sizeof(*label_entries)) < 0 ||
        JS_SetPropertyFunctionList(ctx, s->prototypes[SCRIPT_FIELDSET], fieldset_entries, sizeof(fieldset_entries) / sizeof(*fieldset_entries)) < 0)
        goto done;

    /* HTMLButtonElement.prototype.type */
    {
        JSAtom t_atom = JS_NewAtom(ctx, "type");
        JSCFunctionType gt = {.getter = button_type_get};
        JSCFunctionType st = {.setter_magic = ctrl_refl_str_set};
        JSValue getter = JS_NewCFunction2(ctx, gt.generic, "get type", 0, JS_CFUNC_getter, 0);
        JSValue setter = JS_NewCFunction2(ctx, st.generic, "set type", 1, JS_CFUNC_setter_magic, (4 << 8) | RA_TYPE);
        int rc = (t_atom == JS_ATOM_NULL || JS_IsException(getter) || JS_IsException(setter)) ? -1 :
            JS_DefinePropertyGetSet(ctx, s->prototypes[18], t_atom, getter, setter,
                                    JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (t_atom != JS_ATOM_NULL) JS_FreeAtom(ctx, t_atom);
        if (rc < 0) {
            if (JS_IsException(getter)) JS_FreeValue(ctx, setter);
            else if (JS_IsException(setter)) JS_FreeValue(ctx, getter);
            goto done;
        }
    }

    static const JSCFunctionListEntry hook_entries[] = {
        JS_CFUNC_DEF("begin", 4, activation_begin),
        JS_CFUNC_DEF("finish", 2, activation_finish)
    };
    if (JS_SetPropertyFunctionList(ctx, hooks, hook_entries, 2) < 0 ||
        JS_SetProperty(ctx, s->helpers, s->atom_activation, JS_DupValue(ctx, hooks)) < 0)
        goto done;

    err = 0;

done:
    JS_FreeValue(ctx, hooks);
    JS_FreeValue(ctx, get_time_fn);
    JS_FreeValue(ctx, date_proto);
    JS_FreeValue(ctx, date_ctor);
    JS_FreeValue(ctx, val_ctor);
    JS_FreeValue(ctx, val_proto);
    JS_FreeValue(ctx, global);
    return err;
}
