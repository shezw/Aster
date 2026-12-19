/*
 * Aster | A S T E R
 * QuickJS native bindings for aster.emb & parameterized AsterRing | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "script_internal.h"
#include "aster/emb.h"
#include "aster/emb_config.h"
#include "emb_bytecode.inc"
#include <math.h>
#include <string.h>

typedef struct ScriptEmb ScriptEmb;
typedef struct EmbJSHandle EmbJSHandle;
typedef struct EmbJSRequest EmbJSRequest;
typedef struct EmbJSSub EmbJSSub;
typedef struct EmbJSRing EmbJSRing;

struct ScriptEmb {
    AsterScript *script;
    JSClassID class_id;
    EmbJSHandle *handles;
    EmbJSRequest *requests;
    EmbJSSub *subs;
    EmbJSRing *rings;
};

struct EmbJSHandle {
    EmbJSHandle *next;
    ScriptEmb *service;
    AsterEmbHandle *native;
    JSValue weak;
};

struct EmbJSRequest {
    EmbJSRequest *next;
    ScriptEmb *service;
    uint64_t id;
    JSValue resolve;
    JSValue reject;
};

struct EmbJSSub {
    EmbJSSub *next;
    ScriptEmb *service;
    EmbJSHandle *handle;
    uint64_t id;
    JSValue callback;
};

struct EmbJSRing {
    EmbJSRing *next;
    ScriptEmb *service;
    EmbJSHandle *handle;
    uint64_t id;
    JSValue callback; /* optional watermark callback */
};

static JSClassID emb_handle_class_id;

/* --- Error helpers --- */

static JSValue make_emb_error(JSContext *ctx, const AsterEmbError *err)
{
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    const char *code = aster_emb_error_code_string(err ? err->code : ASTER_EMB_ERR_INTERNAL);
    const char *msg = (err && err->message[0]) ? err->message : code;
    if (JS_SetPropertyStr(ctx, o, "code", JS_NewString(ctx, code)) < 0 ||
        JS_SetPropertyStr(ctx, o, "message", JS_NewString(ctx, msg)) < 0 ||
        JS_SetPropertyStr(ctx, o, "nativeCode", JS_NewInt32(ctx, err ? err->native_code : 0)) < 0) {
        JS_FreeValue(ctx, o);
        return JS_EXCEPTION;
    }
    return o;
}

static JSValue throw_emb_error(JSContext *ctx, const AsterEmbError *err)
{
    JSValue o = make_emb_error(ctx, err);
    return JS_IsException(o) ? o : JS_Throw(ctx, o);
}

static JSValue throw_emb_status(JSContext *ctx, AsterStatus st, const char *msg)
{
    AsterEmbError err;
    aster_emb_error_set(&err, aster_emb_error_from_status(st), 0, msg ? msg : aster_status_string(st));
    return throw_emb_error(ctx, &err);
}

/* --- Bidirectional AsterEmbValue <-> JSValue conversion --- */

static JSValue emb_val_to_js(JSContext *ctx, const AsterEmbValue *v, unsigned depth)
{
    if (!v || depth > 16u) return JS_NULL;
    switch (v->type) {
    case ASTER_EMB_VAL_NULL:   return JS_NULL;
    case ASTER_EMB_VAL_BOOL:   return JS_NewBool(ctx, v->as.b);
    case ASTER_EMB_VAL_INT64:  return JS_NewInt64(ctx, v->as.i64);
    case ASTER_EMB_VAL_UINT64: return JS_NewFloat64(ctx, (double)v->as.u64);
    case ASTER_EMB_VAL_DOUBLE: return JS_NewFloat64(ctx, v->as.f64);
    case ASTER_EMB_VAL_RING:   return JS_NewFloat64(ctx, (double)v->as.ring_id);
    case ASTER_EMB_VAL_STRING:
        return JS_NewStringLen(ctx, v->as.str.data ? v->as.str.data : "", v->as.str.len);
    case ASTER_EMB_VAL_BYTES: {
        JSValue len_arg = JS_NewUint32(ctx, (uint32_t)v->as.bytes.len);
        JSValue ta = JS_NewTypedArray(ctx, 1, &len_arg, JS_TYPED_ARRAY_UINT8);
        JS_FreeValue(ctx, len_arg);
        if (JS_IsException(ta)) return ta;
        if (v->as.bytes.len > 0u && v->as.bytes.data) {
            size_t boff = 0, blen = 0, bpe = 0, ab_sz = 0;
            JSValue ab = JS_GetTypedArrayBuffer(ctx, ta, &boff, &blen, &bpe);
            if (!JS_IsException(ab)) {
                uint8_t *dst = JS_GetArrayBuffer(ctx, &ab_sz, ab);
                if (dst && boff + v->as.bytes.len <= ab_sz) {
                    memcpy(dst + boff, v->as.bytes.data, v->as.bytes.len);
                }
                JS_FreeValue(ctx, ab);
            }
        }
        return ta;
    }
    case ASTER_EMB_VAL_ARRAY: {
        JSValue arr = JS_NewArray(ctx);
        if (JS_IsException(arr)) return arr;
        for (size_t i = 0; i < v->as.arr.count; ++i) {
            JSValue item = emb_val_to_js(ctx, &v->as.arr.items[i], depth + 1u);
            if (JS_IsException(item) || JS_SetPropertyUint32(ctx, arr, (uint32_t)i, item) < 0) {
                JS_FreeValue(ctx, arr);
                return JS_EXCEPTION;
            }
        }
        return arr;
    }
    case ASTER_EMB_VAL_OBJECT: {
        JSValue obj = JS_NewObject(ctx);
        if (JS_IsException(obj)) return obj;
        for (size_t i = 0; i < v->as.obj.count; ++i) {
            const char *k = v->as.obj.fields[i].key;
            if (!k) continue;
            JSValue fv = emb_val_to_js(ctx, &v->as.obj.fields[i].value, depth + 1u);
            if (JS_IsException(fv) || JS_SetPropertyStr(ctx, obj, k, fv) < 0) {
                JS_FreeValue(ctx, obj);
                return JS_EXCEPTION;
            }
        }
        return obj;
    }
    default:
        return JS_NULL;
    }
}

static bool js_to_emb_val(JSContext *ctx, Aster *a, JSValueConst val,
                          AsterEmbValue *out, unsigned depth)
{
    *out = aster_emb_val_null();
    if (depth > 12u) return false;
    if (JS_IsNull(val) || JS_IsUndefined(val)) return true;
    if (JS_IsBool(val)) {
        *out = aster_emb_val_bool(JS_ToBool(ctx, val) != 0);
        return true;
    }
    if (JS_IsNumber(val)) {
        double d = 0.0;
        if (JS_ToFloat64(ctx, &d, val) < 0) return false;
        if (isfinite(d) && floor(d) == d && d >= -9007199254740991.0 && d <= 9007199254740991.0) {
            if (d >= 0.0) *out = aster_emb_val_u64((uint64_t)d);
            else *out = aster_emb_val_i64((int64_t)d);
        } else {
            *out = aster_emb_val_f64(d);
        }
        return true;
    }
    if (JS_IsString(val)) {
        size_t len = 0;
        const char *s = JS_ToCStringLen(ctx, &len, val);
        if (!s) return false;
        char *copy = (char *)aster_allocate(a, len + 1u);
        if (!copy) { JS_FreeCString(ctx, s); return false; }
        if (len) memcpy(copy, s, len);
        copy[len] = '\0';
        JS_FreeCString(ctx, s);
        *out = aster_emb_val_strn(copy, len);
        return true;
    }
    if (JS_IsObject(val)) {
        /* TypedArray or ArrayBuffer -> BYTES */
        size_t boff = 0, blen = 0, bpe = 0;
        JSValue ab = JS_GetTypedArrayBuffer(ctx, val, &boff, &blen, &bpe);
        if (!JS_IsException(ab)) {
            size_t ab_sz = 0;
            uint8_t *base = JS_GetArrayBuffer(ctx, &ab_sz, ab);
            if (!base || boff + blen > ab_sz) {
                JS_FreeValue(ctx, ab);
                return false;
            }
            uint8_t *copy = blen ? (uint8_t *)aster_allocate(a, blen) : NULL;
            if (blen && !copy) { JS_FreeValue(ctx, ab); return false; }
            if (blen) memcpy(copy, base + boff, blen);
            JS_FreeValue(ctx, ab);
            *out = aster_emb_val_bytes(copy, blen);
            return true;
        }
        JS_FreeValue(ctx, JS_GetException(ctx));

        size_t ab_sz = 0;
        uint8_t *raw_ab = JS_GetArrayBuffer(ctx, &ab_sz, val);
        if (raw_ab) {
            uint8_t *copy = ab_sz ? (uint8_t *)aster_allocate(a, ab_sz) : NULL;
            if (ab_sz && !copy) return false;
            if (ab_sz) memcpy(copy, raw_ab, ab_sz);
            *out = aster_emb_val_bytes(copy, ab_sz);
            return true;
        }
        if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));

        /* Array */
        if (JS_IsArray(ctx, val) > 0) {
            JSValue len_v = JS_GetPropertyStr(ctx, val, "length");
            uint32_t len = 0;
            (void)JS_ToUint32(ctx, &len, len_v);
            JS_FreeValue(ctx, len_v);
            if (len == 0u) {
                *out = aster_emb_val_array(NULL, 0u);
                return true;
            }
            if (len > 4096u) return false;
            AsterEmbValue *items = (AsterEmbValue *)aster_allocate(a, len * sizeof(*items));
            if (!items) return false;
            memset(items, 0, len * sizeof(*items));
            *out = aster_emb_val_array(items, len);
            for (uint32_t i = 0; i < len; ++i) {
                JSValue elem = JS_GetPropertyUint32(ctx, val, i);
                bool ok = !JS_IsException(elem) && js_to_emb_val(ctx, a, elem, &items[i], depth + 1u);
                JS_FreeValue(ctx, elem);
                if (!ok) { aster_emb_value_free(a, out); return false; }
            }
            return true;
        }

        /* Plain Object -> OBJECT */
        JSPropertyEnum *props = NULL;
        uint32_t prop_count = 0;
        if (JS_GetOwnPropertyNames(ctx, &props, &prop_count, val,
                                   JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0) {
            return false;
        }
        if (prop_count == 0u) {
            js_free(ctx, props);
            *out = aster_emb_val_object(NULL, 0u);
            return true;
        }
        if (prop_count > 256u) {
            JS_FreePropertyEnum(ctx, props, prop_count);
            return false;
        }
        AsterEmbField *fields = (AsterEmbField *)aster_allocate(a, prop_count * sizeof(*fields));
        if (!fields) {
            JS_FreePropertyEnum(ctx, props, prop_count);
            return false;
        }
        memset(fields, 0, prop_count * sizeof(*fields));
        *out = aster_emb_val_object(fields, prop_count);
        size_t out_n = 0;
        for (uint32_t i = 0; i < prop_count; ++i) {
            JSValue pv = JS_GetProperty(ctx, val, props[i].atom);
            if (JS_IsException(pv)) {
                JS_FreePropertyEnum(ctx, props, prop_count);
                aster_emb_value_free(a, out);
                return false;
            }
            if (JS_IsFunction(ctx, pv) || JS_IsUndefined(pv)) {
                JS_FreeValue(ctx, pv);
                continue;
            }
            const char *kstr = JS_AtomToCString(ctx, props[i].atom);
            if (!kstr) {
                JS_FreeValue(ctx, pv);
                JS_FreePropertyEnum(ctx, props, prop_count);
                aster_emb_value_free(a, out);
                return false;
            }
            size_t klen = strlen(kstr);
            char *kcopy = (char *)aster_allocate(a, klen + 1u);
            if (!kcopy) {
                JS_FreeCString(ctx, kstr);
                JS_FreeValue(ctx, pv);
                JS_FreePropertyEnum(ctx, props, prop_count);
                aster_emb_value_free(a, out);
                return false;
            }
            memcpy(kcopy, kstr, klen + 1u);
            JS_FreeCString(ctx, kstr);
            fields[out_n].key = kcopy;
            bool ok = js_to_emb_val(ctx, a, pv, &fields[out_n].value, depth + 1u);
            JS_FreeValue(ctx, pv);
            if (!ok) {
                JS_FreePropertyEnum(ctx, props, prop_count);
                aster_emb_value_free(a, out);
                return false;
            }
            out_n++;
        }
        out->as.obj.count = out_n;
        JS_FreePropertyEnum(ctx, props, prop_count);
        return true;
    }
    return true;
}

/* --- Helpers for info / stats objects --- */

static JSValue info_to_js(JSContext *ctx, const AsterEmbInfo *info)
{
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    const char *dom = aster_emb_domain_name(info->domain);
    if (JS_SetPropertyStr(ctx, o, "name", JS_NewString(ctx, info->name ? info->name : "")) < 0 ||
        JS_SetPropertyStr(ctx, o, "domain", JS_NewString(ctx, dom ? dom : "custom")) < 0 ||
        JS_SetPropertyStr(ctx, o, "isDefault", JS_NewBool(ctx, info->is_default)) < 0 ||
        JS_SetPropertyStr(ctx, o, "registrationId", JS_NewFloat64(ctx, (double)info->registration_id)) < 0) {
        JS_FreeValue(ctx, o);
        return JS_EXCEPTION;
    }
    if (info->custom_namespace && info->custom_namespace[0]) {
        if (JS_SetPropertyStr(ctx, o, "namespace", JS_NewString(ctx, info->custom_namespace)) < 0) {
            JS_FreeValue(ctx, o);
            return JS_EXCEPTION;
        }
    }
    return o;
}

static JSValue ring_stats_to_js(JSContext *ctx, const AsterRingStats *st)
{
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    if (JS_SetPropertyStr(ctx, o, "writtenFrames", JS_NewFloat64(ctx, (double)st->written_frames)) < 0 ||
        JS_SetPropertyStr(ctx, o, "readFrames", JS_NewFloat64(ctx, (double)st->read_frames)) < 0 ||
        JS_SetPropertyStr(ctx, o, "droppedFrames", JS_NewFloat64(ctx, (double)st->dropped_frames)) < 0 ||
        JS_SetPropertyStr(ctx, o, "overrunCount", JS_NewFloat64(ctx, (double)st->overrun_count)) < 0 ||
        JS_SetPropertyStr(ctx, o, "backpressureCount", JS_NewFloat64(ctx, (double)st->backpressure_count)) < 0 ||
        JS_SetPropertyStr(ctx, o, "highWatermarkFrames", JS_NewUint32(ctx, st->high_watermark_frames)) < 0 ||
        JS_SetPropertyStr(ctx, o, "bufferedFrames", JS_NewUint32(ctx, st->buffered_frames)) < 0 ||
        JS_SetPropertyStr(ctx, o, "capacityFrames", JS_NewUint32(ctx, st->capacity_frames)) < 0 ||
        JS_SetPropertyStr(ctx, o, "frameBytes", JS_NewUint32(ctx, st->frame_bytes)) < 0 ||
        JS_SetPropertyStr(ctx, o, "capacityBytes", JS_NewFloat64(ctx, (double)st->capacity_bytes)) < 0) {
        JS_FreeValue(ctx, o);
        return JS_EXCEPTION;
    }
    return o;
}

/* --- Cleanup helpers --- */

static void remove_sub(ScriptEmb *b, EmbJSSub *sub)
{
    EmbJSSub **pp = &b->subs;
    while (*pp && *pp != sub) pp = &(*pp)->next;
    if (*pp) *pp = sub->next;
    (void)aster_emb_unsubscribe(b->script->owner, sub->id);
    JS_FreeValueRT(b->script->runtime, sub->callback);
    aster_free(b->script->owner, sub);
}

static void remove_ring(ScriptEmb *b, EmbJSRing *rg)
{
    EmbJSRing **pp = &b->rings;
    while (*pp && *pp != rg) pp = &(*pp)->next;
    if (*pp) *pp = rg->next;
    (void)aster_emb_ring_close(b->script->owner, rg->id);
    JS_FreeValueRT(b->script->runtime, rg->callback);
    aster_free(b->script->owner, rg);
}

static void close_js_handle(EmbJSHandle *h)
{
    ScriptEmb *b = h->service;
    for (;;) {
        EmbJSSub *sub = b->subs;
        while (sub && sub->handle != h) sub = sub->next;
        if (!sub) break;
        remove_sub(b, sub);
    }
    for (;;) {
        EmbJSRing *rg = b->rings;
        while (rg && rg->handle != h) rg = rg->next;
        if (!rg) break;
        remove_ring(b, rg);
    }
    if (h->native) {
        (void)aster_emb_close(h->native);
        h->native = NULL;
    }
}

static void handle_finalizer(JSRuntime *rt, JSValue val)
{
    (void)rt;
    EmbJSHandle *h = (EmbJSHandle *)JS_GetOpaque(val, emb_handle_class_id);
    if (!h) return;
    ScriptEmb *b = h->service;
    close_js_handle(h);
    EmbJSHandle **pp = &b->handles;
    while (*pp && *pp != h) pp = &(*pp)->next;
    if (*pp) *pp = h->next;
    aster_free(b->script->owner, h);
}

/* --- Native async callbacks into QuickJS --- */

static void on_request_complete(Aster *a, uint64_t req_id,
                                const AsterEmbError *err,
                                const AsterEmbValue *res, void *ctx)
{
    (void)a; (void)req_id;
    EmbJSRequest *r = (EmbJSRequest *)ctx;
    ScriptEmb *b = r->service;
    AsterScript *s = b->script;

    EmbJSRequest **pp = &b->requests;
    while (*pp && *pp != r) pp = &(*pp)->next;
    if (*pp) *pp = r->next;

    JSValue resolve = r->resolve;
    JSValue reject = r->reject;
    aster_free(s->owner, r);

    if (s->closing || !s->context) {
        JS_FreeValueRT(s->runtime, resolve);
        JS_FreeValueRT(s->runtime, reject);
        return;
    }

    JSContext *jctx = s->context;
    script_enter(s);
    JSValue ret;
    if (err && err->code != ASTER_EMB_OK) {
        JSValue e = make_emb_error(jctx, err);
        ret = JS_Call(jctx, reject, JS_UNDEFINED, 1, &e);
        JS_FreeValue(jctx, e);
    } else {
        JSValue v = res ? emb_val_to_js(jctx, res, 0u) : JS_NULL;
        ret = JS_Call(jctx, resolve, JS_UNDEFINED, 1, &v);
        JS_FreeValue(jctx, v);
    }
    if (JS_IsException(ret)) script_report_exception(s);
    JS_FreeValue(jctx, ret);
    JS_FreeValue(jctx, resolve);
    JS_FreeValue(jctx, reject);
    script_leave(s);
}

static void on_event_emit(Aster *a, uint64_t sub_id, const char *event_name,
                          const AsterEmbValue *payload, void *ctx)
{
    (void)a; (void)sub_id;
    EmbJSSub *sub = (EmbJSSub *)ctx;
    AsterScript *s = sub->service->script;
    if (s->closing || !s->context) return;

    JSContext *jctx = s->context;
    script_enter(s);
    JSValue fn = JS_DupValue(jctx, sub->callback);
    JSValue argv[2];
    argv[0] = payload ? emb_val_to_js(jctx, payload, 0u) : JS_NULL;
    argv[1] = JS_NewString(jctx, event_name ? event_name : "");
    JSValue ret = JS_Call(jctx, fn, JS_UNDEFINED, 2, argv);
    if (JS_IsException(ret)) script_report_exception(s);
    JS_FreeValue(jctx, ret);
    JS_FreeValue(jctx, argv[0]);
    JS_FreeValue(jctx, argv[1]);
    JS_FreeValue(jctx, fn);
    script_leave(s);
}

static void on_ring_watermark(Aster *a, uint64_t ring_id,
                              const AsterRingStats *stats, void *ctx)
{
    (void)a; (void)ring_id;
    EmbJSRing *rg = (EmbJSRing *)ctx;
    AsterScript *s = rg->service->script;
    if (s->closing || !s->context || !JS_IsFunction(s->context, rg->callback)) return;

    JSContext *jctx = s->context;
    script_enter(s);
    JSValue fn = JS_DupValue(jctx, rg->callback);
    JSValue st = ring_stats_to_js(jctx, stats);
    JSValue ret = JS_Call(jctx, fn, JS_UNDEFINED, 1, &st);
    if (JS_IsException(ret)) script_report_exception(s);
    JS_FreeValue(jctx, ret);
    JS_FreeValue(jctx, st);
    JS_FreeValue(jctx, fn);
    script_leave(s);
}

/* --- Native entry function dispatched by emb.js --- */

static JSValue emb_native_dispatch(JSContext *ctx, JSValueConst this_val,
                                   int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = (AsterScript *)JS_GetContextOpaque(ctx);
    ScriptEmb *b = s ? (ScriptEmb *)s->emb_binding : NULL;
    if (!b || argc < 1) return JS_ThrowTypeError(ctx, "invalid emb dispatch");
    int32_t op = -1;
    if (JS_ToInt32(ctx, &op, argv[0]) < 0) return JS_EXCEPTION;

    /* op 0: list() */
    if (op == 0) {
        JSValue arr = JS_NewArray(ctx);
        if (JS_IsException(arr)) return arr;
        size_t n = aster_emb_count(s->owner);
        for (size_t i = 0; i < n; ++i) {
            AsterEmbInfo info;
            if (aster_emb_info(s->owner, i, &info) != ASTER_OK) break;
            JSValue item = info_to_js(ctx, &info);
            if (JS_IsException(item) || JS_SetPropertyUint32(ctx, arr, (uint32_t)i, item) < 0) {
                JS_FreeValue(ctx, arr);
                return JS_EXCEPTION;
            }
        }
        return arr;
    }

    /* op 1: open(name), op 2: custom(ns) */
    if ((op == 1 || op == 2) && argc >= 2) {
        const char *name = JS_ToCString(ctx, argv[1]);
        if (!name) return JS_EXCEPTION;
        AsterEmbHandle *nh = NULL;
        AsterStatus st = (op == 1)
            ? aster_emb_open(s->owner, name, &nh)
            : aster_emb_open_custom(s->owner, name, &nh);
        JS_FreeCString(ctx, name);
        if (st != ASTER_OK) return throw_emb_status(ctx, st, NULL);

        EmbJSHandle *h = (EmbJSHandle *)aster_allocate(s->owner, sizeof(*h));
        if (!h) {
            (void)aster_emb_close(nh);
            return JS_ThrowOutOfMemory(ctx);
        }
        memset(h, 0, sizeof(*h));
        h->service = b;
        h->native = nh;
        JSValue obj = JS_NewObjectClass(ctx, b->class_id);
        if (JS_IsException(obj)) {
            (void)aster_emb_close(nh);
            aster_free(s->owner, h);
            return obj;
        }
        h->weak = obj;
        h->next = b->handles;
        b->handles = h;
        JS_SetOpaque(obj, h);
        AsterEmbInfo info;
        if (aster_emb_handle_info(nh, &info) != ASTER_OK ||
            JS_SetPropertyStr(ctx, obj, "info", info_to_js(ctx, &info)) < 0) {
            JS_FreeValue(ctx, obj);
            return JS_EXCEPTION;
        }
        return obj;
    }

    /* op 6: cancel(reqId) */
    if (op == 6 && argc >= 2) {
        double d = 0.0;
        if (JS_ToFloat64(ctx, &d, argv[1]) < 0) return JS_EXCEPTION;
        return JS_NewBool(ctx, aster_emb_cancel(s->owner, (uint64_t)d));
    }

    /* op 8: unsubscribe(subId) */
    if (op == 8 && argc >= 2) {
        double d = 0.0;
        if (JS_ToFloat64(ctx, &d, argv[1]) < 0) return JS_EXCEPTION;
        uint64_t sid = (uint64_t)d;
        for (EmbJSSub *sub = b->subs; sub; sub = sub->next) {
            if (sub->id == sid) {
                remove_sub(b, sub);
                return JS_TRUE;
            }
        }
        return JS_FALSE;
    }

    /* op 11: ring drainInto(ringId, kind, typedArray) */
    if (op == 11 && argc >= 4) {
        double rid_d = 0.0;
        int32_t kind = 0;
        if (JS_ToFloat64(ctx, &rid_d, argv[1]) < 0 || JS_ToInt32(ctx, &kind, argv[2]) < 0)
            return JS_EXCEPTION;
        AsterRing *ring = aster_emb_ring_get(s->owner, (uint64_t)rid_d);
        if (!ring) return throw_emb_status(ctx, ASTER_CLOSED, "ring is closed");

        size_t boff = 0, blen = 0, bpe = 0, ab_sz = 0;
        JSValue ab = JS_GetTypedArrayBuffer(ctx, argv[3], &boff, &blen, &bpe);
        if (JS_IsException(ab)) return ab;
        uint8_t *base = JS_GetArrayBuffer(ctx, &ab_sz, ab);
        if (!base || boff + blen > ab_sz) {
            JS_FreeValue(ctx, ab);
            return throw_emb_status(ctx, ASTER_INVALID, "invalid typed array");
        }
        uint8_t *dst = base + boff;
        const AsterRingConfig *rc = aster_ring_config(ring);
        AsterRingDrainResult dr;
        memset(&dr, 0, sizeof(dr));

        if (kind == 3 && bpe == 4u) {
            (void)aster_ring_drain_i32(ring, (int32_t *)(void *)dst, (uint32_t)(blen / 4u), &dr);
        } else if (kind == 1 && bpe == 2u) {
            (void)aster_ring_drain_i16(ring, (int16_t *)(void *)dst, (uint32_t)(blen / 2u), &dr);
        } else if (kind == 4 && bpe == 4u) {
            (void)aster_ring_drain_f32(ring, (float *)(void *)dst, (uint32_t)(blen / 4u), &dr);
        } else {
            uint32_t max_frames = rc->frame_bytes ? (uint32_t)(blen / rc->frame_bytes) : 0u;
            (void)aster_ring_read(ring, dst, max_frames, &dr);
        }
        JS_FreeValue(ctx, ab);

        JSValue res = JS_NewObject(ctx);
        if (JS_IsException(res)) return res;
        if (JS_SetPropertyStr(ctx, res, "framesRead", JS_NewUint32(ctx, dr.frames_read)) < 0 ||
            JS_SetPropertyStr(ctx, res, "droppedDelta", JS_NewFloat64(ctx, (double)dr.dropped_delta)) < 0 ||
            JS_SetPropertyStr(ctx, res, "overrunDelta", JS_NewFloat64(ctx, (double)dr.overrun_delta)) < 0 ||
            JS_SetPropertyStr(ctx, res, "totalDropped", JS_NewFloat64(ctx, (double)dr.total_dropped)) < 0 ||
            JS_SetPropertyStr(ctx, res, "totalOverruns", JS_NewFloat64(ctx, (double)dr.total_overruns)) < 0 ||
            JS_SetPropertyStr(ctx, res, "totalBackpressure", JS_NewFloat64(ctx, (double)dr.total_backpressure)) < 0) {
            JS_FreeValue(ctx, res);
            return JS_EXCEPTION;
        }
        return res;
    }

    /* op 12: ring stats, op 13: ring reset, op 14: ring close */
    if ((op == 12 || op == 13 || op == 14) && argc >= 2) {
        double rid_d = 0.0;
        if (JS_ToFloat64(ctx, &rid_d, argv[1]) < 0) return JS_EXCEPTION;
        uint64_t rid = (uint64_t)rid_d;
        if (op == 14) {
            for (EmbJSRing *rg = b->rings; rg; rg = rg->next) {
                if (rg->id == rid) { remove_ring(b, rg); return JS_TRUE; }
            }
            return JS_FALSE;
        }
        AsterRing *ring = aster_emb_ring_get(s->owner, rid);
        if (!ring) return throw_emb_status(ctx, ASTER_CLOSED, "ring is closed");
        if (op == 13) { aster_ring_reset(ring); return JS_UNDEFINED; }
        AsterRingStats st;
        aster_ring_stats(ring, &st);
        return ring_stats_to_js(ctx, &st);
    }

    /* op 15: global emb stats */
    if (op == 15) {
        AsterEmbStats st = aster_emb_stats(s->owner);
        JSValue o = JS_NewObject(ctx);
        if (JS_IsException(o)) return o;
        if (JS_SetPropertyStr(ctx, o, "providers", JS_NewUint32(ctx, (uint32_t)st.providers)) < 0 ||
            JS_SetPropertyStr(ctx, o, "activeHandles", JS_NewUint32(ctx, (uint32_t)st.active_handles)) < 0 ||
            JS_SetPropertyStr(ctx, o, "pendingRequests", JS_NewUint32(ctx, (uint32_t)st.pending_requests)) < 0 ||
            JS_SetPropertyStr(ctx, o, "activeSubscriptions", JS_NewUint32(ctx, (uint32_t)st.active_subscriptions)) < 0 ||
            JS_SetPropertyStr(ctx, o, "activeRings", JS_NewUint32(ctx, (uint32_t)st.active_rings)) < 0 ||
            JS_SetPropertyStr(ctx, o, "ringBytes", JS_NewFloat64(ctx, (double)st.ring_bytes)) < 0 ||
            JS_SetPropertyStr(ctx, o, "callsTotal", JS_NewFloat64(ctx, (double)st.calls_total)) < 0 ||
            JS_SetPropertyStr(ctx, o, "callsFailed", JS_NewFloat64(ctx, (double)st.calls_failed)) < 0 ||
            JS_SetPropertyStr(ctx, o, "callsCancelled", JS_NewFloat64(ctx, (double)st.calls_cancelled)) < 0 ||
            JS_SetPropertyStr(ctx, o, "eventsEmitted", JS_NewFloat64(ctx, (double)st.events_emitted)) < 0 ||
            JS_SetPropertyStr(ctx, o, "eventsDropped", JS_NewFloat64(ctx, (double)st.events_dropped)) < 0) {
            JS_FreeValue(ctx, o);
            return JS_EXCEPTION;
        }
        return o;
    }

    /* Handle-scoped operations (3, 4, 5, 7, 9, 10) */
    if (argc < 2) return throw_emb_status(ctx, ASTER_INVALID, "missing emb handle");
    EmbJSHandle *h = (EmbJSHandle *)JS_GetOpaque2(ctx, argv[1], b->class_id);
    if (!h) return JS_EXCEPTION;
    if (op == 3) {
        close_js_handle(h);
        return JS_UNDEFINED;
    }
    if (!h->native) return throw_emb_status(ctx, ASTER_CLOSED, "handle is closed");

    /* op 9: state() */
    if (op == 9) {
        AsterEmbValue sv;
        AsterStatus st = aster_emb_get_state(h->native, &sv);
        if (st != ASTER_OK) return throw_emb_status(ctx, st, NULL);
        return emb_val_to_js(ctx, &sv, 0u);
    }

    /* op 4: async call(handle, method, args), op 5: sync callSync(handle, method, args) */
    if ((op == 4 || op == 5) && argc >= 4) {
        const char *method = JS_ToCString(ctx, argv[2]);
        if (!method) return JS_EXCEPTION;
        AsterEmbValue c_args = aster_emb_val_null();
        if (!js_to_emb_val(ctx, s->owner, argv[3], &c_args, 0u)) {
            JS_FreeCString(ctx, method);
            return throw_emb_status(ctx, ASTER_INVALID, "failed to convert call args");
        }
        if (op == 5) {
            AsterEmbValue c_res = aster_emb_val_null();
            AsterEmbError err;
            AsterStatus st = aster_emb_call_sync_borrowed(h->native, method, &c_args, &c_res, &err);
            JS_FreeCString(ctx, method);
            aster_emb_value_free(s->owner, &c_args);
            if (st != ASTER_OK) return throw_emb_error(ctx, &err);
            return emb_val_to_js(ctx, &c_res, 0u);
        }
        if (aster_emb_is_sync_only(h->native)) {
            AsterEmbValue c_res = aster_emb_val_null();
            AsterEmbError err;
            AsterStatus st = aster_emb_call_sync_borrowed(h->native, method, &c_args, &c_res, &err);
            JS_FreeCString(ctx, method);
            aster_emb_value_free(s->owner, &c_args);
            JSValue funcs[2];
            JSValue promise = JS_NewPromiseCapability(ctx, funcs);
            if (JS_IsException(promise)) return promise;
            JSValue settled = (st != ASTER_OK) ? make_emb_error(ctx, &err) : emb_val_to_js(ctx, &c_res, 0u);
            if (JS_IsException(settled)) {
                JS_FreeValue(ctx, funcs[0]);
                JS_FreeValue(ctx, funcs[1]);
                JS_FreeValue(ctx, promise);
                return JS_EXCEPTION;
            }
            JSValue call_res = JS_Call(ctx, funcs[st != ASTER_OK ? 1 : 0], JS_UNDEFINED, 1, &settled);
            JS_FreeValue(ctx, settled);
            JS_FreeValue(ctx, funcs[0]);
            JS_FreeValue(ctx, funcs[1]);
            if (JS_IsException(call_res)) {
                JS_FreeValue(ctx, promise);
                return JS_EXCEPTION;
            }
            JS_FreeValue(ctx, call_res);
            JSValue ret = JS_NewObject(ctx);
            if (JS_IsException(ret)) {
                JS_FreeValue(ctx, promise);
                return JS_EXCEPTION;
            }
            if (JS_SetPropertyStr(ctx, ret, "promise", promise) < 0 ||
                JS_SetPropertyStr(ctx, ret, "id", JS_NewInt32(ctx, 0)) < 0) {
                JS_FreeValue(ctx, ret);
                return JS_EXCEPTION;
            }
            return ret;
        }
        EmbJSRequest *r = (EmbJSRequest *)aster_allocate(s->owner, sizeof(*r));
        if (!r) {
            JS_FreeCString(ctx, method);
            aster_emb_value_free(s->owner, &c_args);
            return JS_ThrowOutOfMemory(ctx);
        }
        JSValue funcs[2];
        JSValue promise = JS_NewPromiseCapability(ctx, funcs);
        if (JS_IsException(promise)) {
            JS_FreeCString(ctx, method);
            aster_emb_value_free(s->owner, &c_args);
            aster_free(s->owner, r);
            return promise;
        }
        memset(r, 0, sizeof(*r));
        r->service = b;
        r->resolve = funcs[0];
        r->reject = funcs[1];
        AsterStatus st = aster_emb_call(h->native, method, &c_args, on_request_complete, r, &r->id);
        JS_FreeCString(ctx, method);
        aster_emb_value_free(s->owner, &c_args);
        if (st != ASTER_OK) {
            JS_FreeValue(ctx, r->resolve);
            JS_FreeValue(ctx, r->reject);
            JS_FreeValue(ctx, promise);
            aster_free(s->owner, r);
            return throw_emb_status(ctx, st, NULL);
        }
        r->next = b->requests;
        b->requests = r;
        JSValue ret = JS_NewObject(ctx);
        if (JS_IsException(ret) ||
            JS_SetPropertyStr(ctx, ret, "promise", promise) < 0 ||
            JS_SetPropertyStr(ctx, ret, "id", JS_NewFloat64(ctx, (double)r->id)) < 0) {
            JS_FreeValue(ctx, ret);
            return JS_EXCEPTION;
        }
        return ret;
    }

    /* op 7: subscribe(handle, eventName, filter, callback) */
    if (op == 7 && argc >= 5) {
        const char *ev = JS_ToCString(ctx, argv[2]);
        if (!ev) return JS_EXCEPTION;
        if (!JS_IsFunction(ctx, argv[4])) {
            JS_FreeCString(ctx, ev);
            return throw_emb_status(ctx, ASTER_INVALID, "listener must be a function");
        }
        AsterEmbValue c_filter = aster_emb_val_null();
        if (!js_to_emb_val(ctx, s->owner, argv[3], &c_filter, 0u)) {
            JS_FreeCString(ctx, ev);
            return throw_emb_status(ctx, ASTER_INVALID, "invalid event filter");
        }
        EmbJSSub *sub = (EmbJSSub *)aster_allocate(s->owner, sizeof(*sub));
        if (!sub) {
            JS_FreeCString(ctx, ev);
            aster_emb_value_free(s->owner, &c_filter);
            return JS_ThrowOutOfMemory(ctx);
        }
        memset(sub, 0, sizeof(*sub));
        sub->service = b;
        sub->handle = h;
        sub->callback = JS_DupValue(ctx, argv[4]);
        AsterStatus st = aster_emb_subscribe(h->native, ev, &c_filter, on_event_emit, sub, &sub->id);
        JS_FreeCString(ctx, ev);
        aster_emb_value_free(s->owner, &c_filter);
        if (st != ASTER_OK) {
            JS_FreeValue(ctx, sub->callback);
            aster_free(s->owner, sub);
            return throw_emb_status(ctx, st, NULL);
        }
        sub->next = b->subs;
        b->subs = sub;
        return JS_NewFloat64(ctx, (double)sub->id);
    }

    /* op 10: openRing(handle, source, opts, onWatermark) */
    if (op == 10 && argc >= 5) {
        const char *source = JS_ToCString(ctx, argv[2]);
        if (!source) return JS_EXCEPTION;
        AsterEmbValue c_opts = aster_emb_val_null();
        if (!js_to_emb_val(ctx, s->owner, argv[3], &c_opts, 0u)) {
            JS_FreeCString(ctx, source);
            return throw_emb_status(ctx, ASTER_INVALID, "invalid ring options");
        }

        AsterRingConfig rcfg;
        aster_ring_config_init(&rcfg);
        uint64_t uval = 0;
        const char *sval = NULL;
        if (aster_emb_obj_get_u64(&c_opts, "frameBytes", &uval)) rcfg.frame_bytes = (uint32_t)uval;
        if (aster_emb_obj_get_u64(&c_opts, "capacityFrames", &uval)) rcfg.capacity_frames = (uint32_t)uval;
        if (aster_emb_obj_get_u64(&c_opts, "watermarkFrames", &uval)) rcfg.watermark_frames = (uint32_t)uval;
        if (aster_emb_obj_get_u64(&c_opts, "maxBytes", &uval)) rcfg.max_bytes = (size_t)uval;
        if (aster_emb_obj_get_str(&c_opts, "overflow", &sval, NULL)) {
            if (!aster_ring_overflow_from_name(sval, &rcfg.overflow_policy)) {
                JS_FreeCString(ctx, source);
                aster_emb_value_free(s->owner, &c_opts);
                return throw_emb_status(ctx, ASTER_INVALID, "unknown ring overflow policy");
            }
        }
        if (aster_emb_obj_get_str(&c_opts, "sampleFormat", &sval, NULL)) {
            if (!aster_ring_format_from_name(sval, &rcfg.sample_format)) {
                JS_FreeCString(ctx, source);
                aster_emb_value_free(s->owner, &c_opts);
                return throw_emb_status(ctx, ASTER_INVALID, "unknown ring sampleFormat");
            }
        }

        EmbJSRing *rg = (EmbJSRing *)aster_allocate(s->owner, sizeof(*rg));
        if (!rg) {
            JS_FreeCString(ctx, source);
            aster_emb_value_free(s->owner, &c_opts);
            return JS_ThrowOutOfMemory(ctx);
        }
        memset(rg, 0, sizeof(*rg));
        rg->service = b;
        rg->handle = h;
        rg->callback = JS_IsFunction(ctx, argv[4]) ? JS_DupValue(ctx, argv[4]) : JS_UNDEFINED;

        AsterRing *ring = NULL;
        AsterEmbError err;
        AsterStatus st = aster_emb_ring_open(
            h->native, source, &rcfg, &c_opts,
            JS_IsFunction(ctx, argv[4]) ? on_ring_watermark : NULL, rg,
            &rg->id, &ring, &err);
        JS_FreeCString(ctx, source);
        aster_emb_value_free(s->owner, &c_opts);
        if (st != ASTER_OK) {
            JS_FreeValue(ctx, rg->callback);
            aster_free(s->owner, rg);
            return throw_emb_error(ctx, &err);
        }
        rg->next = b->rings;
        b->rings = rg;

        const AsterRingConfig *actual = aster_ring_config(ring);
        AsterRingStats rstats;
        aster_ring_stats(ring, &rstats);
        JSValue meta = JS_NewObject(ctx);
        if (JS_IsException(meta) ||
            JS_SetPropertyStr(ctx, meta, "id", JS_NewFloat64(ctx, (double)rg->id)) < 0 ||
            JS_SetPropertyStr(ctx, meta, "frameBytes", JS_NewUint32(ctx, actual->frame_bytes)) < 0 ||
            JS_SetPropertyStr(ctx, meta, "capacityFrames", JS_NewUint32(ctx, actual->capacity_frames)) < 0 ||
            JS_SetPropertyStr(ctx, meta, "capacityBytes", JS_NewFloat64(ctx, (double)rstats.capacity_bytes)) < 0 ||
            JS_SetPropertyStr(ctx, meta, "sampleFormat", JS_NewString(ctx, aster_ring_format_name(actual->sample_format))) < 0 ||
            JS_SetPropertyStr(ctx, meta, "overflow", JS_NewString(ctx, aster_ring_overflow_name(actual->overflow_policy))) < 0) {
            JS_FreeValue(ctx, meta);
            return JS_EXCEPTION;
        }
        return meta;
    }

    return throw_emb_status(ctx, ASTER_INVALID, "invalid emb operation");
}

int script_emb_init(AsterScript *s)
{
    ScriptEmb *b = (ScriptEmb *)aster_allocate(s->owner, sizeof(*b));
    if (!b) return -1;
    memset(b, 0, sizeof(*b));
    b->script = s;
    s->emb_binding = b;
    b->class_id = JS_NewClassID(&emb_handle_class_id);
    JSClassDef cls = { .class_name = "AsterEmbHandle", .finalizer = handle_finalizer };
    if (script_ensure_class(s->runtime, b->class_id, &cls) < 0) return -1;

    JSContext *ctx = s->context;
    JSValue native = JS_NewCFunction(ctx, emb_native_dispatch, "embNative", 4);
    JSValue init = JS_IsException(native)
        ? JS_EXCEPTION
        : script_eval_builtin(ctx, emb_bytecode, sizeof(emb_bytecode));
    JSValue res = JS_IsException(init)
        ? JS_EXCEPTION
        : JS_Call(ctx, init, JS_UNDEFINED, 1, &native);
    int status = JS_IsException(res) ? -1 : 0;
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, init);
    JS_FreeValue(ctx, native);
    return status;
}

void script_emb_destroy(AsterScript *s)
{
    ScriptEmb *b = s ? (ScriptEmb *)s->emb_binding : NULL;
    if (!b) return;
    while (b->requests) {
        EmbJSRequest *r = b->requests;
        b->requests = r->next;
        aster_emb_forget_request(s->owner, r->id);
        JS_FreeValueRT(s->runtime, r->resolve);
        JS_FreeValueRT(s->runtime, r->reject);
        aster_free(s->owner, r);
    }
    while (b->subs) remove_sub(b, b->subs);
    while (b->rings) remove_ring(b, b->rings);
    while (b->handles) {
        EmbJSHandle *h = b->handles;
        b->handles = h->next;
        JS_SetOpaque(h->weak, NULL);
        close_js_handle(h);
        aster_free(s->owner, h);
    }
    s->emb_binding = NULL;
    aster_free(s->owner, b);
}
