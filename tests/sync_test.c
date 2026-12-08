/* Aster | A S T E R | Platform sync contract, fallback & parallel stress tests | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "aster/aster.h"
#include "internal.h"
#include "posix.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: FAIL: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
#define OK(c) CHECK((c) == ASTER_OK)

/* --- Helpers for cross-thread try_lock and shared RW-read concurrency tests --- */

typedef struct {
    Aster *a;
    AsterLock *lock;
    bool try_result;
} TryLockJob;

static void *try_lock_thread(void *arg)
{
    TryLockJob *job = arg;
    job->try_result = aster_lock_try_acquire(job->a, job->lock);
    if (job->try_result) aster_lock_release(job->a, job->lock);
    return NULL;
}

static bool contend_try_lock_from_other_thread(Aster *a, AsterLock *lock)
{
    TryLockJob job = { .a = a, .lock = lock, .try_result = true };
    pthread_t th;
    CHECK(pthread_create(&th, NULL, try_lock_thread, &job) == 0);
    CHECK(pthread_join(th, NULL) == 0);
    return job.try_result;
}

typedef struct {
    Aster *a;
    AsterLock *rw;
    atomic_int readers_inside;
    atomic_bool both_observed;
} RwReaderJob;

static void *rw_reader_thread(void *arg)
{
    RwReaderJob *job = arg;
    aster_lock_read_acquire(job->a, job->rw);
    int inside = atomic_fetch_add(&job->readers_inside, 1) + 1;
    if (inside >= 2) {
        atomic_store(&job->both_observed, true);
    } else {
        while (!atomic_load(&job->both_observed)) {
            /* Spin briefly until the second reader enters concurrently. */
        }
    }
    aster_lock_read_release(job->a, job->rw);
    return NULL;
}

static void test_posix_full_capabilities(void)
{
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    Aster *a = NULL;
    OK(aster_create(&cfg, &a));

    CHECK(aster_sync_available(a));
    CHECK(aster_sync_has_try_lock(a));

    static const AsterLockKind kinds[3] = { ASTER_LOCK_MUTEX, ASTER_LOCK_FAST, ASTER_LOCK_RW };
    for (size_t i = 0; i < 3; ++i) {
        AsterLock lk;
        CHECK(aster_lock_init(a, &lk, kinds[i]));
        CHECK(lk.handle != NULL);
        CHECK(lk.requested == kinds[i]);
        CHECK(lk.effective == kinds[i]);
        CHECK(lk.rw_native == (kinds[i] == ASTER_LOCK_RW));

        CHECK(aster_lock_try_acquire(a, &lk));
        CHECK(!contend_try_lock_from_other_thread(a, &lk));
        aster_lock_release(a, &lk);
        CHECK(contend_try_lock_from_other_thread(a, &lk));

        aster_lock_acquire(a, &lk);
        CHECK(!contend_try_lock_from_other_thread(a, &lk));
        aster_lock_release(a, &lk);

        if (kinds[i] == ASTER_LOCK_RW) {
            RwReaderJob rjob = { .a = a, .rw = &lk, .readers_inside = 0, .both_observed = false };
            pthread_t t1, t2;
            CHECK(pthread_create(&t1, NULL, rw_reader_thread, &rjob) == 0);
            CHECK(pthread_create(&t2, NULL, rw_reader_thread, &rjob) == 0);
            CHECK(pthread_join(t1, NULL) == 0);
            CHECK(pthread_join(t2, NULL) == 0);
            CHECK(atomic_load(&rjob.both_observed));
        }

        aster_lock_destroy(a, &lk);
        CHECK(lk.handle == NULL);
    }

    OK(aster_destroy(a));
}

/* --- Mock RTOS platform supporting only MUTEX (or partial hooks / OOM) --- */

typedef struct {
    bool allow_fast;
    bool allow_rw;
    unsigned fail_create_at;
    unsigned create_calls;
    unsigned destroy_calls;
    unsigned live_locks;
    unsigned lock_calls;
    unsigned unlock_calls;
    unsigned rw_exclusive_locks;
    unsigned mock_pfor_calls;
} MockSyncHost;

static void *mock_alloc(void *ctx, size_t n) { (void)ctx; return malloc(n); }
static void mock_free(void *ctx, void *p) { (void)ctx; free(p); }

static void *mock_sync_create(void *ctx, AsterLockKind kind)
{
    MockSyncHost *h = ctx;
    h->create_calls++;
    if (h->fail_create_at && h->create_calls == h->fail_create_at) return NULL;
    if (kind == ASTER_LOCK_FAST && !h->allow_fast) return NULL;
    if (kind == ASTER_LOCK_RW && !h->allow_rw) return NULL;
    pthread_mutex_t *m = malloc(sizeof(*m));
    CHECK(m != NULL);
    CHECK(pthread_mutex_init(m, NULL) == 0);
    h->live_locks++;
    return m;
}

static void mock_sync_destroy(void *ctx, void *lock, AsterLockKind kind)
{
    MockSyncHost *h = ctx;
    if (kind == ASTER_LOCK_FAST) CHECK(h->allow_fast);
    if (kind == ASTER_LOCK_RW) CHECK(h->allow_rw);
    pthread_mutex_t *m = lock;
    CHECK(pthread_mutex_destroy(m) == 0);
    free(m);
    h->destroy_calls++;
    CHECK(h->live_locks > 0);
    h->live_locks--;
}

static void mock_sync_lock(void *ctx, void *lock, AsterLockKind kind)
{
    MockSyncHost *h = ctx;
    CHECK(pthread_mutex_lock((pthread_mutex_t *)lock) == 0);
    h->lock_calls++;
    if (kind == ASTER_LOCK_RW) h->rw_exclusive_locks++;
}

static void mock_sync_unlock(void *ctx, void *lock, AsterLockKind kind)
{
    MockSyncHost *h = ctx;
    (void)kind;
    h->unlock_calls++;
    CHECK(pthread_mutex_unlock((pthread_mutex_t *)lock) == 0);
}

typedef struct {
    Aster *a;
    AsterLock *lock;
    uint32_t *counter;
    uint32_t iters;
} FallbackRaceJob;

static void *fallback_read_lock_worker(void *arg)
{
    FallbackRaceJob *job = arg;
    for (uint32_t i = 0; i < job->iters; ++i) {
        aster_lock_read_acquire(job->a, job->lock);
        (*job->counter)++;
        aster_lock_read_release(job->a, job->lock);
    }
    return NULL;
}

static void test_degradation_mutex_only(void)
{
    MockSyncHost host = { .allow_fast = false, .allow_rw = false };
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = &host;
    cfg.platform.allocate = mock_alloc;
    cfg.platform.deallocate = mock_free;
    cfg.platform.sync = (AsterSyncOps){
        .create = mock_sync_create,
        .destroy = mock_sync_destroy,
        .lock = mock_sync_lock,
        .unlock = mock_sync_unlock,
        .try_lock = NULL,
        .read_lock = NULL,
        .read_unlock = NULL,
    };

    Aster *a = NULL;
    OK(aster_create(&cfg, &a));
    CHECK(aster_sync_available(a));
    CHECK(!aster_sync_has_try_lock(a));
    /* Single-threaded instance does not eagerly allocate parallel locks. */
    CHECK(host.live_locks == 0);

    AsterLock fast, rw;
    CHECK(aster_lock_init(a, &fast, ASTER_LOCK_FAST));
    CHECK(fast.requested == ASTER_LOCK_FAST);
    CHECK(fast.effective == ASTER_LOCK_MUTEX);
    CHECK(!fast.rw_native);
    CHECK(!aster_lock_try_acquire(a, &fast));

    CHECK(aster_lock_init(a, &rw, ASTER_LOCK_RW));
    CHECK(rw.requested == ASTER_LOCK_RW);
    CHECK(rw.effective == ASTER_LOCK_MUTEX);
    CHECK(!rw.rw_native);

    /* Degraded RW read_acquire must serialize via exclusive MUTEX across 4 threads. */
    uint32_t shared_counter = 0;
    FallbackRaceJob job = { .a = a, .lock = &rw, .counter = &shared_counter, .iters = 5000u };
    pthread_t th[4];
    for (int i = 0; i < 4; ++i) CHECK(pthread_create(&th[i], NULL, fallback_read_lock_worker, &job) == 0);
    for (int i = 0; i < 4; ++i) CHECK(pthread_join(th[i], NULL) == 0);
    CHECK(shared_counter == 20000u);

    aster_lock_destroy(a, &fast);
    aster_lock_destroy(a, &rw);
    CHECK(host.live_locks == 0);
    OK(aster_destroy(a));
    CHECK(host.live_locks == 0);
}

static void test_rw_without_read_hooks(void)
{
    MockSyncHost host = { .allow_fast = false, .allow_rw = true };
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = &host;
    cfg.platform.allocate = mock_alloc;
    cfg.platform.deallocate = mock_free;
    cfg.platform.sync = (AsterSyncOps){
        .create = mock_sync_create,
        .destroy = mock_sync_destroy,
        .lock = mock_sync_lock,
        .unlock = mock_sync_unlock,
        .read_lock = NULL,
        .read_unlock = NULL,
    };

    Aster *a = NULL;
    OK(aster_create(&cfg, &a));

    AsterLock rw;
    CHECK(aster_lock_init(a, &rw, ASTER_LOCK_RW));
    CHECK(rw.effective == ASTER_LOCK_RW);
    CHECK(!rw.rw_native);

    aster_lock_read_acquire(a, &rw);
    aster_lock_read_release(a, &rw);
    CHECK(host.rw_exclusive_locks == 1u);

    aster_lock_destroy(a, &rw);
    CHECK(host.live_locks == 0);
    OK(aster_destroy(a));
}

static void mock_pfor_must_not_run(void *ctx, uint32_t count, uint32_t min_grain,
                                   void (*fn)(void *user, uint32_t begin, uint32_t end, uint32_t worker_id),
                                   void *user)
{
    MockSyncHost *h = ctx;
    (void)min_grain;
    if (h) h->mock_pfor_calls++;
    fn(user, 0u, count, 1u);
}

typedef struct {
    uint32_t sum;
    uint32_t nonzero_workers;
} SerialSliceProbe;

static void serial_slice_fn(void *user, uint32_t begin, uint32_t end, uint32_t worker_id)
{
    SerialSliceProbe *p = user;
    if (worker_id != 0u) p->nonzero_workers++;
    for (uint32_t i = begin; i < end; ++i) p->sum += i;
}

static void test_fail_closed_parallel(void)
{
    /* Case A: parallel_workers=4 + parallel_for, but sync is completely absent. */
    MockSyncHost host = {0};
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = &host;
    cfg.platform.allocate = mock_alloc;
    cfg.platform.deallocate = mock_free;
    cfg.platform.parallel_workers = 4u;
    cfg.platform.parallel_for = mock_pfor_must_not_run;
    cfg.platform.sync = (AsterSyncOps){0};

    Aster *a = NULL;
    OK(aster_create(&cfg, &a));
    CHECK(!aster_sync_available(a));
    CHECK(aster_parallel_workers(a) == 1u);
    SerialSliceProbe probe = {0};
    aster_parallel_for(a, 100u, 1u, serial_slice_fn, &probe);
    CHECK(host.mock_pfor_calls == 0u);
    CHECK(probe.nonzero_workers == 0u);
    CHECK(probe.sum == 4950u);
    OK(aster_destroy(a));

    /* Case B: partial sync (unlock == NULL) also fails closed. */
    cfg.platform.sync = (AsterSyncOps){
        .create = mock_sync_create,
        .destroy = mock_sync_destroy,
        .lock = mock_sync_lock,
        .unlock = NULL,
    };
    OK(aster_create(&cfg, &a));
    CHECK(!aster_sync_available(a));
    CHECK(aster_parallel_workers(a) == 1u);
    probe = (SerialSliceProbe){0};
    aster_parallel_for(a, 50u, 1u, serial_slice_fn, &probe);
    CHECK(host.mock_pfor_calls == 0u);
    CHECK(probe.sum == 1225u);
    OK(aster_destroy(a));

    /* Case C: OOM on 2nd lock creation rolls back 1st lock and clamps to 1 worker. */
    host = (MockSyncHost){ .fail_create_at = 2u };
    cfg.platform.sync = (AsterSyncOps){
        .create = mock_sync_create,
        .destroy = mock_sync_destroy,
        .lock = mock_sync_lock,
        .unlock = mock_sync_unlock,
    };
    OK(aster_create(&cfg, &a));
    CHECK(host.create_calls == 2u);
    CHECK(host.live_locks == 0u);
    CHECK(aster_parallel_workers(a) == 1u);
    probe = (SerialSliceProbe){0};
    aster_parallel_for(a, 20u, 1u, serial_slice_fn, &probe);
    CHECK(host.mock_pfor_calls == 0u);
    CHECK(probe.sum == 190u);
    OK(aster_destroy(a));
    CHECK(host.live_locks == 0u);
}

/* --- 4-thread fork-join parallel_for stress on Aster allocator + vendor_lock --- */

typedef struct {
    void (*fn)(void *user, uint32_t begin, uint32_t end, uint32_t worker_id);
    void *user;
    uint32_t begin;
    uint32_t end;
    uint32_t worker_id;
} ParSliceArg;

static void *par_worker_entry(void *arg)
{
    ParSliceArg *s = arg;
    s->fn(s->user, s->begin, s->end, s->worker_id);
    return NULL;
}

static void posix_4way_parallel_for(void *ctx, uint32_t count, uint32_t min_grain,
                                    void (*fn)(void *user, uint32_t begin, uint32_t end, uint32_t worker_id),
                                    void *user)
{
    (void)ctx;
    if (count <= min_grain || count < 4u) {
        fn(user, 0u, count, 0u);
        return;
    }
    ParSliceArg slices[4];
    pthread_t th[3];
    uint32_t base = count / 4u;
    uint32_t rem = count % 4u;
    uint32_t cur = 0u;
    for (uint32_t w = 0; w < 4u; ++w) {
        uint32_t len = base + (w < rem ? 1u : 0u);
        slices[w] = (ParSliceArg){ .fn = fn, .user = user, .begin = cur, .end = cur + len, .worker_id = w };
        cur += len;
    }
    for (uint32_t w = 1u; w < 4u; ++w) {
        CHECK(pthread_create(&th[w - 1u], NULL, par_worker_entry, &slices[w]) == 0);
    }
    fn(user, slices[0].begin, slices[0].end, 0u);
    for (uint32_t w = 1u; w < 4u; ++w) {
        CHECK(pthread_join(th[w - 1u], NULL) == 0);
    }
}

typedef struct {
    Aster *a;
    uint32_t vendor_counter;
} AllocStressCtx;

static void alloc_stress_worker(void *user, uint32_t begin, uint32_t end, uint32_t worker_id)
{
    AllocStressCtx *st = user;
    void *ptrs[16] = {0};
    for (uint32_t i = begin; i < end; ++i) {
        for (uint32_t k = 0; k < 16u; ++k) {
            size_t sz = (k & 1u) ? (16u + ((i * 17u + k * 23u + worker_id * 7u) % 176u))
                                 : (256u + ((i * 31u + k * 41u) % 1024u));
            ptrs[k] = aster_allocate(st->a, sz);
            CHECK(ptrs[k] != NULL);
            memset(ptrs[k], (int)((i + k + worker_id) & 0xFFu), sz);
            if ((k % 3u) == 0u) {
                size_t grown = sz + 128u;
                void *n = aster_reallocate(st->a, ptrs[k], grown);
                CHECK(n != NULL);
                ptrs[k] = n;
            }
        }
        aster_lock_acquire(st->a, &st->a->vendor_lock);
        st->vendor_counter++;
        aster_lock_release(st->a, &st->a->vendor_lock);

        for (uint32_t k = 0; k < 16u; ++k) {
            aster_free(st->a, ptrs[k]);
            ptrs[k] = NULL;
        }
    }
}

static void test_parallel_allocator_stress(void)
{
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.parallel_workers = 4u;
    cfg.platform.parallel_for = posix_4way_parallel_for;

    Aster *a = NULL;
    OK(aster_create(&cfg, &a));
    CHECK(aster_parallel_workers(a) == 4u);
    CHECK(a->alloc_lock.handle != NULL);
    CHECK(a->vendor_lock.handle != NULL);
    CHECK(a->alloc_lock.effective == ASTER_LOCK_MUTEX);
    CHECK(a->vendor_lock.effective == ASTER_LOCK_MUTEX);

    AsterMemoryStats base = aster_memory_stats(a);
    AllocStressCtx ctx = { .a = a, .vendor_counter = 0u };
    for (int round = 0; round < 10; ++round) {
        aster_parallel_for(a, 64u, 1u, alloc_stress_worker, &ctx);
    }
    CHECK(ctx.vendor_counter == 640u);

    AsterMemoryStats after = aster_memory_stats(a);
    CHECK(after.live_bytes == base.live_bytes);
    CHECK(after.live_blocks == base.live_blocks);
    CHECK(after.allocation_failures == 0u);
    OK(aster_destroy(a));
}

int main(void)
{
    test_posix_full_capabilities();
    test_degradation_mutex_only();
    test_rw_without_read_hooks();
    test_fail_closed_parallel();
    test_parallel_allocator_stress();
    puts("PASS aster_sync (POSIX MUTEX/FAST/RW, RTOS fallback, fail-closed guard, 4-thread parallel stress)");
    return 0;
}
