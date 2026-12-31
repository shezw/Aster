/*
 * Aster | A S T E R
 * Pure C11 native bindings for aster.emb & parameterized AsterRing | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "script_internal.h"
#include "qjs_modules.h"
#include "aster/emb.h"
#include "aster/emb_config.h"
#include <math.h>
#include <string.h>
#include "emb_schema.inc"

typedef struct ScriptEmb ScriptEmb;
typedef struct EmbJSHandle EmbJSHandle;
typedef struct EmbJSRequest EmbJSRequest;
typedef struct EmbJSSub EmbJSSub;
typedef struct EmbJSRing EmbJSRing;

typedef struct {
    uint64_t id;
    bool closed;
} EmbRingWrap;

struct ScriptEmb {
    AsterScript *script;
    JSClassID class_id;
    JSClassID ring_class_id;
    JSValue error_proto;
    JSValue error_ctor;
    JSValue lazy_defaults[EMB_SCHEMA_DOMAIN_COUNT + 1u];
    EmbJSHandle *handles;
    EmbJSRequest *requests;
    EmbJSSub *subs;
    EmbJSRing *rings;
};

struct EmbJSHandle {
    EmbJSHandle *next;
    ScriptEmb *service;
    AsterEmbHandle *native;
    const EmbDomainSpec *dom_spec;
    JSValue weak;
};

struct EmbJSRequest {
    EmbJSRequest *next;
    ScriptEmb *service;
    uint64_t id;
    JSValue resolve;
    JSValue reject;
    JSValue signal;
    JSValue abort_fn;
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
    JSValue callback;
};

static JSClassID emb_handle_class_id, emb_ring_class_id;

static const EmbDomainSpec *find_domain_spec(const char *name)
{
    if (!name) return NULL;
    for (size_t i = 0; i < EMB_SCHEMA_DOMAIN_COUNT; ++i) {
        if (!strcmp(k_emb_domains[i].name, name)) return &k_emb_domains[i];
    }
    return NULL;
}

/* --- AsterEmbError --- */

static JSValue new_emb_error_obj(JSContext *ctx, JSValueConst proto,
                                 const char *code, const char *msg, int32_t native_code)
{
    const char *c_use = (code && code[0]) ? code : "INTERNAL";
    const char *m_use = (msg && msg[0]) ? msg : c_use;
    JSValue obj = JS_IsObject(proto) ? JS_NewObjectProto(ctx, proto) : JS_NewError(ctx);
    if (JS_IsException(obj)) return obj;
    if (JS_DefinePropertyValueStr(ctx, obj, "name", JS_NewString(ctx, "AsterEmbError"), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, obj, "code", JS_NewString(ctx, c_use), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, obj, "message", JS_NewString(ctx, m_use), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, obj, "nativeCode", JS_NewInt32(ctx, native_code), JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue emb_error_ctor(JSContext *ctx, JSValueConst new_target, int argc, JSValueConst *argv)
{
    AsterScript *s = script_context(ctx);
    ScriptEmb *b = s ? (ScriptEmb *)s->emb_binding : NULL;
    JSValue proto = JS_IsUndefined(new_target) ? JS_UNDEFINED : JS_GetPropertyStr(ctx, new_target, "prototype");
    if (JS_IsException(proto)) return JS_EXCEPTION;
    if (!JS_IsObject(proto) && b) {
        JS_FreeValue(ctx, proto);
        proto = JS_DupValue(ctx, b->error_proto);
    }

    const char *code_s = NULL, *msg_s = NULL;
    if (argc > 0 && !JS_IsUndefined(argv[0]) && !JS_IsNull(argv[0])) {
        code_s = JS_ToCString(ctx, argv[0]);
        if (!code_s) { JS_FreeValue(ctx, proto); return JS_EXCEPTION; }
    }
    if (argc > 1 && !JS_IsUndefined(argv[1]) && !JS_IsNull(argv[1])) {
        msg_s = JS_ToCString(ctx, argv[1]);
        if (!msg_s) {
            if (code_s) JS_FreeCString(ctx, code_s);
            JS_FreeValue(ctx, proto);
            return JS_EXCEPTION;
        }
    }
    int32_t ncode = 0;
    if (argc > 2 && !JS_IsUndefined(argv[2]) && JS_ToInt32(ctx, &ncode, argv[2]) < 0) {
        if (msg_s) JS_FreeCString(ctx, msg_s);
        if (code_s) JS_FreeCString(ctx, code_s);
        JS_FreeValue(ctx, proto);
        return JS_EXCEPTION;
    }
    JSValue obj = new_emb_error_obj(ctx, proto, code_s, msg_s, ncode);
    if (msg_s) JS_FreeCString(ctx, msg_s);
    if (code_s) JS_FreeCString(ctx, code_s);
    JS_FreeValue(ctx, proto);
    return obj;
}

static JSValue make_emb_error_str(JSContext *ctx, const char *code, const char *msg, int32_t native_code)
{
    AsterScript *s = script_context(ctx);
    ScriptEmb *b = s ? (ScriptEmb *)s->emb_binding : NULL;
    return new_emb_error_obj(ctx, b ? b->error_proto : JS_UNDEFINED, code, msg, native_code);
}

static JSValue make_emb_error(JSContext *ctx, const AsterEmbError *err)
{
    const char *code = aster_emb_error_code_string(err ? err->code : ASTER_EMB_ERR_INTERNAL);
    const char *msg = (err && err->message[0]) ? err->message : code;
    return make_emb_error_str(ctx, code, msg, err ? err->native_code : 0);
}

static JSValue throw_emb_error_str(JSContext *ctx, const char *code, const char *msg, int32_t native_code)
{
    JSValue e = make_emb_error_str(ctx, code, msg, native_code);
    return JS_IsException(e) ? e : JS_Throw(ctx, e);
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

static JSValue reject_with_error(JSContext *ctx, JSValue err_val)
{
    if (JS_IsException(err_val)) return JS_EXCEPTION;
    JSValue funcs[2];
    JSValue promise = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(promise)) { JS_FreeValue(ctx, err_val); return JS_EXCEPTION; }
    JSValue r = JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &err_val);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, err_val);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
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
                if (dst && boff + v->as.bytes.len <= ab_sz)
                    memcpy(dst + boff, v->as.bytes.data, v->as.bytes.len);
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
        size_t boff = 0, blen = 0, bpe = 0;
        JSValue ab = JS_GetTypedArrayBuffer(ctx, val, &boff, &blen, &bpe);
        if (!JS_IsException(ab)) {
            size_t ab_sz = 0;
            uint8_t *base = JS_GetArrayBuffer(ctx, &ab_sz, ab);
            if (!base || boff + blen > ab_sz) { JS_FreeValue(ctx, ab); return false; }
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

        if (JS_IsArray(ctx, val) > 0) {
            JSValue len_v = JS_GetPropertyStr(ctx, val, "length");
            uint32_t len = 0;
            (void)JS_ToUint32(ctx, &len, len_v);
            JS_FreeValue(ctx, len_v);
            if (len == 0u) { *out = aster_emb_val_array(NULL, 0u); return true; }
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

        JSPropertyEnum *props = NULL;
        uint32_t prop_count = 0;
        if (JS_GetOwnPropertyNames(ctx, &props, &prop_count, val,
                                   JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0)
            return false;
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
        if (!fields) { JS_FreePropertyEnum(ctx, props, prop_count); return false; }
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

static bool is_typed_or_buffer(JSContext *ctx, JSValueConst val)
{
    if (!JS_IsObject(val)) return false;
    size_t boff = 0, blen = 0, bpe = 0;
    JSValue ab = JS_GetTypedArrayBuffer(ctx, val, &boff, &blen, &bpe);
    if (!JS_IsException(ab)) { JS_FreeValue(ctx, ab); return true; }
    JS_FreeValue(ctx, JS_GetException(ctx));
    size_t sz = 0;
    if (JS_GetArrayBuffer(ctx, &sz, val)) return true;
    if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));
    return false;
}

/* --- Info / Stats helpers --- */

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

static void ring_finalizer(JSRuntime *rt, JSValue val)
{
    js_free_rt(rt, JS_GetOpaque(val, emb_ring_class_id));
}

/* --- Native async callbacks --- */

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
    JSValue signal = r->signal;
    JSValue abort_fn = r->abort_fn;
    aster_free(s->owner, r);

    if (s->closing || !s->context) {
        JS_FreeValueRT(s->runtime, resolve);
        JS_FreeValueRT(s->runtime, reject);
        JS_FreeValueRT(s->runtime, signal);
        JS_FreeValueRT(s->runtime, abort_fn);
        return;
    }

    JSContext *jctx = s->context;
    script_enter(s);
    if (JS_IsObject(signal) && JS_IsFunction(jctx, abort_fn)) {
        JSValue rm_fn = JS_GetPropertyStr(jctx, signal, "removeEventListener");
        if (JS_IsFunction(jctx, rm_fn)) {
            JSValue ev_str = JS_NewString(jctx, "abort");
            JSValueConst rargs[2] = {ev_str, abort_fn};
            JSValue rv = JS_Call(jctx, rm_fn, signal, 2, rargs);
            if (JS_IsException(rv)) JS_FreeValue(jctx, JS_GetException(jctx));
            else JS_FreeValue(jctx, rv);
            JS_FreeValue(jctx, ev_str);
        } else if (JS_IsException(rm_fn)) {
            JS_FreeValue(jctx, JS_GetException(jctx));
        }
        JS_FreeValue(jctx, rm_fn);
    }
    JS_FreeValue(jctx, signal);
    JS_FreeValue(jctx, abort_fn);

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

/* --- AsterRingHandle methods --- */

static int detect_ring_array_kind(JSContext *ctx, JSValueConst val)
{
    static const struct { const char *name; int kind; } k_types[4] = {
        {"Int32Array", 3}, {"Int16Array", 1}, {"Float32Array", 4}, {"Uint8Array", 0}
    };
    JSValue global = JS_GetGlobalObject(ctx);
    if (JS_IsException(global)) return -2;
    for (int i = 0; i < 4; ++i) {
        JSValue ctor = JS_GetPropertyStr(ctx, global, k_types[i].name);
        int inst = JS_IsException(ctor) ? -1 : JS_IsInstanceOf(ctx, val, ctor);
        JS_FreeValue(ctx, ctor);
        if (inst < 0) { JS_FreeValue(ctx, global); return -2; }
        if (inst > 0) { JS_FreeValue(ctx, global); return k_types[i].kind; }
    }
    JS_FreeValue(ctx, global);
    return -1;
}

static JSValue ring_drain_into(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    EmbRingWrap *w = JS_GetOpaque(self, emb_ring_class_id);
    if (!w) return JS_ThrowTypeError(ctx, "Illegal AsterRingHandle receiver");
    if (w->closed) return throw_emb_error_str(ctx, "CLOSED", "ring is closed", 0);
    JSValueConst ta = argc ? argv[0] : JS_UNDEFINED;
    int kind = detect_ring_array_kind(ctx, ta);
    if (kind == -2) return JS_EXCEPTION;
    if (kind < 0)
        return throw_emb_error_str(ctx, "INVALID_ARG",
                                   "drainInto expects Uint8Array/Int16Array/Int32Array/Float32Array", 0);

    AsterScript *s = script_context(ctx);
    AsterRing *ring = aster_emb_ring_get(s->owner, w->id);
    if (!ring) return throw_emb_status(ctx, ASTER_CLOSED, "ring is closed");

    size_t boff = 0, blen = 0, bpe = 0, ab_sz = 0;
    JSValue ab = JS_GetTypedArrayBuffer(ctx, ta, &boff, &blen, &bpe);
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

    if (kind == 3 && bpe == 4u)
        (void)aster_ring_drain_i32(ring, (int32_t *)(void *)dst, (uint32_t)(blen / 4u), &dr);
    else if (kind == 1 && bpe == 2u)
        (void)aster_ring_drain_i16(ring, (int16_t *)(void *)dst, (uint32_t)(blen / 2u), &dr);
    else if (kind == 4 && bpe == 4u)
        (void)aster_ring_drain_f32(ring, (float *)(void *)dst, (uint32_t)(blen / 4u), &dr);
    else {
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

static JSValue ring_stats_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    EmbRingWrap *w = JS_GetOpaque(self, emb_ring_class_id);
    if (!w) return JS_ThrowTypeError(ctx, "Illegal AsterRingHandle receiver");
    if (w->closed) return throw_emb_error_str(ctx, "CLOSED", "ring is closed", 0);
    AsterRing *ring = aster_emb_ring_get(script_context(ctx)->owner, w->id);
    if (!ring) return throw_emb_status(ctx, ASTER_CLOSED, "ring is closed");
    AsterRingStats st;
    aster_ring_stats(ring, &st);
    return ring_stats_to_js(ctx, &st);
}

static JSValue ring_reset_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    EmbRingWrap *w = JS_GetOpaque(self, emb_ring_class_id);
    if (!w) return JS_ThrowTypeError(ctx, "Illegal AsterRingHandle receiver");
    if (w->closed) return throw_emb_error_str(ctx, "CLOSED", "ring is closed", 0);
    AsterRing *ring = aster_emb_ring_get(script_context(ctx)->owner, w->id);
    if (!ring) return throw_emb_status(ctx, ASTER_CLOSED, "ring is closed");
    aster_ring_reset(ring);
    return JS_UNDEFINED;
}

static JSValue ring_close_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    EmbRingWrap *w = JS_GetOpaque(self, emb_ring_class_id);
    if (!w) return JS_ThrowTypeError(ctx, "Illegal AsterRingHandle receiver");
    if (w->closed) return JS_UNDEFINED;
    w->closed = true;
    AsterScript *s = script_context(ctx);
    ScriptEmb *b = s ? (ScriptEmb *)s->emb_binding : NULL;
    if (b) {
        for (EmbJSRing *rg = b->rings; rg; rg = rg->next) {
            if (rg->id == w->id) { remove_ring(b, rg); break; }
        }
    }
    return JS_UNDEFINED;
}

/* --- AsterEmbHandle methods --- */

static JSValue abort_cancel_cb(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv,
                               int magic, JSValue *data)
{
    (void)self; (void)argc; (void)argv; (void)magic;
    double rid = 0;
    if (JS_ToFloat64(ctx, &rid, data[0]) == 0)
        (void)aster_emb_cancel(script_context(ctx)->owner, (uint64_t)rid);
    return JS_UNDEFINED;
}

static JSValue handle_call_impl(JSContext *ctx, EmbJSHandle *h, const char *method,
                                JSValueConst args_val, JSValueConst opts_val)
{
    AsterScript *s = script_context(ctx);
    ScriptEmb *b = (ScriptEmb *)s->emb_binding;

    JSValue signal = JS_UNDEFINED;
    if (JS_IsObject(opts_val)) {
        signal = JS_GetPropertyStr(ctx, opts_val, "signal");
        if (JS_IsException(signal)) {
            JSValue exc = JS_GetException(ctx);
            return reject_with_error(ctx, exc);
        }
        if (JS_IsObject(signal)) {
            JSValue ab_v = JS_GetPropertyStr(ctx, signal, "aborted");
            if (JS_IsException(ab_v)) {
                JS_FreeValue(ctx, signal);
                return reject_with_error(ctx, JS_GetException(ctx));
            }
            bool is_aborted = JS_ToBool(ctx, ab_v) != 0;
            JS_FreeValue(ctx, ab_v);
            if (is_aborted) {
                JS_FreeValue(ctx, signal);
                return reject_with_error(ctx, make_emb_error_str(ctx, "CANCELLED", "aborted before call", 0));
            }
        }
    }

    if (!h->native) {
        JS_FreeValue(ctx, signal);
        AsterEmbError err;
        aster_emb_error_set(&err, ASTER_EMB_ERR_CLOSED, 0, "handle is closed");
        return reject_with_error(ctx, make_emb_error(ctx, &err));
    }

    AsterEmbValue c_args = aster_emb_val_null();
    if (!js_to_emb_val(ctx, s->owner, args_val, &c_args, 0u)) {
        JS_FreeValue(ctx, signal);
        AsterEmbError err;
        aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "failed to convert call args");
        return reject_with_error(ctx, make_emb_error(ctx, &err));
    }

    if (aster_emb_is_sync_only(h->native)) {
        JS_FreeValue(ctx, signal);
        AsterEmbValue c_res = aster_emb_val_null();
        AsterEmbError err;
        AsterStatus st = aster_emb_call_sync_borrowed(h->native, method, &c_args, &c_res, &err);
        aster_emb_value_free(s->owner, &c_args);
        if (st != ASTER_OK) return reject_with_error(ctx, make_emb_error(ctx, &err));
        JSValue funcs[2];
        JSValue promise = JS_NewPromiseCapability(ctx, funcs);
        if (JS_IsException(promise)) return promise;
        JSValue settled = emb_val_to_js(ctx, &c_res, 0u);
        JSValue cr = JS_IsException(settled) ? JS_EXCEPTION : JS_Call(ctx, funcs[0], JS_UNDEFINED, 1, &settled);
        JS_FreeValue(ctx, settled);
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        if (JS_IsException(cr)) { JS_FreeValue(ctx, promise); return JS_EXCEPTION; }
        JS_FreeValue(ctx, cr);
        return promise;
    }

    EmbJSRequest *r = (EmbJSRequest *)aster_allocate(s->owner, sizeof(*r));
    if (!r) {
        JS_FreeValue(ctx, signal);
        aster_emb_value_free(s->owner, &c_args);
        return JS_ThrowOutOfMemory(ctx);
    }
    JSValue funcs[2];
    JSValue promise = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(promise)) {
        JS_FreeValue(ctx, signal);
        aster_emb_value_free(s->owner, &c_args);
        aster_free(s->owner, r);
        return promise;
    }
    *r = (EmbJSRequest){
        .service = b, .resolve = funcs[0], .reject = funcs[1],
        .signal = JS_UNDEFINED, .abort_fn = JS_UNDEFINED
    };
    AsterStatus st = aster_emb_call(h->native, method, &c_args, on_request_complete, r, &r->id);
    aster_emb_value_free(s->owner, &c_args);
    if (st != ASTER_OK) {
        JS_FreeValue(ctx, signal);
        JS_FreeValue(ctx, r->resolve);
        JS_FreeValue(ctx, r->reject);
        JS_FreeValue(ctx, promise);
        aster_free(s->owner, r);
        AsterEmbError err;
        aster_emb_error_set(&err, aster_emb_error_from_status(st), 0, aster_status_string(st));
        return reject_with_error(ctx, make_emb_error(ctx, &err));
    }
    r->next = b->requests;
    b->requests = r;

    if (JS_IsObject(signal)) {
        JSValue add_fn = JS_GetPropertyStr(ctx, signal, "addEventListener");
        if (JS_IsFunction(ctx, add_fn)) {
            JSValue id_v = JS_NewFloat64(ctx, (double)r->id);
            JSValue cb = JS_NewCFunctionData(ctx, abort_cancel_cb, 0, 0, 1, &id_v);
            JS_FreeValue(ctx, id_v);
            JSValue once_obj = JS_NewObject(ctx);
            JSValue ev_str = JS_NewString(ctx, "abort");
            if (!JS_IsException(cb) && !JS_IsException(once_obj) && !JS_IsException(ev_str)) {
                JS_DefinePropertyValueStr(ctx, once_obj, "once", JS_TRUE, JS_PROP_C_W_E);
                /* Save before calling addEventListener in case signal triggers synchronously */
                r->signal = JS_DupValue(ctx, signal);
                r->abort_fn = JS_DupValue(ctx, cb);
                JSValueConst aargs[3] = {ev_str, cb, once_obj};
                JSValue rv = JS_Call(ctx, add_fn, signal, 3, aargs);
                if (JS_IsException(rv)) JS_FreeValue(ctx, JS_GetException(ctx));
                else JS_FreeValue(ctx, rv);
            }
            JS_FreeValue(ctx, ev_str);
            JS_FreeValue(ctx, once_obj);
            JS_FreeValue(ctx, cb);
        } else if (JS_IsException(add_fn)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, add_fn);
    }
    JS_FreeValue(ctx, signal);
    return promise;
}

static JSValue handle_call_sync_impl(JSContext *ctx, EmbJSHandle *h, const char *method, JSValueConst args_val)
{
    if (!h->native) return throw_emb_status(ctx, ASTER_CLOSED, "handle is closed");
    Aster *owner = h->service->script->owner;
    AsterEmbValue c_args = aster_emb_val_null();
    if (!js_to_emb_val(ctx, owner, args_val, &c_args, 0u))
        return throw_emb_status(ctx, ASTER_INVALID, "failed to convert call args");
    AsterEmbValue c_res = aster_emb_val_null();
    AsterEmbError err;
    AsterStatus st = aster_emb_call_sync_borrowed(h->native, method, &c_args, &c_res, &err);
    aster_emb_value_free(owner, &c_args);
    if (st != ASTER_OK) return throw_emb_error(ctx, &err);
    return emb_val_to_js(ctx, &c_res, 0u);
}

static EmbJSHandle *check_emb_handle(JSContext *ctx, JSValueConst self)
{
    return (EmbJSHandle *)JS_GetOpaque2(ctx, self, emb_handle_class_id);
}

static JSValue handle_call_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    EmbJSHandle *h = check_emb_handle(ctx, self);
    if (!h) return JS_EXCEPTION;
    const char *m = JS_ToCString(ctx, argc ? argv[0] : JS_UNDEFINED);
    if (!m) return reject_with_error(ctx, JS_GetException(ctx));
    JSValue res = handle_call_impl(ctx, h, m, argc > 1 ? argv[1] : JS_NULL, argc > 2 ? argv[2] : JS_UNDEFINED);
    JS_FreeCString(ctx, m);
    return res;
}

static JSValue handle_call_sync_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    EmbJSHandle *h = check_emb_handle(ctx, self);
    if (!h) return JS_EXCEPTION;
    const char *m = JS_ToCString(ctx, argc ? argv[0] : JS_UNDEFINED);
    if (!m) return JS_EXCEPTION;
    JSValue res = handle_call_sync_impl(ctx, h, m, argc > 1 ? argv[1] : JS_NULL);
    JS_FreeCString(ctx, m);
    return res;
}

static JSValue unsub_thunk(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv,
                           int magic, JSValue *data)
{
    (void)self; (void)argc; (void)argv; (void)magic;
    double d = 0;
    if (JS_ToFloat64(ctx, &d, data[0]) < 0) return JS_FALSE;
    uint64_t sid = (uint64_t)d;
    if (!sid) return JS_FALSE;
    data[0] = JS_NewInt32(ctx, 0);
    AsterScript *s = script_context(ctx);
    ScriptEmb *b = s ? (ScriptEmb *)s->emb_binding : NULL;
    if (!b) return JS_FALSE;
    for (EmbJSSub *sub = b->subs; sub; sub = sub->next) {
        if (sub->id == sid) {
            remove_sub(b, sub);
            return JS_TRUE;
        }
    }
    return JS_FALSE;
}

static JSValue handle_on_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    EmbJSHandle *h = check_emb_handle(ctx, self);
    if (!h) return JS_EXCEPTION;
    if (argc < 2 || !JS_IsFunction(ctx, argv[1]))
        return throw_emb_error_str(ctx, "INVALID_ARG", "event listener must be a function", 0);
    if (!h->native) return throw_emb_status(ctx, ASTER_CLOSED, "handle is closed");

    const char *ev = JS_ToCString(ctx, argv[0]);
    if (!ev) return JS_EXCEPTION;
    ScriptEmb *b = h->service;
    Aster *owner = b->script->owner;
    AsterEmbValue c_filter = aster_emb_val_null();
    if (argc > 2 && !JS_IsUndefined(argv[2]) && !js_to_emb_val(ctx, owner, argv[2], &c_filter, 0u)) {
        JS_FreeCString(ctx, ev);
        return throw_emb_status(ctx, ASTER_INVALID, "invalid event filter");
    }
    EmbJSSub *sub = (EmbJSSub *)aster_allocate(owner, sizeof(*sub));
    if (!sub) {
        JS_FreeCString(ctx, ev);
        aster_emb_value_free(owner, &c_filter);
        return JS_ThrowOutOfMemory(ctx);
    }
    *sub = (EmbJSSub){.service = b, .handle = h, .callback = JS_DupValue(ctx, argv[1])};
    AsterStatus st = aster_emb_subscribe(h->native, ev, &c_filter, on_event_emit, sub, &sub->id);
    JS_FreeCString(ctx, ev);
    aster_emb_value_free(owner, &c_filter);
    if (st != ASTER_OK) {
        JS_FreeValue(ctx, sub->callback);
        aster_free(owner, sub);
        return throw_emb_status(ctx, st, NULL);
    }
    sub->next = b->subs;
    b->subs = sub;

    JSValue sid_v = JS_NewFloat64(ctx, (double)sub->id);
    JSValue fn = JS_NewCFunctionData(ctx, unsub_thunk, 0, 0, 1, &sid_v);
    JS_FreeValue(ctx, sid_v);
    return fn;
}

static JSValue handle_open_ring_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    EmbJSHandle *h = check_emb_handle(ctx, self);
    if (!h) return JS_EXCEPTION;
    if (!h->native) return throw_emb_status(ctx, ASTER_CLOSED, "handle is closed");

    const char *def_src = (h->dom_spec && h->dom_spec->default_ring) ? h->dom_spec->default_ring : "default";
    const char *csrc = NULL;
    JSValueConst opts_val = JS_UNDEFINED;
    if (argc > 0 && JS_IsString(argv[0])) {
        csrc = JS_ToCString(ctx, argv[0]);
        if (!csrc) return JS_EXCEPTION;
        opts_val = argc > 1 ? argv[1] : JS_UNDEFINED;
    } else {
        opts_val = argc > 0 ? argv[0] : JS_UNDEFINED;
    }
    const char *source = csrc ? csrc : def_src;

    JSValue wm_cb = JS_UNDEFINED;
    if (JS_IsObject(opts_val)) {
        wm_cb = JS_GetPropertyStr(ctx, opts_val, "onWatermark");
        if (JS_IsException(wm_cb)) {
            if (csrc) JS_FreeCString(ctx, csrc);
            return JS_EXCEPTION;
        }
        if (!JS_IsFunction(ctx, wm_cb)) {
            JS_FreeValue(ctx, wm_cb);
            wm_cb = JS_UNDEFINED;
        }
    }

    ScriptEmb *b = h->service;
    Aster *owner = b->script->owner;
    AsterEmbValue c_opts = aster_emb_val_null();
    if (JS_IsObject(opts_val) && !js_to_emb_val(ctx, owner, opts_val, &c_opts, 0u)) {
        JS_FreeValue(ctx, wm_cb);
        if (csrc) JS_FreeCString(ctx, csrc);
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
            JS_FreeValue(ctx, wm_cb);
            if (csrc) JS_FreeCString(ctx, csrc);
            aster_emb_value_free(owner, &c_opts);
            return throw_emb_status(ctx, ASTER_INVALID, "unknown ring overflow policy");
        }
    }
    if (aster_emb_obj_get_str(&c_opts, "sampleFormat", &sval, NULL)) {
        if (!aster_ring_format_from_name(sval, &rcfg.sample_format)) {
            JS_FreeValue(ctx, wm_cb);
            if (csrc) JS_FreeCString(ctx, csrc);
            aster_emb_value_free(owner, &c_opts);
            return throw_emb_status(ctx, ASTER_INVALID, "unknown ring sampleFormat");
        }
    }

    EmbJSRing *rg = (EmbJSRing *)aster_allocate(owner, sizeof(*rg));
    if (!rg) {
        JS_FreeValue(ctx, wm_cb);
        if (csrc) JS_FreeCString(ctx, csrc);
        aster_emb_value_free(owner, &c_opts);
        return JS_ThrowOutOfMemory(ctx);
    }
    *rg = (EmbJSRing){.service = b, .handle = h, .callback = wm_cb};
    AsterRing *ring = NULL;
    AsterEmbError err;
    AsterStatus st = aster_emb_ring_open(
        h->native, source, &rcfg, &c_opts,
        JS_IsFunction(ctx, wm_cb) ? on_ring_watermark : NULL, rg,
        &rg->id, &ring, &err);
    if (csrc) JS_FreeCString(ctx, csrc);
    aster_emb_value_free(owner, &c_opts);
    if (st != ASTER_OK) {
        JS_FreeValue(ctx, rg->callback);
        aster_free(owner, rg);
        return throw_emb_error(ctx, &err);
    }
    rg->next = b->rings;
    b->rings = rg;

    const AsterRingConfig *actual = aster_ring_config(ring);
    AsterRingStats rstats;
    aster_ring_stats(ring, &rstats);
    JSValue obj = JS_NewObjectClass(ctx, emb_ring_class_id);
    if (JS_IsException(obj)) return obj;
    EmbRingWrap *w = js_malloc(ctx, sizeof(*w));
    if (!w) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    *w = (EmbRingWrap){.id = rg->id, .closed = false};
    JS_SetOpaque(obj, w);

    if (JS_DefinePropertyValueStr(ctx, obj, "id", JS_NewFloat64(ctx, (double)rg->id), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, obj, "frameBytes", JS_NewUint32(ctx, actual->frame_bytes), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, obj, "capacityFrames", JS_NewUint32(ctx, actual->capacity_frames), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, obj, "capacityBytes", JS_NewFloat64(ctx, (double)rstats.capacity_bytes), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, obj, "sampleFormat", JS_NewString(ctx, aster_ring_format_name(actual->sample_format)), JS_PROP_C_W_E) < 0 ||
        JS_DefinePropertyValueStr(ctx, obj, "overflow", JS_NewString(ctx, aster_ring_overflow_name(actual->overflow_policy)), JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue handle_snapshot_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    EmbJSHandle *h = check_emb_handle(ctx, self);
    if (!h) return JS_EXCEPTION;
    if (!h->native) return throw_emb_status(ctx, ASTER_CLOSED, "handle is closed");
    AsterEmbValue sv;
    AsterStatus st = aster_emb_get_state(h->native, &sv);
    if (st != ASTER_OK) return throw_emb_status(ctx, st, NULL);
    return emb_val_to_js(ctx, &sv, 0u);
}

static JSValue handle_close_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    EmbJSHandle *h = check_emb_handle(ctx, self);
    if (!h) return JS_EXCEPTION;
    close_js_handle(h);
    return JS_UNDEFINED;
}

static JSValue normalize_shorthand_args(JSContext *ctx, const EmbMethodSpec *spec,
                                        JSValueConst a0, JSValueConst a1)
{
    if (spec->pair0) {
        if (JS_IsObject(a0) && !is_typed_or_buffer(ctx, a0))
            return JS_DupValue(ctx, a0);
        JSValue o = JS_NewObject(ctx);
        if (JS_IsException(o)) return o;
        if (JS_SetPropertyStr(ctx, o, spec->pair0, JS_DupValue(ctx, a0)) < 0) {
            JS_FreeValue(ctx, o);
            return JS_EXCEPTION;
        }
        if (spec->pair1 && !JS_IsUndefined(a1) &&
            JS_SetPropertyStr(ctx, o, spec->pair1, JS_DupValue(ctx, a1)) < 0) {
            JS_FreeValue(ctx, o);
            return JS_EXCEPTION;
        }
        return o;
    }
    if (spec->shorthand) {
        if (JS_IsUndefined(a0) || JS_IsNull(a0)) return JS_NewObject(ctx);
        if (JS_IsObject(a0) && !is_typed_or_buffer(ctx, a0))
            return JS_DupValue(ctx, a0);
        JSValue o = JS_NewObject(ctx);
        if (JS_IsException(o)) return o;
        if (JS_SetPropertyStr(ctx, o, spec->shorthand, JS_DupValue(ctx, a0)) < 0) {
            JS_FreeValue(ctx, o);
            return JS_EXCEPTION;
        }
        return o;
    }
    return JS_IsUndefined(a0) ? JS_NewObject(ctx) : JS_DupValue(ctx, a0);
}

static JSValue emb_shorthand_method(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int magic)
{
    EmbJSHandle *h = check_emb_handle(ctx, self);
    if (!h) return JS_EXCEPTION;
    const EmbMethodSpec *spec = &k_emb_methods[magic];
    JSValueConst a0 = argc > 0 ? argv[0] : JS_UNDEFINED;
    JSValueConst a1 = argc > 1 ? argv[1] : JS_UNDEFINED;
    JSValueConst a2 = argc > 2 ? argv[2] : JS_UNDEFINED;

    if (spec->is_sync) {
        JSValue norm = normalize_shorthand_args(ctx, spec, a0, a1);
        if (JS_IsException(norm)) return norm;
        JSValue res = handle_call_sync_impl(ctx, h, spec->name, norm);
        JS_FreeValue(ctx, norm);
        return res;
    }

    JSValue norm = JS_UNDEFINED;
    JSValueConst opts = JS_UNDEFINED;
    if (spec->pair0) {
        if (JS_IsObject(a0) && !is_typed_or_buffer(ctx, a0)) {
            norm = JS_DupValue(ctx, a0);
            opts = a1;
        } else {
            norm = normalize_shorthand_args(ctx, spec, a0, a1);
            opts = a2;
        }
    } else {
        norm = normalize_shorthand_args(ctx, spec, a0, a1);
        if (JS_IsObject(a1)) {
            JSAtom sig_atom = JS_NewAtom(ctx, "signal");
            int has = sig_atom != JS_ATOM_NULL ? JS_HasProperty(ctx, a1, sig_atom) : 0;
            if (sig_atom != JS_ATOM_NULL) JS_FreeAtom(ctx, sig_atom);
            if (has > 0) opts = a1;
        }
    }
    if (JS_IsException(norm)) return norm;
    JSValue res = handle_call_impl(ctx, h, spec->name, norm, opts);
    JS_FreeValue(ctx, norm);
    return res;
}

static JSValue open_handle_obj(JSContext *ctx, const char *name, bool is_custom)
{
    AsterScript *s = script_context(ctx);
    ScriptEmb *b = (ScriptEmb *)s->emb_binding;
    AsterEmbHandle *nh = NULL;
    AsterStatus st = is_custom ? aster_emb_open_custom(s->owner, name, &nh) :
        aster_emb_open(s->owner, name, &nh);
    if (st != ASTER_OK) return throw_emb_status(ctx, st, NULL);

    EmbJSHandle *h = (EmbJSHandle *)aster_allocate(s->owner, sizeof(*h));
    if (!h) {
        (void)aster_emb_close(nh);
        return JS_ThrowOutOfMemory(ctx);
    }
    JSValue obj = JS_NewObjectClass(ctx, b->class_id);
    if (JS_IsException(obj)) {
        (void)aster_emb_close(nh);
        aster_free(s->owner, h);
        return obj;
    }
    AsterEmbInfo info;
    AsterStatus info_st = aster_emb_handle_info(nh, &info);
    if (info_st != ASTER_OK) {
        (void)aster_emb_close(nh);
        aster_free(s->owner, h);
        JS_FreeValue(ctx, obj);
        return throw_emb_status(ctx, info_st, NULL);
    }
    const EmbDomainSpec *dspec = find_domain_spec(aster_emb_domain_name(info.domain));
    *h = (EmbJSHandle){
        .service = b, .native = nh, .dom_spec = dspec, .weak = obj, .next = b->handles
    };
    b->handles = h;
    JS_SetOpaque(obj, h);

    if (JS_DefinePropertyValueStr(ctx, obj, "provider", info_to_js(ctx, &info), JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    if (dspec && dspec->method_count > 0) {
        for (uint16_t i = 0; i < dspec->method_count; ++i) {
            int midx = (int)(dspec->method_offset + i);
            JSValue fn = JS_NewCFunctionMagic(ctx, emb_shorthand_method, k_emb_methods[midx].name, 0,
                                              JS_CFUNC_generic_magic, midx);
            if (JS_IsException(fn) ||
                JS_DefinePropertyValueStr(ctx, obj, k_emb_methods[midx].name, fn, JS_PROP_C_W_E) < 0) {
                JS_FreeValue(ctx, obj);
                return JS_EXCEPTION;
            }
        }
    }
    return obj;
}

/* --- aster.emb top-level namespace methods & lazy getters --- */

static JSValue emb_ns_domains(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) return arr;
    for (uint32_t i = 0; i < EMB_SCHEMA_DOMAIN_COUNT; ++i) {
        if (JS_DefinePropertyValueUint32(ctx, arr, i, JS_NewString(ctx, k_emb_domains[i].name), JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, arr);
            return JS_EXCEPTION;
        }
    }
    return arr;
}

static JSValue emb_ns_list(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    Aster *owner = script_context(ctx)->owner;
    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) return arr;
    size_t n = aster_emb_count(owner);
    for (size_t i = 0; i < n; ++i) {
        AsterEmbInfo info;
        if (aster_emb_info(owner, i, &info) != ASTER_OK) break;
        JSValue item = info_to_js(ctx, &info);
        if (JS_IsException(item) || JS_SetPropertyUint32(ctx, arr, (uint32_t)i, item) < 0) {
            JS_FreeValue(ctx, arr);
            return JS_EXCEPTION;
        }
    }
    return arr;
}

static JSValue emb_ns_stats(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    AsterEmbStats st = aster_emb_stats(script_context(ctx)->owner);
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

static JSValue emb_ns_open(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int is_custom)
{
    (void)self;
    const char *name = JS_ToCString(ctx, argc ? argv[0] : JS_UNDEFINED);
    if (!name) return JS_EXCEPTION;
    JSValue res = open_handle_obj(ctx, name, is_custom != 0);
    JS_FreeCString(ctx, name);
    return res;
}

static JSValue emb_ns_open_ring(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    JSValueConst target = argc ? argv[0] : JS_UNDEFINED;
    JSValue opened = JS_UNDEFINED;
    if (JS_IsString(target)) {
        const char *name = JS_ToCString(ctx, target);
        if (!name) return JS_EXCEPTION;
        opened = open_handle_obj(ctx, name, false);
        JS_FreeCString(ctx, name);
        if (JS_IsException(opened)) return opened;
        target = opened;
    }
    JSValue fn = JS_IsObject(target) ? JS_GetPropertyStr(ctx, target, "openRing") : JS_ThrowTypeError(ctx, "Expected domain name or EmbHandle");
    JSValueConst arg = argc > 1 ? argv[1] : JS_UNDEFINED;
    JSValue res = JS_IsException(fn) ? JS_EXCEPTION : JS_Call(ctx, fn, target, argc > 1 ? 1 : 0, &arg);
    JS_FreeValue(ctx, fn);
    JS_FreeValue(ctx, opened);
    return res;
}

static JSValue emb_lazy_enum_get(JSContext *ctx, JSValueConst self, int idx)
{
    const EmbEnumSpec *spec = &k_emb_enums[idx];
    JSValue o = JS_NewObject(ctx);
    if (JS_IsException(o)) return o;
    for (uint16_t i = 0; i < spec->entry_count; ++i) {
        const EmbEnumEntry *e = &k_emb_enum_entries[spec->entry_offset + i];
        if (JS_DefinePropertyValueStr(ctx, o, e->key, JS_NewString(ctx, e->val), JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, o);
            return JS_EXCEPTION;
        }
    }
    if (script_freeze_object(ctx, o) < 0) {
        JS_FreeValue(ctx, o);
        return JS_EXCEPTION;
    }
    if (JS_IsObject(self))
        (void)JS_DefinePropertyValueStr(ctx, self, spec->name, JS_DupValue(ctx, o), JS_PROP_C_W_E);
    return o;
}

static JSValue emb_lazy_domain_get(JSContext *ctx, JSValueConst self, int idx)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    ScriptEmb *b = s ? (ScriptEmb *)s->emb_binding : NULL;
    if (!b) return JS_ThrowTypeError(ctx, "aster.emb detached");
    if (!JS_IsUndefined(b->lazy_defaults[idx]))
        return JS_DupValue(ctx, b->lazy_defaults[idx]);
    JSValue h = open_handle_obj(ctx, k_emb_domains[idx].name, false);
    if (JS_IsException(h)) return h;
    b->lazy_defaults[idx] = JS_DupValue(ctx, h);
    return h;
}

int script_emb_init(AsterScript *s)
{
    ScriptEmb *b = (ScriptEmb *)aster_allocate(s->owner, sizeof(*b));
    if (!b) return -1;
    memset(b, 0, sizeof(*b));
    b->script = s;
    b->error_proto = JS_UNDEFINED;
    b->error_ctor = JS_UNDEFINED;
    for (size_t i = 0; i <= EMB_SCHEMA_DOMAIN_COUNT; ++i) b->lazy_defaults[i] = JS_UNDEFINED;
    s->emb_binding = b;

    b->class_id = JS_NewClassID(&emb_handle_class_id);
    b->ring_class_id = JS_NewClassID(&emb_ring_class_id);
    JSClassDef h_cls = {.class_name = "AsterEmbHandle", .finalizer = handle_finalizer};
    JSClassDef r_cls = {.class_name = "AsterRingHandle", .finalizer = ring_finalizer};
    if (script_ensure_class(s->runtime, b->class_id, &h_cls) < 0 ||
        script_ensure_class(s->runtime, b->ring_class_id, &r_cls) < 0)
        return -1;

    JSContext *ctx = s->context;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue err_base = JS_IsException(global) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, global, "Error");
    JSValue err_base_proto = JS_IsException(err_base) ? JS_EXCEPTION : JS_GetPropertyStr(ctx, err_base, "prototype");
    JSValue err_proto = JS_IsException(err_base_proto) ? JS_EXCEPTION : JS_NewObjectProto(ctx, err_base_proto);
    JSValue err_ctor = JS_NewCFunction2(ctx, emb_error_ctor, "AsterEmbError", 2, JS_CFUNC_constructor, 0);
    JSValue h_proto = JS_NewObject(ctx);
    JSValue r_proto = JS_NewObject(ctx);
    JSValue emb_ns = JS_NewObject(ctx);
    JSValue aster_ns = JS_UNDEFINED;
    int status = -1;

    if (JS_IsException(global) || JS_IsException(err_proto) || JS_IsException(err_ctor) ||
        JS_IsException(h_proto) || JS_IsException(r_proto) || JS_IsException(emb_ns))
        goto done;

    if (JS_DefinePropertyValueStr(ctx, err_proto, "name", JS_NewString(ctx, "AsterEmbError"), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_SetConstructor(ctx, err_ctor, err_proto) < 0 ||
        JS_SetPrototype(ctx, err_ctor, err_base) < 0)
        goto done;
    b->error_proto = JS_DupValue(ctx, err_proto);
    b->error_ctor = JS_DupValue(ctx, err_ctor);

    static const JSCFunctionListEntry handle_methods[] = {
        SCRIPT_IDL_METHOD("call", 1, handle_call_method),
        SCRIPT_IDL_METHOD("callSync", 1, handle_call_sync_method),
        SCRIPT_IDL_METHOD("on", 2, handle_on_method),
        SCRIPT_IDL_METHOD("openRing", 0, handle_open_ring_method),
        SCRIPT_IDL_METHOD("snapshot", 0, handle_snapshot_method),
        SCRIPT_IDL_METHOD("close", 0, handle_close_method)
    };
    static const JSCFunctionListEntry ring_methods[] = {
        SCRIPT_IDL_METHOD("drainInto", 1, ring_drain_into),
        SCRIPT_IDL_METHOD("stats", 0, ring_stats_method),
        SCRIPT_IDL_METHOD("reset", 0, ring_reset_method),
        SCRIPT_IDL_METHOD("close", 0, ring_close_method)
    };
    static const JSCFunctionListEntry ns_methods[] = {
        SCRIPT_IDL_METHOD("domains", 0, emb_ns_domains),
        SCRIPT_IDL_METHOD("list", 0, emb_ns_list),
        SCRIPT_IDL_METHOD("stats", 0, emb_ns_stats),
        SCRIPT_IDL_METHOD_MAGIC("open", 1, emb_ns_open, 0),
        SCRIPT_IDL_METHOD_MAGIC("custom", 1, emb_ns_open, 1),
        SCRIPT_IDL_METHOD("openRing", 1, emb_ns_open_ring)
    };

    if (JS_SetPropertyFunctionList(ctx, h_proto, handle_methods, sizeof(handle_methods) / sizeof(*handle_methods)) < 0 ||
        JS_SetPropertyFunctionList(ctx, r_proto, ring_methods, sizeof(ring_methods) / sizeof(*ring_methods)) < 0 ||
        JS_SetPropertyFunctionList(ctx, emb_ns, ns_methods, sizeof(ns_methods) / sizeof(*ns_methods)) < 0 ||
        JS_DefinePropertyValueStr(ctx, emb_ns, "Error", JS_DupValue(ctx, err_ctor), JS_PROP_C_W_E) < 0)
        goto done;

    JS_SetClassProto(ctx, b->class_id, JS_DupValue(ctx, h_proto));
    JS_SetClassProto(ctx, b->ring_class_id, JS_DupValue(ctx, r_proto));

    /* Lazy self-replacing getters for frozen runtime enums */
    for (size_t i = 0; i < EMB_SCHEMA_ENUM_COUNT; ++i) {
        JSCFunctionListEntry ge = SCRIPT_IDL_GETTER_MAGIC(k_emb_enums[i].name, emb_lazy_enum_get, (int16_t)i);
        if (JS_SetPropertyFunctionList(ctx, emb_ns, &ge, 1) < 0) goto done;
    }

    /* Lazy getters for default domain handles */
    for (size_t i = 0; i < EMB_SCHEMA_DOMAIN_COUNT; ++i) {
        if (!strcmp(k_emb_domains[i].name, "custom")) continue;
        JSCFunctionListEntry ge = SCRIPT_IDL_GETTER_MAGIC(k_emb_domains[i].name, emb_lazy_domain_get, (int16_t)i);
        if (JS_SetPropertyFunctionList(ctx, emb_ns, &ge, 1) < 0) goto done;
    }

    aster_ns = JS_GetPropertyStr(ctx, global, "aster");
    if (JS_IsException(aster_ns)) goto done;
    if (!JS_IsObject(aster_ns)) {
        JS_FreeValue(ctx, aster_ns);
        aster_ns = JS_NewObject(ctx);
        if (JS_IsException(aster_ns) ||
            JS_SetPropertyStr(ctx, global, "aster", JS_DupValue(ctx, aster_ns)) < 0)
            goto done;
    }
    if (JS_SetPropertyStr(ctx, aster_ns, "emb", JS_DupValue(ctx, emb_ns)) < 0)
        goto done;

    status = 0;

done:
    JS_FreeValue(ctx, aster_ns);
    JS_FreeValue(ctx, emb_ns);
    JS_FreeValue(ctx, r_proto);
    JS_FreeValue(ctx, h_proto);
    JS_FreeValue(ctx, err_ctor);
    JS_FreeValue(ctx, err_proto);
    JS_FreeValue(ctx, err_base_proto);
    JS_FreeValue(ctx, err_base);
    JS_FreeValue(ctx, global);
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
        JS_FreeValueRT(s->runtime, r->signal);
        JS_FreeValueRT(s->runtime, r->abort_fn);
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
    for (size_t i = 0; i <= EMB_SCHEMA_DOMAIN_COUNT; ++i)
        JS_FreeValueRT(s->runtime, b->lazy_defaults[i]);
    JS_FreeValueRT(s->runtime, b->error_proto);
    JS_FreeValueRT(s->runtime, b->error_ctor);
    s->emb_binding = NULL;
    aster_free(s->owner, b);
}
