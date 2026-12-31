/* Aster | A S T E R | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include <math.h>
#include <string.h>

typedef struct ScriptWidget {
    DomWidget widget;
    struct ScriptWidget *next, *ready_next;
    AsterScript *script;
    JSValue resolve;
    uint32_t id;
} ScriptWidget;

static void ready(DomWidget *w)
{
    ScriptWidget *r = (ScriptWidget *)w;
    AsterScript *s = r->script;
    if (s->closing) return;
    if (s->widgets_tail) s->widgets_tail->ready_next = r;
    else s->widgets_ready = r;
    s->widgets_tail = r;
}

static void release(AsterScript *s, ScriptWidget *r)
{
    html_buffer_free(s->owner, &r->widget.title);
    html_buffer_free(s->owner, &r->widget.message);
    html_buffer_free(s->owner, &r->widget.value);
    html_buffer_free(s->owner, &r->widget.preedit);
    JS_FreeValue(s->context, r->resolve);
}

static JSValue result(JSContext *ctx, const DomWidget *w)
{
    if (w->kind == UI_ALERT) return JS_UNDEFINED;
    if (w->kind == UI_CONFIRM) return JS_NewBool(ctx, w->accepted);
    if (w->kind == UI_PROMPT) return w->accepted ? JS_NewStringLen(ctx, html_string(&w->value), w->value.length) : JS_NULL;
    return JS_NewString(ctx, w->accepted ? "closed" : "cancelled");
}

static int string_val(AsterScript *s, JSValueConst val, HtmlBuffer *buffer)
{
    size_t length = 0;
    const char *str = JS_ToCStringLen(s->context, &length, val);
    if (!str) return -1;
    bool ok = !length || html_buffer_append(s->owner, buffer, str, length);
    JS_FreeCString(s->context, str);
    if (!ok) JS_ThrowOutOfMemory(s->context);
    return ok ? 0 : -1;
}

static int string_arg(AsterScript *s, int argc, JSValueConst *argv, int index, HtmlBuffer *buffer)
{
    if (argc <= index || JS_IsUndefined(argv[index])) return 0;
    return string_val(s, argv[index], buffer);
}

static AsterStatus invoke(AsterScript *s, UiAction action, DomWidget *w)
{
    if (s->owner->closed && action != UI_REMOVE) return ASTER_CLOSED;
    if (s->document->view_widget) return s->document->view_widget(s->document->view, action, w);
    w->done = true;
    if (w->finished) w->finished(w);
    return ASTER_OK;
}

static JSValue simple(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    ScriptWidget r = {.widget = {.kind = (UiKind)kind, .synchronous = true}, .resolve = JS_UNDEFINED};
    JSValue answer = JS_EXCEPTION;
    if (string_arg(s, argc, argv, 0, &r.widget.message) == 0 &&
        (kind != UI_PROMPT || string_arg(s, argc, argv, 1, &r.widget.value) == 0)) {
        uint64_t start = aster_now_ns(s->owner);
        s->waiting_dialog = true;
        AsterStatus status = invoke(s, UI_OPEN, &r.widget);
        s->waiting_dialog = false;
        uint64_t elapsed = aster_now_ns(s->owner) - start;
        s->deadline = elapsed > UINT64_MAX - s->deadline ? UINT64_MAX : s->deadline + elapsed;
        answer = status == ASTER_OK ? result(ctx, &r.widget) : script_status(ctx, status);
    }
    release(s, &r);
    return answer;
}

static ScriptWidget *lookup(AsterScript *s, uint32_t id)
{
    for (ScriptWidget *r = s->widgets; r; r = r->next)
        if (r->id == id) return r;
    return NULL;
}

static int open_async_widget(AsterScript *s, UiKind kind, HtmlBuffer *title, HtmlBuffer *msg,
                             HtmlBuffer *val, double fraction, bool cancellable, double ms,
                             UiTone tone, bool closable, JSValueConst resolve_fn, uint32_t *out_id)
{
    JSContext *ctx = s->context;
    ScriptWidget *r = aster_allocate(s->owner, sizeof(*r));
    if (!r) { JS_ThrowOutOfMemory(ctx); return -1; }
    *r = (ScriptWidget){
        .script = s,
        .resolve = JS_DupValue(ctx, resolve_fn),
        .widget = {
            .finished = ready,
            .kind = kind,
            .title = *title,
            .message = *msg,
            .value = *val,
            .fraction = fraction,
            .cancellable = cancellable,
            .tone = tone,
            .closable = closable
        }
    };
    *title = (HtmlBuffer){0};
    *msg = (HtmlBuffer){0};
    *val = (HtmlBuffer){0};
    if (ms > 0) {
        uint64_t now = aster_now_ns(s->owner), delta = (uint64_t)(ms * 1000000.0);
        r->widget.expires = UINT64_MAX - now < delta ? UINT64_MAX : now + delta;
    }
    do { r->id = ++s->widget_serial; } while (!r->id || lookup(s, r->id));
    AsterStatus status = invoke(s, UI_OPEN, &r->widget);
    if (status != ASTER_OK) {
        (void)script_status(ctx, status);
        release(s, r);
        aster_free(s->owner, r);
        return -1;
    }
    r->next = s->widgets;
    s->widgets = r;
    if (out_id) *out_id = r->id;
    return 0;
}

static int extract_title(AsterScript *s, JSValueConst opt, HtmlBuffer *out)
{
    if (JS_IsUndefined(opt) || JS_IsNull(opt)) return 0;
    JSContext *ctx = s->context;
    JSValue tv = JS_GetPropertyStr(ctx, opt, "title");
    if (JS_IsException(tv)) return -1;
    if (JS_IsNull(tv) || JS_IsUndefined(tv)) {
        JS_FreeValue(ctx, tv);
        return 0;
    }
    int rc = string_val(s, tv, out);
    JS_FreeValue(ctx, tv);
    return rc;
}

static JSValue ui_dialog(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    JSValue resolving[2];
    JSValue promise = JS_NewPromiseCapability(ctx, resolving);
    if (JS_IsException(promise)) return promise;

    JSValueConst msg_v = (argc > 0 && !JS_IsUndefined(argv[0])) ? argv[0] : JS_UNDEFINED;
    JSValueConst init_v = (kind == UI_PROMPT && argc > 1 && !JS_IsUndefined(argv[1])) ? argv[1] : JS_UNDEFINED;
    int opt_idx = kind == UI_PROMPT ? 2 : 1;
    JSValueConst opt_v = (argc > opt_idx && !JS_IsUndefined(argv[opt_idx])) ? argv[opt_idx] : JS_UNDEFINED;

    HtmlBuffer title = {0}, msg = {0}, val = {0};
    bool ok = extract_title(s, opt_v, &title) == 0 &&
              (JS_IsUndefined(msg_v) || string_val(s, msg_v, &msg) == 0) &&
              (JS_IsUndefined(init_v) || string_val(s, init_v, &val) == 0) &&
              open_async_widget(s, (UiKind)kind, &title, &msg, &val, -1.0, false, 0.0, UI_TONE_NONE, false, resolving[0], NULL) == 0;

    html_buffer_free(s->owner, &title);
    html_buffer_free(s->owner, &msg);
    html_buffer_free(s->owner, &val);
    if (!ok) {
        JSValue err = JS_GetException(ctx);
        JSValue r = JS_Call(ctx, resolving[1], JS_UNDEFINED, 1, &err);
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, err);
    }
    JS_FreeValue(ctx, resolving[0]);
    JS_FreeValue(ctx, resolving[1]);
    return promise;
}

static int parse_toast_tone(JSContext *ctx, JSValueConst val, UiTone *out)
{
    if (JS_IsNull(val) || JS_IsUndefined(val)) { *out = UI_TONE_NONE; return 0; }
    size_t len = 0;
    const char *raw = JS_ToCStringLen(ctx, &len, val);
    if (!raw) return -1;
    char lower[16];
    bool match = false;
    if (len < sizeof(lower)) {
        bool ascii = true;
        for (size_t i = 0; i < len; ++i) {
            unsigned char c = (unsigned char)raw[i];
            if (c >= 0x80) { ascii = false; break; }
            lower[i] = (char)html_lower(c);
        }
        lower[len] = '\0';
        if (ascii) {
            static const char *const names[] = {"none", "info", "success", "warning", "error"};
            for (int i = 0; i < 5; ++i) {
                if (strlen(names[i]) == len && !memcmp(names[i], lower, len)) {
                    *out = (UiTone)i;
                    match = true;
                    break;
                }
            }
        }
    }
    JS_FreeCString(ctx, raw);
    if (!match) {
        JS_ThrowRangeError(ctx, "Invalid toast type");
        return -1;
    }
    return 0;
}

static int compute_amount(JSContext *ctx, JSValueConst val, double max_num, double *out)
{
    if (JS_IsNull(val) || JS_IsUndefined(val)) {
        *out = -1.0;
        return 0;
    }
    double v = NAN;
    if (!JS_IsNumber(val) || JS_ToFloat64(ctx, &v, val) < 0 || !isfinite(v) || !isfinite(max_num) || !(max_num > 0.0)) {
        if (!JS_HasException(ctx))
            JS_ThrowRangeError(ctx, "Finite progress and a positive maximum are required");
        return -1;
    }
    double ratio = v / max_num;
    if (ratio < 0.0) ratio = 0.0;
    else if (ratio > 1.0) ratio = 1.0;
    *out = ratio;
    return 0;
}

static JSValue ui_on_cancel_cb(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)self; (void)magic;
    if (argc > 0 && JS_IsString(argv[0])) {
        size_t len = 0;
        const char *reason = JS_ToCStringLen(ctx, &len, argv[0]);
        bool cancelled = reason && len == 9 && !memcmp(reason, "cancelled", 9);
        JS_FreeCString(ctx, reason);
        if (cancelled) return JS_Call(ctx, data[0], JS_UNDEFINED, 0, NULL);
    }
    return JS_UNDEFINED;
}

static JSValue ui_handle_close(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int cancel_flag, JSValue *data)
{
    (void)self; (void)argc; (void)argv;
    AsterScript *s = script_context(ctx);
    uint32_t id = 0;
    if (JS_ToUint32(ctx, &id, data[0]) < 0) return JS_EXCEPTION;
    ScriptWidget *r = lookup(s, id);
    if (!r || r->widget.done) return JS_FALSE;
    r->widget.accepted = !cancel_flag;
    AsterStatus status = invoke(s, UI_REMOVE, &r->widget);
    return status == ASTER_OK ? JS_TRUE : script_status(ctx, status);
}

static JSValue ui_handle_update(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)self; (void)magic;
    AsterScript *s = script_context(ctx);
    uint32_t id = 0;
    if (JS_ToUint32(ctx, &id, data[0]) < 0) return JS_EXCEPTION;

    JSValue cur_max_v = JS_GetPropertyStr(ctx, data[1], "max");
    JSValue cur_val_v = JS_GetPropertyStr(ctx, data[1], "value");
    double cur_max = 1.0;
    if (JS_IsException(cur_max_v) || JS_IsException(cur_val_v) || JS_ToFloat64(ctx, &cur_max, cur_max_v) < 0) {
        JS_FreeValue(ctx, cur_max_v);
        JS_FreeValue(ctx, cur_val_v);
        return JS_EXCEPTION;
    }
    JS_FreeValue(ctx, cur_max_v);

    JSValueConst opt = argc > 0 ? argv[0] : JS_UNDEFINED;
    double next_max = cur_max;
    JSValue next_val = JS_UNDEFINED;
    JSValue msg_prop = JS_UNDEFINED;

    if (JS_IsNumber(opt)) {
        next_val = JS_DupValue(ctx, opt);
    } else {
        JSValue max_prop = JS_GetPropertyStr(ctx, opt, "max");
        if (JS_IsException(max_prop)) { JS_FreeValue(ctx, cur_val_v); return JS_EXCEPTION; }
        bool has_max = !JS_IsNull(max_prop) && !JS_IsUndefined(max_prop);
        int max_err = has_max ? JS_ToFloat64(ctx, &next_max, max_prop) : 0;
        JS_FreeValue(ctx, max_prop);
        if (max_err < 0) { JS_FreeValue(ctx, cur_val_v); return JS_EXCEPTION; }

        if (!JS_IsObject(opt) && !JS_IsFunction(ctx, opt)) {
            JS_FreeValue(ctx, cur_val_v);
            return JS_ThrowTypeError(ctx, "Options object required");
        }
        JSAtom val_atom = JS_NewAtom(ctx, "value");
        if (val_atom == JS_ATOM_NULL) { JS_FreeValue(ctx, cur_val_v); return JS_EXCEPTION; }
        int has_val = JS_HasProperty(ctx, opt, val_atom);
        if (has_val < 0) { JS_FreeAtom(ctx, val_atom); JS_FreeValue(ctx, cur_val_v); return JS_EXCEPTION; }
        if (has_val) next_val = JS_GetProperty(ctx, opt, val_atom);
        else next_val = JS_DupValue(ctx, cur_val_v);
        JS_FreeAtom(ctx, val_atom);
        if (JS_IsException(next_val)) { JS_FreeValue(ctx, cur_val_v); return JS_EXCEPTION; }

        msg_prop = JS_GetPropertyStr(ctx, opt, "message");
        if (JS_IsException(msg_prop)) {
            JS_FreeValue(ctx, next_val);
            JS_FreeValue(ctx, cur_val_v);
            return JS_EXCEPTION;
        }
    }
    JS_FreeValue(ctx, cur_val_v);

    HtmlBuffer text = {0};
    bool has_msg = !JS_IsUndefined(msg_prop);
    if (has_msg && string_val(s, msg_prop, &text) < 0) {
        JS_FreeValue(ctx, msg_prop);
        JS_FreeValue(ctx, next_val);
        return JS_EXCEPTION;
    }
    JS_FreeValue(ctx, msg_prop);

    double fraction = -1.0;
    if (compute_amount(ctx, next_val, next_max, &fraction) < 0) {
        html_buffer_free(s->owner, &text);
        JS_FreeValue(ctx, next_val);
        return JS_EXCEPTION;
    }

    ScriptWidget *r = lookup(s, id);
    if (!r || r->widget.done) {
        html_buffer_free(s->owner, &text);
        JS_FreeValue(ctx, next_val);
        return JS_FALSE;
    }
    if (has_msg) {
        html_buffer_free(s->owner, &r->widget.message);
        r->widget.message = text;
    }
    r->widget.fraction = fraction;
    AsterStatus status = invoke(s, UI_UPDATE, &r->widget);
    if (status != ASTER_OK) {
        JS_FreeValue(ctx, next_val);
        return script_status(ctx, status);
    }
    if (JS_SetPropertyStr(ctx, data[1], "max", JS_NewFloat64(ctx, next_max)) < 0 ||
        JS_SetPropertyStr(ctx, data[1], "value", next_val) < 0)
        return JS_EXCEPTION;
    return JS_TRUE;
}

static JSValue ui_notice(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int kind)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    JSValue msg_owned = JS_UNDEFINED;
    JSValueConst opt_v;
    bool has_opt;

    if (kind == UI_PROGRESS) {
        has_opt = argc > 0 && !JS_IsUndefined(argv[0]);
        opt_v = has_opt ? argv[0] : JS_UNDEFINED;
        if (has_opt) {
            JSValue mp = JS_GetPropertyStr(ctx, opt_v, "message");
            if (JS_IsException(mp)) return JS_EXCEPTION;
            if (JS_IsNull(mp) || JS_IsUndefined(mp)) {
                JS_FreeValue(ctx, mp);
                msg_owned = JS_NewString(ctx, "");
            } else {
                msg_owned = mp;
            }
        } else {
            msg_owned = JS_NewString(ctx, "");
        }
    } else {
        msg_owned = JS_DupValue(ctx, argc > 0 ? argv[0] : JS_UNDEFINED);
        has_opt = argc > 1 && !JS_IsUndefined(argv[1]);
        opt_v = has_opt ? argv[1] : JS_UNDEFINED;
    }
    if (JS_IsException(msg_owned)) return JS_EXCEPTION;

    bool cancellable = false, closable = false;
    UiTone tone = UI_TONE_NONE;
    HtmlBuffer title = {0}, msg_buf = {0}, empty_val = {0};
    double duration = kind == UI_TOAST ? 2500.0 : 0.0;
    double max_num = 1.0, fraction = -1.0;
    JSValue val_prop = JS_NULL, on_cancel = JS_UNDEFINED;
    JSValue handle = JS_EXCEPTION;

    if (kind == UI_PROGRESS && has_opt) {
        JSValue cv = JS_GetPropertyStr(ctx, opt_v, "cancellable");
        if (JS_IsException(cv)) goto cleanup;
        cancellable = JS_ToBool(ctx, cv) != 0;
        JS_FreeValue(ctx, cv);
    }
    if (kind == UI_TOAST && has_opt) {
        JSValue clv = JS_GetPropertyStr(ctx, opt_v, "closable");
        if (JS_IsException(clv)) goto cleanup;
        closable = JS_ToBool(ctx, clv) != 0;
        JS_FreeValue(ctx, clv);

        JSValue tv = JS_GetPropertyStr(ctx, opt_v, "type");
        if (JS_IsException(tv)) goto cleanup;
        int trc = parse_toast_tone(ctx, tv, &tone);
        JS_FreeValue(ctx, tv);
        if (trc < 0) goto cleanup;
    }
    if (has_opt && extract_title(s, opt_v, &title) < 0) goto cleanup;
    if (kind == UI_TOAST && has_opt) {
        JSValue dv = JS_GetPropertyStr(ctx, opt_v, "duration");
        if (JS_IsException(dv)) goto cleanup;
        if (!JS_IsNull(dv) && !JS_IsUndefined(dv) && JS_ToFloat64(ctx, &duration, dv) < 0) {
            JS_FreeValue(ctx, dv);
            goto cleanup;
        }
        JS_FreeValue(ctx, dv);
    }
    if (!isfinite(duration) || duration < 0.0 || duration > 2147483647.0) {
        JS_ThrowRangeError(ctx, "Invalid toast duration");
        goto cleanup;
    }
    if (has_opt) {
        JSValue mv = JS_GetPropertyStr(ctx, opt_v, "max");
        if (JS_IsException(mv)) goto cleanup;
        if (!JS_IsNull(mv) && !JS_IsUndefined(mv) && JS_ToFloat64(ctx, &max_num, mv) < 0) {
            JS_FreeValue(ctx, mv);
            goto cleanup;
        }
        JS_FreeValue(ctx, mv);

        JSValue vv = JS_GetPropertyStr(ctx, opt_v, "value");
        if (JS_IsException(vv)) goto cleanup;
        if (!JS_IsNull(vv) && !JS_IsUndefined(vv)) val_prop = vv;
        else JS_FreeValue(ctx, vv);
    }
    if (compute_amount(ctx, val_prop, max_num, &fraction) < 0) goto cleanup;
    if (has_opt) {
        on_cancel = JS_GetPropertyStr(ctx, opt_v, "onCancel");
        if (JS_IsException(on_cancel)) goto cleanup;
        if (!JS_IsNull(on_cancel) && !JS_IsUndefined(on_cancel) && !JS_IsFunction(ctx, on_cancel)) {
            JS_ThrowTypeError(ctx, "onCancel must be a function");
            goto cleanup;
        }
    }
    if (string_val(s, msg_owned, &msg_buf) < 0) goto cleanup;

    {
        JSValue resolving[2];
        JSValue closed = JS_NewPromiseCapability(ctx, resolving);
        if (JS_IsException(closed)) goto cleanup;
        uint32_t id = 0;
        int orc = open_async_widget(s, (UiKind)kind, &title, &msg_buf, &empty_val, fraction,
                                    cancellable, duration, tone, closable, resolving[0], &id);
        JS_FreeValue(ctx, resolving[0]);
        JS_FreeValue(ctx, resolving[1]);
        if (orc < 0) { JS_FreeValue(ctx, closed); goto cleanup; }

        if (JS_IsFunction(ctx, on_cancel)) {
            JSValue then_fn = JS_GetPropertyStr(ctx, closed, "then");
            JSValue cb = JS_NewCFunctionData(ctx, ui_on_cancel_cb, 1, 0, 1, &on_cancel);
            if (JS_IsException(then_fn) || JS_IsException(cb)) {
                JS_FreeValue(ctx, then_fn);
                JS_FreeValue(ctx, cb);
                JS_FreeValue(ctx, closed);
                goto cleanup;
            }
            JSValue chained = JS_Call(ctx, then_fn, closed, 1, &cb);
            JS_FreeValue(ctx, cb);
            JS_FreeValue(ctx, then_fn);
            if (JS_IsException(chained)) { JS_FreeValue(ctx, closed); goto cleanup; }
            JS_FreeValue(ctx, chained);
        }

        JSValue id_val = JS_NewUint32(ctx, id);
        JSValue close_fn = JS_NewCFunctionData(ctx, ui_handle_close, 0, 0, 1, &id_val);
        JSValue obj = JS_NewObject(ctx);
        if (JS_IsException(obj) || JS_IsException(close_fn) ||
            JS_DefinePropertyValueStr(ctx, obj, "closed", closed, JS_PROP_ENUMERABLE) < 0 ||
            JS_DefinePropertyValueStr(ctx, obj, "close", close_fn, JS_PROP_ENUMERABLE) < 0) {
            JS_FreeValue(ctx, obj);
            goto cleanup;
        }
        if (kind == UI_PROGRESS) {
            JSValue state = JS_NewObject(ctx);
            if (JS_IsException(state) ||
                JS_SetPropertyStr(ctx, state, "max", JS_NewFloat64(ctx, max_num)) < 0 ||
                JS_SetPropertyStr(ctx, state, "value", JS_DupValue(ctx, val_prop)) < 0) {
                JS_FreeValue(ctx, state);
                JS_FreeValue(ctx, obj);
                goto cleanup;
            }
            JSValue upd_data[2] = {id_val, state};
            JSValue upd_fn = JS_NewCFunctionData(ctx, ui_handle_update, 1, 0, 2, upd_data);
            JS_FreeValue(ctx, state);
            if (JS_IsException(upd_fn) ||
                JS_DefinePropertyValueStr(ctx, obj, "update", upd_fn, JS_PROP_ENUMERABLE) < 0) {
                JS_FreeValue(ctx, obj);
                goto cleanup;
            }
            if (cancellable) {
                JSValue cancel_fn = JS_NewCFunctionData(ctx, ui_handle_close, 0, 1, 1, &id_val);
                if (JS_IsException(cancel_fn) ||
                    JS_DefinePropertyValueStr(ctx, obj, "cancel", cancel_fn, JS_PROP_ENUMERABLE) < 0) {
                    JS_FreeValue(ctx, obj);
                    goto cleanup;
                }
            }
        }
        if (JS_PreventExtensions(ctx, obj) < 0) {
            JS_FreeValue(ctx, obj);
            goto cleanup;
        }
        handle = obj;
    }

cleanup:
    html_buffer_free(s->owner, &title);
    html_buffer_free(s->owner, &msg_buf);
    html_buffer_free(s->owner, &empty_val);
    JS_FreeValue(ctx, on_cancel);
    JS_FreeValue(ctx, val_prop);
    JS_FreeValue(ctx, msg_owned);
    return handle;
}

static JSValue get_ui(JSContext *ctx, JSValueConst self)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    if (JS_IsUndefined(s->ui_api)) {
        JSValue api = JS_NewObject(ctx);
        if (JS_IsException(api)) return api;
        static const struct {
            const char *name;
            uint8_t arity;
            JSCFunctionMagic *fn;
            int magic;
        } methods[] = {
            {"alert", 0, ui_dialog, UI_ALERT},
            {"confirm", 0, ui_dialog, UI_CONFIRM},
            {"prompt", 0, ui_dialog, UI_PROMPT},
            {"toast", 1, ui_notice, UI_TOAST},
            {"progress", 0, ui_notice, UI_PROGRESS}
        };
        for (size_t i = 0; i < sizeof(methods) / sizeof(*methods); ++i) {
            JSValue fn = JS_NewCFunctionMagic(ctx, methods[i].fn, methods[i].name, methods[i].arity,
                                              JS_CFUNC_generic_magic, methods[i].magic);
            if (JS_IsException(fn) ||
                JS_DefinePropertyValueStr(ctx, api, methods[i].name, fn, JS_PROP_ENUMERABLE) < 0) {
                JS_FreeValue(ctx, api);
                return JS_EXCEPTION;
            }
        }
        if (JS_PreventExtensions(ctx, api) < 0) {
            JS_FreeValue(ctx, api);
            return JS_EXCEPTION;
        }
        s->ui_api = api;
    }
    return JS_DupValue(ctx, s->ui_api);
}

int script_widgets_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JSValue global = JS_GetGlobalObject(ctx);
    static const JSCFunctionListEntry dialogs[] = {
        JS_CFUNC_MAGIC_DEF("alert", 0, simple, UI_ALERT),
        JS_CFUNC_MAGIC_DEF("confirm", 0, simple, UI_CONFIRM),
        JS_CFUNC_MAGIC_DEF("prompt", 0, simple, UI_PROMPT)
    };
    int err = JS_SetPropertyFunctionList(ctx, global, dialogs, 3);
    JSValue root = err < 0 ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "aster");
    if (JS_IsUndefined(root)) {
        root = JS_NewObject(ctx);
        if (!JS_IsException(root))
            err = JS_DefinePropertyValueStr(ctx, global, "aster", JS_DupValue(ctx, root), JS_PROP_ENUMERABLE);
    }
    JSCFunctionListEntry ui[] = {JS_CGETSET_DEF("ui", get_ui, NULL)};
    ui[0].prop_flags = JS_PROP_ENUMERABLE;
    if (JS_IsException(root)) err = -1;
    if (err >= 0) err = JS_SetPropertyFunctionList(ctx, root, ui, 1);
    if (err >= 0) err = script_fps_init(s, root);
    if (err >= 0) err = JS_PreventExtensions(ctx, root);
    JS_FreeValue(ctx, root);
    JS_FreeValue(ctx, global);
    return err < 0 ? -1 : 0;
}

AsterStatus script_widgets_checkpoint(AsterScript *s)
{
    while (s->widgets_ready) {
        ScriptWidget *r = s->widgets_ready;
        JSValue value = result(s->context, &r->widget);
        if (JS_IsException(value)) return ASTER_NOMEM;
        s->widgets_ready = r->ready_next;
        if (!s->widgets_ready) s->widgets_tail = NULL;
        ScriptWidget **slot = &s->widgets;
        while (*slot != r) slot = &(*slot)->next;
        *slot = r->next;
        script_enter(s);
        JSValue settled = JS_Call(s->context, r->resolve, JS_UNDEFINED, 1, &value);
        script_leave(s);
        JS_FreeValue(s->context, value);
        bool failed = JS_IsException(settled);
        JS_FreeValue(s->context, settled);
        release(s, r);
        aster_free(s->owner, r);
        if (failed) return ASTER_NOMEM;
    }
    return ASTER_OK;
}

void script_widgets_destroy(AsterScript *s)
{
    while (s->widgets) {
        ScriptWidget *r = s->widgets;
        s->widgets = r->next;
        if (!r->widget.done) (void)invoke(s, UI_REMOVE, &r->widget);
        release(s, r);
        aster_free(s->owner, r);
    }
    s->widgets_ready = s->widgets_tail = NULL;
    JS_FreeValue(s->context, s->ui_api);
    s->ui_api = JS_UNDEFINED;
}
