/*
 * Aster | A S T E R
 * Playground/ThorVG/src/profile_test.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#include "profile.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static void *host_worker(void *unused)
{
    (void)unused;
    void *p = ap_malloc(4096);
    ap_free(p);
    return NULL;
}
int main(void)
{
    /* SDL/host allocations and out-of-scope C++ allocations must stay excluded. */
    void *host = ap_malloc(4096);
    ap_scope(1);
    unsigned char *p = ap_malloc(100);
    CHECK(p && (uintptr_t)p % _Alignof(max_align_t) == 0);
    memset(p, 0x42, 100);
    CHECK(ap_stats().live_bytes == 100);
    pthread_t worker;
    CHECK(pthread_create(&worker, NULL, host_worker, NULL) == 0);
    CHECK(pthread_join(worker, NULL) == 0);
    CHECK(ap_stats().live_bytes == 100 && ap_stats().peak_bytes == 100);
    p = ap_realloc(p, 300);
    CHECK(p && p[99] == 0x42 && ap_stats().live_bytes == 300);
    void *failed = ap_realloc(p, SIZE_MAX);
    CHECK(!failed && p[99] == 0x42 && ap_stats().live_bytes == 300);
    CHECK(!ap_calloc(SIZE_MAX, 2));
    p = ap_realloc(p, 40);
    unsigned char *q = ap_calloc(4, 20);
    CHECK(q && q[79] == 0 && ap_stats().live_bytes == 120);
    ap_scope(0);
    ap_free(p);
    ap_free(q);
    ap_free(host);
    CHECK(ap_stats().live_bytes == 0 && ap_stats().live_blocks == 0);
    CHECK(ap_stats().peak_bytes == 300 && ap_stats().failures == 2);
    puts("allocator accounting passed");
    return 0;
}
