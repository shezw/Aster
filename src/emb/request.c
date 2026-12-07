/*
 * Aster | A S T E R
 * Embedded bridge sync/async request dispatch & cancellation | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "emb_internal.h"
#include <string.h>

static void request_unlink_free(EmbSystem *s, EmbRequestNode *r)
{
    Aster *a = s->owner;
    (void)aster_deferred_cancel(a, &r->deferred);
    EmbRequestNode **pp = &s->requests;
    while (*pp && *pp != r) pp = &(*pp)->next;
    if (*pp) {
        *pp = r->next;
        if (s->stats.pending_requests) s->stats.pending_requests--;
    }
    if (r->has_result) aster_emb_value_free(a, &r->result);
    aster_free(a, r);
}

static void request_dispatch(Aster *a, void *ctx)
{
    EmbRequestNode *r = (EmbRequestNode *)ctx;
    EmbSystem *s = r->sys;
    AsterEmbCompletion cb = r->cb;
    void *user_ctx = r->ctx;
    uint64_t id = r->id;
    AsterEmbError err = r->err;
    AsterEmbValue res = r->result;
    bool has_res = r->has_result;

    /* Detach before invoking user callback so callback may safely close handle
     * or issue nested requests without re-entrancy hazards. */
    EmbRequestNode **pp = &s->requests;
    while (*pp && *pp != r) pp = &(*pp)->next;
    if (*pp) {
        *pp = r->next;
        if (s->stats.pending_requests) s->stats.pending_requests--;
    }
    r->has_result = false;
    aster_free(a, r);

    if (cb && !a->closed) {
        ++a->callback_depth;
        cb(a, id, &err, has_res ? &res : NULL, user_ctx);
        --a->callback_depth;
    }
    if (has_res) aster_emb_value_free(a, &res);
}

bool aster_emb_is_sync_only(const AsterEmbHandle *h)
{
    return h && !h->closed && h->provider &&
           !h->provider->ops.call_async && h->provider->ops.call_sync;
}

AsterStatus aster_emb_call_sync_borrowed(AsterEmbHandle *h, const char *method,
                                         const AsterEmbValue *args,
                                         AsterEmbValue *out_borrowed,
                                         AsterEmbError *out_err)
{
    aster_emb_error_clear(out_err);
    if (out_borrowed) *out_borrowed = aster_emb_val_null();
    if (!h || !method || !method[0]) {
        aster_emb_error_set(out_err, ASTER_EMB_ERR_INVALID_ARG, 0, "invalid call arguments");
        return ASTER_INVALID;
    }
    if (h->closed || !h->provider) {
        aster_emb_error_set(out_err, ASTER_EMB_ERR_CLOSED, 0, "handle is closed");
        return ASTER_CLOSED;
    }
    EmbSystem *s = h->sys;
    if (!h->provider->ops.call_sync) {
        aster_emb_error_set(out_err, ASTER_EMB_ERR_UNSUPPORTED, 0, "synchronous call unsupported");
        return ASTER_UNSUPPORTED;
    }
    s->stats.calls_total++;
    AsterEmbValue raw = aster_emb_val_null();
    AsterEmbError err;
    aster_emb_error_clear(&err);
    AsterStatus st = h->provider->ops.call_sync(h->provider->ctx, h, method, args, &raw, &err);
    if (st != ASTER_OK) {
        s->stats.calls_failed++;
        if (err.code == ASTER_EMB_OK) {
            aster_emb_error_set(&err, aster_emb_error_from_status(st), 0, aster_status_string(st));
        }
        if (out_err) *out_err = err;
        return st;
    }
    if (out_borrowed) *out_borrowed = raw;
    return ASTER_OK;
}

AsterStatus aster_emb_call_sync(AsterEmbHandle *h, const char *method,
                                const AsterEmbValue *args,
                                AsterEmbValue *out_result,
                                AsterEmbError *out_err)
{
    AsterEmbValue raw = aster_emb_val_null();
    AsterStatus st = aster_emb_call_sync_borrowed(h, method, args, out_result ? &raw : NULL, out_err);
    if (st != ASTER_OK) {
        if (out_result) *out_result = aster_emb_val_null();
        return st;
    }
    if (out_result) {
        AsterStatus cst = aster_emb_value_clone(h->sys->owner, &raw, out_result);
        if (cst != ASTER_OK) {
            h->sys->stats.calls_failed++;
            aster_emb_error_set(out_err, ASTER_EMB_ERR_OUT_OF_MEMORY, 0, "oom cloning result");
            return cst;
        }
    }
    return ASTER_OK;
}

AsterStatus aster_emb_call(AsterEmbHandle *h, const char *method,
                           const AsterEmbValue *args,
                           AsterEmbCompletion cb, void *ctx,
                           uint64_t *out_request_id)
{
    if (out_request_id) *out_request_id = 0u;
    if (!h || !method || !method[0] || !cb) return ASTER_INVALID;
    if (h->closed || !h->provider) return ASTER_CLOSED;

    EmbSystem *s = h->sys;
    Aster *a = s->owner;
    if (a->closed) return ASTER_CLOSED;
    if (s->stats.pending_requests >= s->limits.max_pending_requests)
        return ASTER_LIMIT;

    EmbRequestNode *r = (EmbRequestNode *)aster_allocate(a, sizeof(*r));
    if (!r) return ASTER_NOMEM;
    memset(r, 0, sizeof(*r));
    r->sys = s;
    r->handle = h;
    r->id = s->next_id++;
    r->cb = cb;
    r->ctx = ctx;

    r->next = s->requests;
    s->requests = r;
    s->stats.pending_requests++;
    s->stats.calls_total++;
    if (out_request_id) *out_request_id = r->id;

    AsterEmbError err;
    aster_emb_error_clear(&err);
    AsterStatus st = ASTER_UNSUPPORTED;
    if (h->provider->ops.call_async) {
        st = h->provider->ops.call_async(h->provider->ctx, h, r->id, method, args, &err);
        if (st == ASTER_OK) return ASTER_OK;
    }
    if (st == ASTER_UNSUPPORTED && h->provider->ops.call_sync) {
        AsterEmbValue raw = aster_emb_val_null();
        aster_emb_error_clear(&err);
        st = h->provider->ops.call_sync(h->provider->ctx, h, method, args, &raw, &err);
        if (st == ASTER_OK) {
            return aster_emb_complete(a, r->id, NULL, &raw);
        }
        if (err.code == ASTER_EMB_OK) {
            aster_emb_error_set(&err, aster_emb_error_from_status(st), 0, aster_status_string(st));
        }
        return aster_emb_complete(a, r->id, &err, NULL);
    }

    if (err.code == ASTER_EMB_OK) {
        aster_emb_error_set(&err, aster_emb_error_from_status(st), 0, aster_status_string(st));
    }
    return aster_emb_complete(a, r->id, &err, NULL);
}

AsterStatus aster_emb_complete(Aster *a, uint64_t request_id,
                               const AsterEmbError *err,
                               const AsterEmbValue *result)
{
    if (!a || !request_id || !a->emb) return ASTER_NOT_FOUND;
    EmbSystem *s = (EmbSystem *)a->emb;
    EmbRequestNode *r = s->requests;
    while (r && r->id != request_id) r = r->next;
    if (!r || r->completed || r->cancelled) return ASTER_NOT_FOUND;

    r->completed = true;
    if (err && err->code != ASTER_EMB_OK) {
        r->err = *err;
        s->stats.calls_failed++;
    } else {
        aster_emb_error_clear(&r->err);
        if (result) {
            AsterStatus st = aster_emb_value_clone(a, result, &r->result);
            if (st != ASTER_OK) {
                aster_emb_error_set(&r->err, ASTER_EMB_ERR_OUT_OF_MEMORY, 0, "oom cloning async result");
                s->stats.calls_failed++;
            } else {
                r->has_result = true;
            }
        }
    }

    AsterStatus dst = aster_defer(a, &r->deferred, request_dispatch, r);
    if (dst != ASTER_OK) {
        request_unlink_free(s, r);
        return dst;
    }
    return ASTER_OK;
}

bool aster_emb_cancel(Aster *a, uint64_t request_id)
{
    if (!a || !request_id || !a->emb) return false;
    EmbSystem *s = (EmbSystem *)a->emb;
    EmbRequestNode *r = s->requests;
    while (r && r->id != request_id) r = r->next;
    if (!r || r->cancelled) return false;

    r->cancelled = true;
    s->stats.calls_cancelled++;
    if (!r->completed && r->handle && r->handle->provider && r->handle->provider->ops.cancel) {
        r->handle->provider->ops.cancel(r->handle->provider->ctx, r->handle, r->id);
    }
    if (!r->completed) {
        r->completed = true;
        aster_emb_error_set(&r->err, ASTER_EMB_ERR_CANCELLED, 0, "request cancelled");
        if (r->has_result) {
            aster_emb_value_free(a, &r->result);
            r->has_result = false;
        }
        if (aster_defer(a, &r->deferred, request_dispatch, r) != ASTER_OK) {
            request_unlink_free(s, r);
        }
    }
    return true;
}

void aster_emb_forget_request(Aster *a, uint64_t request_id)
{
    if (!a || !request_id || !a->emb) return;
    EmbSystem *s = (EmbSystem *)a->emb;
    EmbRequestNode *r = s->requests;
    while (r && r->id != request_id) r = r->next;
    if (!r) return;
    if (!r->completed && r->handle && r->handle->provider && r->handle->provider->ops.cancel) {
        r->handle->provider->ops.cancel(r->handle->provider->ctx, r->handle, r->id);
    }
    request_unlink_free(s, r);
}

void emb_handle_detach_requests(EmbSystem *s, AsterEmbHandle *h, AsterEmbErrorCode reason)
{
    Aster *a = s->owner;
    EmbRequestNode *r = s->requests;
    while (r) {
        EmbRequestNode *next = r->next;
        if (r->handle == h) {
            if (!r->completed) {
                if (h->provider && h->provider->ops.cancel) {
                    h->provider->ops.cancel(h->provider->ctx, h, r->id);
                }
                r->completed = true;
                r->cancelled = true;
                s->stats.calls_cancelled++;
                aster_emb_error_set(&r->err, reason, 0,
                    reason == ASTER_EMB_ERR_DISCONNECTED ? "provider disconnected" : "handle closed");
                if (a->closed || aster_defer(a, &r->deferred, request_dispatch, r) != ASTER_OK) {
                    request_unlink_free(s, r);
                }
            } else if (a->closed) {
                request_unlink_free(s, r);
            }
        }
        r = next;
    }
}
