/* Aster | Compile WebIDL keyframe inputs and hold native playback activity | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "web_effect.h"
#include "../css/values.h"
#include <math.h>
#include <stdio.h>

typedef struct ScriptWebMotion {
    struct ScriptWebMotion *next;
    CssWebEffect *effect;
    JSValue object; /* Owned by the activity list until idle or finished without fill. */
    bool finished_sent;
} ScriptWebMotion;
typedef struct ScriptWebNotification {
    struct ScriptWebNotification *next;
    JSValue object;
    uint8_t kind; /* 0 = finish, 1 = cancel, 2 = remove */
    double current_ms, timeline_ms;
} ScriptWebNotification;

static JSClassID effect_class;
static bool array_size(JSContext *ctx, JSValueConst array, uint32_t *out)
{
    JSValue n = JS_GetPropertyStr(ctx, array, "length");
    int rc = JS_IsException(n) ? -1 : JS_ToUint32(ctx, out, n);
    JS_FreeValue(ctx, n);
    return rc == 0;
}
static bool number_at(JSContext *ctx, JSValueConst array, uint32_t i, double *out)
{
    JSValue v = JS_GetPropertyUint32(ctx, array, i);
    int rc = JS_IsException(v) ? -1 : JS_ToFloat64(ctx, out, v);
    JS_FreeValue(ctx, v);
    return rc == 0;
}
static const char *string_at(JSContext *ctx, JSValueConst array, uint32_t i, size_t *length)
{
    JSValue v = JS_GetPropertyUint32(ctx, array, i);
    const char *s = JS_IsException(v) ? NULL : JS_ToCStringLen(ctx, length, v);
    JS_FreeValue(ctx, v);
    return s;
}
static AsterStatus easing(Aster *owner, const char *s, size_t n, CssEasing *out)
{
    CssSyntax syntax = {0};
    AsterStatus status = css_tokenize(owner, s, n, false, &syntax);
    if (status == ASTER_OK && !css_easing_parse(&syntax, (CssRange){0, (uint32_t)(syntax.count - 1)}, out))
        status = ASTER_INVALID;
    css_syntax_destroy(&syntax);
    return status;
}
typedef struct {
    CssProperty items[CSS_LONGHAND_COUNT];
    size_t count;
    bool has_custom;
} PropertySet;

static void record_property(PropertySet *set, AsterStringView name)
{
    CssProperty p = css_property_find(name);
    if (p == CSS_CUSTOM_PROPERTY) {
        set->has_custom = true;
        return;
    }
    if (p == CSS_UNKNOWN_PROPERTY || p == CSS_ALL)
        return;
    CssProperty expanded[CSS_LONGHAND_COUNT];
    size_t n = p < CSS_LONGHAND_COUNT ? 1 : css_property_longhands(p, expanded);
    if (p < CSS_LONGHAND_COUNT)
        expanded[0] = p;
    for (size_t i = 0; i < n; ++i) {
        bool seen = false;
        for (size_t j = 0; j < set->count; ++j)
            if (set->items[j] == expanded[i]) {
                seen = true;
                break;
            }
        if (!seen && set->count < CSS_LONGHAND_COUNT)
            set->items[set->count++] = expanded[i];
    }
}

static AsterStatus append_frame(JSContext *ctx, Aster *owner, HtmlBuffer *source, JSValueConst row,
                                double *previous, PropertySet *props)
{
    uint32_t count;
    double offset;
    if (!array_size(ctx, row, &count) || count < 2 || !number_at(ctx, row, 0, &offset))
        return ASTER_INVALID;
    if (!(offset >= 0 && offset <= 1 && offset >= *previous))
        return ASTER_INVALID;
    *previous = offset;
    char at[48];
    int written = snprintf(at, sizeof(at), "%.17g%%{", offset * 100);
    if (written <= 0 || (size_t)written >= sizeof(at))
        return ASTER_INVALID;
    if (!html_buffer_append(owner, source, at, (size_t)written))
        return ASTER_NOMEM;
    CssDeclarationBlock *block = NULL;
    AsterStatus status = css_block_parse(owner, "", 0, &block);
    size_t n;
    const char *curve = string_at(ctx, row, 1, &n);
    CssEasing parsed;
    if (!curve)
        status = ASTER_INVALID;
    if (status == ASTER_OK)
        status = easing(owner, curve, n, &parsed);
    if (status == ASTER_OK)
        status = css_block_set(block, (AsterStringView){"animation-timing-function", 25},
                               (AsterStringView){curve, n}, false, NULL);
    JS_FreeCString(ctx, curve);
    for (uint32_t i = 2; status == ASTER_OK && i + 1 < count; i += 2) {
        size_t a, b;
        const char *key = string_at(ctx, row, i, &a);
        const char *value = key ? string_at(ctx, row, i + 1, &b) : NULL;
        if (!value)
            status = ASTER_INVALID;
        else {
            bool changed = false;
            status = css_block_set(block, (AsterStringView){key, a}, (AsterStringView){value, b}, false,
                                   &changed);
            if (status == ASTER_OK && changed)
                record_property(props, (AsterStringView){key, a});
        }
        JS_FreeCString(ctx, key);
        JS_FreeCString(ctx, value);
    }
    HtmlBuffer declarations = {0};
    if (status == ASTER_OK)
        status = css_block_serialize(block, &declarations);
    if (status == ASTER_OK && (!html_buffer_append(owner, source, declarations.data, declarations.length) ||
                               !html_buffer_append(owner, source, "}", 1)))
        status = ASTER_NOMEM;
    html_buffer_free(owner, &declarations);
    css_block_destroy(block);
    return status;
}

typedef struct {
    CssAnimationTiming time;
    CssEasing easing;
    double end_delay, iteration_start;
} EffectTiming;

static AsterStatus read_timing(JSContext *ctx, JSValueConst array, EffectTiming *out)
{
    double fields[7];
    for (unsigned i = 0; i < 7; ++i)
        if (!number_at(ctx, array, i, &fields[i]))
            return ASTER_INVALID;
    if (!(fields[0] >= 0) || !isfinite(fields[1]) || !(fields[2] >= 0) || !isfinite(fields[3]) ||
        !isfinite(fields[4]) || fields[4] < 0 || fields[5] < 0 || fields[5] > CSS_FILL_BOTH ||
        fields[6] < 0 || fields[6] > CSS_DIRECTION_ALTERNATE_REVERSE)
        return ASTER_INVALID;
    size_t len;
    const char *curve = string_at(ctx, array, 7, &len);
    if (!curve)
        return ASTER_INVALID;
    AsterStatus status = easing(script_context(ctx)->owner, curve, len, &out->easing);
    JS_FreeCString(ctx, curve);
    out->time = (CssAnimationTiming){.duration = fields[0] * 1e6,
                                     .delay = fields[1] * 1e6,
                                     .iterations = fields[2],
                                     .fill = (CssFillMode)fields[5],
                                     .direction = (CssPlaybackDirection)fields[6]};
    out->end_delay = fields[3] * 1e6;
    out->iteration_start = fields[4];
    return status;
}

static JSValue create(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    (void)argc;
    AsterScript *s = script_context(ctx);
    AsterNode *target = script_node(ctx, argv[0]);
    if (!target || target->type != ASTER_NODE_ELEMENT)
        return JS_ThrowTypeError(ctx, "Expected an Element target");
    uint32_t count;
    if (!array_size(ctx, argv[1], &count))
        return JS_EXCEPTION;
    EffectTiming timing = {0};
    AsterStatus status = read_timing(ctx, argv[2], &timing);
    HtmlBuffer buffer = {0};
    if (status == ASTER_OK && !html_buffer_append(s->owner, &buffer, "@keyframes effect{", 18))
        status = ASTER_NOMEM;
    double previous = -1;
    PropertySet props = {0};
    for (uint32_t i = 0; i < count && status == ASTER_OK; ++i) {
        JSValue row = JS_GetPropertyUint32(ctx, argv[1], i);
        status =
            JS_IsException(row) ? ASTER_INVALID : append_frame(ctx, s->owner, &buffer, row, &previous, &props);
        JS_FreeValue(ctx, row);
    }
    if (status == ASTER_OK && !html_buffer_append(s->owner, &buffer, "}", 1))
        status = ASTER_NOMEM;
    CssSheet *sheet = NULL;
    if (status == ASTER_OK)
        status = css_sheet_parse(s->owner, buffer.data, buffer.length, &sheet);
    html_buffer_free(s->owner, &buffer);
    CssWebEffect *effect = NULL;
    if (status == ASTER_OK)
        status = css_web_effect_new(target, sheet, &timing.time, timing.easing, timing.end_delay,
                                    timing.iteration_start, &effect);
    if (status == ASTER_OK)
        status = css_web_effect_set_properties(effect, props.items, props.count, props.has_custom);
    if (status == ASTER_OK) {
        double pseudo;
        if (!number_at(ctx, argv[2], 8, &pseudo)) {
            css_web_effect_release(effect);
            effect = NULL;
            status = ASTER_INVALID;
        } else {
            effect->pseudo = (int)pseudo;
            effect->inactive_timeline = JS_ToBool(ctx, argv[3]);
        }
    }
    if (status != ASTER_OK && effect) {
        css_web_effect_release(effect);
        effect = NULL;
    }
    css_sheet_destroy(sheet);
    if (status != ASTER_OK)
        return JS_HasException(ctx) ? JS_EXCEPTION
               : status == ASTER_INVALID
                   ? JS_ThrowTypeError(ctx, "Invalid keyframe easing, timing or offsets")
                   : script_status(ctx, status);
    ScriptWebMotion *m = js_mallocz(ctx, sizeof(*m));
    if (!m) {
        css_web_effect_release(effect);
        return JS_EXCEPTION;
    }
    JSValue handle = JS_NewObjectClass(ctx, effect_class);
    if (JS_IsException(handle)) {
        css_web_effect_release(effect);
        js_free(ctx, m);
        return JS_EXCEPTION;
    }
    m->object = JS_UNDEFINED;
    m->effect = effect;
    JS_SetOpaque(handle, m);
    return handle;
}
static void destroy(JSRuntime *rt, JSValue object)
{
    ScriptWebMotion *m = JS_GetOpaque(object, effect_class);
    if (m) {
        css_web_effect_release(m->effect);
        js_free_rt(rt, m);
    }
}
static void link_activity(AsterScript *s, ScriptWebMotion *m, JSValueConst object)
{
    if (!JS_IsUndefined(m->object))
        return;
    ScriptWebMotion **slot = &s->web_motions;
    while (*slot && (*slot)->effect->order < m->effect->order)
        slot = &(*slot)->next;
    m->object = JS_DupValue(s->context, object);
    m->next = *slot;
    *slot = m;
}
static void unlink_activity(AsterScript *s, ScriptWebMotion *m)
{
    ScriptWebMotion **slot = &s->web_motions;
    while (*slot && *slot != m)
        slot = &(*slot)->next;
    if (*slot) {
        *slot = m->next;
        m->next = NULL;
        JSValue object = m->object;
        m->object = JS_UNDEFINED;
        JS_FreeValue(s->context, object);
    }
}
static AsterStatus notify(AsterScript *s, JSValueConst object, uint8_t kind, double ms)
{
    ScriptWebNotification *event = js_malloc(s->context, sizeof(*event));
    if (!event)
        return ASTER_NOMEM;
    uint64_t time = s->web_timeline_time;
    *event = (ScriptWebNotification){.object = JS_DupValue(s->context, object),
                                     .kind = kind,
                                     .current_ms = ms,
                                     .timeline_ms =
                                         time > s->time_origin ? (double)(time - s->time_origin) / 1e6 : 0};
    if (s->web_notice_tail)
        s->web_notice_tail->next = event;
    else
        s->web_notice = event;
    s->web_notice_tail = event;
    if (s->owner->config.platform.wake)
        s->owner->config.platform.wake(s->owner->config.platform.context);
    return ASTER_OK;
}
enum {
    PLAY,
    PAUSE,
    CANCEL,
    FINISH,
    SET_TIME,
    GET_TIME,
    STATE,
    SET_RATE,
    GET_RATE,
    START_TIME,
    TIMELINE_TIME,
    PARSE_EASING,
    SAMPLE,
    UPDATE_TIMING,
    PARSE_OFFSET,
    SERIALIZE_VALUE,
    REPLACE_STATE,
    PERSIST,
    SET_START_TIME
};
static uint64_t timeline_now(AsterScript *s)
{
    uint64_t now = aster_render_now_ns(s->owner);
    if (now < s->time_origin)
        now = s->time_origin;
    if (s->web_timeline_time > now)
        now = s->web_timeline_time;
    s->web_timeline_time = now;
    return now;
}
static JSValue command(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    (void)argc;
    AsterScript *s = script_context(ctx);
    int32_t op;
    if (JS_ToInt32(ctx, &op, argv[1]) < 0)
        return JS_EXCEPTION;
    uint64_t now = timeline_now(s);
    if (op == TIMELINE_TIME)
        return JS_NewFloat64(ctx, now >= s->time_origin ? (double)(now - s->time_origin) / 1e6 : 0);
    if (op == PARSE_EASING) {
        size_t n;
        const char *text = JS_ToCStringLen(ctx, &n, argv[3]);
        if (!text)
            return JS_EXCEPTION;
        CssEasing parsed;
        HtmlBuffer out = {0};
        AsterStatus st = easing(s->owner, text, n, &parsed);
        JS_FreeCString(ctx, text);
        if (st == ASTER_OK)
            st = css_easing_serialize(s->owner, &parsed, &out);
        JSValue result = st == ASTER_OK        ? JS_NewStringLen(ctx, out.data, out.length)
                         : st == ASTER_INVALID ? JS_ThrowTypeError(ctx, "Invalid animation easing")
                                               : script_status(ctx, st);
        html_buffer_free(s->owner, &out);
        return result;
    }
    if (op == PARSE_OFFSET) {
        size_t n;
        const char *text = JS_ToCStringLen(ctx, &n, argv[3]);
        if (!text)
            return JS_EXCEPTION;
        CssSyntax syntax = {0};
        AsterStatus st = css_tokenize(s->owner, text, n, false, &syntax);
        JS_FreeCString(ctx, text);
        CssNumeric num = {0};
        bool ok = st == ASTER_OK && syntax.count > 0 &&
                  css_numeric(&syntax, (CssRange){0, (uint32_t)(syntax.count - 1)}, CSS_NUMBER_VALUE, false,
                              NULL, &num);
        css_syntax_destroy(&syntax);
        if (st != ASTER_OK)
            return script_status(ctx, st);
        return ok ? JS_NewFloat64(ctx, num.value) : JS_NULL;
    }
    if (op == SERIALIZE_VALUE) {
        size_t nl, vl;
        const char *name = JS_ToCStringLen(ctx, &nl, argv[2]);
        const char *val = name ? JS_ToCStringLen(ctx, &vl, argv[3]) : NULL;
        if (!val) {
            JS_FreeCString(ctx, name);
            return JS_EXCEPTION;
        }
        CssDeclarationBlock *block = NULL;
        HtmlBuffer out = {0};
        bool changed = false;
        AsterStatus st = css_block_parse(s->owner, "", 0, &block);
        if (st == ASTER_OK)
            st = css_block_set(block, (AsterStringView){name, nl}, (AsterStringView){val, vl}, false,
                               &changed);
        if (st == ASTER_OK && changed)
            st = css_block_value(block, (AsterStringView){name, nl}, &out);
        JS_FreeCString(ctx, name);
        JS_FreeCString(ctx, val);
        css_block_destroy(block);
        JSValue result = st != ASTER_OK ? script_status(ctx, st)
                         : changed      ? JS_NewStringLen(ctx, out.data, out.length)
                                        : JS_NULL;
        html_buffer_free(s->owner, &out);
        return result;
    }
    ScriptWebMotion *m = JS_GetOpaque2(ctx, argv[0], effect_class);
    if (!m)
        return JS_EXCEPTION;
    CssWebEffect *effect = m->effect;
    double value;
    switch (op) {
    case SAMPLE: {
        CssAnimationSample sample = css_web_effect_sample(effect, now);
        JSValue result = JS_NewArray(ctx);
        if (JS_IsException(result))
            return result;
        const double values[] = {css_web_effect_end(effect) / 1e6,
                                 css_timing_active_duration(&effect->timing) / 1e6,
                                 css_web_effect_time(effect, now) / 1e6, sample.progress, sample.iteration};
        for (unsigned i = 0; i < 5; ++i) {
            JSValue field = isnan(values[i]) ? JS_NULL : JS_NewFloat64(ctx, values[i]);
            if (JS_SetPropertyUint32(ctx, result, i, field) < 0) {
                JS_FreeValue(ctx, result);
                return JS_EXCEPTION;
            }
        }
        return result;
    }
    case UPDATE_TIMING: {
        EffectTiming update;
        AsterStatus st = read_timing(ctx, argv[3], &update);
        if (st != ASTER_OK)
            return JS_HasException(ctx) ? JS_EXCEPTION : script_status(ctx, st);
        double time = css_web_effect_time(effect, now);
        effect->timing = update.time;
        effect->easing = update.easing;
        effect->iteration_start = update.iteration_start;
        effect->end_delay = update.end_delay;
        if (effect->idle)
            return JS_UNDEFINED;
        css_web_effect_seek(effect, now, time);
        break;
    }
    case GET_TIME:
        value = css_web_effect_time(effect, now);
        return isnan(value) ? JS_NULL : JS_NewFloat64(ctx, value / 1e6);
    case STATE:
        return JS_NewString(ctx, effect->idle                           ? "idle"
                                 : !effect->clock.running               ? "paused"
                                 : css_web_effect_finished(effect, now) ? "finished"
                                                                        : "running");
    case GET_RATE:
        return JS_NewFloat64(ctx, effect->rate);
    case START_TIME:
        if (effect->idle || !effect->clock.running || !effect->rate)
            return JS_NULL;
        return JS_NewFloat64(
            ctx, ((double)effect->clock.anchor_ns - s->time_origin - effect->clock.held_time / effect->rate) /
                     1e6);
    case SET_START_TIME:
        if (JS_IsNull(argv[3])) {
            css_web_effect_set_start_time(effect, now, 0, true);
        } else {
            if (JS_ToFloat64(ctx, &value, argv[3]) < 0)
                return JS_EXCEPTION;
            if (!isfinite(value))
                return JS_ThrowTypeError(ctx, "Expected finite startTime");
            css_web_effect_set_start_time(effect, now, (double)s->time_origin + value * 1e6, false);
        }
        break;
    case REPLACE_STATE:
        return JS_NewString(ctx, effect->replace_state == CSS_WEB_REPLACE_REMOVED     ? "removed"
                                 : effect->replace_state == CSS_WEB_REPLACE_PERSISTED ? "persisted"
                                                                                      : "active");
    case PERSIST:
        css_web_effect_persist(effect);
        if (!effect->idle)
            link_activity(s, m, argv[2]);
        return JS_UNDEFINED;
    case CANCEL:
        if (!effect->idle) {
            if (notify(s, argv[2], 1, NAN) != ASTER_OK)
                return JS_EXCEPTION;
            css_web_effect_cancel(effect);
            m->finished_sent = false;
            unlink_activity(s, m);
        }
        return JS_UNDEFINED;
    case SET_TIME:
    case SET_RATE:
        if (JS_ToFloat64(ctx, &value, argv[3]) < 0)
            return JS_EXCEPTION;
        if (!isfinite(value))
            return JS_ThrowTypeError(ctx, "Expected finite animation value");
        if (op == SET_RATE) {
            css_web_effect_rate(effect, now, value);
            if (effect->idle)
                return JS_UNDEFINED;
        } else
            css_web_effect_seek(effect, now, value * 1e6);
        break;
    case PLAY:
        css_web_effect_play(effect, now);
        break;
    case PAUSE:
        css_web_effect_pause(effect, now);
        break;
    case FINISH: {
        double end = effect->rate < 0 ? 0 : css_web_effect_end(effect);
        if (!effect->rate || !isfinite(end))
            return script_dom_error(ctx, "InvalidStateError", "Animation cannot finish");
        effect->clock.running = true;
        css_web_effect_seek(effect, now, end);
        break;
    }
    default:
        return JS_ThrowInternalError(ctx, "Unknown animation command");
    }
    if (!css_web_effect_finished(effect, now))
        m->finished_sent = false;
    if (effect->replace_state != CSS_WEB_REPLACE_REMOVED)
        link_activity(s, m, argv[2]);
    return JS_UNDEFINED;
}

int script_motion_functions(AsterScript *s, JSValue *factory, JSValue *operation)
{
    JS_NewClassID(&effect_class);
    JSClassDef def = {.class_name = "Keyframe playback", .finalizer = destroy};
    if (!JS_IsRegisteredClass(s->runtime, effect_class) && JS_NewClass(s->runtime, effect_class, &def) < 0)
        return -1;
    *factory = JS_NewCFunction(s->context, create, "compileEffect", 4);
    *operation = JS_NewCFunction(s->context, command, "controlEffect", 4);
    return JS_IsException(*factory) || JS_IsException(*operation) ? -1 : 0;
}
AsterStatus script_motion_objects(AsterScript *s, AsterNode *target, bool subtree, int pseudo, JSValue array,
                                  uint32_t index)
{
    uint64_t now = timeline_now(s);
    for (ScriptWebMotion *m = s->web_motions; m; m = m->next) {
        CssWebEffect *e = m->effect;
        if (e->idle || e->replace_state == CSS_WEB_REPLACE_REMOVED)
            continue;
        CssAnimationSample sample = css_web_effect_sample(e, now);
        bool current =
            e->rate > 0 ? sample.phase == CSS_PHASE_BEFORE : e->rate < 0 && sample.phase == CSS_PHASE_AFTER;
        if (!(sample.in_effect || current || sample.phase == CSS_PHASE_ACTIVE))
            continue;
        if (pseudo ? e->pseudo != pseudo : !subtree && e->pseudo)
            continue;
        AsterNode *node = e->target;
        if (subtree && !pseudo)
            while (node && node != target)
                node = node->parent;
        if (node == target &&
            JS_DefinePropertyValueUint32(s->context, array, index++, JS_DupValue(s->context, m->object),
                                         JS_PROP_C_W_E) < 0)
            return ASTER_NOMEM;
    }
    return ASTER_OK;
}
static AsterStatus remove_replaced(AsterScript *s, uint64_t now)
{
    for (ScriptWebMotion *m = s->web_motions, *next; m; m = next) {
        next = m->next;
        CssWebEffect *a = m->effect;
        if (a->idle || a->replace_state != CSS_WEB_REPLACE_ACTIVE || !a->target || a->has_custom ||
            !a->property_count || !css_web_effect_finished(a, now) || !css_web_effect_sample(a, now).in_effect)
            continue;
        bool all_covered = true;
        for (size_t pi = 0; pi < a->property_count && all_covered; ++pi) {
            bool covered = false;
            for (ScriptWebMotion *n = m->next; n; n = n->next) {
                CssWebEffect *b = n->effect;
                if (b->idle || b->replace_state == CSS_WEB_REPLACE_REMOVED || b->target != a->target ||
                    b->pseudo != a->pseudo || !css_web_effect_finished(b, now) ||
                    !css_web_effect_sample(b, now).in_effect)
                    continue;
                if (css_web_effect_has_property(b, a->properties[pi])) {
                    covered = true;
                    break;
                }
            }
            all_covered = covered;
        }
        if (!all_covered)
            continue;
        AsterStatus st = notify(s, m->object, 2, css_web_effect_time(a, now) / 1e6);
        if (st != ASTER_OK)
            return st;
        css_web_effect_remove(a);
        unlink_activity(s, m);
    }
    return ASTER_OK;
}
AsterStatus script_motion_events(AsterScript *s, size_t *remaining, bool *complete)
{
    uint64_t now = timeline_now(s);
    for (ScriptWebMotion *m = s->web_motions, *next; m; m = next) {
        next = m->next;
        if (m->finished_sent || !css_web_effect_finished(m->effect, now))
            continue;
        AsterStatus st = notify(s, m->object, 0, css_web_effect_time(m->effect, now) / 1e6);
        if (st != ASTER_OK)
            return st;
        m->finished_sent = true;
        if (!css_web_effect_sample(m->effect, now).in_effect) {
            css_web_effect_unlink(m->effect);
            unlink_activity(s, m);
        }
    }
    AsterStatus replaced = remove_replaced(s, now);
    if (replaced != ASTER_OK)
        return replaced;
    while (*remaining && s->web_notice) {
        ScriptWebNotification *event = s->web_notice;
        s->web_notice = event->next;
        if (!s->web_notice)
            s->web_notice_tail = NULL;
        --*remaining;
        if (s->owner->turn_ctx)
            ++s->owner->turn_ctx->tasks_run;
        JSContext *ctx = s->context;
        JSValue args[] = {event->object, JS_NewInt32(ctx, event->kind),
                          isnan(event->current_ms) ? JS_NULL : JS_NewFloat64(ctx, event->current_ms),
                          JS_NewFloat64(ctx, event->timeline_ms)};
        uint64_t failures = s->owner->memory.allocation_failures;
        AsterStatus prev_event = s->native_event_status;
        s->native_event_status = ASTER_OK;
        script_enter(s);
        if (JS_IsUndefined(s->web_notify))
            (void)script_ensure_lazy_builtin(s, SCRIPT_LAZY_WEB_ANIMATIONS);
        JSValue object = JS_IsUndefined(s->web_notify) ? JS_EXCEPTION
                                                       : JS_Call(ctx, s->web_notify, JS_UNDEFINED, 4, args);
        /* Promise jobs run before animation playback events in the frame. */
        AsterStatus dispatch_status = ASTER_OK;
        if (!JS_IsException(object) && !s->owner->closed) {
            AsterStatus cp = aster_script_checkpoint(s);
            if (cp != ASTER_OK && cp != ASTER_INVALID)
                dispatch_status = cp;
        }
        JSValue dispatched = (dispatch_status != ASTER_OK || JS_IsException(object)) ? JS_EXCEPTION
                             : s->owner->closed                                      ? JS_UNDEFINED
                                                                                     : script_dispatch(s, args[0], object, true, true);
        if (s->native_event_status != ASTER_OK)
            dispatch_status = s->native_event_status;
        s->native_event_status = prev_event;
        if (JS_IsException(dispatched)) {
            if (dispatch_status == ASTER_OK) {
                if (s->owner->memory.allocation_failures != failures)
                    dispatch_status = ASTER_NOMEM;
                else if (s->interrupted)
                    dispatch_status = ASTER_LIMIT;
            }
            script_report_uncaught(s, NULL, false);
        }
        JS_FreeValue(ctx, dispatched);
        JS_FreeValue(ctx, object);
        script_leave(s);
        for (int i = 0; i < 4; ++i)
            JS_FreeValue(ctx, args[i]);
        js_free(ctx, event);
        if (s->owner->closed)
            return ASTER_CLOSED;
        if (dispatch_status != ASTER_OK && dispatch_status != ASTER_INVALID)
            return dispatch_status;
        AsterStatus status = script_checkpoint_turn(s);
        if (status != ASTER_OK && status != ASTER_INVALID)
            return status;
        if (aster_turn_budget_exhausted(s->owner))
            break;
    }
    *complete = !s->web_notice && !aster_turn_yielded(s->owner);
    return ASTER_OK;
}
uint64_t script_motion_delay(AsterScript *s)
{
    if (s->web_notice)
        return 0;
    uint64_t now = aster_now_ns(s->owner), delay = UINT64_MAX;
    for (ScriptWebMotion *m = s->web_motions; m; m = m->next) {
        CssWebEffect *e = m->effect;
        if (m->finished_sent || e->inactive_timeline || !e->clock.running || !e->rate)
            continue;
        double delta = ((e->rate > 0 ? css_web_effect_end(e) : 0) - css_web_effect_time(e, now)) / e->rate;
        if (delta <= 0)
            return 0;
        if (delta < (double)delay)
            delay = (uint64_t)ceil(delta);
    }
    return delay;
}
void script_motion_destroy(AsterScript *s)
{
    while (s->web_notice) {
        ScriptWebNotification *n = s->web_notice;
        s->web_notice = n->next;
        JS_FreeValue(s->context, n->object);
        js_free(s->context, n);
    }
    s->web_notice_tail = NULL;
    while (s->web_motions) {
        ScriptWebMotion *m = s->web_motions;
        css_web_effect_cancel(m->effect);
        unlink_activity(s, m);
    }
    JS_FreeValue(s->context, s->web_notify);
    s->web_notify = JS_UNDEFINED;
}
