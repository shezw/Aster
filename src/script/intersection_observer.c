/* Aster | Rendering-step intersection samples and native C11 Web IDL bindings | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "syntax.h"
#include <math.h>
#include <stdio.h>

typedef struct {
    double time, ratio;
    bool intersecting;
    JSValue target, root_bounds, bounding_rect, intersection_rect;
} ScriptIntersectionEntry;

typedef struct Observer Observer;
typedef struct IntersectionWatch {
    struct IntersectionWatch *next, *on_target;
    ScriptNode *target;
    Observer *observer;
    size_t threshold;
    bool intersecting;
} Watch;

typedef struct Sample {
    struct Sample *next;
    JSValue target;
    double time, ratio;
    DomIntersectionGeometry geometry;
} Sample;

struct Observer {
    Observer *next, *pending_next;
    AsterScript *script;
    JSValue self, callback, root, threshold_array;
    DomIntersectionMargin margins[2];
    Watch *targets, *tail;
    Sample *first, *last;
    uint64_t serial;
    size_t threshold_count;
    bool pending;
    double thresholds[];
};

typedef struct IntersectionState {
    Observer *active, *pending, *pending_tail;
    uint64_t serial, generation, task;
    bool dirty;
} State;

static JSClassID observer_class, entry_class;

static JSValue illegal_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static void entry_finalize(JSRuntime *rt, JSValue obj)
{
    ScriptIntersectionEntry *e = JS_GetOpaque(obj, entry_class);
    if (!e) return;
    JS_FreeValueRT(rt, e->target);
    JS_FreeValueRT(rt, e->root_bounds);
    JS_FreeValueRT(rt, e->bounding_rect);
    JS_FreeValueRT(rt, e->intersection_rect);
    js_free_rt(rt, e);
}

static void entry_trace(JSRuntime *rt, JSValueConst obj, JS_MarkFunc *mark)
{
    ScriptIntersectionEntry *e = JS_GetOpaque(obj, entry_class);
    if (!e) return;
    JS_MarkValue(rt, e->target, mark);
    JS_MarkValue(rt, e->root_bounds, mark);
    JS_MarkValue(rt, e->bounding_rect, mark);
    JS_MarkValue(rt, e->intersection_rect, mark);
}

static JSValue entry_get(JSContext *ctx, JSValueConst self, int field)
{
    ScriptIntersectionEntry *e = JS_GetOpaque(self, entry_class);
    if (!e) return JS_ThrowTypeError(ctx, "IntersectionObserverEntry required");
    switch (field) {
    case 0: return JS_NewFloat64(ctx, e->time);
    case 1: return JS_DupValue(ctx, e->target);
    case 2: return JS_DupValue(ctx, e->root_bounds);
    case 3: return JS_DupValue(ctx, e->bounding_rect);
    case 4: return JS_DupValue(ctx, e->intersection_rect);
    case 5: return JS_NewBool(ctx, e->intersecting);
    default: return JS_NewFloat64(ctx, e->ratio);
    }
}

static JSValue new_intersection_entry(JSContext *ctx, const Sample *s)
{
    JSValue obj = JS_NewObjectClass(ctx, entry_class);
    if (JS_IsException(obj)) return obj;
    ScriptIntersectionEntry *e = js_malloc(ctx, sizeof(*e));
    if (!e) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    const DomIntersectionGeometry *g = &s->geometry;
    *e = (ScriptIntersectionEntry){
        .time = s->time,
        .ratio = s->ratio,
        .intersecting = g->intersecting,
        .target = JS_DupValue(ctx, s->target),
        .root_bounds = script_new_dom_rect_ro(ctx, g->root.x, g->root.y, g->root.width, g->root.height),
        .bounding_rect = script_new_dom_rect_ro(ctx, g->target.x, g->target.y, g->target.width, g->target.height),
        .intersection_rect = script_new_dom_rect_ro(ctx, g->intersection.x, g->intersection.y,
                                                    g->intersection.width, g->intersection.height)
    };
    JS_SetOpaque(obj, e);
    if (JS_IsException(e->root_bounds) || JS_IsException(e->bounding_rect) || JS_IsException(e->intersection_rect)) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static AsterStatus margin(Aster *owner, const char *source, size_t length, DomIntersectionMargin *out)
{
    CssSyntax syntax;
    AsterStatus status = css_tokenize(owner, source, length, false, &syntax);
    if (status != ASTER_OK) return status;
    double values[4] = {0};
    bool percentages[4] = {false};
    unsigned count = 0;
    for (size_t i = 0; i < syntax.count; ++i) {
        const CssToken *t = &syntax.tokens[i];
        if (t->kind == CSS_SPACE || t->kind == CSS_EOF) continue;
        if (count == 4) { status = ASTER_INVALID; break; }
        double scale = 1;
        if (t->kind == CSS_PERCENTAGE) percentages[count] = true;
        else if (t->kind == CSS_DIMENSION) {
            if (css_equal(&syntax, t->text, "px", true)) scale = 1;
            else if (css_equal(&syntax, t->text, "in", true)) scale = 96;
            else if (css_equal(&syntax, t->text, "cm", true)) scale = 96 / 2.54;
            else if (css_equal(&syntax, t->text, "mm", true)) scale = 96 / 25.4;
            else if (css_equal(&syntax, t->text, "q", true)) scale = 96 / 101.6;
            else if (css_equal(&syntax, t->text, "pt", true)) scale = 96 / 72.;
            else if (css_equal(&syntax, t->text, "pc", true)) scale = 16;
            else { status = ASTER_INVALID; break; }
        } else { status = ASTER_INVALID; break; }
        values[count++] = t->kind == CSS_PERCENTAGE ? t->number : trunc(t->number * scale);
    }
    css_syntax_destroy(&syntax);
    if (status != ASTER_OK) return status;
    for (unsigned i = 0; i < 4; ++i) {
        unsigned k = i < count ? i : (i == 3 && count >= 2 ? 1 : 0);
        out->side[i] = values[k];
        if (percentages[k]) out->percentages |= 1u << i;
    }
    return ASTER_OK;
}

static void remove_watch(Watch *w)
{
    Observer *o = w->observer;
    Watch **link = &w->target->intersection_watches;
    while (*link != w) link = &(*link)->on_target;
    *link = w->on_target;
    Watch *previous = NULL;
    link = &o->targets;
    while (*link != w) { previous = *link; link = &(*link)->next; }
    *link = w->next;
    if (o->tail == w) o->tail = previous;
    if (!o->targets) {
        Observer **slot = &o->script->intersection->active;
        while (*slot != o) slot = &(*slot)->next;
        *slot = o->next;
        o->next = NULL;
    }
    aster_free(o->script->owner, w);
    JS_FreeValueRT(o->script->runtime, o->self);
}

void script_intersection_node_free(ScriptNode *node)
{
    while (node->intersection_watches) remove_watch(node->intersection_watches);
}

void script_intersection_node_mark(JSRuntime *rt, ScriptNode *node, JS_MarkFunc *mark)
{
    for (Watch *w = node->intersection_watches; w; w = w->on_target)
        JS_MarkValue(rt, w->observer->self, mark);
}

static void clear_samples(Observer *o)
{
    while (o->first) {
        Sample *s = o->first;
        o->first = s->next;
        JS_FreeValueRT(o->script->runtime, s->target);
        aster_free(o->script->owner, s);
    }
    o->last = NULL;
}

static void finalize(JSRuntime *rt, JSValue obj)
{
    Observer *o = JS_GetOpaque(obj, observer_class);
    if (!o) return;
    while (o->targets) remove_watch(o->targets);
    clear_samples(o);
    JS_FreeValueRT(rt, o->callback);
    JS_FreeValueRT(rt, o->root);
    JS_FreeValueRT(rt, o->threshold_array);
    aster_free(o->script->owner, o);
}

static void trace(JSRuntime *rt, JSValueConst obj, JS_MarkFunc *mark)
{
    Observer *o = JS_GetOpaque(obj, observer_class);
    if (!o) return;
    JS_MarkValue(rt, o->callback, mark);
    JS_MarkValue(rt, o->root, mark);
    JS_MarkValue(rt, o->threshold_array, mark);
    for (Sample *s = o->first; s; s = s->next) JS_MarkValue(rt, s->target, mark);
}

static int convert_threshold_num(JSContext *ctx, JSValueConst val, double *out)
{
    double x = 0;
    if (JS_ToFloat64(ctx, &x, val) < 0) return -1;
    if (!isfinite(x)) {
        JS_ThrowTypeError(ctx, "Expected a finite threshold");
        return -1;
    }
    if (x < 0.0 || x > 1.0) {
        JS_ThrowRangeError(ctx, "Threshold outside [0,1]");
        return -1;
    }
    if (x == 0.0) x = 0.0;
    *out = x;
    return 0;
}

static int parse_thresholds(JSContext *ctx, JSValueConst val, double **out_vals, size_t *out_count, JSValue *out_array)
{
    *out_vals = NULL;
    *out_count = 0;
    *out_array = JS_UNDEFINED;

    double *vals = NULL;
    size_t count = 0, cap = 0;

    if (!JS_IsUndefined(val)) {
        bool handled_seq = false;
        if (!JS_IsNull(val) && (JS_IsObject(val) || JS_IsFunction(ctx, val))) {
            JSValue global = JS_GetGlobalObject(ctx);
            JSValue sym = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Symbol");
            JSValue it_sym = JS_IsException(sym) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, sym, "iterator");
            JSAtom it_atom = JS_IsException(it_sym) ? JS_ATOM_NULL : JS_ValueToAtom(ctx, it_sym);
            JS_FreeValue(ctx, it_sym);
            JS_FreeValue(ctx, sym);
            JS_FreeValue(ctx, global);
            if (it_atom == JS_ATOM_NULL) return -1;
            JSValue method = JS_GetProperty(ctx, val, it_atom);
            JS_FreeAtom(ctx, it_atom);
            if (JS_IsException(method)) return -1;
            if (!JS_IsUndefined(method) && !JS_IsNull(method)) {
                handled_seq = true;
                if (!JS_IsFunction(ctx, method)) {
                    JS_FreeValue(ctx, method);
                    JS_ThrowTypeError(ctx, "Expected iterable thresholds");
                    return -1;
                }
                JSValue iter = JS_Call(ctx, method, val, 0, NULL);
                JS_FreeValue(ctx, method);
                if (JS_IsException(iter)) return -1;
                if (!JS_IsObject(iter) && !JS_IsFunction(ctx, iter)) {
                    JS_FreeValue(ctx, iter);
                    JS_ThrowTypeError(ctx, "Iterator required");
                    return -1;
                }
                JSValue next = JS_GetPropertyStr(ctx, iter, "next");
                if (JS_IsException(next)) { JS_FreeValue(ctx, iter); return -1; }
                for (;;) {
                    JSValue step = JS_Call(ctx, next, iter, 0, NULL);
                    if (JS_IsException(step)) {
                        js_free(ctx, vals); JS_FreeValue(ctx, next); JS_FreeValue(ctx, iter);
                        return -1;
                    }
                    if (!JS_IsObject(step) && !JS_IsFunction(ctx, step)) {
                        JS_FreeValue(ctx, step); js_free(ctx, vals);
                        JS_FreeValue(ctx, next); JS_FreeValue(ctx, iter);
                        JS_ThrowTypeError(ctx, "Iterator result required");
                        return -1;
                    }
                    JSValue done_v = JS_GetPropertyStr(ctx, step, "done");
                    if (JS_IsException(done_v)) {
                        JS_FreeValue(ctx, step); js_free(ctx, vals);
                        JS_FreeValue(ctx, next); JS_FreeValue(ctx, iter);
                        return -1;
                    }
                    int done = JS_ToBool(ctx, done_v);
                    JS_FreeValue(ctx, done_v);
                    if (done) { JS_FreeValue(ctx, step); break; }
                    JSValue item = JS_GetPropertyStr(ctx, step, "value");
                    JS_FreeValue(ctx, step);
                    if (JS_IsException(item)) {
                        js_free(ctx, vals); JS_FreeValue(ctx, next); JS_FreeValue(ctx, iter);
                        return -1;
                    }
                    double d = 0;
                    int rc = convert_threshold_num(ctx, item, &d);
                    JS_FreeValue(ctx, item);
                    if (rc < 0) {
                        js_free(ctx, vals);
                        JS_FreeValue(ctx, next);
                        script_iterator_close_on_exception(ctx, iter);
                        JS_FreeValue(ctx, iter);
                        return -1;
                    }
                    if (count == cap) {
                        size_t ncap = cap ? cap * 2 : 4;
                        double *nv = js_realloc(ctx, vals, ncap * sizeof(*nv));
                        if (!nv) {
                            js_free(ctx, vals);
                            JS_FreeValue(ctx, next);
                            script_iterator_close_on_exception(ctx, iter);
                            JS_FreeValue(ctx, iter);
                            return -1;
                        }
                        vals = nv;
                        cap = ncap;
                    }
                    vals[count++] = d;
                }
                JS_FreeValue(ctx, next);
                JS_FreeValue(ctx, iter);
            } else {
                JS_FreeValue(ctx, method);
            }
        }
        if (!handled_seq) {
            double d = 0;
            if (convert_threshold_num(ctx, val, &d) < 0) return -1;
            vals = js_malloc(ctx, sizeof(*vals));
            if (!vals) return -1;
            vals[0] = d;
            count = 1;
        }
    }

    if (!count) {
        vals = js_realloc(ctx, vals, sizeof(*vals));
        if (!vals) return -1;
        vals[0] = 0.0;
        count = 1;
    }

    /* Insertion sort ascending */
    for (size_t i = 1; i < count; ++i) {
        double key = vals[i];
        size_t j = i;
        while (j > 0 && vals[j - 1] > key) {
            vals[j] = vals[j - 1];
            --j;
        }
        vals[j] = key;
    }

    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) { js_free(ctx, vals); return -1; }
    for (size_t i = 0; i < count; ++i) {
        if (JS_DefinePropertyValueUint32(ctx, arr, (uint32_t)i, JS_NewFloat64(ctx, vals[i]), JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, arr);
            js_free(ctx, vals);
            return -1;
        }
    }
    if (script_freeze_object(ctx, arr) < 0) {
        JS_FreeValue(ctx, arr);
        js_free(ctx, vals);
        return -1;
    }
    *out_vals = vals;
    *out_count = count;
    *out_array = arr;
    return 0;
}

static JSValue observer_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    JSValue obj = aster_qjs_object_from_constructor(ctx, new_target, observer_class);
    if (JS_IsException(obj)) return obj;

    if (argc < 1 || !JS_IsFunction(ctx, argv[0])) {
        JS_FreeValue(ctx, obj);
        return JS_ThrowTypeError(ctx, "Intersection callback required");
    }

    JSValue root_prop = JS_UNDEFINED, margin_prop = JS_UNDEFINED, scroll_prop = JS_UNDEFINED, thresh_prop = JS_UNDEFINED;
    JSValue margin_str = JS_UNDEFINED, scroll_str = JS_UNDEFINED, thresh_arr = JS_UNDEFINED;
    double *thresh_vals = NULL;
    size_t thresh_count = 0;

    JSValueConst opts = argc > 1 ? argv[1] : JS_UNDEFINED;
    if (!JS_IsUndefined(opts) && !JS_IsNull(opts)) {
        if (!JS_IsObject(opts) && !JS_IsFunction(ctx, opts)) {
            JS_ThrowTypeError(ctx, "Options dictionary required");
            goto fail;
        }
        root_prop = JS_GetPropertyStr(ctx, opts, "root");
        if (JS_IsException(root_prop)) goto fail;
        margin_prop = JS_GetPropertyStr(ctx, opts, "rootMargin");
        if (JS_IsException(margin_prop)) goto fail;
        scroll_prop = JS_GetPropertyStr(ctx, opts, "scrollMargin");
        if (JS_IsException(scroll_prop)) goto fail;
        if (!JS_IsUndefined(margin_prop)) {
            margin_str = JS_ToString(ctx, margin_prop);
            if (JS_IsException(margin_str)) goto fail;
        }
        if (!JS_IsUndefined(scroll_prop)) {
            scroll_str = JS_ToString(ctx, scroll_prop);
            if (JS_IsException(scroll_str)) goto fail;
        }
        thresh_prop = JS_GetPropertyStr(ctx, opts, "threshold");
        if (JS_IsException(thresh_prop)) goto fail;
    }

    if (parse_thresholds(ctx, thresh_prop, &thresh_vals, &thresh_count, &thresh_arr) < 0)
        goto fail;

    JSValue root_val = JS_IsUndefined(root_prop) ? JS_NULL : root_prop;
    if (!JS_IsNull(root_val)) {
        AsterNode *rn = script_node(ctx, root_val);
        if (!rn) goto fail;
        if (rn->type != ASTER_NODE_ELEMENT && rn->type != ASTER_NODE_DOCUMENT) {
            JS_ThrowTypeError(ctx, "Invalid intersection root");
            goto fail;
        }
    }

    AsterScript *s = script_context(ctx);
    DomIntersectionMargin margins[2] = {0};
    for (unsigned i = 0; i < 2; ++i) {
        JSValue s_val = i == 0 ? margin_str : scroll_str;
        const char *str = "0px";
        size_t slen = 3;
        const char *cstr = NULL;
        if (!JS_IsUndefined(s_val)) {
            cstr = JS_ToCStringLen(ctx, &slen, s_val);
            if (!cstr) goto fail;
            str = cstr;
        }
        AsterStatus st = margin(s->owner, str, slen, &margins[i]);
        if (cstr) JS_FreeCString(ctx, cstr);
        if (st != ASTER_OK) {
            if (st == ASTER_INVALID) script_dom_error(ctx, "SyntaxError", "Invalid intersection margin");
            else script_status(ctx, st);
            goto fail;
        }
    }

    if (!thresh_count || (SIZE_MAX - sizeof(Observer)) / thresh_count < sizeof(double)) {
        JS_ThrowOutOfMemory(ctx);
        goto fail;
    }
    if (!s->intersection) {
        State *state = aster_allocate(s->owner, sizeof(*state));
        if (!state) { JS_ThrowOutOfMemory(ctx); goto fail; }
        *state = (State){0};
        s->intersection = state;
    }

    Observer *o = aster_allocate(s->owner, sizeof(*o) + thresh_count * sizeof(double));
    if (!o) { JS_ThrowOutOfMemory(ctx); goto fail; }
    *o = (Observer){
        .script = s,
        .self = obj,
        .callback = JS_DupValue(ctx, argv[0]),
        .root = JS_DupValue(ctx, root_val),
        .threshold_array = thresh_arr,
        .margins = {margins[0], margins[1]},
        .threshold_count = thresh_count,
        .serial = ++s->intersection->serial
    };
    thresh_arr = JS_UNDEFINED;
    memcpy(o->thresholds, thresh_vals, thresh_count * sizeof(double));
    JS_SetOpaque(obj, o);

    js_free(ctx, thresh_vals);
    JS_FreeValue(ctx, thresh_prop);
    JS_FreeValue(ctx, scroll_str);
    JS_FreeValue(ctx, margin_str);
    JS_FreeValue(ctx, scroll_prop);
    JS_FreeValue(ctx, margin_prop);
    JS_FreeValue(ctx, root_prop);
    return obj;

fail:
    js_free(ctx, thresh_vals);
    JS_FreeValue(ctx, thresh_arr);
    JS_FreeValue(ctx, thresh_prop);
    JS_FreeValue(ctx, scroll_str);
    JS_FreeValue(ctx, margin_str);
    JS_FreeValue(ctx, scroll_prop);
    JS_FreeValue(ctx, margin_prop);
    JS_FreeValue(ctx, root_prop);
    JS_FreeValue(ctx, obj);
    return JS_EXCEPTION;
}

static JSValue records(JSContext *ctx, Observer *o)
{
    JSValue array = JS_NewArray(ctx);
    if (JS_IsException(array)) return array;
    uint32_t index = 0;
    for (Sample *s = o->first; s; s = s->next) {
        JSValue entry = new_intersection_entry(ctx, s);
        if (JS_IsException(entry) || JS_DefinePropertyValueUint32(ctx, array, index++, entry, JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, array);
            return JS_EXCEPTION;
        }
    }
    clear_samples(o);
    return array;
}

static JSValue serialize_margin(JSContext *ctx, const DomIntersectionMargin *m)
{
    char buf[256];
    size_t used = 0;
    for (unsigned i = 0; i < 4; ++i) {
        JSValue number = JS_NewFloat64(ctx, m->side[i]);
        const char *s = JS_ToCString(ctx, number);
        JS_FreeValue(ctx, number);
        if (!s) return JS_EXCEPTION;
        int n = snprintf(buf + used, sizeof(buf) - used, "%s%s%s", i ? " " : "", s, m->percentages & (1u << i) ? "%" : "px");
        JS_FreeCString(ctx, s);
        if (n < 0 || (size_t)n >= sizeof(buf) - used) return JS_ThrowRangeError(ctx, "Invalid margin");
        used += (size_t)n;
    }
    return JS_NewStringLen(ctx, buf, used);
}

enum { PROP_ROOT, PROP_ROOT_MARGIN, PROP_SCROLL_MARGIN, PROP_THRESHOLDS };

static JSValue observer_prop_get(JSContext *ctx, JSValueConst self, int prop)
{
    Observer *o = JS_GetOpaque2(ctx, self, observer_class);
    if (!o) return JS_EXCEPTION;
    if (prop == PROP_ROOT) return JS_DupValue(ctx, o->root);
    if (prop == PROP_THRESHOLDS) return JS_DupValue(ctx, o->threshold_array);
    return serialize_margin(ctx, &o->margins[prop == PROP_SCROLL_MARGIN]);
}

enum { OP_OBSERVE, OP_UNOBSERVE, OP_DISCONNECT, OP_RECORDS };

static JSValue observer_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int op)
{
    Observer *o = JS_GetOpaque2(ctx, self, observer_class);
    if (!o) return JS_EXCEPTION;
    if (op == OP_RECORDS) return records(ctx, o);
    if (op == OP_DISCONNECT) { while (o->targets) remove_watch(o->targets); return JS_UNDEFINED; }
    ScriptNode *b = script_binding2(ctx, argc ? argv[0] : JS_UNDEFINED);
    if (!b) return JS_EXCEPTION;
    if (b->node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Expected an Element");
    for (Watch *w = o->targets; w; w = w->next) {
        if (w->target == b) {
            if (op == OP_UNOBSERVE) remove_watch(w);
            return JS_UNDEFINED;
        }
    }
    if (op == OP_UNOBSERVE) return JS_UNDEFINED;
    Watch *w = aster_allocate(o->script->owner, sizeof(*w));
    if (!w) return JS_ThrowOutOfMemory(ctx);
    State *state = o->script->intersection;
    if (!o->targets) {
        Observer **slot = &state->active;
        while (*slot && (*slot)->serial < o->serial) slot = &(*slot)->next;
        o->next = *slot;
        *slot = o;
    }
    *w = (Watch){.observer = o, .target = b, .threshold = SIZE_MAX, .on_target = b->intersection_watches};
    JS_DupValue(ctx, o->self);
    b->intersection_watches = w;
    if (o->tail) o->tail->next = w;
    else o->targets = w;
    o->tail = w;
    state->dirty = true;
    o->script->owner->render_requested = true;
    aster_wake(o->script->owner);
    return JS_UNDEFINED;
}

static void notify(Aster *owner, void *opaque)
{
    AsterScript *s = opaque;
    State *state = s->intersection;
    state->task = 0;
    Observer *batch = state->pending;
    state->pending = state->pending_tail = NULL;
    while (batch) {
        Observer *o = batch;
        batch = o->pending_next;
        o->pending_next = NULL;
        o->pending = false;
        if (o->first && !owner->closed) {
            script_enter(s);
            JSValue list = records(s->context, o);
            JSValue args[] = {list, o->self};
            JSValue result = JS_IsException(list) ? JS_EXCEPTION : JS_Call(s->context, o->callback, o->self, 2, args);
            if (JS_IsException(result)) {
                if (JS_IsException(list)) script_report_exception(s);
                else script_report_uncaught(s, NULL, false);
            }
            JS_FreeValue(s->context, result);
            JS_FreeValue(s->context, list);
            script_leave(s);
            if (!owner->closed) (void)aster_script_checkpoint(s);
        }
        JS_FreeValue(s->context, o->self);
    }
}

static AsterStatus queue(Observer *o, Watch *w, const DomIntersectionGeometry *geometry, double ratio, double time)
{
    AsterScript *s = o->script;
    Sample *record = aster_allocate(s->owner, sizeof(*record));
    if (!record) return ASTER_NOMEM;
    *record = (Sample){.geometry = *geometry, .time = time, .ratio = ratio, .target = JS_DupValue(s->context, w->target->weak)};
    State *state = s->intersection;
    if (!state->task) {
        AsterStatus status = aster_timer_start(s->owner, 0, 0, notify, s, &state->task);
        if (status != ASTER_OK) {
            JS_FreeValue(s->context, record->target);
            aster_free(s->owner, record);
            return status;
        }
    }
    if (o->last) o->last->next = record;
    else o->first = record;
    o->last = record;
    if (!o->pending) {
        o->pending = true;
        JS_DupValue(s->context, o->self);
        if (state->pending_tail) state->pending_tail->pending_next = o;
        else state->pending = o;
        state->pending_tail = o;
    }
    return ASTER_OK;
}

bool script_intersection_due(AsterScript *s)
{
    State *state = s->intersection;
    AsterDocument *d = s->document;
    return state && state->active && d->view_intersection &&
        (state->dirty || state->generation != d->intersection_generation);
}

AsterStatus script_intersection_update(AsterScript *s)
{
    if (!script_intersection_due(s)) return ASTER_OK;
    AsterDocument *d = s->document;
    State *state = s->intersection;
    uint64_t ns = aster_render_now_ns(s->owner);
    double time = ns >= s->time_origin ? (double)(ns - s->time_origin) / 1000000. : 0;
    for (Observer *o = state->active; o; o = o->next) {
        ScriptNode *b = script_binding(s, o->root);
        for (Watch *w = o->targets; w; w = w->next) {
            DomIntersectionGeometry geometry;
            AsterStatus status = d->view_intersection(d->view, b ? b->node : NULL, w->target->node, &o->margins[0], &o->margins[1], &geometry);
            if (status != ASTER_OK) return status;
            double area = geometry.target.width * geometry.target.height;
            double ratio = area ? fmin(1, geometry.intersection.width * geometry.intersection.height / area) : (double)geometry.intersecting;
            size_t low = 0, high = o->threshold_count;
            while (low < high) {
                size_t mid = low + (high - low) / 2;
                if (o->thresholds[mid] > ratio) high = mid;
                else low = mid + 1;
            }
            geometry.intersecting = geometry.intersecting && low != 0;
            if (low == w->threshold && geometry.intersecting == w->intersecting) continue;
            status = queue(o, w, &geometry, ratio, time);
            if (status != ASTER_OK) return status;
            w->threshold = low;
            w->intersecting = geometry.intersecting;
        }
    }
    state->generation = d->intersection_generation;
    state->dirty = false;
    return ASTER_OK;
}

void script_intersection_close(AsterScript *s)
{
    State *state = s->intersection;
    if (state) {
        if (state->task) aster_timer_cancel(s->owner, state->task);
        while (state->active) remove_watch(state->active->targets);
        while (state->pending) {
            Observer *o = state->pending;
            state->pending = o->pending_next;
            o->pending = false;
            clear_samples(o);
            JS_FreeValue(s->context, o->self);
        }
        aster_free(s->owner, state);
        s->intersection = NULL;
    }
}

int script_intersection_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&observer_class);
    JS_NewClassID(&entry_class);
    JSClassDef obs_cls = {.class_name = "IntersectionObserver", .gc_mark = trace, .finalizer = finalize};
    JSClassDef ent_cls = {.class_name = "IntersectionObserverEntry", .gc_mark = entry_trace, .finalizer = entry_finalize};
    if (script_ensure_class(s->runtime, observer_class, &obs_cls) < 0 ||
        script_ensure_class(s->runtime, entry_class, &ent_cls) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue obs_proto = JS_NewObject(ctx);
    JSValue obs_ctor = JS_NewCFunction2(ctx, observer_ctor, "IntersectionObserver", 1, JS_CFUNC_constructor, 0);
    JSValue ent_proto = JS_NewObject(ctx);
    JSValue ent_ctor = JS_NewCFunction2(ctx, illegal_ctor, "IntersectionObserverEntry", 0, JS_CFUNC_constructor, 0);
    int rc = -1;

    if (JS_IsException(global) || JS_IsException(obs_proto) || JS_IsException(obs_ctor) ||
        JS_IsException(ent_proto) || JS_IsException(ent_ctor))
        goto done;

    static const JSCFunctionListEntry obs_members[] = {
        SCRIPT_IDL_GETTER_MAGIC("root", observer_prop_get, PROP_ROOT),
        SCRIPT_IDL_GETTER_MAGIC("rootMargin", observer_prop_get, PROP_ROOT_MARGIN),
        SCRIPT_IDL_GETTER_MAGIC("scrollMargin", observer_prop_get, PROP_SCROLL_MARGIN),
        SCRIPT_IDL_GETTER_MAGIC("thresholds", observer_prop_get, PROP_THRESHOLDS),
        SCRIPT_IDL_METHOD_MAGIC("observe", 1, observer_method, OP_OBSERVE),
        SCRIPT_IDL_METHOD_MAGIC("unobserve", 1, observer_method, OP_UNOBSERVE),
        SCRIPT_IDL_METHOD_MAGIC("disconnect", 0, observer_method, OP_DISCONNECT),
        SCRIPT_IDL_METHOD_MAGIC("takeRecords", 0, observer_method, OP_RECORDS),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "IntersectionObserver", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry ent_members[] = {
        SCRIPT_IDL_GETTER_MAGIC("time", entry_get, 0),
        SCRIPT_IDL_GETTER_MAGIC("target", entry_get, 1),
        SCRIPT_IDL_GETTER_MAGIC("rootBounds", entry_get, 2),
        SCRIPT_IDL_GETTER_MAGIC("boundingClientRect", entry_get, 3),
        SCRIPT_IDL_GETTER_MAGIC("intersectionRect", entry_get, 4),
        SCRIPT_IDL_GETTER_MAGIC("isIntersecting", entry_get, 5),
        SCRIPT_IDL_GETTER_MAGIC("intersectionRatio", entry_get, 6),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "IntersectionObserverEntry", JS_PROP_CONFIGURABLE)
    };

    if (JS_SetPropertyFunctionList(ctx, obs_proto, obs_members, sizeof(obs_members) / sizeof(*obs_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, ent_proto, ent_members, sizeof(ent_members) / sizeof(*ent_members)) < 0 ||
        JS_SetConstructor(ctx, obs_ctor, obs_proto) < 0 ||
        JS_SetConstructor(ctx, ent_ctor, ent_proto) < 0)
        goto done;

    JS_SetClassProto(ctx, observer_class, JS_DupValue(ctx, obs_proto));
    JS_SetClassProto(ctx, entry_class, JS_DupValue(ctx, ent_proto));

    if (JS_DefinePropertyValueStr(ctx, global, "IntersectionObserver", JS_DupValue(ctx, obs_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "IntersectionObserverEntry", JS_DupValue(ctx, ent_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;
    rc = 0;

done:
    JS_FreeValue(ctx, ent_ctor);
    JS_FreeValue(ctx, ent_proto);
    JS_FreeValue(ctx, obs_ctor);
    JS_FreeValue(ctx, obs_proto);
    JS_FreeValue(ctx, global);
    return rc;
}
