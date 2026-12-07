/*
 * Aster | A S T E R
 * Embedded bridge event subscriptions & bounded deferred dispatch | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "emb_internal.h"
#include <string.h>

static void event_item_free(Aster *a, EmbEventItem *it)
{
    if (!it) return;
    if (it->name) aster_free(a, it->name);
    aster_emb_value_free(a, &it->payload);
    aster_free(a, it);
}

static void sub_free(EmbSystem *s, EmbSubNode *sub)
{
    Aster *a = s->owner;
    (void)aster_deferred_cancel(a, &sub->deferred);
    while (sub->q_head) {
        EmbEventItem *it = sub->q_head;
        sub->q_head = it->next;
        event_item_free(a, it);
    }
    sub->q_tail = NULL;
    sub->q_count = 0u;
    if (sub->event_name) aster_free(a, sub->event_name);
    aster_free(a, sub);
}

static void sub_dispatch(Aster *a, void *ctx)
{
    EmbSubNode *sub = (EmbSubNode *)ctx;
    if (sub->cancelled || a->closed) return;
    EmbEventItem *it = sub->q_head;
    if (!it) return;
    sub->q_head = it->next;
    if (!sub->q_head) sub->q_tail = NULL;
    sub->q_count--;

    if (sub->q_head && !sub->cancelled) {
        (void)aster_defer(a, &sub->deferred, sub_dispatch, sub);
    }

    AsterEmbEventCallback cb = sub->cb;
    void *user_ctx = sub->ctx;
    uint64_t id = sub->id;
    if (cb) {
        ++a->callback_depth;
        cb(a, id, it->name, &it->payload, user_ctx);
        --a->callback_depth;
    }
    event_item_free(a, it);
}

AsterStatus aster_emb_subscribe(AsterEmbHandle *h, const char *event_name,
                                const AsterEmbValue *filter,
                                AsterEmbEventCallback cb, void *ctx,
                                uint64_t *out_sub_id)
{
    if (out_sub_id) *out_sub_id = 0u;
    if (!h || !event_name || !event_name[0] || !cb) return ASTER_INVALID;
    if (h->closed || !h->provider) return ASTER_CLOSED;

    EmbSystem *s = h->sys;
    Aster *a = s->owner;
    if (a->closed) return ASTER_CLOSED;
    if (s->stats.active_subscriptions >= s->limits.max_subscriptions)
        return ASTER_LIMIT;

    EmbSubNode *sub = (EmbSubNode *)aster_allocate(a, sizeof(*sub));
    if (!sub) return ASTER_NOMEM;
    memset(sub, 0, sizeof(*sub));
    sub->sys = s;
    sub->handle = h;
    sub->provider = h->provider;
    sub->id = s->next_id++;
    sub->event_name = emb_strdup(a, event_name);
    if (!sub->event_name) {
        aster_free(a, sub);
        return ASTER_NOMEM;
    }
    sub->cb = cb;
    sub->ctx = ctx;

    if (h->provider->ops.subscribe) {
        AsterEmbError err;
        aster_emb_error_clear(&err);
        AsterStatus st = h->provider->ops.subscribe(h->provider->ctx, h, sub->id,
                                                    sub->event_name, filter, &err);
        if (st != ASTER_OK) {
            aster_free(a, sub->event_name);
            aster_free(a, sub);
            return st;
        }
    }

    sub->next = s->subs;
    s->subs = sub;
    s->stats.active_subscriptions++;
    if (out_sub_id) *out_sub_id = sub->id;
    return ASTER_OK;
}

bool aster_emb_unsubscribe(Aster *a, uint64_t sub_id)
{
    if (!a || !sub_id || !a->emb) return false;
    EmbSystem *s = (EmbSystem *)a->emb;
    EmbSubNode **pp = &s->subs;
    while (*pp && (*pp)->id != sub_id) pp = &(*pp)->next;
    if (!*pp) return false;

    EmbSubNode *sub = *pp;
    *pp = sub->next;
    sub->cancelled = true;
    if (s->stats.active_subscriptions) s->stats.active_subscriptions--;
    if (sub->provider && sub->provider->active && sub->provider->ops.unsubscribe && sub->handle) {
        sub->provider->ops.unsubscribe(sub->provider->ctx, sub->handle, sub->id);
    }
    sub_free(s, sub);
    return true;
}

void emb_handle_detach_subs(EmbSystem *s, AsterEmbHandle *h)
{
    EmbSubNode **pp = &s->subs;
    while (*pp) {
        EmbSubNode *sub = *pp;
        if (sub->handle == h) {
            *pp = sub->next;
            sub->cancelled = true;
            if (s->stats.active_subscriptions) s->stats.active_subscriptions--;
            if (sub->provider && sub->provider->active && sub->provider->ops.unsubscribe) {
                sub->provider->ops.unsubscribe(sub->provider->ctx, h, sub->id);
            }
            sub_free(s, sub);
        } else {
            pp = &sub->next;
        }
    }
}

static AsterStatus enqueue_event(EmbSystem *s, EmbSubNode *sub,
                                 const char *event_name, const AsterEmbValue *payload)
{
    Aster *a = s->owner;
    if (sub->cancelled || a->closed) return ASTER_CLOSED;
    if (sub->q_count >= s->limits.max_event_queue) {
        /* Drop oldest queued event to keep bounded RAM and deliver fresh state. */
        EmbEventItem *drop = sub->q_head;
        if (drop) {
            sub->q_head = drop->next;
            if (!sub->q_head) sub->q_tail = NULL;
            sub->q_count--;
            event_item_free(a, drop);
            s->stats.events_dropped++;
        }
    }
    EmbEventItem *it = (EmbEventItem *)aster_allocate(a, sizeof(*it));
    if (!it) {
        s->stats.events_dropped++;
        return ASTER_NOMEM;
    }
    memset(it, 0, sizeof(*it));
    it->name = emb_strdup(a, event_name);
    if (!it->name) {
        aster_free(a, it);
        s->stats.events_dropped++;
        return ASTER_NOMEM;
    }
    if (payload) {
        AsterStatus st = aster_emb_value_clone(a, payload, &it->payload);
        if (st != ASTER_OK) {
            aster_free(a, it->name);
            aster_free(a, it);
            s->stats.events_dropped++;
            return st;
        }
    }

    if (sub->q_tail) sub->q_tail->next = it;
    else sub->q_head = it;
    sub->q_tail = it;
    sub->q_count++;
    s->stats.events_emitted++;

    if (sub->q_count == 1u) {
        (void)aster_defer(a, &sub->deferred, sub_dispatch, sub);
    }
    return ASTER_OK;
}

AsterStatus aster_emb_emit_sub(Aster *a, uint64_t sub_id,
                               const char *event_name, const AsterEmbValue *payload)
{
    if (!a || !sub_id || !event_name || !event_name[0] || !a->emb) return ASTER_INVALID;
    EmbSystem *s = (EmbSystem *)a->emb;
    for (EmbSubNode *sub = s->subs; sub; sub = sub->next) {
        if (sub->id == sub_id) return enqueue_event(s, sub, event_name, payload);
    }
    return ASTER_NOT_FOUND;
}

AsterStatus aster_emb_emit(Aster *a, uint64_t reg_id,
                           const char *event_name, const AsterEmbValue *payload)
{
    if (!a || !reg_id || !event_name || !event_name[0] || !a->emb) return ASTER_INVALID;
    EmbSystem *s = (EmbSystem *)a->emb;
    AsterStatus last_err = ASTER_OK;
    for (EmbSubNode *sub = s->subs; sub; sub = sub->next) {
        if (!sub->provider || sub->provider->reg_id != reg_id) continue;
        if (!strcmp(sub->event_name, "*") || !strcmp(sub->event_name, event_name)) {
            AsterStatus st = enqueue_event(s, sub, event_name, payload);
            if (st != ASTER_OK) last_err = st;
        }
    }
    return last_err;
}
