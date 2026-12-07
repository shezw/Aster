/*
 * Aster | A S T E R
 * Tier 0 C11 unit tests for aster.emb core registry, CUSTOM, events & rings | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/emb.h"
#include "aster/emb_mock.h"
#include "posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

typedef struct {
    bool called;
    AsterEmbError err;
    int64_t i64_val;
    bool has_val;
} CallCapture;

static void on_done(Aster *a, uint64_t id, const AsterEmbError *err,
                    const AsterEmbValue *res, void *ctx)
{
    (void)a; (void)id;
    CallCapture *c = (CallCapture *)ctx;
    c->called = true;
    if (err) c->err = *err;
    if (res && res->type == ASTER_EMB_VAL_OBJECT) {
        c->has_val = aster_emb_obj_get_i64(res, "voltageMv", &c->i64_val);
    }
}

typedef struct {
    int count;
    char last_event[32];
    int64_t last_pin;
} EvCapture;

static void on_ev(Aster *a, uint64_t sid, const char *name,
                  const AsterEmbValue *payload, void *ctx)
{
    (void)a; (void)sid;
    EvCapture *c = (EvCapture *)ctx;
    c->count++;
    snprintf(c->last_event, sizeof(c->last_event), "%s", name ? name : "");
    (void)aster_emb_obj_get_i64(payload, "pin", &c->last_pin);
}

typedef struct {
    int wakes;
    uint32_t last_buffered;
} WmCapture;

static void on_wm(Aster *a, uint64_t rid, const AsterRingStats *st, void *ctx)
{
    (void)a; (void)rid;
    WmCapture *c = (WmCapture *)ctx;
    c->wakes++;
    c->last_buffered = st->buffered_frames;
}

typedef struct {
    bool closed_ring;
    uint64_t pending_req;
    AsterRing *ring;
} HotplugDrv;

static AsterStatus hp_call_async(void *ctx, AsterEmbHandle *h, uint64_t req_id,
                                 const char *method, const AsterEmbValue *args,
                                 AsterEmbError *err)
{
    (void)h; (void)method; (void)args; (void)err;
    HotplugDrv *d = (HotplugDrv *)ctx;
    d->pending_req = req_id;
    return ASTER_OK; /* stay pending until cancelled or disconnected */
}

static AsterStatus hp_ring_open(void *ctx, AsterEmbHandle *h, const char *src,
                                AsterRing *ring, const AsterEmbValue *opts,
                                AsterEmbError *err)
{
    (void)h; (void)src; (void)opts; (void)err;
    HotplugDrv *d = (HotplugDrv *)ctx;
    d->ring = ring;
    return ASTER_OK;
}

static void hp_ring_close(void *ctx, AsterEmbHandle *h, AsterRing *ring)
{
    (void)h; (void)ring;
    HotplugDrv *d = (HotplugDrv *)ctx;
    d->closed_ring = true;
    d->ring = NULL;
}

static void pump_all(Aster *a)
{
    for (int i = 0; i < 16; ++i) {
        uint64_t delay = 0;
        CHECK(aster_pump(a, 16u, &delay) == ASTER_OK);
        if (delay > UINT64_C(1000000)) break;
    }
}

int main(void)
{
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();

    /* 1. Policy denied check */
    cfg.policy.emb = false;
    Aster *denied = NULL;
    CHECK(aster_create(&cfg, &denied) == ASTER_OK);
    CHECK(aster_emb_mock_install(denied, 0u) == ASTER_DENIED);
    CHECK(aster_destroy(denied) == ASTER_OK);

    /* 2. Full mock + custom + events + ring watermark */
    cfg.policy.emb = true;
    Aster *a = NULL;
    CHECK(aster_create(&cfg, &a) == ASTER_OK);
    CHECK(aster_emb_compiled() == true);
    CHECK(aster_emb_mock_install(a, 0u) == ASTER_OK);
    CHECK(aster_emb_count(a) >= 10u);

    /* Custom service P1S */
    AsterEmbHandle *p1s = NULL;
    CHECK(aster_emb_open_custom(a, "p1s", &p1s) == ASTER_OK);
    CallCapture cap = {0};
    uint64_t req_id = 0;
    CHECK(aster_emb_call(p1s, "readBattery", NULL, on_done, &cap, &req_id) == ASTER_OK);
    pump_all(a);
    CHECK(cap.called && cap.err.code == ASTER_EMB_OK && cap.has_val && cap.i64_val == 4120);
    CHECK(aster_emb_close(p1s) == ASTER_OK);

    /* GPIO sync + event fan-out */
    AsterEmbHandle *gpio = NULL;
    CHECK(aster_emb_open_domain(a, ASTER_EMB_DOMAIN_GPIO, &gpio) == ASTER_OK);
    EvCapture ev = {0};
    uint64_t sub_id = 0;
    CHECK(aster_emb_subscribe(gpio, "edge", NULL, on_ev, &ev, &sub_id) == ASTER_OK);
    AsterEmbField wf[2] = {
        { "pin", aster_emb_val_u64(45u) },
        { "level", aster_emb_val_u64(1u) }
    };
    AsterEmbValue wargs = aster_emb_val_object(wf, 2u);
    AsterEmbValue wres = aster_emb_val_null();
    AsterEmbError werr;
    CHECK(aster_emb_call_sync(gpio, "writeSync", &wargs, &wres, &werr) == ASTER_OK);
    CHECK(wres.type == ASTER_EMB_VAL_UINT64 && wres.as.u64 == 1u);
    aster_emb_value_free(a, &wres);
    pump_all(a);
    CHECK(ev.count == 1 && !strcmp(ev.last_event, "edge") && ev.last_pin == 45);
    CHECK(aster_emb_unsubscribe(a, sub_id) == true);
    CHECK(aster_emb_close(gpio) == ASTER_OK);

    /* Hotplug disconnect + ring watermark via pump */
    HotplugDrv drv = {0};
    AsterEmbProvider hp = {0};
    hp.name = "hotplug0";
    hp.ops.call_async = hp_call_async;
    hp.ops.ring_open = hp_ring_open;
    hp.ops.ring_close = hp_ring_close;
    hp.context = &drv;
    uint64_t hp_reg = 0;
    CHECK(aster_emb_register_custom(a, "hotplug0", &hp, &hp_reg) == ASTER_OK);

    AsterEmbHandle *hph = NULL;
    CHECK(aster_emb_open_custom(a, "hotplug0", &hph) == ASTER_OK);

    AsterRingConfig rcfg;
    aster_ring_config_init(&rcfg);
    rcfg.frame_bytes = 2u;
    rcfg.capacity_frames = 16u;
    rcfg.watermark_frames = 4u;
    WmCapture wmc = {0};
    uint64_t rid = 0;
    AsterRing *ring = NULL;
    AsterEmbError rerr;
    CHECK(aster_emb_ring_open(hph, "pcm", &rcfg, NULL, on_wm, &wmc, &rid, &ring, &rerr) == ASTER_OK);
    int16_t samples[6] = { 1, 2, 3, 4, 5, 6 };
    CHECK(aster_ring_write(ring, samples, 6u) == 6u);
    pump_all(a);
    CHECK(wmc.wakes == 1 && wmc.last_buffered == 6u);

    /* Leave an async request pending, then hot-unregister the provider! */
    CallCapture hpcap = {0};
    uint64_t hp_req = 0;
    CHECK(aster_emb_call(hph, "waitForever", NULL, on_done, &hpcap, &hp_req) == ASTER_OK);
    CHECK(aster_emb_unregister(a, "hotplug0") == ASTER_OK);
    CHECK(drv.closed_ring == true);
    pump_all(a);
    CHECK(hpcap.called && hpcap.err.code == ASTER_EMB_ERR_DISCONNECTED);
    CHECK(aster_emb_close(hph) == ASTER_OK);

    AsterEmbStats st = aster_emb_stats(a);
    CHECK(st.active_handles == 0u && st.active_rings == 0u &&
          st.active_subscriptions == 0u && st.pending_requests == 0u &&
          st.ring_bytes == 0u);

    CHECK(aster_destroy(a) == ASTER_OK);
    puts("PASS emb_core_test");
    return 0;
}
