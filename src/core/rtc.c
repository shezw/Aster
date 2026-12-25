/*
 * Aster | A S T E R
 * Modular WebRTC Control Plane Core (Engine Registry, Thread-Safe Event Queue, EMB Projection) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "rtc_internal.h"
#include "internal.h"
#include "aster/media.h"
#include "aster/net.h"
#if EMB_ENABLE
#include "aster/emb.h"
#endif
#include <string.h>

#if defined(ASTER_RTC_BUILTIN_ENABLE) && ASTER_RTC_BUILTIN_ENABLE
AsterStatus aster_rtc_builtin_get_engine(Aster *owner, AsterRtcEngine *out_engine);
#endif

enum {
    RTC_EVENT_QUEUE_MAX = 256,
    RTC_MAX_LISTENERS   = 16
};

typedef struct QueuedRtcEvent {
    struct QueuedRtcEvent *next;
    AsterRtcEvent          ev;
    char                  *str1_buf;
    char                  *str2_buf;
    char                  *str3_buf;
    char                  *str4_buf;
    uint8_t               *bytes_buf;
} QueuedRtcEvent;

typedef struct {
    uint64_t           id;
    AsterRtcListenerFn fn;
    void              *opaque;
} RtcListener;

typedef struct {
    Aster         *owner;
    bool           has_engine;
    bool           engine_is_builtin;
    AsterRtcEngine engine;

    AsterLock       lock;
    bool            lock_ready;
    QueuedRtcEvent *q_head;
    QueuedRtcEvent *q_tail;
    size_t          q_count;

    uint64_t    next_id;
    RtcListener listeners[RTC_MAX_LISTENERS];

#if EMB_ENABLE
    bool emb_rtc_bound;
#endif
} RtcCore;

bool aster_rtc_compiled(void)
{
    return true;
}

static char *dup_str_budget(Aster *owner, const char *s, size_t len, size_t *out_len)
{
    if (!s) {
        if (out_len) *out_len = 0u;
        return NULL;
    }
    if (len == 0u) len = strlen(s);
    char *copy = (char *)aster_allocate(owner, len + 1u);
    if (!copy) {
        if (out_len) *out_len = 0u;
        return NULL;
    }
    if (len > 0u) memcpy(copy, s, len);
    copy[len] = '\0';
    if (out_len) *out_len = len;
    return copy;
}

static void free_queued_event(Aster *owner, QueuedRtcEvent *node)
{
    if (!node) return;
    if (node->str1_buf) aster_free(owner, node->str1_buf);
    if (node->str2_buf) aster_free(owner, node->str2_buf);
    if (node->str3_buf) aster_free(owner, node->str3_buf);
    if (node->str4_buf) aster_free(owner, node->str4_buf);
    if (node->bytes_buf) aster_free(owner, node->bytes_buf);
    aster_free(owner, node);
}

static void rtc_sink_emit(void *ctx, const AsterRtcEvent *ev)
{
    RtcCore *rc = (RtcCore *)ctx;
    if (!rc || !ev || !rc->lock_ready) return;

    QueuedRtcEvent *node = (QueuedRtcEvent *)aster_allocate(rc->owner, sizeof(*node));
    if (!node) return;
    memset(node, 0, sizeof(*node));
    node->ev = *ev;

    if (ev->str1) {
        node->str1_buf = dup_str_budget(rc->owner, ev->str1, ev->str1_len, &node->ev.str1_len);
        node->ev.str1 = node->str1_buf;
    }
    if (ev->str2) {
        node->str2_buf = dup_str_budget(rc->owner, ev->str2, ev->str2_len, &node->ev.str2_len);
        node->ev.str2 = node->str2_buf;
    }
    if (ev->str3) {
        node->str3_buf = dup_str_budget(rc->owner, ev->str3, ev->str3_len, &node->ev.str3_len);
        node->ev.str3 = node->str3_buf;
    }
    if (ev->str4) {
        node->str4_buf = dup_str_budget(rc->owner, ev->str4, ev->str4_len, &node->ev.str4_len);
        node->ev.str4 = node->str4_buf;
    }
    if (ev->bytes && ev->bytes_len > 0u) {
        node->bytes_buf = (uint8_t *)aster_allocate(rc->owner, ev->bytes_len);
        if (node->bytes_buf) {
            memcpy(node->bytes_buf, ev->bytes, ev->bytes_len);
            node->ev.bytes = node->bytes_buf;
            node->ev.bytes_len = ev->bytes_len;
        } else {
            node->ev.bytes = NULL;
            node->ev.bytes_len = 0u;
        }
    } else {
        node->ev.bytes = NULL;
        node->ev.bytes_len = 0u;
    }

    bool dropped = false;
    aster_lock_acquire(rc->owner, &rc->lock);
    if (rc->q_count < RTC_EVENT_QUEUE_MAX) {
        if (rc->q_tail) rc->q_tail->next = node;
        else rc->q_head = node;
        rc->q_tail = node;
        ++rc->q_count;
    } else {
        dropped = true;
    }
    aster_lock_release(rc->owner, &rc->lock);

    if (dropped) {
        free_queued_event(rc->owner, node);
    } else {
        aster_wake(rc->owner);
    }
}

static bool rtc_pending_core(void *rtc_core)
{
    RtcCore *rc = (RtcCore *)rtc_core;
    if (!rc || !rc->lock_ready) return false;
    aster_lock_acquire(rc->owner, &rc->lock);
    bool has = (rc->q_count > 0u);
    aster_lock_release(rc->owner, &rc->lock);
    return has;
}

void aster_rtc_pump_core(void *rtc_core)
{
    RtcCore *rc = (RtcCore *)rtc_core;
    if (!rc || !rc->lock_ready) return;

    for (unsigned budget = 0; budget < RTC_EVENT_QUEUE_MAX; ++budget) {
        QueuedRtcEvent *node = NULL;
        aster_lock_acquire(rc->owner, &rc->lock);
        if (rc->q_head) {
            node = rc->q_head;
            rc->q_head = node->next;
            if (!rc->q_head) rc->q_tail = NULL;
            --rc->q_count;
        }
        aster_lock_release(rc->owner, &rc->lock);
        if (!node) break;

        for (size_t i = 0; i < RTC_MAX_LISTENERS; ++i) {
            if (rc->listeners[i].id != 0u && rc->listeners[i].fn) {
                rc->listeners[i].fn(rc->listeners[i].opaque, &node->ev);
            }
        }
        free_queued_event(rc->owner, node);
    }
}

#if EMB_ENABLE
static AsterStatus emb_rtc_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                const AsterEmbValue *args, AsterEmbValue *out_res,
                                AsterEmbError *err)
{
    (void)handle; (void)args;
    RtcCore *rc = (RtcCore *)ctx;
    if (!rc || !method) return ASTER_INVALID;

    if (strcmp(method, "info") == 0) {
        AsterEmbField fields[] = {
            { "compiled",   aster_emb_val_bool(true) },
            { "engine",     rc->has_engine && rc->engine.name ? aster_emb_val_str(rc->engine.name) : aster_emb_val_null() },
            { "caps",       aster_emb_val_u64(rc->has_engine ? rc->engine.caps : 0u) },
            { "liveStreams", aster_emb_val_u64(aster_media_live_stream_count(rc->owner)) }
        };
        AsterEmbValue obj = {
            .type = ASTER_EMB_VAL_OBJECT,
            .as.obj = { .fields = fields, .count = sizeof(fields) / sizeof(fields[0]) }
        };
        return aster_emb_value_clone(rc->owner, &obj, out_res);
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media.rtc method");
    return ASTER_UNSUPPORTED;
}

static void emb_bind_rtc(RtcCore *rc)
{
    if (!rc || rc->emb_rtc_bound) return;
    AsterEmbProvider p;
    memset(&p, 0, sizeof(p));
    p.name = "media.rtc";
    p.domain = ASTER_EMB_DOMAIN_CUSTOM;
    p.custom_namespace = "media.rtc";
    p.context = rc;
    p.ops.call_sync = emb_rtc_call;
    uint64_t reg_id = 0u;
    if (aster_emb_register_custom(rc->owner, "media.rtc", &p, &reg_id) == ASTER_OK) {
        rc->emb_rtc_bound = true;
    }
}
#endif

static void rtc_core_close(void *rtc_core)
{
    RtcCore *rc = (RtcCore *)rtc_core;
    if (!rc) return;
    Aster *owner = rc->owner;

#if EMB_ENABLE
    if (rc->emb_rtc_bound) {
        (void)aster_emb_unregister(owner, "media.rtc");
        rc->emb_rtc_bound = false;
    }
#endif

    if (rc->has_engine && rc->engine.shutdown) {
        rc->engine.shutdown(rc->engine.context);
    }
    rc->has_engine = false;

    while (rc->q_head) {
        QueuedRtcEvent *n = rc->q_head;
        rc->q_head = n->next;
        free_queued_event(owner, n);
    }
    rc->q_tail = NULL;
    rc->q_count = 0u;

    if (rc->lock_ready) {
        aster_lock_destroy(owner, &rc->lock);
        rc->lock_ready = false;
    }
    owner->rtc = NULL;
    owner->rtc_close = NULL;
    owner->rtc_pump = NULL;
    owner->rtc_pending = NULL;
    aster_free(owner, rc);
}

static RtcCore *ensure_rtc(Aster *owner)
{
    if (!owner) return NULL;
    if (owner->rtc) return (RtcCore *)owner->rtc;
    RtcCore *rc = (RtcCore *)aster_allocate(owner, sizeof(*rc));
    if (!rc) return NULL;
    memset(rc, 0, sizeof(*rc));
    rc->owner = owner;
    rc->next_id = 1u;
    if (!aster_lock_init(owner, &rc->lock, ASTER_LOCK_MUTEX)) {
        aster_free(owner, rc);
        return NULL;
    }
    rc->lock_ready = true;
    owner->rtc = rc;
    owner->rtc_close = rtc_core_close;
    owner->rtc_pump = aster_rtc_pump_core;
    owner->rtc_pending = rtc_pending_core;
    return rc;
}

static void maybe_free_idle_rtc(RtcCore *rc)
{
    if (!rc || rc->has_engine || rc->q_head) return;
    for (size_t i = 0; i < RTC_MAX_LISTENERS; ++i) {
        if (rc->listeners[i].id != 0u) return;
    }
    rtc_core_close(rc);
}

AsterStatus aster_rtc_register_engine(Aster *owner, const AsterRtcEngine *engine)
{
    if (!owner || !engine) return ASTER_INVALID;
    if (engine->struct_size != sizeof(AsterRtcEngine) ||
        engine->abi_version != ASTER_RTC_ABI_VERSION ||
        !engine->name || !*engine->name) {
        return ASTER_INVALID;
    }
    RtcCore *rc = ensure_rtc(owner);
    if (!rc) return ASTER_NOMEM;
    aster_rtc_unregister_engine(owner);

    rc->engine = *engine;
    AsterRtcEventSink sink = { .context = rc, .emit = rtc_sink_emit };
    if (rc->engine.init) {
        AsterStatus st = rc->engine.init(rc->engine.context, sink);
        if (st != ASTER_OK) {
            memset(&rc->engine, 0, sizeof(rc->engine));
            return st;
        }
    }
    rc->has_engine = true;
    rc->engine_is_builtin = false;
#if EMB_ENABLE
    emb_bind_rtc(rc);
#endif
    return ASTER_OK;
}

void aster_rtc_unregister_engine(Aster *owner)
{
    RtcCore *rc = owner ? (RtcCore *)owner->rtc : NULL;
    if (!rc || !rc->has_engine) return;
#if EMB_ENABLE
    if (rc->emb_rtc_bound) {
        (void)aster_emb_unregister(owner, "media.rtc");
        rc->emb_rtc_bound = false;
    }
#endif
    if (rc->engine.shutdown) rc->engine.shutdown(rc->engine.context);
    memset(&rc->engine, 0, sizeof(rc->engine));
    rc->has_engine = false;
    rc->engine_is_builtin = false;
    maybe_free_idle_rtc(rc);
}

const AsterRtcEngine *aster_rtc_get_engine(Aster *owner)
{
    if (!owner || owner->closed) return NULL;
    RtcCore *rc = (RtcCore *)owner->rtc;
    if (rc && rc->has_engine) return &rc->engine;

#if defined(ASTER_RTC_BUILTIN_ENABLE) && ASTER_RTC_BUILTIN_ENABLE
    /* Priority 2: auto-instantiate portable built-in C11 WebRTC engine when
     * no external platform/vendor engine was registered and UDP is available. */
    if (aster_udp_get(owner) != NULL) {
        rc = ensure_rtc(owner);
        if (!rc) return NULL;
        AsterRtcEngine builtin;
        if (aster_rtc_builtin_get_engine(owner, &builtin) == ASTER_OK) {
            rc->engine = builtin;
            AsterRtcEventSink sink = { .context = rc, .emit = rtc_sink_emit };
            if (!rc->engine.init || rc->engine.init(rc->engine.context, sink) == ASTER_OK) {
                rc->has_engine = true;
                rc->engine_is_builtin = true;
#if EMB_ENABLE
                emb_bind_rtc(rc);
#endif
                return &rc->engine;
            }
            if (rc->engine.shutdown) rc->engine.shutdown(rc->engine.context);
            memset(&rc->engine, 0, sizeof(rc->engine));
        }
    }
#endif
    return NULL;
}

uint64_t aster_rtc_next_id(Aster *owner)
{
    RtcCore *rc = ensure_rtc(owner);
    if (!rc) return 0u;
    return rc->next_id++;
}

uint64_t aster_rtc_add_listener(Aster *owner, AsterRtcListenerFn fn, void *opaque)
{
    RtcCore *rc = ensure_rtc(owner);
    if (!rc || !fn) return 0u;
    for (size_t i = 0; i < RTC_MAX_LISTENERS; ++i) {
        if (rc->listeners[i].id == 0u) {
            uint64_t id = rc->next_id++;
            rc->listeners[i].id = id;
            rc->listeners[i].fn = fn;
            rc->listeners[i].opaque = opaque;
            return id;
        }
    }
    return 0u;
}

void aster_rtc_remove_listener(Aster *owner, uint64_t listener_id)
{
    RtcCore *rc = owner ? (RtcCore *)owner->rtc : NULL;
    if (!rc || !listener_id) return;
    for (size_t i = 0; i < RTC_MAX_LISTENERS; ++i) {
        if (rc->listeners[i].id == listener_id) {
            rc->listeners[i].id = 0u;
            rc->listeners[i].fn = NULL;
            rc->listeners[i].opaque = NULL;
            maybe_free_idle_rtc(rc);
            return;
        }
    }
}
