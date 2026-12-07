/*
 * Aster | A S T E R
 * Tier 0 unit & concurrency tests for parameterized AsterRing | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/ring.h"
#include "posix.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

static Aster *make_aster(size_t mem_limit)
{
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = mem_limit;
    Aster *a = NULL;
    CHECK(aster_create(&cfg, &a) == ASTER_OK && a != NULL);
    return a;
}

static void test_validation_and_budget(void)
{
    Aster *a = make_aster(128u * 1024u);
    AsterRingConfig cfg;
    aster_ring_config_init(&cfg);
    AsterRing *r = NULL;

    /* Invalid frame_bytes for format */
    cfg.sample_format = ASTER_RING_FMT_I24_LE;
    cfg.frame_bytes = 2u;
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_INVALID);

    cfg.sample_format = ASTER_RING_FMT_I16_LE;
    cfg.frame_bytes = 3u;
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_INVALID);

    /* max_bytes ceiling */
    cfg.sample_format = ASTER_RING_FMT_I16_LE;
    cfg.frame_bytes = 2u;
    cfg.capacity_frames = 500u; /* rounds up to 512 => 1024 B */
    cfg.max_bytes = 1000u;
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_NOMEM);

    cfg.max_bytes = 1024u;
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_OK && r != NULL);
    CHECK(aster_ring_config(r)->capacity_frames == 512u);
    aster_ring_destroy(r);

    /* Instance memory budget OOM */
    cfg.capacity_frames = 65536u;
    cfg.max_bytes = 0u; /* 131072 B > 128 KiB total budget */
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_NOMEM);

    CHECK(aster_destroy(a) == ASTER_OK);
}

static void test_i24_compact_sign_extend_and_wrap(void)
{
    Aster *a = make_aster(256u * 1024u);
    AsterRingConfig cfg;
    aster_ring_config_init(&cfg);
    cfg.sample_format = ASTER_RING_FMT_I24_LE;
    cfg.frame_bytes = 3u;
    cfg.capacity_frames = 8u;
    cfg.overflow_policy = ASTER_RING_BACKPRESSURE;
    cfg.max_bytes = 24u; /* exactly 8 * 3B = 24B (25% smaller than 32B i32) */

    AsterRing *r = NULL;
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_OK);

    /* Advance cursor by 5 to force wrap-around across index 7->0 */
    uint8_t dummy[15] = {0};
    int32_t scratch[8];
    CHECK(aster_ring_write(r, dummy, 5u) == 5u);
    CHECK(aster_ring_drain_i32(r, scratch, 5u, NULL) == 5u);

    const int32_t expected[6] = { 0, 1, -1, 8388607, -8388608, -512 };
    uint8_t packed[18];
    for (int i = 0; i < 6; ++i) {
        uint32_t u = (uint32_t)expected[i];
        packed[i * 3 + 0] = (uint8_t)(u & 0xFFu);
        packed[i * 3 + 1] = (uint8_t)((u >> 8) & 0xFFu);
        packed[i * 3 + 2] = (uint8_t)((u >> 16) & 0xFFu);
    }
    CHECK(aster_ring_write(r, packed, 6u) == 6u);

    int32_t out[6] = {0};
    AsterRingDrainResult dr;
    CHECK(aster_ring_drain_i32(r, out, 6u, &dr) == 6u);
    CHECK(dr.frames_read == 6u);
    for (int i = 0; i < 6; ++i) {
        CHECK(out[i] == expected[i]);
    }

    aster_ring_destroy(r);
    CHECK(aster_destroy(a) == ASTER_OK);
}

static void test_overflow_policies_and_watermark(void)
{
    Aster *a = make_aster(256u * 1024u);
    int wake_count = 0;

    /* 1. OVERWRITE */
    AsterRingConfig cfg;
    aster_ring_config_init(&cfg);
    cfg.frame_bytes = 4u;
    cfg.sample_format = ASTER_RING_FMT_I32_LE;
    cfg.capacity_frames = 4u;
    cfg.watermark_frames = 2u;
    cfg.overflow_policy = ASTER_RING_OVERWRITE;
    AsterRing *r = NULL;
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_OK);

    int32_t in[10];
    for (int i = 0; i < 10; ++i) in[i] = 100 + i;
    CHECK(aster_ring_write(r, in, 6u) == 4u); /* > cap clamps to last 4: 102..105 */
    CHECK(aster_ring_take_watermark(r) == true);
    CHECK(aster_ring_take_watermark(r) == false); /* one-shot */
    CHECK(aster_ring_write(r, in + 6, 2u) == 2u); /* now 104,105,106,107 */

    int32_t out[4] = {0};
    AsterRingDrainResult dr;
    CHECK(aster_ring_drain_i32(r, out, 4u, &dr) == 4u);
    CHECK(out[0] == 104 && out[1] == 105 && out[2] == 106 && out[3] == 107);
    CHECK(dr.total_dropped == 4u);
    CHECK(dr.total_overruns >= 2u);
    aster_ring_destroy(r);

    /* 2. DROP_NEW */
    cfg.overflow_policy = ASTER_RING_DROP_NEW;
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_OK);
    CHECK(aster_ring_write(r, in, 3u) == 3u);
    CHECK(aster_ring_write(r, in + 3, 3u) == 1u); /* only 1 slot free, 2 dropped */
    CHECK(aster_ring_drain_i32(r, out, 4u, &dr) == 4u);
    CHECK(out[0] == 100 && out[1] == 101 && out[2] == 102 && out[3] == 103);
    CHECK(dr.total_dropped == 2u && dr.total_overruns == 1u);
    aster_ring_destroy(r);

    /* 3. BACKPRESSURE */
    cfg.overflow_policy = ASTER_RING_BACKPRESSURE;
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_OK);
    CHECK(aster_ring_write(r, in, 4u) == 4u);
    CHECK(aster_ring_write(r, in + 4, 2u) == 0u); /* full -> backpressure */
    AsterRingStats st;
    aster_ring_stats(r, &st);
    CHECK(st.backpressure_count == 1u && st.dropped_frames == 0u);
    CHECK(aster_ring_drain_i32(r, out, 2u, &dr) == 2u);
    CHECK(out[0] == 100 && out[1] == 101);
    CHECK(aster_ring_write(r, in + 4, 2u) == 2u); /* now succeeds */
    CHECK(aster_ring_drain_i32(r, out, 4u, &dr) == 4u);
    CHECK(out[0] == 102 && out[1] == 103 && out[2] == 104 && out[3] == 105);
    aster_ring_destroy(r);

    (void)wake_count;
    CHECK(aster_destroy(a) == ASTER_OK);
}

/* Multi-threaded SPSC tear-free verification for OVERWRITE mode */
typedef struct {
    uint32_t seq;
    uint32_t inv_seq;
    uint32_t magic;
} ImuCheckFrame;

typedef struct {
    AsterRing *ring;
    _Atomic bool done;
    uint32_t total_frames;
} StressCtx;

static void *producer_thread(void *arg)
{
    StressCtx *ctx = (StressCtx *)arg;
    ImuCheckFrame batch[4];
    for (uint32_t s = 1u; s <= ctx->total_frames; ) {
        uint32_t n = (ctx->total_frames - s + 1u) < 4u ? (ctx->total_frames - s + 1u) : 4u;
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t seq = s + i;
            batch[i].seq = seq;
            batch[i].inv_seq = ~seq;
            batch[i].magic = seq ^ 0xA55A1234u;
        }
        (void)aster_ring_write(ctx->ring, batch, n);
        s += n;
    }
    atomic_store_explicit(&ctx->done, true, memory_order_release);
    return NULL;
}

static void test_spsc_overwrite_tear_free(void)
{
    Aster *a = make_aster(256u * 1024u);
    AsterRingConfig cfg;
    aster_ring_config_init(&cfg);
    cfg.frame_bytes = sizeof(ImuCheckFrame);
    cfg.sample_format = ASTER_RING_FMT_RAW_U8;
    cfg.capacity_frames = 32u; /* intentionally tiny to force heavy wrap-around! */
    cfg.overflow_policy = ASTER_RING_OVERWRITE;
    cfg.watermark_frames = 8u;

    AsterRing *r = NULL;
    CHECK(aster_ring_create(a, &cfg, &r) == ASTER_OK);

    StressCtx ctx = { .ring = r, .total_frames = 200000u };
    atomic_init(&ctx.done, false);
    pthread_t th;
    CHECK(pthread_create(&th, NULL, producer_thread, &ctx) == 0);

    ImuCheckFrame out[16];
    uint32_t last_seq = 0u;
    uint64_t checked = 0u;
    for (;;) {
        uint32_t n = aster_ring_read(r, out, 16u, NULL);
        for (uint32_t i = 0; i < n; ++i) {
            /* Any torn read would fail inv_seq/magic or go backwards! */
            CHECK(out[i].inv_seq == ~out[i].seq);
            CHECK(out[i].magic == (out[i].seq ^ 0xA55A1234u));
            CHECK(out[i].seq > last_seq);
            last_seq = out[i].seq;
            checked++;
        }
        if (n == 0u && atomic_load_explicit(&ctx.done, memory_order_acquire)) {
            if (aster_ring_available(r) == 0u) break;
        }
    }
    CHECK(pthread_join(th, NULL) == 0);
    AsterRingStats st;
    aster_ring_stats(r, &st);
    CHECK(st.written_frames == 200000u);
    CHECK(checked > 0u);
    printf("PASS emb_ring_test (spsc checked=%llu dropped=%llu overruns=%llu)\n",
           (unsigned long long)checked,
           (unsigned long long)st.dropped_frames,
           (unsigned long long)st.overrun_count);

    aster_ring_destroy(r);
    CHECK(aster_destroy(a) == ASTER_OK);
}

int main(void)
{
    test_validation_and_budget();
    test_i24_compact_sign_extend_and_wrap();
    test_overflow_policies_and_watermark();
    test_spsc_overwrite_tear_free();
    return 0;
}
