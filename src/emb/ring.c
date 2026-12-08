/*
 * Aster | A S T E R
 * Parameterized lock-free SPSC AsterRing implementation | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/ring.h"
#include "internal.h"
#include <stdatomic.h>
#include <string.h>

struct AsterRing {
    Aster *owner;
    AsterRingConfig cfg;
    uint32_t mask;
    size_t capacity_bytes;
    uint8_t *buffer;

    /* Strict single-writer 32-bit atomics (100% zero-RMW load/store only, safe
     * even on external non-shareable PSRAM without a hardware exclusive monitor).
     * Producer owns: write_begin, write_end, wm_fire_seq, prod_written,
     *                prod_dropped, prod_overruns, prod_backpressure, high_watermark.
     * Consumer owns: read_pos, wm_arm_seq, wm_ack_seq, cons_read_total,
     *                cons_dropped_total, cons_overrun_total, last_prod_*. */
    _Atomic uint32_t write_begin;
    _Atomic uint32_t write_end;
    _Atomic uint32_t read_pos;

    _Atomic uint32_t wm_arm_seq;
    _Atomic uint32_t wm_fire_seq;
    uint32_t wm_ack_seq;

    _Atomic uint32_t prod_written;
    _Atomic uint32_t prod_dropped;
    _Atomic uint32_t prod_overruns;
    _Atomic uint32_t prod_backpressure;
    _Atomic uint32_t high_watermark;

    uint64_t cons_read_total;
    uint64_t cons_dropped_total;
    uint64_t cons_overrun_total;
    uint32_t last_prod_written;
    uint64_t prod_written_acc;
    uint32_t last_prod_dropped;
    uint64_t prod_dropped_acc;
    uint32_t last_prod_overruns;
    uint64_t prod_overruns_acc;
    uint32_t last_prod_bp;
    uint64_t prod_bp_acc;
};

static uint32_t next_pow2_u32(uint32_t v)
{
    if (v <= 2u) return 2u;
    if (v > (UINT32_MAX >> 1) + 1u) return 0u;
    v--;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    return v + 1u;
}

static bool format_valid(AsterRingSampleFormat fmt, uint32_t frame_bytes)
{
    if (!frame_bytes) return false;
    switch (fmt) {
    case ASTER_RING_FMT_RAW_U8:  return true;
    case ASTER_RING_FMT_I16_LE:  return (frame_bytes % 2u) == 0u;
    case ASTER_RING_FMT_I24_LE:  return (frame_bytes % 3u) == 0u;
    case ASTER_RING_FMT_I32_LE:  return (frame_bytes % 4u) == 0u;
    case ASTER_RING_FMT_F32_LE:  return (frame_bytes % 4u) == 0u;
    default: return false;
    }
}

void aster_ring_config_init(AsterRingConfig *c)
{
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->frame_bytes = 2u;
    c->capacity_frames = 1024u;
    c->watermark_frames = 256u;
    c->max_bytes = 64u * 1024u;
    c->overflow_policy = ASTER_RING_OVERWRITE;
    c->sample_format = ASTER_RING_FMT_I16_LE;
}

AsterStatus aster_ring_create(Aster *a, const AsterRingConfig *cfg, AsterRing **out)
{
    if (!out) return ASTER_INVALID;
    *out = NULL;
    if (!a || !cfg) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    if ((unsigned)cfg->overflow_policy > (unsigned)ASTER_RING_BACKPRESSURE)
        return ASTER_INVALID;
    if (!format_valid(cfg->sample_format, cfg->frame_bytes))
        return ASTER_INVALID;
    uint32_t cap = next_pow2_u32(cfg->capacity_frames ? cfg->capacity_frames : 2u);
    if (!cap) return ASTER_LIMIT;
    if ((size_t)cap > SIZE_MAX / (size_t)cfg->frame_bytes)
        return ASTER_NOMEM;
    size_t payload_bytes = (size_t)cap * (size_t)cfg->frame_bytes;
    if (cfg->max_bytes > 0 && payload_bytes > cfg->max_bytes)
        return ASTER_NOMEM;

    AsterRing *r = (AsterRing *)aster_allocate(a, sizeof(*r));
    if (!r) return ASTER_NOMEM;
    memset(r, 0, sizeof(*r));
    uint8_t *buf = (uint8_t *)aster_allocate(a, payload_bytes);
    if (!buf) {
        aster_free(a, r);
        return ASTER_NOMEM;
    }
    memset(buf, 0, payload_bytes);

    r->owner = a;
    r->cfg = *cfg;
    r->cfg.capacity_frames = cap;
    if (r->cfg.watermark_frames > cap) r->cfg.watermark_frames = cap;
    r->mask = cap - 1u;
    r->capacity_bytes = payload_bytes;
    r->buffer = buf;

    atomic_init(&r->write_begin, 0u);
    atomic_init(&r->write_end, 0u);
    atomic_init(&r->read_pos, 0u);
    atomic_init(&r->wm_arm_seq, r->cfg.watermark_frames ? 1u : 0u);
    atomic_init(&r->wm_fire_seq, 0u);
    r->wm_ack_seq = 0u;
    atomic_init(&r->prod_written, 0u);
    atomic_init(&r->prod_dropped, 0u);
    atomic_init(&r->prod_overruns, 0u);
    atomic_init(&r->prod_backpressure, 0u);
    atomic_init(&r->high_watermark, 0u);

    *out = r;
    return ASTER_OK;
}

void aster_ring_destroy(AsterRing *r)
{
    if (!r) return;
    Aster *a = r->owner;
    if (r->buffer) aster_free(a, r->buffer);
    aster_free(a, r);
}

const AsterRingConfig *aster_ring_config(const AsterRing *r)
{
    return r ? &r->cfg : NULL;
}

static void ring_update_high_watermark(AsterRing *r, uint32_t used)
{
    uint32_t cap = r->cfg.capacity_frames;
    if (used > cap) used = cap;
    uint32_t cur = atomic_load_explicit(&r->high_watermark, memory_order_relaxed);
    if (used > cur) {
        atomic_store_explicit(&r->high_watermark, used, memory_order_relaxed);
    }
}

static void ring_check_watermark(AsterRing *r, uint32_t used)
{
    if (!r->cfg.watermark_frames || used < r->cfg.watermark_frames) return;
    uint32_t armed = atomic_load_explicit(&r->wm_arm_seq, memory_order_acquire);
    uint32_t fired = atomic_load_explicit(&r->wm_fire_seq, memory_order_relaxed);
    if (armed != fired) {
        atomic_store_explicit(&r->wm_fire_seq, armed, memory_order_release);
        if (r->cfg.wake) r->cfg.wake(r->cfg.wake_context);
    }
}

static void copy_into_ring(AsterRing *r, uint32_t start_pos,
                           const uint8_t *src, uint32_t count)
{
    uint32_t cap = r->cfg.capacity_frames;
    uint32_t fb = r->cfg.frame_bytes;
    uint32_t idx = start_pos & r->mask;
    uint32_t first = cap - idx;
    if (first > count) first = count;
    memcpy(r->buffer + (size_t)idx * fb, src, (size_t)first * fb);
    if (count > first) {
        uint32_t second = count - first;
        memcpy(r->buffer, src + (size_t)first * fb, (size_t)second * fb);
    }
}

uint32_t aster_ring_write(AsterRing *r, const void *frames, uint32_t frame_count)
{
    if (!r || !frames || !frame_count) return 0u;
    const uint8_t *src = (const uint8_t *)frames;
    uint32_t cap = r->cfg.capacity_frames;
    uint32_t w = atomic_load_explicit(&r->write_end, memory_order_relaxed);
    uint32_t rd = atomic_load_explicit(&r->read_pos, memory_order_acquire);
    uint32_t used = (uint32_t)(w - rd);

    if (r->cfg.overflow_policy == ASTER_RING_OVERWRITE) {
        uint32_t to_write = frame_count;
        if (to_write > cap) {
            uint32_t skip = to_write - cap;
            src += (size_t)skip * r->cfg.frame_bytes;
            to_write = cap;
            atomic_store_explicit(&r->prod_dropped,
                atomic_load_explicit(&r->prod_dropped, memory_order_relaxed) + skip,
                memory_order_relaxed);
            atomic_store_explicit(&r->prod_overruns,
                atomic_load_explicit(&r->prod_overruns, memory_order_relaxed) + 1u,
                memory_order_relaxed);
        }
        uint32_t next_w = w + to_write;
        /* Publish write_begin strictly before mutating payload slots so consumer
         * detects any wrap-around overlap without locks or RMW instructions. */
        atomic_store_explicit(&r->write_begin, next_w, memory_order_release);
        atomic_thread_fence(memory_order_seq_cst);
        copy_into_ring(r, w, src, to_write);
        atomic_store_explicit(&r->write_end, next_w, memory_order_release);
        atomic_store_explicit(&r->prod_written,
            atomic_load_explicit(&r->prod_written, memory_order_relaxed) + to_write,
            memory_order_relaxed);
        uint32_t new_used = (uint32_t)(next_w - rd);
        ring_update_high_watermark(r, new_used);
        ring_check_watermark(r, new_used > cap ? cap : new_used);
        return to_write;
    }

    /* DROP_NEW and BACKPRESSURE: never overwrite unread slots. */
    uint32_t free_slots = (used >= cap) ? 0u : (cap - used);
    uint32_t fit = frame_count <= free_slots ? frame_count : free_slots;
    if (fit > 0u) {
        uint32_t next_w = w + fit;
        copy_into_ring(r, w, src, fit);
        atomic_store_explicit(&r->write_begin, next_w, memory_order_relaxed);
        atomic_store_explicit(&r->write_end, next_w, memory_order_release);
        atomic_store_explicit(&r->prod_written,
            atomic_load_explicit(&r->prod_written, memory_order_relaxed) + fit,
            memory_order_relaxed);
        uint32_t new_used = used + fit;
        ring_update_high_watermark(r, new_used);
        ring_check_watermark(r, new_used);
    }
    if (fit < frame_count) {
        if (r->cfg.overflow_policy == ASTER_RING_DROP_NEW) {
            uint32_t dropped = frame_count - fit;
            atomic_store_explicit(&r->prod_dropped,
                atomic_load_explicit(&r->prod_dropped, memory_order_relaxed) + dropped,
                memory_order_relaxed);
            atomic_store_explicit(&r->prod_overruns,
                atomic_load_explicit(&r->prod_overruns, memory_order_relaxed) + 1u,
                memory_order_relaxed);
        } else {
            atomic_store_explicit(&r->prod_backpressure,
                atomic_load_explicit(&r->prod_backpressure, memory_order_relaxed) + 1u,
                memory_order_relaxed);
        }
    }
    return fit;
}

static void sync_prod_counters(AsterRing *r)
{
    uint32_t pw = atomic_load_explicit(&r->prod_written, memory_order_relaxed);
    r->prod_written_acc += (uint32_t)(pw - r->last_prod_written);
    r->last_prod_written = pw;

    uint32_t pd = atomic_load_explicit(&r->prod_dropped, memory_order_relaxed);
    r->prod_dropped_acc += (uint32_t)(pd - r->last_prod_dropped);
    r->last_prod_dropped = pd;

    uint32_t po = atomic_load_explicit(&r->prod_overruns, memory_order_relaxed);
    r->prod_overruns_acc += (uint32_t)(po - r->last_prod_overruns);
    r->last_prod_overruns = po;

    uint32_t pb = atomic_load_explicit(&r->prod_backpressure, memory_order_relaxed);
    r->prod_bp_acc += (uint32_t)(pb - r->last_prod_bp);
    r->last_prod_bp = pb;
}

typedef void (*RingCopyFn)(const uint8_t *src_bytes, uint32_t frame_count,
                           uint32_t frame_bytes, void *dst, uint32_t frame_offset);

static void copy_raw_fn(const uint8_t *src, uint32_t count, uint32_t fb,
                        void *dst, uint32_t frame_off)
{
    memcpy((uint8_t *)dst + (size_t)frame_off * fb, src, (size_t)count * fb);
}

static void copy_i24_to_i32_fn(const uint8_t *src, uint32_t count, uint32_t fb,
                               void *dst, uint32_t frame_off)
{
    uint32_t samples_per_frame = fb / 3u;
    uint32_t total_samples = count * samples_per_frame;
    int32_t *out = (int32_t *)dst + (size_t)frame_off * samples_per_frame;
    for (uint32_t i = 0; i < total_samples; ++i) {
        const uint8_t *p = src + (size_t)i * 3u;
        uint32_t u = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
        if (u & 0x00800000u) u |= 0xFF000000u;
        int32_t v;
        memcpy(&v, &u, sizeof(v));
        out[i] = v;
    }
}

static uint32_t ring_drain_common(AsterRing *r, void *dst, uint32_t max_frames,
                                  RingCopyFn copy_fn, AsterRingDrainResult *out_res)
{
    if (out_res) memset(out_res, 0, sizeof(*out_res));
    if (!r || !dst || !max_frames) return 0u;

    uint32_t cap = r->cfg.capacity_frames;
    uint32_t fb = r->cfg.frame_bytes;
    uint64_t prev_dropped = r->cons_dropped_total + r->prod_dropped_acc;
    uint64_t prev_overruns = r->cons_overrun_total + r->prod_overruns_acc;

    if (r->cfg.overflow_policy != ASTER_RING_OVERWRITE) {
        uint32_t rd = atomic_load_explicit(&r->read_pos, memory_order_relaxed);
        uint32_t w = atomic_load_explicit(&r->write_end, memory_order_acquire);
        uint32_t avail = (uint32_t)(w - rd);
        uint32_t n = avail < max_frames ? avail : max_frames;
        if (n > 0u) {
            uint32_t idx = rd & r->mask;
            uint32_t first = cap - idx;
            if (first > n) first = n;
            copy_fn(r->buffer + (size_t)idx * fb, first, fb, dst, 0u);
            if (n > first) {
                copy_fn(r->buffer, n - first, fb, dst, first);
            }
            atomic_store_explicit(&r->read_pos, rd + n, memory_order_release);
            r->cons_read_total += n;
        }
        sync_prod_counters(r);
        uint32_t rem = avail - n;
        if (r->cfg.watermark_frames && rem < r->cfg.watermark_frames) {
            aster_ring_rearm_watermark(r);
        }
        if (out_res) {
            uint64_t tot_drop = r->cons_dropped_total + r->prod_dropped_acc;
            uint64_t tot_ov = r->cons_overrun_total + r->prod_overruns_acc;
            out_res->frames_read = n;
            out_res->dropped_delta = tot_drop - prev_dropped;
            out_res->overrun_delta = tot_ov - prev_overruns;
            out_res->total_dropped = tot_drop;
            out_res->total_overruns = tot_ov;
            out_res->total_backpressure = r->prod_bp_acc;
        }
        return n;
    }

    /* Tear-free OVERWRITE read with bounded retry. */
    uint32_t frames_read = 0u;
    for (unsigned attempt = 0; attempt < 8u; ++attempt) {
        uint32_t rd = atomic_load_explicit(&r->read_pos, memory_order_relaxed);
        uint32_t w_end = atomic_load_explicit(&r->write_end, memory_order_acquire);
        uint32_t avail = (uint32_t)(w_end - rd);
        if (avail == 0u) break;

        uint32_t lap_drop = 0u;
        uint32_t start = rd;
        if (avail > cap) {
            lap_drop = avail - cap;
            start = w_end - cap;
            avail = cap;
        }
        uint32_t n = avail < max_frames ? avail : max_frames;
        uint32_t idx = start & r->mask;
        uint32_t first = cap - idx;
        if (first > n) first = n;
        copy_fn(r->buffer + (size_t)idx * fb, first, fb, dst, 0u);
        if (n > first) {
            copy_fn(r->buffer, n - first, fb, dst, first);
        }
        atomic_thread_fence(memory_order_acquire);
        uint32_t w_beg = atomic_load_explicit(&r->write_begin, memory_order_acquire);
        if ((uint32_t)(w_beg - start) <= cap) {
            /* Zero overlap during the entire copy window! */
            atomic_store_explicit(&r->read_pos, start + n, memory_order_release);
            r->cons_read_total += n;
            if (lap_drop > 0u) {
                r->cons_dropped_total += lap_drop;
                r->cons_overrun_total += 1u;
            }
            frames_read = n;
            break;
        }
        if (attempt == 7u) {
            /* Extreme producer saturation: snap read_pos forward to avoid livelock. */
            uint32_t latest = atomic_load_explicit(&r->write_end, memory_order_acquire);
            uint32_t lost = (uint32_t)(latest - rd);
            atomic_store_explicit(&r->read_pos, latest, memory_order_release);
            r->cons_dropped_total += lost;
            r->cons_overrun_total += 1u;
        }
    }

    sync_prod_counters(r);
    uint32_t rem = aster_ring_available(r);
    if (r->cfg.watermark_frames && rem < r->cfg.watermark_frames) {
        aster_ring_rearm_watermark(r);
    }
    if (out_res) {
        uint64_t tot_drop = r->cons_dropped_total + r->prod_dropped_acc;
        uint64_t tot_ov = r->cons_overrun_total + r->prod_overruns_acc;
        out_res->frames_read = frames_read;
        out_res->dropped_delta = tot_drop - prev_dropped;
        out_res->overrun_delta = tot_ov - prev_overruns;
        out_res->total_dropped = tot_drop;
        out_res->total_overruns = tot_ov;
        out_res->total_backpressure = r->prod_bp_acc;
    }
    return frames_read;
}

uint32_t aster_ring_read(AsterRing *r, void *out_frames, uint32_t max_frames,
                         AsterRingDrainResult *out_res)
{
    return ring_drain_common(r, out_frames, max_frames, copy_raw_fn, out_res);
}

uint32_t aster_ring_drain_i16(AsterRing *r, int16_t *out_samples,
                              uint32_t max_samples, AsterRingDrainResult *out_res)
{
    if (!r || r->cfg.sample_format != ASTER_RING_FMT_I16_LE) {
        if (out_res) memset(out_res, 0, sizeof(*out_res));
        return 0u;
    }
    uint32_t spf = r->cfg.frame_bytes / 2u;
    uint32_t max_frames = max_samples / spf;
    return ring_drain_common(r, out_samples, max_frames, copy_raw_fn, out_res);
}

uint32_t aster_ring_drain_i32(AsterRing *r, int32_t *out_samples,
                              uint32_t max_samples, AsterRingDrainResult *out_res)
{
    if (!r) {
        if (out_res) memset(out_res, 0, sizeof(*out_res));
        return 0u;
    }
    if (r->cfg.sample_format == ASTER_RING_FMT_I24_LE) {
        uint32_t spf = r->cfg.frame_bytes / 3u;
        uint32_t max_frames = max_samples / spf;
        return ring_drain_common(r, out_samples, max_frames, copy_i24_to_i32_fn, out_res);
    }
    if (r->cfg.sample_format == ASTER_RING_FMT_I32_LE) {
        uint32_t spf = r->cfg.frame_bytes / 4u;
        uint32_t max_frames = max_samples / spf;
        return ring_drain_common(r, out_samples, max_frames, copy_raw_fn, out_res);
    }
    if (out_res) memset(out_res, 0, sizeof(*out_res));
    return 0u;
}

uint32_t aster_ring_drain_f32(AsterRing *r, float *out_samples,
                              uint32_t max_samples, AsterRingDrainResult *out_res)
{
    if (!r || r->cfg.sample_format != ASTER_RING_FMT_F32_LE) {
        if (out_res) memset(out_res, 0, sizeof(*out_res));
        return 0u;
    }
    uint32_t spf = r->cfg.frame_bytes / 4u;
    uint32_t max_frames = max_samples / spf;
    return ring_drain_common(r, out_samples, max_frames, copy_raw_fn, out_res);
}

uint32_t aster_ring_available(const AsterRing *r)
{
    if (!r) return 0u;
    uint32_t w = atomic_load_explicit(&r->write_end, memory_order_acquire);
    uint32_t rd = atomic_load_explicit(&r->read_pos, memory_order_acquire);
    uint32_t avail = (uint32_t)(w - rd);
    return avail > r->cfg.capacity_frames ? r->cfg.capacity_frames : avail;
}

void aster_ring_stats(const AsterRing *r, AsterRingStats *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!r) return;
    AsterRing *mr = (AsterRing *)r;
    sync_prod_counters(mr);
    out->written_frames = r->prod_written_acc;
    out->read_frames = r->cons_read_total;
    out->dropped_frames = r->cons_dropped_total + r->prod_dropped_acc;
    out->overrun_count = r->cons_overrun_total + r->prod_overruns_acc;
    out->backpressure_count = r->prod_bp_acc;
    out->high_watermark_frames = atomic_load_explicit(&r->high_watermark, memory_order_relaxed);
    out->buffered_frames = aster_ring_available(r);
    out->capacity_frames = r->cfg.capacity_frames;
    out->frame_bytes = r->cfg.frame_bytes;
    out->capacity_bytes = r->capacity_bytes;
}

void aster_ring_reset(AsterRing *r)
{
    if (!r) return;
    uint32_t w = atomic_load_explicit(&r->write_end, memory_order_acquire);
    atomic_store_explicit(&r->read_pos, w, memory_order_release);
    uint32_t fired = atomic_load_explicit(&r->wm_fire_seq, memory_order_acquire);
    r->wm_ack_seq = fired;
    if (r->cfg.watermark_frames) {
        uint32_t armed = atomic_load_explicit(&r->wm_arm_seq, memory_order_relaxed);
        if (armed == fired) {
            atomic_store_explicit(&r->wm_arm_seq, fired + 1u, memory_order_release);
        }
    }
}

bool aster_ring_take_watermark(AsterRing *r)
{
    if (!r) return false;
    uint32_t fired = atomic_load_explicit(&r->wm_fire_seq, memory_order_acquire);
    if (fired == r->wm_ack_seq) return false;
    r->wm_ack_seq = fired;
    return true;
}

void aster_ring_rearm_watermark(AsterRing *r)
{
    if (!r || !r->cfg.watermark_frames) return;
    uint32_t armed = atomic_load_explicit(&r->wm_arm_seq, memory_order_relaxed);
    uint32_t fired = atomic_load_explicit(&r->wm_fire_seq, memory_order_acquire);
    if (armed == fired) {
        atomic_store_explicit(&r->wm_arm_seq, armed + 1u, memory_order_release);
    }
}

const char *aster_ring_overflow_name(AsterRingOverflow policy)
{
    switch (policy) {
    case ASTER_RING_OVERWRITE:    return "overwrite";
    case ASTER_RING_DROP_NEW:     return "drop_new";
    case ASTER_RING_BACKPRESSURE: return "backpressure";
    default: return "unknown";
    }
}

bool aster_ring_overflow_from_name(const char *name, AsterRingOverflow *out)
{
    if (!name || !out) return false;
    if (!strcmp(name, "overwrite"))    { *out = ASTER_RING_OVERWRITE; return true; }
    if (!strcmp(name, "drop_new"))     { *out = ASTER_RING_DROP_NEW; return true; }
    if (!strcmp(name, "backpressure")) { *out = ASTER_RING_BACKPRESSURE; return true; }
    return false;
}

const char *aster_ring_format_name(AsterRingSampleFormat fmt)
{
    switch (fmt) {
    case ASTER_RING_FMT_RAW_U8: return "raw_u8";
    case ASTER_RING_FMT_I16_LE: return "i16_le";
    case ASTER_RING_FMT_I24_LE: return "i24_le";
    case ASTER_RING_FMT_I32_LE: return "i32_le";
    case ASTER_RING_FMT_F32_LE: return "f32_le";
    default: return "unknown";
    }
}

bool aster_ring_format_from_name(const char *name, AsterRingSampleFormat *out)
{
    if (!name || !out) return false;
    if (!strcmp(name, "raw_u8") || !strcmp(name, "u8")) { *out = ASTER_RING_FMT_RAW_U8; return true; }
    if (!strcmp(name, "i16_le") || !strcmp(name, "i16")) { *out = ASTER_RING_FMT_I16_LE; return true; }
    if (!strcmp(name, "i24_le") || !strcmp(name, "i24")) { *out = ASTER_RING_FMT_I24_LE; return true; }
    if (!strcmp(name, "i32_le") || !strcmp(name, "i32")) { *out = ASTER_RING_FMT_I32_LE; return true; }
    if (!strcmp(name, "f32_le") || !strcmp(name, "f32")) { *out = ASTER_RING_FMT_F32_LE; return true; }
    return false;
}
