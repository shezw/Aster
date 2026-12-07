/*
 * Aster | A S T E R
 * Desktop & CI Mock Providers for aster.emb | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/emb_mock.h"
#include "aster/emb_config.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MOCK_PI 3.14159265358979323846

typedef struct MockKvEntry {
    struct MockKvEntry *next;
    char *key;
    AsterEmbValue val;
} MockKvEntry;

typedef struct MockFileEntry {
    struct MockFileEntry *next;
    char *path;
    uint8_t *data;
    size_t len;
} MockFileEntry;

typedef struct MockAsyncOp {
    struct MockAsyncOp *next;
    struct MockProvider *prov;
    uint64_t req_id;
    uint64_t timer_id;
    AsterEmbError err;
    AsterEmbValue result;
    bool has_result;
} MockAsyncOp;

typedef struct MockProvider {
    Aster *owner;
    AsterEmbDomain domain;
    char name[32];
    uint64_t reg_id;
    uint64_t latency_ns;

    /* Stateful mock backing per domain */
    uint8_t gpio_levels[64];
    uint32_t pwm_freq[8];
    double pwm_duty[8];
    uint32_t uart_baud;
    bool sd_mounted;
    bool ble_advertising;
    char ble_adv_name[48];
    bool ble_connected;
    char ble_peer[32];
    uint16_t ble_mtu;
    struct {
        char svc_uuid[40];
        char chr_uuid[40];
        bool notify_sub;
        uint8_t val[128];
        size_t len;
    } gatt_chars[16];
    size_t gatt_char_count;
    size_t gatt_svc_count;
    bool wlan_connected;
    bool wlan_ap_active;
    char wlan_ssid[48];
    uint8_t i2c_regs[256];
    uint32_t display_bl;
    uint32_t mic_rate;
    uint32_t mic_bits;
    uint32_t imu_rate;

    MockKvEntry *kv_head;
    MockFileEntry *file_head;
    MockAsyncOp *ops_head;

    /* Active simulated ring producer */
    AsterRing *ring;
    uint64_t ring_timer_id;
    uint64_t ring_sample_idx;
} MockProvider;

static char *mock_strdup(Aster *a, const char *s)
{
    size_t n = s ? strlen(s) : 0u;
    char *p = (char *)aster_allocate(a, n + 1u);
    if (!p) return NULL;
    if (n) memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static void mock_async_fire(Aster *a, void *ctx)
{
    MockAsyncOp *op = (MockAsyncOp *)ctx;
    MockProvider *m = op->prov;
    MockAsyncOp **pp = &m->ops_head;
    while (*pp && *pp != op) pp = &(*pp)->next;
    if (*pp) *pp = op->next;

    (void)aster_emb_complete(a, op->req_id,
                             op->err.code != ASTER_EMB_OK ? &op->err : NULL,
                             op->has_result ? &op->result : NULL);
    if (op->has_result) aster_emb_value_free(a, &op->result);
    aster_free(a, op);
}

static AsterStatus mock_finish(MockProvider *m, uint64_t req_id,
                               const AsterEmbError *err,
                               const AsterEmbValue *res)
{
    if (m->latency_ns == 0u) {
        return aster_emb_complete(m->owner, req_id, err, res);
    }
    MockAsyncOp *op = (MockAsyncOp *)aster_allocate(m->owner, sizeof(*op));
    if (!op) return aster_emb_complete(m->owner, req_id, err, res);
    memset(op, 0, sizeof(*op));
    op->prov = m;
    op->req_id = req_id;
    if (err) op->err = *err;
    if (res) {
        if (aster_emb_value_clone(m->owner, res, &op->result) == ASTER_OK)
            op->has_result = true;
    }
    if (aster_timer_start(m->owner, m->latency_ns, 0u, mock_async_fire, op, &op->timer_id) != ASTER_OK) {
        if (op->has_result) aster_emb_value_free(m->owner, &op->result);
        aster_free(m->owner, op);
        return aster_emb_complete(m->owner, req_id, err, res);
    }
    op->next = m->ops_head;
    m->ops_head = op;
    return ASTER_OK;
}

static void mock_cancel(void *ctx, AsterEmbHandle *h, uint64_t req_id)
{
    (void)h;
    MockProvider *m = (MockProvider *)ctx;
    MockAsyncOp **pp = &m->ops_head;
    while (*pp) {
        MockAsyncOp *op = *pp;
        if (op->req_id == req_id) {
            *pp = op->next;
            (void)aster_timer_cancel(m->owner, op->timer_id);
            if (op->has_result) aster_emb_value_free(m->owner, &op->result);
            aster_free(m->owner, op);
            return;
        }
        pp = &op->next;
    }
}

/* --- Simulated Ring Producers (Mic 1kHz sine PCM in i16_le/i24_le, IMU 6-axis, ADC) --- */
static void mock_ring_tick(Aster *a, void *ctx)
{
    (void)a;
    MockProvider *m = (MockProvider *)ctx;
    if (!m->ring) return;
    const AsterRingConfig *cfg = aster_ring_config(m->ring);
    if (!cfg) return;

    if (m->domain == ASTER_EMB_DOMAIN_CUSTOM && !strcmp(m->name, "mic_probe")) {
        uint32_t rate = m->mic_rate ? m->mic_rate : 16000u;
        uint32_t batch = 160u; /* 10 ms @ 16 kHz */
        if (cfg->sample_format == ASTER_RING_FMT_I24_LE && cfg->frame_bytes == 3u) {
            uint8_t buf[160u * 3u];
            for (uint32_t i = 0; i < batch; ++i) {
                double t = (double)(m->ring_sample_idx++) / (double)rate;
                int32_t s24 = (int32_t)(sin(2.0 * MOCK_PI * 1000.0 * t) * 4000000.0);
                uint32_t u = (uint32_t)s24;
                buf[i * 3u + 0u] = (uint8_t)(u & 0xFFu);
                buf[i * 3u + 1u] = (uint8_t)((u >> 8) & 0xFFu);
                buf[i * 3u + 2u] = (uint8_t)((u >> 16) & 0xFFu);
            }
            (void)aster_ring_write(m->ring, buf, batch);
        } else if (cfg->sample_format == ASTER_RING_FMT_I16_LE && cfg->frame_bytes == 2u) {
            int16_t buf[160];
            for (uint32_t i = 0; i < batch; ++i) {
                double t = (double)(m->ring_sample_idx++) / (double)rate;
                buf[i] = (int16_t)(sin(2.0 * MOCK_PI * 1000.0 * t) * 16000.0);
            }
            (void)aster_ring_write(m->ring, buf, batch);
        }
    } else if (m->domain == ASTER_EMB_DOMAIN_IMU) {
        /* 6-axis int16_t (12 bytes/frame): ax, ay, az, gx, gy, gz */
        if (cfg->frame_bytes == 12u) {
            int16_t frames[4][6];
            uint32_t rate = m->imu_rate ? m->imu_rate : 200u;
            for (uint32_t i = 0; i < 4u; ++i) {
                double t = (double)(m->ring_sample_idx++) / (double)rate;
                frames[i][0] = (int16_t)(sin(2.0 * MOCK_PI * 2.0 * t) * 4096.0);
                frames[i][1] = (int16_t)(cos(2.0 * MOCK_PI * 2.0 * t) * 4096.0);
                frames[i][2] = 16384; /* +1g */
                frames[i][3] = (int16_t)(sin(2.0 * MOCK_PI * 5.0 * t) * 1024.0);
                frames[i][4] = (int16_t)(cos(2.0 * MOCK_PI * 5.0 * t) * 1024.0);
                frames[i][5] = 0;
            }
            (void)aster_ring_write(m->ring, frames, 4u);
        }
    } else if (m->domain == ASTER_EMB_DOMAIN_ADC) {
        if (cfg->frame_bytes == 2u) {
            int16_t buf[8];
            for (uint32_t i = 0; i < 8u; ++i) {
                double t = (double)(m->ring_sample_idx++) * 0.01;
                buf[i] = (int16_t)(1650.0 + sin(t) * 400.0);
            }
            (void)aster_ring_write(m->ring, buf, 8u);
        }
    }
}

static AsterStatus mock_ring_open(void *ctx, AsterEmbHandle *h, const char *src,
                                  AsterRing *ring, const AsterEmbValue *opts,
                                  AsterEmbError *out_err)
{
    (void)h; (void)src; (void)opts;
    MockProvider *m = (MockProvider *)ctx;
    if (m->ring) {
        aster_emb_error_set(out_err, ASTER_EMB_ERR_BUSY, 0, "mock ring already open");
        return ASTER_BUSY;
    }
    m->ring = ring;
    m->ring_sample_idx = 0u;
    bool is_mic_probe = (m->domain == ASTER_EMB_DOMAIN_CUSTOM && !strcmp(m->name, "mic_probe"));
    if (is_mic_probe || m->domain == ASTER_EMB_DOMAIN_IMU ||
        m->domain == ASTER_EMB_DOMAIN_ADC) {
        uint64_t interval = is_mic_probe
            ? UINT64_C(10000000) /* 10 ms */
            : UINT64_C(20000000); /* 20 ms */
        (void)aster_timer_start(m->owner, interval, interval, mock_ring_tick, m, &m->ring_timer_id);
    }
    return ASTER_OK;
}

static void mock_ring_close(void *ctx, AsterEmbHandle *h, AsterRing *ring)
{
    (void)h;
    MockProvider *m = (MockProvider *)ctx;
    if (m->ring == ring) {
        if (m->ring_timer_id) {
            (void)aster_timer_cancel(m->owner, m->ring_timer_id);
            m->ring_timer_id = 0u;
        }
        m->ring = NULL;
    }
}

/* --- Domain dispatchers --- */

static AsterStatus mock_call_sync(void *ctx, AsterEmbHandle *h, const char *method,
                                  const AsterEmbValue *args, AsterEmbValue *out_res,
                                  AsterEmbError *out_err)
{
    (void)h;
    MockProvider *m = (MockProvider *)ctx;

    if (m->domain == ASTER_EMB_DOMAIN_GPIO) {
        uint64_t pin = 0u;
        if (!strcmp(method, "configure")) {
            if (!aster_emb_obj_get_u64(args, "pin", &pin) || pin >= 64u) {
                aster_emb_error_set(out_err, ASTER_EMB_ERR_INVALID_ARG, 0, "invalid gpio pin");
                return ASTER_INVALID;
            }
            *out_res = aster_emb_val_bool(true);
            return ASTER_OK;
        }
        if (!strcmp(method, "write") || !strcmp(method, "writeSync")) {
            uint64_t level = 0u;
            bool blevel = false;
            if (!aster_emb_obj_get_u64(args, "pin", &pin) || pin >= 64u) {
                aster_emb_error_set(out_err, ASTER_EMB_ERR_INVALID_ARG, 0, "invalid gpio pin");
                return ASTER_INVALID;
            }
            if (aster_emb_obj_get_bool(args, "level", &blevel)) level = blevel ? 1u : 0u;
            else if (!aster_emb_obj_get_u64(args, "level", &level)) level = 0u;
            uint8_t prev = m->gpio_levels[pin];
            m->gpio_levels[pin] = level ? 1u : 0u;
            if (prev != m->gpio_levels[pin]) {
                AsterEmbField ef[2] = {
                    { "pin", aster_emb_val_u64(pin) },
                    { "level", aster_emb_val_u64(m->gpio_levels[pin]) }
                };
                AsterEmbValue ev = aster_emb_val_object(ef, 2u);
                (void)aster_emb_emit(m->owner, m->reg_id, "edge", &ev);
            }
            *out_res = aster_emb_val_u64(m->gpio_levels[pin]);
            return ASTER_OK;
        }
        if (!strcmp(method, "read") || !strcmp(method, "readSync")) {
            if (!aster_emb_obj_get_u64(args, "pin", &pin) || pin >= 64u) {
                aster_emb_error_set(out_err, ASTER_EMB_ERR_INVALID_ARG, 0, "invalid gpio pin");
                return ASTER_INVALID;
            }
            *out_res = aster_emb_val_u64(m->gpio_levels[pin]);
            return ASTER_OK;
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_KV) {
        const char *key = NULL;
        if (!strcmp(method, "set")) {
            const AsterEmbValue *val = aster_emb_obj_get(args, "value");
            if (!aster_emb_obj_get_str(args, "key", &key, NULL) || !key[0] || !val) {
                aster_emb_error_set(out_err, ASTER_EMB_ERR_INVALID_ARG, 0, "kv.set requires key and value");
                return ASTER_INVALID;
            }
            for (MockKvEntry *e = m->kv_head; e; e = e->next) {
                if (!strcmp(e->key, key)) {
                    AsterEmbValue next = aster_emb_val_null();
                    AsterStatus st = aster_emb_value_clone(m->owner, val, &next);
                    if (st != ASTER_OK) return st;
                    aster_emb_value_free(m->owner, &e->val);
                    e->val = next;
                    *out_res = aster_emb_val_bool(true);
                    return ASTER_OK;
                }
            }
            MockKvEntry *e = (MockKvEntry *)aster_allocate(m->owner, sizeof(*e));
            if (!e) return ASTER_NOMEM;
            memset(e, 0, sizeof(*e));
            e->key = mock_strdup(m->owner, key);
            if (!e->key || aster_emb_value_clone(m->owner, val, &e->val) != ASTER_OK) {
                if (e->key) aster_free(m->owner, e->key);
                aster_free(m->owner, e);
                return ASTER_NOMEM;
            }
            e->next = m->kv_head;
            m->kv_head = e;
            *out_res = aster_emb_val_bool(true);
            return ASTER_OK;
        }
        if (!strcmp(method, "get")) {
            if (!aster_emb_obj_get_str(args, "key", &key, NULL) || !key[0]) {
                aster_emb_error_set(out_err, ASTER_EMB_ERR_INVALID_ARG, 0, "kv.get requires key");
                return ASTER_INVALID;
            }
            for (MockKvEntry *e = m->kv_head; e; e = e->next) {
                if (!strcmp(e->key, key)) {
                    *out_res = e->val;
                    return ASTER_OK;
                }
            }
            *out_res = aster_emb_val_null();
            return ASTER_OK;
        }
        if (!strcmp(method, "remove")) {
            if (!aster_emb_obj_get_str(args, "key", &key, NULL)) return ASTER_INVALID;
            MockKvEntry **pp = &m->kv_head;
            while (*pp && strcmp((*pp)->key, key) != 0) pp = &(*pp)->next;
            if (*pp) {
                MockKvEntry *e = *pp;
                *pp = e->next;
                aster_free(m->owner, e->key);
                aster_emb_value_free(m->owner, &e->val);
                aster_free(m->owner, e);
                *out_res = aster_emb_val_bool(true);
            } else {
                *out_res = aster_emb_val_bool(false);
            }
            return ASTER_OK;
        }
        if (!strcmp(method, "keys")) {
            size_t count = 0u;
            for (MockKvEntry *e = m->kv_head; e; e = e->next) count++;
            AsterEmbValue stack_items[32];
            size_t n = count < 32u ? count : 32u;
            size_t idx = 0u;
            for (MockKvEntry *e = m->kv_head; e && idx < n; e = e->next) {
                stack_items[idx++] = aster_emb_val_str(e->key);
            }
            *out_res = aster_emb_val_array(stack_items, n);
            return ASTER_OK;
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_ADC && (!strcmp(method, "read") || !strcmp(method, "readSync"))) {
        uint64_t ch = 0u;
        (void)aster_emb_obj_get_u64(args, "channel", &ch);
        static AsterEmbField f[2];
        f[0] = (AsterEmbField){ "channel", aster_emb_val_u64(ch) };
        f[1] = (AsterEmbField){ "mv", aster_emb_val_u64(1650u + (ch * 100u)) };
        *out_res = aster_emb_val_object(f, 2u);
        return ASTER_OK;
    }

    if (m->domain == ASTER_EMB_DOMAIN_CUSTOM && !strcmp(m->name, "p1s")) {
        if (!strcmp(method, "readBattery")) {
            static AsterEmbField f[4];
            f[0] = (AsterEmbField){ "voltageMv", aster_emb_val_u64(4120u) };
            f[1] = (AsterEmbField){ "soc", aster_emb_val_u64(92u) };
            f[2] = (AsterEmbField){ "tempC", aster_emb_val_f64(28.5) };
            f[3] = (AsterEmbField){ "charging", aster_emb_val_bool(false) };
            *out_res = aster_emb_val_object(f, 4u);
            return ASTER_OK;
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_CUSTOM && !strcmp(m->name, "diag")) {
        if (!strcmp(method, "ping")) {
            const char *msg = "pong";
            (void)aster_emb_obj_get_str(args, "msg", &msg, NULL);
            static AsterEmbField f[2];
            f[0] = (AsterEmbField){ "ok", aster_emb_val_bool(true) };
            f[1] = (AsterEmbField){ "echo", aster_emb_val_str(msg) };
            *out_res = aster_emb_val_object(f, 2u);
            return ASTER_OK;
        }
    }

    aster_emb_error_set(out_err, ASTER_EMB_ERR_UNSUPPORTED, 0, "sync method unsupported");
    return ASTER_UNSUPPORTED;
}

static AsterStatus mock_call_async(void *ctx, AsterEmbHandle *h, uint64_t req_id,
                                   const char *method, const AsterEmbValue *args,
                                   AsterEmbError *out_err)
{
    (void)h;
    MockProvider *m = (MockProvider *)ctx;
    AsterEmbError err;
    aster_emb_error_clear(&err);

    if (m->domain == ASTER_EMB_DOMAIN_BLE) {
        if (!strcmp(method, "adv")) {
            const char *name = "Aster-Mock";
            (void)aster_emb_obj_get_str(args, "name", &name, NULL);
            snprintf(m->ble_adv_name, sizeof(m->ble_adv_name), "%s", name);
            m->ble_advertising = true;
            AsterEmbField sf[2] = {
                { "advertising", aster_emb_val_bool(true) },
                { "name", aster_emb_val_str(m->ble_adv_name) }
            };
            AsterEmbValue sv = aster_emb_val_object(sf, 2u);
            (void)aster_emb_publish_state(m->owner, m->reg_id, &sv);
            return mock_finish(m, req_id, NULL, &sv);
        }
        if (!strcmp(method, "stopAdv")) {
            m->ble_advertising = false;
            AsterEmbValue sv = aster_emb_val_bool(true);
            return mock_finish(m, req_id, NULL, &sv);
        }
        if (!strcmp(method, "scan")) {
            AsterEmbField dev[3] = {
                { "address", aster_emb_val_str("AA:BB:CC:DD:EE:01") },
                { "name", aster_emb_val_str(m->ble_adv_name[0] ? m->ble_adv_name : "VaporKit-Peer") },
                { "rssi", aster_emb_val_i64(-52) }
            };
            AsterEmbValue dv = aster_emb_val_object(dev, 3u);
            (void)aster_emb_emit(m->owner, m->reg_id, "advFound", &dv);
            AsterEmbValue arr = aster_emb_val_array(&dv, 1u);
            return mock_finish(m, req_id, NULL, &arr);
        }
        if (!strcmp(method, "connect")) {
            const char *addr = "AA:BB:CC:DD:EE:01";
            (void)aster_emb_obj_get_str(args, "address", &addr, NULL);
            snprintf(m->ble_peer, sizeof(m->ble_peer), "%s", addr);
            m->ble_connected = true;
            if (!m->ble_mtu) m->ble_mtu = 247u;
            AsterEmbField rf[4] = {
                { "connected", aster_emb_val_bool(true) },
                { "connHandle", aster_emb_val_u64(1u) },
                { "address", aster_emb_val_str(m->ble_peer) },
                { "mtu", aster_emb_val_u64(m->ble_mtu) }
            };
            AsterEmbValue rv = aster_emb_val_object(rf, 4u);
            (void)aster_emb_publish_state(m->owner, m->reg_id, &rv);
            (void)aster_emb_emit(m->owner, m->reg_id, "connected", &rv);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "disconnect")) {
            m->ble_connected = false;
            AsterEmbField rf[2] = {
                { "connected", aster_emb_val_bool(false) },
                { "address", aster_emb_val_str(m->ble_peer) }
            };
            AsterEmbValue rv = aster_emb_val_object(rf, 2u);
            (void)aster_emb_publish_state(m->owner, m->reg_id, &rv);
            (void)aster_emb_emit(m->owner, m->reg_id, "disconnected", &rv);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "gattServe")) {
            const AsterEmbValue *svcs = aster_emb_obj_get(args, "services");
            if (!svcs || svcs->type != ASTER_EMB_VAL_ARRAY || svcs->as.arr.count == 0u) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "gattServe requires non-empty services array");
                return mock_finish(m, req_id, &err, NULL);
            }
            m->gatt_char_count = 0u;
            m->gatt_svc_count = 0u;
            for (size_t si = 0; si < svcs->as.arr.count; ++si) {
                const AsterEmbValue *s = &svcs->as.arr.items[si];
                const char *su = NULL;
                if (!aster_emb_obj_get_str(s, "uuid", &su, NULL) || !su[0]) continue;
                const AsterEmbValue *chars = aster_emb_obj_get(s, "characteristics");
                if (!chars || chars->type != ASTER_EMB_VAL_ARRAY) continue;
                m->gatt_svc_count++;
                for (size_t ci = 0; ci < chars->as.arr.count && m->gatt_char_count < 16u; ++ci) {
                    const AsterEmbValue *c = &chars->as.arr.items[ci];
                    const char *cu = NULL;
                    if (!aster_emb_obj_get_str(c, "uuid", &cu, NULL) || !cu[0]) continue;
                    size_t idx = m->gatt_char_count++;
                    memset(&m->gatt_chars[idx], 0, sizeof(m->gatt_chars[idx]));
                    snprintf(m->gatt_chars[idx].svc_uuid, sizeof(m->gatt_chars[idx].svc_uuid), "%s", su);
                    snprintf(m->gatt_chars[idx].chr_uuid, sizeof(m->gatt_chars[idx].chr_uuid), "%s", cu);
                    const uint8_t *init_v = NULL;
                    size_t init_n = 0u;
                    if (aster_emb_obj_get_bytes(c, "value", &init_v, &init_n)) {
                        if (init_n > sizeof(m->gatt_chars[idx].val)) init_n = sizeof(m->gatt_chars[idx].val);
                        if (init_n) memcpy(m->gatt_chars[idx].val, init_v, init_n);
                        m->gatt_chars[idx].len = init_n;
                    }
                }
            }
            AsterEmbField rf[3] = {
                { "ok", aster_emb_val_bool(true) },
                { "serviceCount", aster_emb_val_u64(m->gatt_svc_count) },
                { "charCount", aster_emb_val_u64(m->gatt_char_count) }
            };
            AsterEmbValue rv = aster_emb_val_object(rf, 3u);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "discover")) {
            AsterEmbValue svc_arr[8];
            AsterEmbField svc_f[8][2];
            AsterEmbValue chr_arr[16];
            AsterEmbField chr_f[16][2];
            size_t sn = 0u;
            size_t c_cursor = 0u;
            for (size_t i = 0; i < m->gatt_char_count && sn < 8u; ++i) {
                bool seen = false;
                for (size_t j = 0; j < i; ++j) {
                    if (!strcmp(m->gatt_chars[j].svc_uuid, m->gatt_chars[i].svc_uuid)) { seen = true; break; }
                }
                if (seen) continue;
                size_t c_start = c_cursor;
                for (size_t j = i; j < m->gatt_char_count && c_cursor < 16u; ++j) {
                    if (strcmp(m->gatt_chars[j].svc_uuid, m->gatt_chars[i].svc_uuid) != 0) continue;
                    chr_f[c_cursor][0] = (AsterEmbField){ "uuid", aster_emb_val_str(m->gatt_chars[j].chr_uuid) };
                    chr_f[c_cursor][1] = (AsterEmbField){ "handle", aster_emb_val_u64(0x20u + j) };
                    chr_arr[c_cursor] = aster_emb_val_object(chr_f[c_cursor], 2u);
                    c_cursor++;
                }
                svc_f[sn][0] = (AsterEmbField){ "uuid", aster_emb_val_str(m->gatt_chars[i].svc_uuid) };
                svc_f[sn][1] = (AsterEmbField){ "characteristics", aster_emb_val_array(chr_arr + c_start, c_cursor - c_start) };
                svc_arr[sn] = aster_emb_val_object(svc_f[sn], 2u);
                sn++;
            }
            AsterEmbValue rv = aster_emb_val_array(svc_arr, sn);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "setCharValue") || !strcmp(method, "write")) {
            const uint8_t *data = NULL;
            size_t len = 0u;
            if (!aster_emb_obj_get_bytes(args, "data", &data, &len)) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "ble write requires bytes data");
                return mock_finish(m, req_id, &err, NULL);
            }
            const char *cu = NULL;
            (void)aster_emb_obj_get_str(args, "charUuid", &cu, NULL);
            size_t slot = 0u;
            bool found = false;
            if (cu && cu[0]) {
                for (size_t i = 0; i < m->gatt_char_count; ++i) {
                    if (!strcmp(m->gatt_chars[i].chr_uuid, cu)) { slot = i; found = true; break; }
                }
                if (!found) {
                    aster_emb_error_set(&err, ASTER_EMB_ERR_NOT_FOUND, 0, "characteristic UUID not found");
                    return mock_finish(m, req_id, &err, NULL);
                }
            } else if (m->gatt_char_count > 0u) {
                slot = 0u; found = true;
            }
            if (!found) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_NOT_FOUND, 0, "no GATT characteristics registered");
                return mock_finish(m, req_id, &err, NULL);
            }
            if (len > sizeof(m->gatt_chars[slot].val)) len = sizeof(m->gatt_chars[slot].val);
            if (len) memcpy(m->gatt_chars[slot].val, data, len);
            m->gatt_chars[slot].len = len;
            if (!strcmp(method, "write")) {
                AsterEmbField ef[4] = {
                    { "connHandle", aster_emb_val_u64(1u) },
                    { "serviceUuid", aster_emb_val_str(m->gatt_chars[slot].svc_uuid) },
                    { "charUuid", aster_emb_val_str(m->gatt_chars[slot].chr_uuid) },
                    { "data", aster_emb_val_bytes(data, len) }
                };
                AsterEmbValue ev = aster_emb_val_object(ef, 4u);
                (void)aster_emb_emit(m->owner, m->reg_id, "writeReq", &ev);
                AsterEmbField rf[1] = { { "written", aster_emb_val_u64(len) } };
                AsterEmbValue rv = aster_emb_val_object(rf, 1u);
                return mock_finish(m, req_id, NULL, &rv);
            }
            AsterEmbValue rv = aster_emb_val_bool(true);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "read")) {
            const char *cu = NULL;
            (void)aster_emb_obj_get_str(args, "charUuid", &cu, NULL);
            size_t slot = 0u;
            bool found = false;
            if (cu && cu[0]) {
                for (size_t i = 0; i < m->gatt_char_count; ++i) {
                    if (!strcmp(m->gatt_chars[i].chr_uuid, cu)) { slot = i; found = true; break; }
                }
            } else if (m->gatt_char_count > 0u) {
                slot = 0u; found = true;
            }
            if (!found) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_NOT_FOUND, 0, "characteristic UUID not found");
                return mock_finish(m, req_id, &err, NULL);
            }
            AsterEmbValue rv = aster_emb_val_bytes(m->gatt_chars[slot].val, m->gatt_chars[slot].len);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "subscribe")) {
            const char *cu = NULL;
            bool en = true;
            (void)aster_emb_obj_get_str(args, "charUuid", &cu, NULL);
            (void)aster_emb_obj_get_bool(args, "enable", &en);
            size_t slot = 0u;
            bool found = false;
            if (cu && cu[0]) {
                for (size_t i = 0; i < m->gatt_char_count; ++i) {
                    if (!strcmp(m->gatt_chars[i].chr_uuid, cu)) { slot = i; found = true; break; }
                }
            } else if (m->gatt_char_count > 0u) {
                slot = 0u; found = true;
            }
            if (!found) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_NOT_FOUND, 0, "characteristic UUID not found");
                return mock_finish(m, req_id, &err, NULL);
            }
            m->gatt_chars[slot].notify_sub = en;
            AsterEmbField ef[4] = {
                { "connHandle", aster_emb_val_u64(1u) },
                { "serviceUuid", aster_emb_val_str(m->gatt_chars[slot].svc_uuid) },
                { "charUuid", aster_emb_val_str(m->gatt_chars[slot].chr_uuid) },
                { "notify", aster_emb_val_bool(en) }
            };
            AsterEmbValue ev = aster_emb_val_object(ef, 4u);
            (void)aster_emb_emit(m->owner, m->reg_id, "subscribeChanged", &ev);
            AsterEmbValue rv = aster_emb_val_bool(true);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "notify")) {
            const uint8_t *data = NULL;
            size_t len = 0u;
            const char *cu = NULL;
            (void)aster_emb_obj_get_bytes(args, "data", &data, &len);
            (void)aster_emb_obj_get_str(args, "charUuid", &cu, NULL);
            size_t slot = 0u;
            if (cu && cu[0]) {
                for (size_t i = 0; i < m->gatt_char_count; ++i) {
                    if (!strcmp(m->gatt_chars[i].chr_uuid, cu)) { slot = i; break; }
                }
            }
            const char *su = slot < m->gatt_char_count ? m->gatt_chars[slot].svc_uuid : "FFE0";
            const char *cstr = slot < m->gatt_char_count ? m->gatt_chars[slot].chr_uuid : "FFE1";
            AsterEmbField ef[4] = {
                { "connHandle", aster_emb_val_u64(1u) },
                { "serviceUuid", aster_emb_val_str(su) },
                { "charUuid", aster_emb_val_str(cstr) },
                { "data", aster_emb_val_bytes(data, len) }
            };
            AsterEmbValue ev = aster_emb_val_object(ef, 4u);
            (void)aster_emb_emit(m->owner, m->reg_id, "notify", &ev);
            AsterEmbValue rv = aster_emb_val_u64(len);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "setMtu")) {
            uint64_t mtu = 247u;
            (void)aster_emb_obj_get_u64(args, "mtu", &mtu);
            if (mtu < 23u) mtu = 23u;
            if (mtu > 517u) mtu = 517u;
            m->ble_mtu = (uint16_t)mtu;
            AsterEmbField rf[1] = { { "mtu", aster_emb_val_u64(m->ble_mtu) } };
            AsterEmbValue rv = aster_emb_val_object(rf, 1u);
            (void)aster_emb_emit(m->owner, m->reg_id, "mtuChanged", &rv);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "status")) {
            AsterEmbField rf[5] = {
                { "advertising", aster_emb_val_bool(m->ble_advertising) },
                { "connected", aster_emb_val_bool(m->ble_connected) },
                { "mtu", aster_emb_val_u64(m->ble_mtu ? m->ble_mtu : 23u) },
                { "name", aster_emb_val_str(m->ble_adv_name) },
                { "serviceCount", aster_emb_val_u64(m->gatt_svc_count) }
            };
            AsterEmbValue rv = aster_emb_val_object(rf, 5u);
            return mock_finish(m, req_id, NULL, &rv);
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_WLAN) {
        if (!strcmp(method, "scan")) {
            AsterEmbField ap[3] = {
                { "ssid", aster_emb_val_str(m->wlan_ssid[0] ? m->wlan_ssid : "VaporKit-AP") },
                { "rssi", aster_emb_val_i64(-48) },
                { "channel", aster_emb_val_u64(6u) }
            };
            AsterEmbValue av = aster_emb_val_object(ap, 3u);
            AsterEmbValue arr = aster_emb_val_array(&av, 1u);
            return mock_finish(m, req_id, NULL, &arr);
        }
        if (!strcmp(method, "connect")) {
            const char *ssid = NULL;
            if (!aster_emb_obj_get_str(args, "ssid", &ssid, NULL) || !ssid[0]) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "wlan.connect requires ssid");
                return mock_finish(m, req_id, &err, NULL);
            }
            snprintf(m->wlan_ssid, sizeof(m->wlan_ssid), "%s", ssid);
            m->wlan_connected = true;
            AsterEmbField rf[3] = {
                { "connected", aster_emb_val_bool(true) },
                { "ssid", aster_emb_val_str(m->wlan_ssid) },
                { "ip", aster_emb_val_str("192.168.4.2") }
            };
            AsterEmbValue rv = aster_emb_val_object(rf, 3u);
            (void)aster_emb_publish_state(m->owner, m->reg_id, &rv);
            (void)aster_emb_emit(m->owner, m->reg_id, "gotIp", &rv);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "disconnect")) {
            m->wlan_connected = false;
            AsterEmbField rf[1] = { { "connected", aster_emb_val_bool(false) } };
            AsterEmbValue rv = aster_emb_val_object(rf, 1u);
            (void)aster_emb_emit(m->owner, m->reg_id, "disconnected", &rv);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "startAP")) {
            const char *ssid = "VaporKit-AP";
            (void)aster_emb_obj_get_str(args, "ssid", &ssid, NULL);
            snprintf(m->wlan_ssid, sizeof(m->wlan_ssid), "%s", ssid);
            m->wlan_ap_active = true;
            AsterEmbField rf[2] = {
                { "apActive", aster_emb_val_bool(true) },
                { "ssid", aster_emb_val_str(m->wlan_ssid) }
            };
            AsterEmbValue rv = aster_emb_val_object(rf, 2u);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "stopAP")) {
            m->wlan_ap_active = false;
            AsterEmbValue rv = aster_emb_val_bool(true);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "status")) {
            AsterEmbField rf[3] = {
                { "connected", aster_emb_val_bool(m->wlan_connected) },
                { "apActive", aster_emb_val_bool(m->wlan_ap_active) },
                { "ssid", aster_emb_val_str(m->wlan_ssid) }
            };
            AsterEmbValue rv = aster_emb_val_object(rf, 3u);
            return mock_finish(m, req_id, NULL, &rv);
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_UART) {
        if (!strcmp(m->name, "uart2") && m->sd_mounted) {
            aster_emb_error_set(&err, ASTER_EMB_ERR_PIN_CONFLICT, -1,
                                "uart2 conflicts with mounted SD NAND (GPIO17/18)");
            return mock_finish(m, req_id, &err, NULL);
        }
        if (!strcmp(method, "configure")) {
            uint64_t baud = 115200u;
            (void)aster_emb_obj_get_u64(args, "baud", &baud);
            m->uart_baud = (uint32_t)baud;
            AsterEmbField rf[1] = { { "baud", aster_emb_val_u64(m->uart_baud) } };
            AsterEmbValue rv = aster_emb_val_object(rf, 1u);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "write")) {
            const uint8_t *data = NULL;
            size_t len = 0u;
            if (!aster_emb_obj_get_bytes(args, "data", &data, &len)) {
                const char *s = NULL;
                if (aster_emb_obj_get_str(args, "data", &s, &len)) data = (const uint8_t *)s;
            }
            if (!data) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "uart.write requires data");
                return mock_finish(m, req_id, &err, NULL);
            }
            /* Loopback into active rx ring if open, and emit data event. */
            uint32_t accepted = (uint32_t)len;
            if (m->ring) {
                const AsterRingConfig *rc = aster_ring_config(m->ring);
                if (rc && rc->frame_bytes == 1u) {
                    accepted = aster_ring_write(m->ring, data, (uint32_t)len);
                }
            }
            AsterEmbField ef[1] = { { "data", aster_emb_val_bytes(data, len) } };
            AsterEmbValue ev = aster_emb_val_object(ef, 1u);
            (void)aster_emb_emit(m->owner, m->reg_id, "data", &ev);
            AsterEmbField rf[2] = {
                { "written", aster_emb_val_u64(len) },
                { "ringAccepted", aster_emb_val_u64(accepted) }
            };
            AsterEmbValue rv = aster_emb_val_object(rf, 2u);
            return mock_finish(m, req_id, NULL, &rv);
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_I2C) {
        if (!strcmp(method, "scan")) {
            AsterEmbValue addrs[3] = {
                aster_emb_val_u64(0x18u),
                aster_emb_val_u64(0x20u),
                aster_emb_val_u64(0x63u)
            };
            AsterEmbValue arr = aster_emb_val_array(addrs, 3u);
            return mock_finish(m, req_id, NULL, &arr);
        }
        if (!strcmp(method, "writeReg")) {
            uint64_t reg = 0u;
            const uint8_t *data = NULL;
            size_t len = 0u;
            if (!aster_emb_obj_get_u64(args, "reg", &reg) || reg > 255u ||
                !aster_emb_obj_get_bytes(args, "data", &data, &len)) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "invalid i2c.writeReg args");
                return mock_finish(m, req_id, &err, NULL);
            }
            for (size_t i = 0; i < len && reg + i < 256u; ++i) m->i2c_regs[reg + i] = data[i];
            AsterEmbValue rv = aster_emb_val_u64(len);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "readReg")) {
            uint64_t reg = 0u, len = 1u;
            if (!aster_emb_obj_get_u64(args, "reg", &reg) || reg > 255u) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "invalid i2c.readReg args");
                return mock_finish(m, req_id, &err, NULL);
            }
            (void)aster_emb_obj_get_u64(args, "len", &len);
            if (len > 256u - reg) len = 256u - reg;
            AsterEmbValue rv = aster_emb_val_bytes(m->i2c_regs + reg, (size_t)len);
            return mock_finish(m, req_id, NULL, &rv);
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_SPI && !strcmp(method, "transfer")) {
        const uint8_t *tx = NULL;
        size_t len = 0u;
        if (!aster_emb_obj_get_bytes(args, "tx", &tx, &len)) {
            aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "spi.transfer requires tx bytes");
            return mock_finish(m, req_id, &err, NULL);
        }
        /* Loopback MOSI -> MISO */
        AsterEmbValue rv = aster_emb_val_bytes(tx, len);
        return mock_finish(m, req_id, NULL, &rv);
    }

    if (m->domain == ASTER_EMB_DOMAIN_PWM) {
        uint64_t ch = 0u;
        (void)aster_emb_obj_get_u64(args, "channel", &ch);
        if (ch >= 8u) {
            aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "pwm channel out of range");
            return mock_finish(m, req_id, &err, NULL);
        }
        if (!strcmp(method, "set")) {
            uint64_t freq = 20000u;
            double duty = 0.5;
            (void)aster_emb_obj_get_u64(args, "freqHz", &freq);
            (void)aster_emb_obj_get_f64(args, "duty", &duty);
            m->pwm_freq[ch] = (uint32_t)freq;
            m->pwm_duty[ch] = duty;
            AsterEmbValue rv = aster_emb_val_bool(true);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "stop")) {
            m->pwm_duty[ch] = 0.0;
            AsterEmbValue rv = aster_emb_val_bool(true);
            return mock_finish(m, req_id, NULL, &rv);
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_STORAGE) {
        const char *path = NULL;
        if (!strcmp(method, "write")) {
            const uint8_t *data = NULL;
            size_t len = 0u;
            if (!aster_emb_obj_get_str(args, "path", &path, NULL) || !path[0] ||
                !aster_emb_obj_get_bytes(args, "data", &data, &len)) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "storage.write requires path & bytes");
                return mock_finish(m, req_id, &err, NULL);
            }
            MockFileEntry *f = m->file_head;
            while (f && strcmp(f->path, path) != 0) f = f->next;
            uint8_t *copy = len ? (uint8_t *)aster_allocate(m->owner, len) : NULL;
            if (len && !copy) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_OUT_OF_MEMORY, 0, "oom storage write");
                return mock_finish(m, req_id, &err, NULL);
            }
            if (len) memcpy(copy, data, len);
            if (f) {
                if (f->data) aster_free(m->owner, f->data);
                f->data = copy;
                f->len = len;
            } else {
                f = (MockFileEntry *)aster_allocate(m->owner, sizeof(*f));
                if (!f) {
                    if (copy) aster_free(m->owner, copy);
                    aster_emb_error_set(&err, ASTER_EMB_ERR_OUT_OF_MEMORY, 0, "oom storage entry");
                    return mock_finish(m, req_id, &err, NULL);
                }
                f->path = mock_strdup(m->owner, path);
                f->data = copy;
                f->len = len;
                f->next = m->file_head;
                m->file_head = f;
            }
            AsterEmbField rf[1] = { { "written", aster_emb_val_u64(len) } };
            AsterEmbValue rv = aster_emb_val_object(rf, 1u);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "read")) {
            if (!aster_emb_obj_get_str(args, "path", &path, NULL) || !path[0]) {
                aster_emb_error_set(&err, ASTER_EMB_ERR_INVALID_ARG, 0, "storage.read requires path");
                return mock_finish(m, req_id, &err, NULL);
            }
            for (MockFileEntry *f = m->file_head; f; f = f->next) {
                if (!strcmp(f->path, path)) {
                    AsterEmbValue rv = aster_emb_val_bytes(f->data, f->len);
                    return mock_finish(m, req_id, NULL, &rv);
                }
            }
            aster_emb_error_set(&err, ASTER_EMB_ERR_NOT_FOUND, 0, "file not found");
            return mock_finish(m, req_id, &err, NULL);
        }
        if (!strcmp(method, "remove")) {
            if (!aster_emb_obj_get_str(args, "path", &path, NULL)) return ASTER_INVALID;
            MockFileEntry **pp = &m->file_head;
            while (*pp && strcmp((*pp)->path, path) != 0) pp = &(*pp)->next;
            bool removed = false;
            if (*pp) {
                MockFileEntry *f = *pp;
                *pp = f->next;
                aster_free(m->owner, f->path);
                if (f->data) aster_free(m->owner, f->data);
                aster_free(m->owner, f);
                removed = true;
            }
            AsterEmbValue rv = aster_emb_val_bool(removed);
            return mock_finish(m, req_id, NULL, &rv);
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_DISPLAY) {
        if (!strcmp(method, "setBacklight")) {
            uint64_t pct = 100u;
            (void)aster_emb_obj_get_u64(args, "percent", &pct);
            if (pct > 100u) pct = 100u;
            m->display_bl = (uint32_t)pct;
            AsterEmbValue rv = aster_emb_val_u64(m->display_bl);
            return mock_finish(m, req_id, NULL, &rv);
        }
        if (!strcmp(method, "info")) {
            AsterEmbField rf[3] = {
                { "width", aster_emb_val_u64(240u) },
                { "height", aster_emb_val_u64(280u) },
                { "backlight", aster_emb_val_u64(m->display_bl) }
            };
            AsterEmbValue rv = aster_emb_val_object(rf, 3u);
            return mock_finish(m, req_id, NULL, &rv);
        }
    }

    if (m->domain == ASTER_EMB_DOMAIN_CUSTOM && !strcmp(m->name, "mic_probe") && !strcmp(method, "configure")) {
        uint64_t rate = 16000u, bits = 16u;
        (void)aster_emb_obj_get_u64(args, "sampleRate", &rate);
        (void)aster_emb_obj_get_u64(args, "bits", &bits);
        m->mic_rate = (uint32_t)rate;
        m->mic_bits = (uint32_t)bits;
        AsterEmbField rf[2] = {
            { "sampleRate", aster_emb_val_u64(m->mic_rate) },
            { "bits", aster_emb_val_u64(m->mic_bits) }
        };
        AsterEmbValue rv = aster_emb_val_object(rf, 2u);
        return mock_finish(m, req_id, NULL, &rv);
    }

    if (m->domain == ASTER_EMB_DOMAIN_IMU && !strcmp(method, "configure")) {
        uint64_t rate = 200u;
        (void)aster_emb_obj_get_u64(args, "sampleRateHz", &rate);
        m->imu_rate = (uint32_t)rate;
        AsterEmbField rf[1] = { { "sampleRateHz", aster_emb_val_u64(m->imu_rate) } };
        AsterEmbValue rv = aster_emb_val_object(rf, 1u);
        return mock_finish(m, req_id, NULL, &rv);
    }

    if (m->domain == ASTER_EMB_DOMAIN_POWER && !strcmp(method, "info")) {
        AsterEmbField rf[2] = {
            { "supplyMv", aster_emb_val_u64(5020u) },
            { "board", aster_emb_val_str("mock-host") }
        };
        AsterEmbValue rv = aster_emb_val_object(rf, 2u);
        return mock_finish(m, req_id, NULL, &rv);
    }

    /* Fall back to call_sync for GPIO/KV/ADC/CUSTOM sync methods. */
    (void)out_err;
    return ASTER_UNSUPPORTED;
}

static void mock_destroy(void *ctx, Aster *a)
{
    MockProvider *m = (MockProvider *)ctx;
    if (!m) return;
    if (m->ring_timer_id) (void)aster_timer_cancel(a, m->ring_timer_id);
    while (m->ops_head) {
        MockAsyncOp *op = m->ops_head;
        m->ops_head = op->next;
        (void)aster_timer_cancel(a, op->timer_id);
        if (op->has_result) aster_emb_value_free(a, &op->result);
        aster_free(a, op);
    }
    while (m->kv_head) {
        MockKvEntry *e = m->kv_head;
        m->kv_head = e->next;
        aster_free(a, e->key);
        aster_emb_value_free(a, &e->val);
        aster_free(a, e);
    }
    while (m->file_head) {
        MockFileEntry *f = m->file_head;
        m->file_head = f->next;
        aster_free(a, f->path);
        if (f->data) aster_free(a, f->data);
        aster_free(a, f);
    }
    aster_free(a, m);
}

AsterStatus aster_emb_mock_register(Aster *a, const char *name,
                                    AsterEmbDomain domain, bool is_default,
                                    uint64_t latency_ns)
{
    if (!a || !name || !name[0]) return ASTER_INVALID;
    if (!aster_emb_domain_compiled(domain)) return ASTER_UNSUPPORTED;

    MockProvider *m = (MockProvider *)aster_allocate(a, sizeof(*m));
    if (!m) return ASTER_NOMEM;
    memset(m, 0, sizeof(*m));
    m->owner = a;
    m->domain = domain;
    m->latency_ns = latency_ns;
    snprintf(m->name, sizeof(m->name), "%s", name);
    m->uart_baud = 115200u;
    m->sd_mounted = true;
    m->display_bl = 80u;
    m->ble_mtu = 247u;
    m->gatt_svc_count = 1u;
    m->gatt_char_count = 1u;
    snprintf(m->gatt_chars[0].svc_uuid, sizeof(m->gatt_chars[0].svc_uuid), "FFE0");
    snprintf(m->gatt_chars[0].chr_uuid, sizeof(m->gatt_chars[0].chr_uuid), "FFE1");
    m->mic_rate = 16000u;
    m->mic_bits = 16u;
    m->imu_rate = 200u;
    m->i2c_regs[0xFDu] = 0x83u; /* ES8311 ID1 mock */
    m->i2c_regs[0xFEu] = 0x11u; /* ES8311 ID2 mock */

    AsterEmbProvider desc;
    memset(&desc, 0, sizeof(desc));
    desc.name = name;
    desc.domain = domain;
    desc.custom_namespace = (domain == ASTER_EMB_DOMAIN_CUSTOM) ? name : NULL;
    desc.is_default = is_default;
    desc.ops.call_sync = mock_call_sync;
    desc.ops.call_async = mock_call_async;
    desc.ops.cancel = mock_cancel;
    desc.ops.ring_open = mock_ring_open;
    desc.ops.ring_close = mock_ring_close;
    desc.ops.destroy = mock_destroy;
    desc.context = m;

    AsterStatus st = aster_emb_register(a, &desc, &m->reg_id);
    if (st != ASTER_OK) {
        aster_free(a, m);
        return st;
    }
    return ASTER_OK;
}

AsterStatus aster_emb_mock_install(Aster *a, uint64_t latency_ns)
{
    static const struct { const char *name; AsterEmbDomain domain; bool def; } table[] = {
        { "ble0",     ASTER_EMB_DOMAIN_BLE,     true  },
        { "bt0",      ASTER_EMB_DOMAIN_BT,      true  },
        { "wlan0",    ASTER_EMB_DOMAIN_WLAN,    true  },
        { "uart1",    ASTER_EMB_DOMAIN_UART,    true  },
        { "uart2",    ASTER_EMB_DOMAIN_UART,    false },
        { "i2c0",     ASTER_EMB_DOMAIN_I2C,     true  },
        { "spi0",     ASTER_EMB_DOMAIN_SPI,     true  },
        { "gpio0",    ASTER_EMB_DOMAIN_GPIO,    true  },
        { "pwm0",     ASTER_EMB_DOMAIN_PWM,     true  },
        { "adc0",     ASTER_EMB_DOMAIN_ADC,     true  },
        { "kv0",      ASTER_EMB_DOMAIN_KV,      true  },
        { "storage0", ASTER_EMB_DOMAIN_STORAGE, true  },
        { "display0", ASTER_EMB_DOMAIN_DISPLAY, true  },
        { "input0",   ASTER_EMB_DOMAIN_INPUT,   true  },
        { "power0",   ASTER_EMB_DOMAIN_POWER,   true  },
        { "imu0",     ASTER_EMB_DOMAIN_IMU,     true  },
        { "mic_probe", ASTER_EMB_DOMAIN_CUSTOM, false },
        { "p1s",      ASTER_EMB_DOMAIN_CUSTOM,  false },
        { "diag",     ASTER_EMB_DOMAIN_CUSTOM,  false }
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); ++i) {
        if (!aster_emb_domain_compiled(table[i].domain)) continue;
        AsterStatus st = aster_emb_mock_register(a, table[i].name, table[i].domain,
                                                 table[i].def, latency_ns);
        if (st != ASTER_OK) return st;
    }
    return ASTER_OK;
}
