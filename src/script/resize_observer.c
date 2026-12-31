/* Aster | Post-layout resize observations & native C11 Web IDL bindings | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include <string.h>

typedef struct {
    double inline_size, block_size;
} ScriptResizeSize;

typedef struct {
    JSValue target, rect, content, border, device;
} ScriptResizeEntry;

typedef struct ResizeObserver ResizeObserver;
typedef struct ResizeWatch {
    struct ResizeWatch *next, *on_target;
    ResizeObserver *observer;
    ScriptNode *target;
    uint64_t serial;
    double last[2];
    unsigned box;
} ResizeWatch;

struct ResizeObserver {
    AsterScript *script;
    ResizeObserver *next;
    JSValue self, callback;
    uint64_t serial;
    ResizeWatch *targets, *tail;
};

/* Only an active delivery holds the targets strongly. User callbacks may
 * unobserve, disconnect, release JS wrappers, or register more targets. */
typedef struct ResizeSample {
    struct ResizeSample *next;
    JSValue target;
    uint64_t serial;
    size_t depth;
    double values[8];
} ResizeSample;

typedef struct ResizeBatch {
    struct ResizeBatch *next;
    JSValue observer;
    ResizeSample *first, *last;
} ResizeBatch;

typedef struct ResizeState {
    ResizeObserver *observers;
    ResizeBatch *batch, *tail;
    uint64_t serial, generation, retry;
    size_t depth, shallowest;
    bool dirty, round;
} ResizeState;

static JSClassID resize_id, resize_entry_id, resize_size_id;

static JSValue illegal_ctor(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

/* ResizeObserverSize */
static void size_finalize(JSRuntime *rt, JSValue val)
{
    js_free_rt(rt, JS_GetOpaque(val, resize_size_id));
}

static JSValue size_get(JSContext *ctx, JSValueConst self, int block)
{
    ScriptResizeSize *sz = JS_GetOpaque(self, resize_size_id);
    if (!sz) return JS_ThrowTypeError(ctx, "Illegal ResizeObserverSize receiver");
    return JS_NewFloat64(ctx, block ? sz->block_size : sz->inline_size);
}

static JSValue make_frozen_sizes(JSContext *ctx, double w, double h)
{
    JSValue obj = JS_NewObjectClass(ctx, resize_size_id);
    if (JS_IsException(obj)) return obj;
    ScriptResizeSize *sz = js_malloc(ctx, sizeof(*sz));
    if (!sz) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *sz = (ScriptResizeSize){w, h};
    JS_SetOpaque(obj, sz);

    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) { JS_FreeValue(ctx, obj); return arr; }
    if (JS_DefinePropertyValueUint32(ctx, arr, 0, obj, JS_PROP_C_W_E) < 0 ||
        script_freeze_object(ctx, arr) < 0) {
        JS_FreeValue(ctx, arr);
        return JS_EXCEPTION;
    }
    return arr;
}

/* ResizeObserverEntry */
static void entry_finalize(JSRuntime *rt, JSValue val)
{
    ScriptResizeEntry *e = JS_GetOpaque(val, resize_entry_id);
    if (!e) return;
    JS_FreeValueRT(rt, e->target);
    JS_FreeValueRT(rt, e->rect);
    JS_FreeValueRT(rt, e->content);
    JS_FreeValueRT(rt, e->border);
    JS_FreeValueRT(rt, e->device);
    js_free_rt(rt, e);
}

static void entry_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    ScriptResizeEntry *e = JS_GetOpaque(val, resize_entry_id);
    if (!e) return;
    JS_MarkValue(rt, e->target, mark);
    JS_MarkValue(rt, e->rect, mark);
    JS_MarkValue(rt, e->content, mark);
    JS_MarkValue(rt, e->border, mark);
    JS_MarkValue(rt, e->device, mark);
}

static JSValue entry_get(JSContext *ctx, JSValueConst self, int field)
{
    ScriptResizeEntry *e = JS_GetOpaque(self, resize_entry_id);
    if (!e) return JS_ThrowTypeError(ctx, "Illegal ResizeObserverEntry receiver");
    switch (field) {
    case 0: return JS_DupValue(ctx, e->target);
    case 1: return JS_DupValue(ctx, e->rect);
    case 2: return JS_DupValue(ctx, e->content);
    case 3: return JS_DupValue(ctx, e->border);
    default: return JS_DupValue(ctx, e->device);
    }
}

static JSValue new_resize_entry(JSContext *ctx, JSValueConst target, const double v[8])
{
    JSValue obj = JS_NewObjectClass(ctx, resize_entry_id);
    if (JS_IsException(obj)) return obj;
    ScriptResizeEntry *e = js_malloc(ctx, sizeof(*e));
    if (!e) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *e = (ScriptResizeEntry){
        .target = JS_DupValue(ctx, target),
        .rect = script_new_dom_rect_ro(ctx, v[0], v[1], v[2], v[3]),
        .content = make_frozen_sizes(ctx, v[2], v[3]),
        .border = make_frozen_sizes(ctx, v[4], v[5]),
        .device = make_frozen_sizes(ctx, v[6], v[7])
    };
    JS_SetOpaque(obj, e);
    if (JS_IsException(e->rect) || JS_IsException(e->content) ||
        JS_IsException(e->border) || JS_IsException(e->device)) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

/* ResizeObserver */
static void remove_watch(ResizeWatch *watch)
{
    ResizeObserver *o = watch->observer;
    ResizeWatch **node_link = &watch->target->resize_watches;
    while (*node_link != watch) node_link = &(*node_link)->on_target;
    *node_link = watch->on_target;
    ResizeWatch *prev = NULL, **link = &o->targets;
    while (*link != watch) { prev = *link; link = &(*link)->next; }
    *link = watch->next;
    if (o->tail == watch) o->tail = prev;
    if (!o->targets) {
        ResizeObserver **slot = &o->script->resize->observers;
        while (*slot != o) slot = &(*slot)->next;
        *slot = o->next;
        o->next = NULL;
    }
    aster_free(o->script->owner, watch);
    JS_FreeValueRT(o->script->runtime, o->self);
}

void script_resize_node_free(ScriptNode *node)
{
    while (node->resize_watches) remove_watch(node->resize_watches);
}

void script_resize_node_mark(JSRuntime *rt, ScriptNode *node, JS_MarkFunc *mark)
{
    for (ResizeWatch *w = node->resize_watches; w; w = w->on_target)
        JS_MarkValue(rt, w->observer->self, mark);
}

static void finalize(JSRuntime *rt, JSValue value)
{
    ResizeObserver *o = JS_GetOpaque(value, resize_id);
    if (!o) return;
    while (o->targets) remove_watch(o->targets);
    JS_FreeValueRT(rt, o->callback);
    aster_free(o->script->owner, o);
}

static void mark_callback(JSRuntime *rt, JSValueConst value, JS_MarkFunc *mark)
{
    ResizeObserver *o = JS_GetOpaque(value, resize_id);
    if (o) JS_MarkValue(rt, o->callback, mark);
}

static JSValue resize_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    if (argc < 1 || !JS_IsFunction(ctx, argv[0]))
        return JS_ThrowTypeError(ctx, "Resize callback required");
    AsterScript *s = script_context(ctx);
    if (!s->resize) {
        s->resize = aster_allocate(s->owner, sizeof(*s->resize));
        if (!s->resize) return JS_ThrowOutOfMemory(ctx);
        *s->resize = (ResizeState){0};
    }
    JSValue obj = aster_qjs_object_from_constructor(ctx, new_target, resize_id);
    if (JS_IsException(obj)) return obj;
    ResizeObserver *o = aster_allocate(s->owner, sizeof(*o));
    if (!o) { JS_FreeValue(ctx, obj); return JS_ThrowOutOfMemory(ctx); }
    *o = (ResizeObserver){
        .script = s,
        .self = obj,
        .callback = JS_DupValue(ctx, argv[0]),
        .serial = ++s->resize->serial
    };
    JS_SetOpaque(obj, o);
    return obj;
}

static ResizeWatch *registration(ResizeObserver *o, ScriptNode *target)
{
    for (ResizeWatch *w = target->resize_watches; w; w = w->on_target)
        if (w->observer == o) return w;
    return NULL;
}

static JSValue resize_observe(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ResizeObserver *o = JS_GetOpaque2(ctx, self, resize_id);
    if (!o) return JS_EXCEPTION;
    ScriptNode *b = script_binding2(ctx, argc ? argv[0] : JS_UNDEFINED);
    if (!b) return JS_EXCEPTION;
    if (b->node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Element required");

    unsigned box = 0;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && !JS_IsNull(argv[1])) {
        JSValueConst opts = argv[1];
        if (!JS_IsObject(opts) && !JS_IsFunction(ctx, opts))
            return JS_ThrowTypeError(ctx, "Dictionary required");
        JSValue val = JS_GetPropertyStr(ctx, opts, "box");
        if (JS_IsException(val)) return JS_EXCEPTION;
        if (!JS_IsUndefined(val)) {
            size_t len = 0;
            const char *str = JS_ToCStringLen(ctx, &len, val);
            JS_FreeValue(ctx, val);
            if (!str) return JS_EXCEPTION;
            int idx = (len == 11 && !memcmp(str, "content-box", 11)) ? 0 :
                      (len == 10 && !memcmp(str, "border-box", 10)) ? 1 :
                      (len == 24 && !memcmp(str, "device-pixel-content-box", 24)) ? 2 : -1;
            JS_FreeCString(ctx, str);
            if (idx < 0) return JS_ThrowTypeError(ctx, "Unknown observed box");
            box = (unsigned)idx;
        }
    }

    AsterScript *s = o->script;
    ResizeWatch *old = registration(o, b);
    if (old && old->box == box) return JS_UNDEFINED;
    ResizeWatch *w = aster_allocate(s->owner, sizeof(*w));
    if (!w) return JS_ThrowOutOfMemory(ctx);
    if (old) remove_watch(old);
    if (!o->targets) {
        ResizeObserver **slot = &s->resize->observers;
        while (*slot && (*slot)->serial < o->serial) slot = &(*slot)->next;
        o->next = *slot;
        *slot = o;
    }
    *w = (ResizeWatch){
        .observer = o, .target = b, .serial = ++s->resize->serial,
        .box = box, .last = {-1, -1}, .on_target = b->resize_watches
    };
    JS_DupValue(ctx, o->self);
    b->resize_watches = w;
    if (o->tail) o->tail->next = w;
    else o->targets = w;
    o->tail = w;
    s->resize->dirty = true;
    s->owner->render_requested = true;
    aster_wake(s->owner);
    return JS_UNDEFINED;
}

static JSValue resize_unobserve(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    ResizeObserver *o = JS_GetOpaque2(ctx, self, resize_id);
    if (!o) return JS_EXCEPTION;
    ScriptNode *b = script_binding2(ctx, argc ? argv[0] : JS_UNDEFINED);
    if (!b) return JS_EXCEPTION;
    if (b->node->type != ASTER_NODE_ELEMENT) return JS_ThrowTypeError(ctx, "Element required");
    ResizeWatch *old = registration(o, b);
    if (old) remove_watch(old);
    return JS_UNDEFINED;
}

static JSValue resize_disconnect(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    ResizeObserver *o = JS_GetOpaque2(ctx, self, resize_id);
    if (!o) return JS_EXCEPTION;
    while (o->targets) remove_watch(o->targets);
    return JS_UNDEFINED;
}

static void release_batch(AsterScript *s, ResizeBatch *batch)
{
    while (batch->first) {
        ResizeSample *sample = batch->first;
        batch->first = sample->next;
        JS_FreeValue(s->context, sample->target);
        aster_free(s->owner, sample);
    }
    JS_FreeValue(s->context, batch->observer);
    aster_free(s->owner, batch);
}

static void clear_batches(AsterScript *s)
{
    ResizeState *r = s->resize;
    while (r->batch) { ResizeBatch *b = r->batch; r->batch = b->next; release_batch(s, b); }
    r->tail = NULL;
}

static AsterStatus gather(AsterScript *s, bool *skipped)
{
    ResizeState *r = s->resize;
    for (ResizeObserver *o = r->observers; o; o = o->next) {
        ResizeBatch *batch = NULL;
        for (ResizeWatch *w = o->targets; w; w = w->next) {
            double values[8] = {0};
            AsterNode *target = w->target->node;
            AsterDocument *doc = target->document;
            if (doc->view_resize_box) {
                AsterStatus st = doc->view_resize_box(doc->view, target, values);
                if (st != ASTER_OK) return st;
            }
            const double *size = values + 2 + w->box * 2;
            if (size[0] == w->last[0] && size[1] == w->last[1]) continue;
            size_t depth = 0;
            AsterNode *root = target;
            for (AsterNode *p = target; p; p = p->parent ? p->parent : dom_shadow_host(p)) { ++depth; root = p; }
            bool connected = (root && root->type == ASTER_NODE_DOCUMENT);
            if (!connected) depth = SIZE_MAX;
            if (connected && depth <= r->depth) { *skipped = true; continue; }
            if (!batch) {
                batch = aster_allocate(s->owner, sizeof(*batch));
                if (!batch) return ASTER_NOMEM;
                *batch = (ResizeBatch){.observer = JS_DupValue(s->context, o->self)};
                if (r->tail) r->tail->next = batch;
                else r->batch = batch;
                r->tail = batch;
            }
            ResizeSample *sample = aster_allocate(s->owner, sizeof(*sample));
            if (!sample) return ASTER_NOMEM;
            *sample = (ResizeSample){.target = JS_DupValue(s->context, w->target->weak), .serial = w->serial, .depth = depth};
            memcpy(sample->values, values, sizeof(values));
            if (batch->last) batch->last->next = sample;
            else batch->first = sample;
            batch->last = sample;
        }
    }
    return ASTER_OK;
}

static AsterStatus broadcast(AsterScript *s, ResizeBatch *batch, size_t *shallowest)
{
    JSContext *ctx = s->context;
    ResizeObserver *o = JS_GetOpaque(batch->observer, resize_id);
    JSValue entries = JS_NewArray(ctx);
    uint32_t count = 0;
    if (JS_IsException(entries)) return ASTER_NOMEM;
    for (ResizeSample *p = batch->first; p; p = p->next) {
        ScriptNode *target = script_binding(s, p->target);
        ResizeWatch *w = registration(o, target);
        if (!w || w->serial != p->serial) continue;
        JSValue entry = new_resize_entry(ctx, p->target, p->values);
        if (JS_IsException(entry) || JS_DefinePropertyValueUint32(ctx, entries, count++, entry, JS_PROP_C_W_E) < 0) {
            if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, entries);
            return ASTER_NOMEM;
        }
    }
    AsterStatus status = ASTER_OK;
    if (count) {
        for (ResizeSample *p = batch->first; p; p = p->next) {
            ResizeWatch *w = registration(o, script_binding(s, p->target));
            if (!w || w->serial != p->serial) continue;
            memcpy(w->last, p->values + 2 + w->box * 2, sizeof(w->last));
            if (p->depth < *shallowest) *shallowest = p->depth;
        }
        JSValue args[] = {entries, batch->observer};
        uint64_t failures = s->owner->memory.allocation_failures;
        JSValue result = JS_Call(ctx, o->callback, batch->observer, 2, args);
        if (JS_IsException(result)) {
            if (s->owner->memory.allocation_failures != failures) status = ASTER_NOMEM;
            else if (s->interrupted) status = ASTER_LIMIT;
            script_report_uncaught(s, NULL, false);
        }
        JS_FreeValue(ctx, result);
    }
    JS_FreeValue(ctx, entries);
    return status;
}

static AsterStatus loop_error(AsterScript *s)
{
    static const char message[] = "ResizeObserver loop completed with undelivered notifications.";
    JSContext *ctx = s->context;
    JSValue msg_val = JS_NewStringLen(ctx, message, sizeof(message) - 1);
    JSValue event = JS_IsException(msg_val) ? JS_EXCEPTION :
        script_new_error_event(s, JS_NULL, msg_val, JS_UNDEFINED, 0, 0);
    JS_FreeValue(ctx, msg_val);
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue result = JS_IsException(event) ? JS_EXCEPTION : script_dispatch(s, global, event, true, true);
    bool ok = !JS_IsException(result);
    if (ok && JS_ToBool(ctx, result))
        script_log(s, true, message, sizeof(message) - 1);
    JS_FreeValue(ctx, result);
    JS_FreeValue(ctx, global);
    JS_FreeValue(ctx, event);
    if (!ok) script_report_exception(s);
    return ASTER_OK;
}

AsterStatus script_resize_deliver(AsterScript *s, size_t *remaining, bool *complete)
{
    ResizeState *r = s->resize;
    AsterDocument *d = s->document;
    if (!r || !d->view || (!r->observers && !r->round)) return ASTER_OK;
    uint64_t now = aster_render_now_ns(s->owner);
    if (r->retry && now < r->retry && !s->ran_frame_callbacks) return ASTER_OK;
    if (!r->round && !r->dirty && r->generation == d->resize_generation) return ASTER_OK;
    AsterStatus status = ASTER_OK;
    for (;;) {
        if (r->round && !r->batch) {
            r->round = false;
            r->depth = r->shallowest;
            status = d->view_flush(d->view, true);
            if (status != ASTER_OK) break;
        }
        if (!r->round) {
            if (!*remaining) { *complete = false; return ASTER_OK; }
            bool skipped = false;
            r->dirty = false; r->retry = 0; r->generation = d->resize_generation;
            status = gather(s, &skipped);
            if (status != ASTER_OK) break;
            if (!r->batch) {
                r->depth = 0;
                if (skipped) {
                    uint64_t interval = aster_get_js_frame_interval_ns(s->owner);
                    r->retry = (interval == UINT64_MAX || UINT64_MAX - now < interval) ? UINT64_MAX : now + interval;
                    r->dirty = true;
                    script_enter(s); status = loop_error(s); script_leave(s);
                }
                return status;
            }
            r->shallowest = SIZE_MAX;
            r->round = true;
        }
        if (!*remaining) { *complete = false; return ASTER_OK; }
        ResizeBatch *b = r->batch;
        r->batch = b->next;
        if (!r->batch) r->tail = NULL;
        --*remaining;
        if (s->owner->turn_ctx) ++s->owner->turn_ctx->tasks_run;
        script_enter(s); status = broadcast(s, b, &r->shallowest); script_leave(s);
        release_batch(s, b);
        if (status == ASTER_OK && !s->owner->closed) status = script_checkpoint_turn(s);
        if (status == ASTER_INVALID) status = ASTER_OK;
        if (status != ASTER_OK || s->owner->closed) break;
        if (!r->batch) {
            r->round = false;
            r->depth = r->shallowest;
            status = d->view_flush(d->view, true);
            if (status != ASTER_OK) break;
            bool skipped = false;
            r->dirty = false; r->retry = 0; r->generation = d->resize_generation;
            status = gather(s, &skipped);
            if (status != ASTER_OK) break;
            if (!r->batch) {
                r->depth = 0;
                if (skipped) {
                    uint64_t interval = aster_get_js_frame_interval_ns(s->owner);
                    r->retry = (interval == UINT64_MAX || UINT64_MAX - now < interval) ? UINT64_MAX : now + interval;
                    r->dirty = true;
                    script_enter(s); status = loop_error(s); script_leave(s);
                }
                return status;
            }
            r->shallowest = SIZE_MAX;
            r->round = true;
        }
        if (aster_turn_budget_exhausted(s->owner)) { *complete = false; return ASTER_OK; }
    }
    clear_batches(s);
    r->round = false; r->depth = 0; r->dirty = true;
    return s->owner->closed ? ASTER_CLOSED : status;
}

uint64_t script_resize_delay(AsterScript *s)
{
    ResizeState *r = s->resize;
    if (!s->document->view || !r || !r->observers) return UINT64_MAX;
    if (r->retry) {
        if (r->retry == UINT64_MAX) return UINT64_MAX;
        uint64_t now = aster_now_ns(s->owner);
        return r->retry > now ? r->retry - now : 0;
    }
    if (!r->dirty && r->generation == s->document->resize_generation) return UINT64_MAX;
    uint64_t frames = s->frames ? aster_js_frame_delay_ns(s->owner) : 0;
    return frames == UINT64_MAX ? 0 : frames;
}

void script_resize_close(AsterScript *s)
{
    ResizeState *r = s->resize;
    if (r) {
        clear_batches(s);
        while (r->observers) remove_watch(r->observers->targets);
        aster_free(s->owner, r);
        s->resize = NULL;
    }
}

int script_resize_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    JS_NewClassID(&resize_id);
    JS_NewClassID(&resize_entry_id);
    JS_NewClassID(&resize_size_id);
    JSClassDef obs_cls = {.class_name = "ResizeObserver", .gc_mark = mark_callback, .finalizer = finalize};
    JSClassDef ent_cls = {.class_name = "ResizeObserverEntry", .gc_mark = entry_mark, .finalizer = entry_finalize};
    JSClassDef sz_cls = {.class_name = "ResizeObserverSize", .finalizer = size_finalize};
    if (script_ensure_class(s->runtime, resize_id, &obs_cls) < 0 ||
        script_ensure_class(s->runtime, resize_entry_id, &ent_cls) < 0 ||
        script_ensure_class(s->runtime, resize_size_id, &sz_cls) < 0)
        return -1;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue obs_proto = JS_NewObject(ctx);
    JSValue obs_ctor = JS_NewCFunction2(ctx, resize_ctor, "ResizeObserver", 1, JS_CFUNC_constructor, 0);
    JSValue ent_proto = JS_NewObject(ctx);
    JSValue ent_ctor = JS_NewCFunction2(ctx, illegal_ctor, "ResizeObserverEntry", 0, JS_CFUNC_constructor, 0);
    JSValue sz_proto = JS_NewObject(ctx);
    JSValue sz_ctor = JS_NewCFunction2(ctx, illegal_ctor, "ResizeObserverSize", 0, JS_CFUNC_constructor, 0);
    int rc = -1;

    if (JS_IsException(global) || JS_IsException(obs_proto) || JS_IsException(obs_ctor) ||
        JS_IsException(ent_proto) || JS_IsException(ent_ctor) ||
        JS_IsException(sz_proto) || JS_IsException(sz_ctor))
        goto done;

    static const JSCFunctionListEntry obs_members[] = {
        SCRIPT_IDL_METHOD("observe", 1, resize_observe),
        SCRIPT_IDL_METHOD("unobserve", 1, resize_unobserve),
        SCRIPT_IDL_METHOD("disconnect", 0, resize_disconnect),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "ResizeObserver", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry ent_members[] = {
        SCRIPT_IDL_GETTER_MAGIC("target", entry_get, 0),
        SCRIPT_IDL_GETTER_MAGIC("contentRect", entry_get, 1),
        SCRIPT_IDL_GETTER_MAGIC("contentBoxSize", entry_get, 2),
        SCRIPT_IDL_GETTER_MAGIC("borderBoxSize", entry_get, 3),
        SCRIPT_IDL_GETTER_MAGIC("devicePixelContentBoxSize", entry_get, 4),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "ResizeObserverEntry", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry sz_members[] = {
        SCRIPT_IDL_GETTER_MAGIC("inlineSize", size_get, 0),
        SCRIPT_IDL_GETTER_MAGIC("blockSize", size_get, 1),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "ResizeObserverSize", JS_PROP_CONFIGURABLE)
    };

    if (JS_SetPropertyFunctionList(ctx, obs_proto, obs_members, sizeof(obs_members) / sizeof(*obs_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, ent_proto, ent_members, sizeof(ent_members) / sizeof(*ent_members)) < 0 ||
        JS_SetPropertyFunctionList(ctx, sz_proto, sz_members, sizeof(sz_members) / sizeof(*sz_members)) < 0 ||
        JS_SetConstructor(ctx, obs_ctor, obs_proto) < 0 ||
        JS_SetConstructor(ctx, ent_ctor, ent_proto) < 0 ||
        JS_SetConstructor(ctx, sz_ctor, sz_proto) < 0)
        goto done;

    JS_SetClassProto(ctx, resize_id, JS_DupValue(ctx, obs_proto));
    JS_SetClassProto(ctx, resize_entry_id, JS_DupValue(ctx, ent_proto));
    JS_SetClassProto(ctx, resize_size_id, JS_DupValue(ctx, sz_proto));

    if (JS_DefinePropertyValueStr(ctx, global, "ResizeObserver", JS_DupValue(ctx, obs_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "ResizeObserverEntry", JS_DupValue(ctx, ent_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "ResizeObserverSize", JS_DupValue(ctx, sz_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0)
        goto done;
    rc = 0;

done:
    JS_FreeValue(ctx, sz_ctor);
    JS_FreeValue(ctx, sz_proto);
    JS_FreeValue(ctx, ent_ctor);
    JS_FreeValue(ctx, ent_proto);
    JS_FreeValue(ctx, obs_ctor);
    JS_FreeValue(ctx, obs_proto);
    JS_FreeValue(ctx, global);
    return rc;
}
