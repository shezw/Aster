/*
 * Aster | A S T E R
 * Embedded bridge provider registry, handles, state snapshots, and rings | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "emb_internal.h"
#include <string.h>

static const char *const k_domain_names[ASTER_EMB_DOMAIN_COUNT] = {
    "ble", "bt", "wlan", "uart", "i2c", "spi", "gpio", "pwm", "adc",
    "kv", "storage", "display", "input", "power", "imu", "custom"
};

const char *aster_emb_domain_name(AsterEmbDomain domain)
{
    return (unsigned)domain < (unsigned)ASTER_EMB_DOMAIN_COUNT
        ? k_domain_names[domain] : NULL;
}

bool aster_emb_domain_from_name(const char *name, AsterEmbDomain *out)
{
    if (!name || !out) return false;
    for (unsigned i = 0; i < (unsigned)ASTER_EMB_DOMAIN_COUNT; ++i) {
        if (!strcmp(name, k_domain_names[i])) {
            *out = (AsterEmbDomain)i;
            return true;
        }
    }
    return false;
}

bool aster_emb_domain_compiled(AsterEmbDomain domain)
{
    switch (domain) {
    case ASTER_EMB_DOMAIN_BLE:     return EMB_BLE_ENABLE != 0;
    case ASTER_EMB_DOMAIN_BT:      return EMB_BT_ENABLE != 0;
    case ASTER_EMB_DOMAIN_WLAN:    return EMB_WLAN_ENABLE != 0;
    case ASTER_EMB_DOMAIN_UART:    return EMB_UART_ENABLE != 0;
    case ASTER_EMB_DOMAIN_I2C:     return EMB_I2C_ENABLE != 0;
    case ASTER_EMB_DOMAIN_SPI:     return EMB_SPI_ENABLE != 0;
    case ASTER_EMB_DOMAIN_GPIO:    return EMB_GPIO_ENABLE != 0;
    case ASTER_EMB_DOMAIN_PWM:     return EMB_PWM_ENABLE != 0;
    case ASTER_EMB_DOMAIN_ADC:     return EMB_ADC_ENABLE != 0;
    case ASTER_EMB_DOMAIN_KV:      return EMB_KV_ENABLE != 0;
    case ASTER_EMB_DOMAIN_STORAGE: return EMB_STORAGE_ENABLE != 0;
    case ASTER_EMB_DOMAIN_DISPLAY: return EMB_DISPLAY_ENABLE != 0;
    case ASTER_EMB_DOMAIN_INPUT:   return EMB_INPUT_ENABLE != 0;
    case ASTER_EMB_DOMAIN_POWER:   return EMB_POWER_ENABLE != 0;
    case ASTER_EMB_DOMAIN_IMU:     return EMB_IMU_ENABLE != 0;
    case ASTER_EMB_DOMAIN_CUSTOM:  return EMB_CUSTOM_ENABLE != 0;
    default:                       return false;
    }
}

void aster_emb_limits_init(AsterEmbLimits *l)
{
    if (!l) return;
    l->max_providers = 32u;
    l->max_handles = 64u;
    l->max_pending_requests = 128u;
    l->max_subscriptions = 128u;
    l->max_rings = 16u;
    l->max_ring_bytes = 512u * 1024u;
    l->max_event_queue = 64u;
}

static void provider_free(Aster *a, EmbProviderNode *p)
{
    if (!p) return;
    if (p->ops.destroy) p->ops.destroy(p->ctx, a);
    if (p->has_state) aster_emb_value_free(a, &p->state);
    if (p->name) aster_free(a, p->name);
    if (p->custom_namespace) aster_free(a, p->custom_namespace);
    if (p->capabilities_json) aster_free(a, p->capabilities_json);
    aster_free(a, p);
}

static void emb_shutdown(void *ptr)
{
    EmbSystem *s = (EmbSystem *)ptr;
    if (!s) return;
    Aster *a = s->owner;
    while (s->handles) (void)aster_emb_close(s->handles);
    while (s->rings) emb_ring_node_free(s, s->rings);
    while (s->providers) {
        EmbProviderNode *p = s->providers;
        s->providers = p->next;
        provider_free(a, p);
    }
    a->emb = NULL;
    a->emb_close = NULL;
    a->emb_pump = NULL;
    aster_free(a, s);
}

EmbSystem *emb_ensure_system(Aster *a, AsterStatus *out_status)
{
    if (out_status) *out_status = ASTER_OK;
    if (!a) { if (out_status) *out_status = ASTER_INVALID; return NULL; }
    if (a->closed) { if (out_status) *out_status = ASTER_CLOSED; return NULL; }
    if (!a->config.policy.emb) { if (out_status) *out_status = ASTER_DENIED; return NULL; }
    if (a->emb) return (EmbSystem *)a->emb;

    EmbSystem *s = (EmbSystem *)aster_allocate(a, sizeof(*s));
    if (!s) { if (out_status) *out_status = ASTER_NOMEM; return NULL; }
    memset(s, 0, sizeof(*s));
    s->owner = a;
    s->next_id = 1u;
    aster_emb_limits_init(&s->limits);
    a->emb = s;
    a->emb_close = emb_shutdown;
    a->emb_pump = emb_pump;
    return s;
}

AsterStatus aster_emb_configure(Aster *a, const AsterEmbLimits *limits)
{
    if (!limits) return ASTER_INVALID;
    AsterStatus st = ASTER_OK;
    EmbSystem *s = emb_ensure_system(a, &st);
    if (!s) return st;
    if (!limits->max_providers || !limits->max_handles || !limits->max_pending_requests ||
        !limits->max_subscriptions || !limits->max_rings || !limits->max_ring_bytes ||
        !limits->max_event_queue)
        return ASTER_INVALID;
    s->limits = *limits;
    return ASTER_OK;
}

static EmbProviderNode *find_provider_by_name(EmbSystem *s, const char *name)
{
    for (EmbProviderNode *p = s->providers; p; p = p->next) {
        if (p->active && !strcmp(p->name, name)) return p;
    }
    return NULL;
}

static EmbProviderNode *find_provider_by_reg(EmbSystem *s, uint64_t reg_id)
{
    for (EmbProviderNode *p = s->providers; p; p = p->next) {
        if (p->active && p->reg_id == reg_id) return p;
    }
    return NULL;
}

static EmbProviderNode *find_provider_default(EmbSystem *s, AsterEmbDomain domain)
{
    EmbProviderNode *first = NULL;
    for (EmbProviderNode *p = s->providers; p; p = p->next) {
        if (!p->active || p->domain != domain) continue;
        if (p->is_default) return p;
        if (!first) first = p;
    }
    return first;
}

static EmbProviderNode *find_provider_custom(EmbSystem *s, const char *ns)
{
    for (EmbProviderNode *p = s->providers; p; p = p->next) {
        if (p->active && p->domain == ASTER_EMB_DOMAIN_CUSTOM &&
            p->custom_namespace && !strcmp(p->custom_namespace, ns))
            return p;
    }
    return NULL;
}

AsterStatus aster_emb_register(Aster *a, const AsterEmbProvider *desc, uint64_t *out_reg_id)
{
    if (out_reg_id) *out_reg_id = 0u;
    if (!desc || !desc->name || !desc->name[0]) return ASTER_INVALID;
    if ((unsigned)desc->domain >= (unsigned)ASTER_EMB_DOMAIN_COUNT) return ASTER_INVALID;
    if (!aster_emb_domain_compiled(desc->domain)) return ASTER_UNSUPPORTED;
    if (desc->domain == ASTER_EMB_DOMAIN_CUSTOM &&
        (!desc->custom_namespace || !desc->custom_namespace[0]))
        return ASTER_INVALID;
    if (!desc->ops.call_sync && !desc->ops.call_async && !desc->ops.ring_open)
        return ASTER_INVALID;

    AsterStatus st = ASTER_OK;
    EmbSystem *s = emb_ensure_system(a, &st);
    if (!s) return st;
    if (s->stats.providers >= s->limits.max_providers) return ASTER_LIMIT;
    if (find_provider_by_name(s, desc->name)) return ASTER_BUSY;
    if (desc->domain == ASTER_EMB_DOMAIN_CUSTOM &&
        find_provider_custom(s, desc->custom_namespace))
        return ASTER_BUSY;

    EmbProviderNode *p = (EmbProviderNode *)aster_allocate(a, sizeof(*p));
    if (!p) return ASTER_NOMEM;
    memset(p, 0, sizeof(*p));
    p->name = emb_strdup(a, desc->name);
    if (!p->name) { aster_free(a, p); return ASTER_NOMEM; }
    if (desc->custom_namespace && desc->custom_namespace[0]) {
        p->custom_namespace = emb_strdup(a, desc->custom_namespace);
        if (!p->custom_namespace) { provider_free(a, p); return ASTER_NOMEM; }
    }
    if (desc->capabilities_json && desc->capabilities_json[0]) {
        p->capabilities_json = emb_strdup(a, desc->capabilities_json);
        if (!p->capabilities_json) { provider_free(a, p); return ASTER_NOMEM; }
    }

    p->reg_id = s->next_id++;
    p->domain = desc->domain;
    p->is_default = desc->is_default;
    p->active = true;
    p->ops = desc->ops;
    p->ctx = desc->context;

    if (p->is_default && p->domain != ASTER_EMB_DOMAIN_CUSTOM) {
        for (EmbProviderNode *o = s->providers; o; o = o->next) {
            if (o->domain == p->domain) o->is_default = false;
        }
    }

    /* Append at tail to preserve deterministic registration enumeration order. */
    EmbProviderNode **tail = &s->providers;
    while (*tail) tail = &(*tail)->next;
    *tail = p;
    s->stats.providers++;
    if (out_reg_id) *out_reg_id = p->reg_id;
    return ASTER_OK;
}

AsterStatus aster_emb_register_custom(Aster *a, const char *ns,
                                      const AsterEmbProvider *provider,
                                      uint64_t *out_reg_id)
{
    if (!ns || !ns[0] || !provider) return ASTER_INVALID;
    AsterEmbProvider copy = *provider;
    copy.domain = ASTER_EMB_DOMAIN_CUSTOM;
    copy.custom_namespace = ns;
    if (!copy.name || !copy.name[0]) copy.name = ns;
    return aster_emb_register(a, &copy, out_reg_id);
}

AsterStatus aster_emb_unregister(Aster *a, const char *name)
{
    if (!a || !name || !name[0]) return ASTER_INVALID;
    EmbSystem *s = (EmbSystem *)a->emb;
    if (!s) return ASTER_NOT_FOUND;

    EmbProviderNode **pp = &s->providers;
    while (*pp && strcmp((*pp)->name, name) != 0) pp = &(*pp)->next;
    if (!*pp) return ASTER_NOT_FOUND;

    EmbProviderNode *p = *pp;
    p->active = false;

    /* Detach all handles owned by this provider, cancelling requests/rings/subs cleanly. */
    AsterEmbHandle *h = s->handles;
    while (h) {
        AsterEmbHandle *next = h->next;
        if (h->provider == p) {
            emb_handle_detach_requests(s, h, ASTER_EMB_ERR_DISCONNECTED);
            emb_handle_detach_rings(s, h);
            /* Notify subscribers before detaching? Emit synchronous disconnect or detach. */
            emb_handle_detach_subs(s, h);
            if (p->ops.close) p->ops.close(p->ctx, a, h);
            h->provider = NULL;
            h->closed = true;
        }
        h = next;
    }

    *pp = p->next;
    s->stats.providers--;
    provider_free(a, p);
    return ASTER_OK;
}

static void fill_info(const EmbProviderNode *p, AsterEmbInfo *out)
{
    out->name = p->name;
    out->domain = p->domain;
    out->custom_namespace = p->custom_namespace;
    out->is_default = p->is_default;
    out->capabilities_json = p->capabilities_json;
    out->registration_id = p->reg_id;
}

size_t aster_emb_count(const Aster *a)
{
    const EmbSystem *s = a ? (const EmbSystem *)a->emb : NULL;
    return s ? s->stats.providers : 0u;
}

AsterStatus aster_emb_info(const Aster *a, size_t index, AsterEmbInfo *out)
{
    if (!a || !out) return ASTER_INVALID;
    const EmbSystem *s = (const EmbSystem *)a->emb;
    if (!s) return ASTER_NOT_FOUND;
    size_t i = 0;
    for (const EmbProviderNode *p = s->providers; p; p = p->next) {
        if (!p->active) continue;
        if (i++ == index) {
            fill_info(p, out);
            return ASTER_OK;
        }
    }
    return ASTER_NOT_FOUND;
}

AsterStatus aster_emb_find_default(const Aster *a, AsterEmbDomain domain, AsterEmbInfo *out)
{
    if (!a || !out || (unsigned)domain >= (unsigned)ASTER_EMB_DOMAIN_COUNT)
        return ASTER_INVALID;
    EmbSystem *s = (EmbSystem *)a->emb;
    if (!s) return ASTER_NOT_FOUND;
    EmbProviderNode *p = find_provider_default(s, domain);
    if (!p) return ASTER_NOT_FOUND;
    fill_info(p, out);
    return ASTER_OK;
}

static AsterStatus open_provider(EmbSystem *s, EmbProviderNode *p, AsterEmbHandle **out)
{
    if (s->stats.active_handles >= s->limits.max_handles) return ASTER_LIMIT;
    Aster *a = s->owner;
    AsterEmbHandle *h = (AsterEmbHandle *)aster_allocate(a, sizeof(*h));
    if (!h) return ASTER_NOMEM;
    memset(h, 0, sizeof(*h));
    h->sys = s;
    h->provider = p;
    if (p->ops.open) {
        AsterEmbError err;
        aster_emb_error_clear(&err);
        AsterStatus st = p->ops.open(p->ctx, a, h, &err);
        if (st != ASTER_OK) {
            aster_free(a, h);
            return st;
        }
    }
    h->next = s->handles;
    s->handles = h;
    s->stats.active_handles++;
    *out = h;
    return ASTER_OK;
}

AsterStatus aster_emb_open(Aster *a, const char *name, AsterEmbHandle **out)
{
    if (!out) return ASTER_INVALID;
    *out = NULL;
    if (!name || !name[0]) return ASTER_INVALID;
    AsterStatus st = ASTER_OK;
    EmbSystem *s = emb_ensure_system(a, &st);
    if (!s) return st;
    EmbProviderNode *p = find_provider_by_name(s, name);
    if (!p) {
        AsterEmbDomain dom;
        if (aster_emb_domain_from_name(name, &dom) && dom != ASTER_EMB_DOMAIN_CUSTOM)
            p = find_provider_default(s, dom);
    }
    if (!p) return ASTER_NOT_FOUND;
    return open_provider(s, p, out);
}

AsterStatus aster_emb_open_domain(Aster *a, AsterEmbDomain domain, AsterEmbHandle **out)
{
    if (!out) return ASTER_INVALID;
    *out = NULL;
    if ((unsigned)domain >= (unsigned)ASTER_EMB_DOMAIN_COUNT ||
        domain == ASTER_EMB_DOMAIN_CUSTOM)
        return ASTER_INVALID;
    if (!aster_emb_domain_compiled(domain)) return ASTER_UNSUPPORTED;
    AsterStatus st = ASTER_OK;
    EmbSystem *s = emb_ensure_system(a, &st);
    if (!s) return st;
    EmbProviderNode *p = find_provider_default(s, domain);
    if (!p) return ASTER_NOT_FOUND;
    return open_provider(s, p, out);
}

AsterStatus aster_emb_open_custom(Aster *a, const char *ns, AsterEmbHandle **out)
{
    if (!out) return ASTER_INVALID;
    *out = NULL;
    if (!ns || !ns[0]) return ASTER_INVALID;
    if (!aster_emb_domain_compiled(ASTER_EMB_DOMAIN_CUSTOM)) return ASTER_UNSUPPORTED;
    AsterStatus st = ASTER_OK;
    EmbSystem *s = emb_ensure_system(a, &st);
    if (!s) return st;
    EmbProviderNode *p = find_provider_custom(s, ns);
    if (!p) return ASTER_NOT_FOUND;
    return open_provider(s, p, out);
}

AsterStatus aster_emb_close(AsterEmbHandle *h)
{
    if (!h) return ASTER_INVALID;
    EmbSystem *s = h->sys;
    Aster *a = s->owner;

    emb_handle_detach_requests(s, h, ASTER_EMB_ERR_CANCELLED);
    emb_handle_detach_rings(s, h);
    emb_handle_detach_subs(s, h);

    if (!h->closed && h->provider && h->provider->ops.close) {
        h->provider->ops.close(h->provider->ctx, a, h);
    }
    h->closed = true;

    AsterEmbHandle **pp = &s->handles;
    while (*pp && *pp != h) pp = &(*pp)->next;
    if (*pp) {
        *pp = h->next;
        s->stats.active_handles--;
    }
    aster_free(a, h);
    return ASTER_OK;
}

AsterStatus aster_emb_handle_info(const AsterEmbHandle *h, AsterEmbInfo *out)
{
    if (!h || !out) return ASTER_INVALID;
    if (h->closed || !h->provider) return ASTER_CLOSED;
    fill_info(h->provider, out);
    return ASTER_OK;
}

void *aster_emb_handle_context(const AsterEmbHandle *h) { return h ? h->user_ctx : NULL; }
void aster_emb_handle_set_context(AsterEmbHandle *h, void *ctx) { if (h) h->user_ctx = ctx; }
Aster *aster_emb_handle_owner(const AsterEmbHandle *h) { return h && h->sys ? h->sys->owner : NULL; }

AsterStatus aster_emb_publish_state(Aster *a, uint64_t reg_id, const AsterEmbValue *state)
{
    if (!a || !reg_id) return ASTER_INVALID;
    EmbSystem *s = (EmbSystem *)a->emb;
    if (!s) return ASTER_NOT_FOUND;
    EmbProviderNode *p = find_provider_by_reg(s, reg_id);
    if (!p) return ASTER_NOT_FOUND;
    AsterEmbValue next = aster_emb_val_null();
    if (state) {
        AsterStatus st = aster_emb_value_clone(a, state, &next);
        if (st != ASTER_OK) return st;
    }
    if (p->has_state) aster_emb_value_free(a, &p->state);
    p->state = next;
    p->has_state = (state != NULL);
    return ASTER_OK;
}

AsterStatus aster_emb_get_state(const AsterEmbHandle *h, AsterEmbValue *out_borrowed)
{
    if (!h || !out_borrowed) return ASTER_INVALID;
    if (h->closed || !h->provider) return ASTER_CLOSED;
    *out_borrowed = h->provider->has_state ? h->provider->state : aster_emb_val_null();
    return ASTER_OK;
}

/* --- Ring registry & watermark pump --- */

static void ring_wake_bridge(void *ctx)
{
    Aster *a = (Aster *)ctx;
    if (a && a->config.platform.wake) {
        a->config.platform.wake(a->config.platform.context);
    }
}

static void ring_watermark_dispatch(Aster *a, void *ctx)
{
    EmbRingNode *rn = (EmbRingNode *)ctx;
    rn->watermark_queued = false;
    if (rn->closed || !rn->cb || !rn->ring) return;
    AsterRingStats st;
    aster_ring_stats(rn->ring, &st);
    ++a->callback_depth;
    rn->cb(a, rn->id, &st, rn->ctx);
    --a->callback_depth;
    if (!rn->closed && rn->ring) {
        const AsterRingConfig *cfg = aster_ring_config(rn->ring);
        if (cfg && cfg->watermark_frames && aster_ring_available(rn->ring) < cfg->watermark_frames) {
            aster_ring_rearm_watermark(rn->ring);
        }
    }
}

void emb_pump(void *sys_ptr)
{
    EmbSystem *s = (EmbSystem *)sys_ptr;
    if (!s || !s->owner || s->owner->closed) return;
    for (EmbRingNode *rn = s->rings; rn; rn = rn->next) {
        if (!rn->closed && rn->ring && rn->cb && !rn->watermark_queued &&
            aster_ring_take_watermark(rn->ring)) {
            rn->watermark_queued = true;
            if (aster_defer(s->owner, &rn->deferred, ring_watermark_dispatch, rn) != ASTER_OK) {
                rn->watermark_queued = false;
            }
        }
    }
}

void emb_ring_node_free(EmbSystem *s, EmbRingNode *rn)
{
    if (!rn) return;
    Aster *a = s->owner;
    if (!rn->closed) {
        rn->closed = true;
        if (rn->provider && rn->provider->ops.ring_close && rn->handle && rn->ring) {
            rn->provider->ops.ring_close(rn->provider->ctx, rn->handle, rn->ring);
        }
    }
    (void)aster_deferred_cancel(a, &rn->deferred);
    rn->watermark_queued = false;

    EmbRingNode **pp = &s->rings;
    while (*pp && *pp != rn) pp = &(*pp)->next;
    if (*pp) {
        *pp = rn->next;
        s->stats.active_rings--;
    }
    if (rn->ring) {
        AsterRingStats st;
        aster_ring_stats(rn->ring, &st);
        if (s->stats.ring_bytes >= st.capacity_bytes) s->stats.ring_bytes -= st.capacity_bytes;
        else s->stats.ring_bytes = 0u;
        aster_ring_destroy(rn->ring);
    }
    if (rn->source_name) aster_free(a, rn->source_name);
    aster_free(a, rn);
}

void emb_handle_detach_rings(EmbSystem *s, AsterEmbHandle *h)
{
    EmbRingNode *rn = s->rings;
    while (rn) {
        EmbRingNode *next = rn->next;
        if (rn->handle == h) emb_ring_node_free(s, rn);
        rn = next;
    }
}

AsterStatus aster_emb_ring_open(AsterEmbHandle *h, const char *source_name,
                                const AsterRingConfig *cfg_in,
                                const AsterEmbValue *opts,
                                AsterEmbRingWatermark on_watermark, void *ctx,
                                uint64_t *out_ring_id, AsterRing **out_ring,
                                AsterEmbError *out_err)
{
    aster_emb_error_clear(out_err);
    if (out_ring_id) *out_ring_id = 0u;
    if (out_ring) *out_ring = NULL;
    if (!h || !cfg_in) {
        aster_emb_error_set(out_err, ASTER_EMB_ERR_INVALID_ARG, 0, "invalid ring arguments");
        return ASTER_INVALID;
    }
    if (h->closed || !h->provider) {
        aster_emb_error_set(out_err, ASTER_EMB_ERR_CLOSED, 0, "handle is closed");
        return ASTER_CLOSED;
    }
    if (!h->provider->ops.ring_open) {
        aster_emb_error_set(out_err, ASTER_EMB_ERR_UNSUPPORTED, 0, "provider does not support rings");
        return ASTER_UNSUPPORTED;
    }
    EmbSystem *s = h->sys;
    Aster *a = s->owner;
    if (s->stats.active_rings >= s->limits.max_rings) {
        aster_emb_error_set(out_err, ASTER_EMB_ERR_LIMIT, 0, "max active rings reached");
        return ASTER_LIMIT;
    }

    AsterRingConfig cfg = *cfg_in;
    size_t remaining_ring_budget = (s->limits.max_ring_bytes > s->stats.ring_bytes)
        ? (s->limits.max_ring_bytes - s->stats.ring_bytes) : 0u;
    if (cfg.max_bytes == 0u || cfg.max_bytes > remaining_ring_budget) {
        cfg.max_bytes = remaining_ring_budget;
    }
    if (!cfg.wake) {
        cfg.wake = ring_wake_bridge;
        cfg.wake_context = a;
    }

    AsterRing *ring = NULL;
    AsterStatus st = aster_ring_create(a, &cfg, &ring);
    if (st != ASTER_OK) {
        aster_emb_error_set(out_err, aster_emb_error_from_status(st), 0, "failed to allocate ring");
        return st;
    }

    EmbRingNode *rn = (EmbRingNode *)aster_allocate(a, sizeof(*rn));
    if (!rn) {
        aster_ring_destroy(ring);
        aster_emb_error_set(out_err, ASTER_EMB_ERR_OUT_OF_MEMORY, 0, "oom allocating ring node");
        return ASTER_NOMEM;
    }
    memset(rn, 0, sizeof(*rn));
    rn->sys = s;
    rn->handle = h;
    rn->provider = h->provider;
    rn->id = s->next_id++;
    rn->source_name = emb_strdup(a, source_name && source_name[0] ? source_name : "default");
    if (!rn->source_name) {
        aster_ring_destroy(ring);
        aster_free(a, rn);
        aster_emb_error_set(out_err, ASTER_EMB_ERR_OUT_OF_MEMORY, 0, "oom copying source name");
        return ASTER_NOMEM;
    }
    rn->ring = ring;
    rn->cb = on_watermark;
    rn->ctx = ctx;

    AsterEmbError drv_err;
    aster_emb_error_clear(&drv_err);
    st = h->provider->ops.ring_open(h->provider->ctx, h, rn->source_name, ring, opts, &drv_err);
    if (st != ASTER_OK) {
        if (drv_err.code == ASTER_EMB_OK) {
            aster_emb_error_set(&drv_err, aster_emb_error_from_status(st), 0, "driver rejected ring_open");
        }
        if (out_err) *out_err = drv_err;
        aster_ring_destroy(ring);
        aster_free(a, rn->source_name);
        aster_free(a, rn);
        return st;
    }

    AsterRingStats rstats;
    aster_ring_stats(ring, &rstats);
    rn->next = s->rings;
    s->rings = rn;
    s->stats.active_rings++;
    s->stats.ring_bytes += rstats.capacity_bytes;

    if (out_ring_id) *out_ring_id = rn->id;
    if (out_ring) *out_ring = ring;
    return ASTER_OK;
}

AsterRing *aster_emb_ring_get(Aster *a, uint64_t ring_id)
{
    if (!a || !ring_id || !a->emb) return NULL;
    EmbSystem *s = (EmbSystem *)a->emb;
    for (EmbRingNode *rn = s->rings; rn; rn = rn->next) {
        if (!rn->closed && rn->id == ring_id) return rn->ring;
    }
    return NULL;
}

AsterStatus aster_emb_ring_close(Aster *a, uint64_t ring_id)
{
    if (!a || !ring_id || !a->emb) return ASTER_NOT_FOUND;
    EmbSystem *s = (EmbSystem *)a->emb;
    for (EmbRingNode *rn = s->rings; rn; rn = rn->next) {
        if (rn->id == ring_id) {
            emb_ring_node_free(s, rn);
            return ASTER_OK;
        }
    }
    return ASTER_NOT_FOUND;
}

AsterEmbStats aster_emb_stats(const Aster *a)
{
    const EmbSystem *s = a ? (const EmbSystem *)a->emb : NULL;
    return s ? s->stats : (AsterEmbStats){0};
}
