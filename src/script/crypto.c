/* Aster | Web Crypto SubtleCrypto.digest binding | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_encoding.h"
#if ASTER_MODULE_DIGEST
#include "../core/digest.h"
#endif

size_t script_crypto_layout_check(size_t *history_offset)
{
    if (history_offset) *history_offset = offsetof(AsterScript, history_state);
    return sizeof(AsterScript);
}

#if ASTER_MODULE_DIGEST

typedef struct ScriptDigest {
    struct ScriptDigest *prev, *next;
    AsterScript *script;
    AsterDeferred task;
    JSValue resolve, reject;
    unsigned digest_bytes;
    uint8_t digest[64];
} ScriptDigest;

struct ScriptCrypto {
    JSValue subtle, subtle_prototype, subtle_constructor;
    ScriptDigest *digests;
};

static void digest_unlink(ScriptDigest *job)
{
    struct ScriptCrypto *c = job->script->crypto_state;
    if (job->prev) job->prev->next = job->next;
    else if (c) c->digests = job->next;
    if (job->next) job->next->prev = job->prev;
    job->prev = job->next = NULL;
}

static void deliver_digest(Aster *owner, void *opaque)
{
    ScriptDigest *job = opaque;
    AsterScript *s = job->script;
    JSContext *ctx = s->context;
    JSValue resolve = job->resolve;
    JSValue reject = job->reject;
    uint8_t digest[64];
    unsigned digest_bytes = job->digest_bytes;
    memcpy(digest, job->digest, digest_bytes);
    digest_unlink(job);
    aster_free(owner, job);
    if (s->closing || owner->closed) {
        JS_FreeValue(ctx, resolve);
        JS_FreeValue(ctx, reject);
        return;
    }
    script_enter(s);
    JSValue buffer = JS_NewArrayBufferCopy(ctx, digest, digest_bytes);
    JSValue result;
    if (JS_IsException(buffer)) {
        if (owner->closed || s->interrupted) {
            result = JS_EXCEPTION;
        } else {
            JSValue err = JS_GetException(ctx);
            result = JS_Call(ctx, reject, JS_UNDEFINED, 1, &err);
            JS_FreeValue(ctx, err);
        }
    } else {
        result = JS_Call(ctx, resolve, JS_UNDEFINED, 1, &buffer);
        JS_FreeValue(ctx, buffer);
    }
    if (JS_IsException(result)) script_report_uncaught(s, NULL, false);
    JS_FreeValue(ctx, result);
    JS_FreeValue(ctx, resolve);
    JS_FreeValue(ctx, reject);
    script_leave(s);
}

static JSValue reject_exception(AsterScript *s, uint64_t failures)
{
    JSContext *ctx = s->context;
    if (s->owner->closed || s->interrupted ||
        s->owner->memory.allocation_failures != failures)
        return JS_EXCEPTION;
    JSValue reason = JS_GetException(ctx);
    JSValue funcs[2];
    JSValue promise = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(promise)) {
        JS_FreeValue(ctx, reason);
        return JS_EXCEPTION;
    }
    JSValue call = JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &reason);
    JS_FreeValue(ctx, reason);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    if (JS_IsException(call)) {
        JS_FreeValue(ctx, promise);
        return JS_EXCEPTION;
    }
    JS_FreeValue(ctx, call);
    return promise;
}

static unsigned match_digest_algorithm(JSValueConst name)
{
    AsterQJSStringView v = aster_qjs_string_view(name);
    if (v.length != 7) return 0;
    uint16_t ch[7];
    for (size_t i = 0; i < 7; ++i)
        ch[i] = v.bytes ? (uint16_t)v.bytes[i] : v.wide[i];
    if ((ch[0] | 32u) != 's' || (ch[1] | 32u) != 'h' || (ch[2] | 32u) != 'a' || ch[3] != '-')
        return 0;
    if (ch[4] == '2' && ch[5] == '5' && ch[6] == '6') return 32;
    if (ch[4] == '3' && ch[5] == '8' && ch[6] == '4') return 48;
    if (ch[4] == '5' && ch[5] == '1' && ch[6] == '2') return 64;
    return 0;
}

static JSValue subtle_constructor(JSContext *ctx, JSValueConst target, int argc, JSValueConst *argv)
{
    (void)target; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static JSValue crypto_subtle_get(JSContext *ctx, JSValueConst self)
{
    AsterScript *s = script_context(ctx);
    if (!JS_StrictEq(ctx, self, s->crypto))
        return JS_ThrowTypeError(ctx, "Crypto receiver required");
    if (!s->document->secure_context || !s->crypto_state)
        return JS_UNDEFINED;
    return JS_DupValue(ctx, s->crypto_state->subtle);
}

static JSValue subtle_digest(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterScript *s = script_context(ctx);
    struct ScriptCrypto *c = s->crypto_state;
    uint64_t failures = s->owner->memory.allocation_failures;

    if (!c || !JS_StrictEq(ctx, self, c->subtle)) {
        JS_ThrowTypeError(ctx, "Illegal invocation");
        return reject_exception(s, failures);
    }
    if (!s->document->secure_context) {
        (void)script_dom_error(ctx, "SecurityError",
                               "SubtleCrypto requires a secure context");
        return reject_exception(s, failures);
    }
    if (argc < 2) {
        JS_ThrowTypeError(ctx, "SubtleCrypto.digest requires 2 arguments");
        return reject_exception(s, failures);
    }

    /* Web IDL argument 0: AlgorithmIdentifier = (object or DOMString). */
    JSValue alg_string = JS_UNDEFINED;
    bool alg_is_object = JS_IsObject(argv[0]);
    if (!alg_is_object) {
        alg_string = JS_ToString(ctx, argv[0]);
        if (JS_IsException(alg_string))
            return reject_exception(s, failures);
    }

    /* Web IDL argument 1: BufferSource (fixed, unshared ArrayBuffer or view). */
    const uint8_t *bytes = NULL;
    size_t length = 0;
    if (aster_qjs_buffer_source(argv[1], &bytes, &length) < 0) {
        JS_FreeValue(ctx, alg_string);
        JS_ThrowTypeError(ctx, "Expected a fixed, unshared BufferSource");
        return reject_exception(s, failures);
    }

    /* Snapshot `data` before normalizing `algorithm` when property access or
     * string conversion can execute author JS and mutate/detach the buffer.
     * For a string or an ordinary object with an own normal string `name`, no
     * JS runs before aster_digest() finishes, avoiding an extra heap copy. */
    uint8_t stack_copy[256];
    uint8_t *heap_copy = NULL;
    const uint8_t *input = bytes;

    if (alg_is_object) {
        alg_string = aster_qjs_own_string_name(ctx, argv[0]);
        if (JS_IsUndefined(alg_string)) {
            if (length) {
                if (length <= sizeof(stack_copy)) {
                    memcpy(stack_copy, bytes, length);
                    input = stack_copy;
                } else {
                    heap_copy = aster_allocate(s->owner, length);
                    if (!heap_copy) return JS_ThrowOutOfMemory(ctx);
                    memcpy(heap_copy, bytes, length);
                    input = heap_copy;
                }
            }
            JSValue name_val = JS_GetPropertyStr(ctx, argv[0], "name");
            if (JS_IsException(name_val)) {
                aster_free(s->owner, heap_copy);
                return reject_exception(s, failures);
            }
            if (JS_IsUndefined(name_val)) {
                aster_free(s->owner, heap_copy);
                JS_ThrowTypeError(ctx, "Algorithm dictionary requires a name");
                return reject_exception(s, failures);
            }
            alg_string = JS_ToString(ctx, name_val);
            JS_FreeValue(ctx, name_val);
            if (JS_IsException(alg_string)) {
                aster_free(s->owner, heap_copy);
                return reject_exception(s, failures);
            }
        }
    }

    unsigned digest_bytes = match_digest_algorithm(alg_string);
    JS_FreeValue(ctx, alg_string);
    if (!digest_bytes) {
        aster_free(s->owner, heap_copy);
        (void)script_dom_error(ctx, "NotSupportedError",
                               "Unsupported digest algorithm");
        return reject_exception(s, failures);
    }

    static const unsigned char empty_byte = 0;
    uint8_t digest[64];
    bool ok = aster_digest(digest_bytes, length ? input : &empty_byte, length, digest);
    aster_free(s->owner, heap_copy);
    if (!ok) {
        (void)script_dom_error(ctx, "OperationError", "Digest computation failed");
        return reject_exception(s, failures);
    }

    ScriptDigest *job = aster_allocate(s->owner, sizeof(*job));
    if (!job) return JS_ThrowOutOfMemory(ctx);
    JSValue funcs[2];
    JSValue promise = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(promise)) {
        aster_free(s->owner, job);
        return JS_EXCEPTION;
    }
    *job = (ScriptDigest){
        .script = s,
        .resolve = funcs[0],
        .reject = funcs[1],
        .digest_bytes = digest_bytes,
    };
    memcpy(job->digest, digest, digest_bytes);
    AsterStatus status = aster_defer(s->owner, &job->task, deliver_digest, job);
    if (status != ASTER_OK) {
        JS_FreeValue(ctx, job->resolve);
        JS_FreeValue(ctx, job->reject);
        aster_free(s->owner, job);
        JS_FreeValue(ctx, promise);
        return script_status(ctx, status);
    }
    job->next = c->digests;
    if (job->next) job->next->prev = job;
    c->digests = job;
    return promise;
}

int script_crypto_init(AsterScript *s)
{
    JSContext *ctx = s->context;
    static const JSCFunctionListEntry subtle_props[] = {
        {"digest", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func={2, JS_CFUNC_generic, {.generic=subtle_digest}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "SubtleCrypto", JS_PROP_CONFIGURABLE)
    };
    struct ScriptCrypto *c = aster_allocate(s->owner, sizeof(*c));
    if (!c) {
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    *c = (struct ScriptCrypto){
        .subtle = JS_UNDEFINED,
        .subtle_prototype = JS_UNDEFINED,
        .subtle_constructor = JS_UNDEFINED,
    };
    JSValue proto = JS_NewObject(ctx);
    JSValue ctor = JS_NewCFunction2(ctx, subtle_constructor, "SubtleCrypto", 0, JS_CFUNC_constructor, 0);
    if (JS_IsException(proto) || JS_IsException(ctor) ||
        JS_SetPropertyFunctionList(ctx, proto, subtle_props, sizeof(subtle_props) / sizeof(*subtle_props)) < 0 ||
        JS_SetConstructor(ctx, ctor, proto) < 0) {
        JS_FreeValue(ctx, ctor);
        JS_FreeValue(ctx, proto);
        aster_free(s->owner, c);
        return -1;
    }
    JSValue instance = JS_NewObjectProto(ctx, proto);
    if (JS_IsException(instance)) {
        JS_FreeValue(ctx, ctor);
        JS_FreeValue(ctx, proto);
        aster_free(s->owner, c);
        return -1;
    }
    c->subtle_prototype = proto;
    c->subtle_constructor = ctor;
    c->subtle = instance;
    s->crypto_state = c;
    return 0;
}

AsterStatus script_crypto_secure_context(AsterScript *s, bool secure)
{
    struct ScriptCrypto *c = s->crypto_state;
    if (!c) return ASTER_OK;
    JSContext *ctx = s->context;
    uint64_t failures = s->owner->memory.allocation_failures;
    JSAtom subtle_key = JS_NewAtom(ctx, "subtle");
    if (!subtle_key) {
        if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));
        return ASTER_NOMEM;
    }
    JSAtom ctor_key = JS_NewAtom(ctx, "SubtleCrypto");
    if (!ctor_key) {
        JS_FreeAtom(ctx, subtle_key);
        if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));
        return ASTER_NOMEM;
    }
    JSValue global = JS_GetGlobalObject(ctx);
    AsterStatus status = ASTER_OK;
    if (secure) {
        JSCFunctionListEntry entry = JS_CGETSET_DEF("subtle", crypto_subtle_get, NULL);
        entry.prop_flags |= JS_PROP_ENUMERABLE;
        if (JS_SetPropertyFunctionList(ctx, s->crypto_prototype, &entry, 1) < 0) {
            status = s->owner->memory.allocation_failures != failures ? ASTER_NOMEM : ASTER_INVALID;
        } else if (JS_DefinePropertyValue(ctx, global, ctor_key,
                                          JS_DupValue(ctx, c->subtle_constructor),
                                          JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) <= 0) {
            (void)JS_DeleteProperty(ctx, s->crypto_prototype, subtle_key, 0);
            status = s->owner->memory.allocation_failures != failures ? ASTER_NOMEM : ASTER_INVALID;
        }
    } else {
        int ok_subtle = JS_DeleteProperty(ctx, s->crypto_prototype, subtle_key, 0);
        int ok_ctor = ok_subtle > 0 ? JS_DeleteProperty(ctx, global, ctor_key, 0) : 0;
        if (ok_subtle <= 0 || ok_ctor <= 0) {
            if (ok_subtle > 0 && ok_ctor <= 0) {
                JSCFunctionListEntry entry = JS_CGETSET_DEF("subtle", crypto_subtle_get, NULL);
                entry.prop_flags |= JS_PROP_ENUMERABLE;
                (void)JS_SetPropertyFunctionList(ctx, s->crypto_prototype, &entry, 1);
            }
            status = s->owner->memory.allocation_failures != failures ? ASTER_NOMEM : ASTER_INVALID;
        }
    }
    JS_FreeValue(ctx, global);
    JS_FreeAtom(ctx, ctor_key);
    JS_FreeAtom(ctx, subtle_key);
    if (status != ASTER_OK && JS_HasException(ctx))
        JS_FreeValue(ctx, JS_GetException(ctx));
    return status;
}

void script_crypto_destroy(AsterScript *s)
{
    struct ScriptCrypto *c = s->crypto_state;
    if (!c) return;
    s->crypto_state = NULL;
    while (c->digests) {
        ScriptDigest *job = c->digests;
        c->digests = job->next;
        aster_deferred_cancel(s->owner, &job->task);
        if (s->context) {
            JS_FreeValue(s->context, job->resolve);
            JS_FreeValue(s->context, job->reject);
        }
        aster_free(s->owner, job);
    }
    if (s->context) {
        JS_FreeValue(s->context, c->subtle);
        JS_FreeValue(s->context, c->subtle_prototype);
        JS_FreeValue(s->context, c->subtle_constructor);
    }
    aster_free(s->owner, c);
}

bool script_crypto_has_pending(const AsterScript *s)
{
    return s && s->crypto_state && s->crypto_state->digests != NULL;
}

#else

int script_crypto_init(AsterScript *s)
{
    (void)s;
    return 0;
}

AsterStatus script_crypto_secure_context(AsterScript *s, bool secure)
{
    (void)s;
    (void)secure;
    return ASTER_OK;
}

void script_crypto_destroy(AsterScript *s)
{
    (void)s;
}

bool script_crypto_has_pending(const AsterScript *s)
{
    (void)s;
    return false;
}

#endif
