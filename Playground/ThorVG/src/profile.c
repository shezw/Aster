/*
 * Aster | A S T E R
 * Playground/ThorVG/src/profile.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#include "profile.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdalign.h>

/* The single-threaded renderer is intentional: no atomic instrumentation cost.
 * Headers preserve max_align_t and remember ownership across scope changes.
 * Measured bytes exclude these headers and libc's allocation metadata.
 */
typedef union {
    max_align_t alignment;
    struct { size_t size; uint64_t magic; int tracked; } h;
} Header;
#define AP_MAGIC UINT64_C(0xa57e12c0ffee0112)
static ApStats stats;
/* SDL/AppKit can allocate from background threads while the caller renders. */
static _Thread_local int active;

void ap_scope(int enabled) { active = enabled; }
int ap_scope_enabled(void) { return active; }
ApStats ap_stats(void) { return stats; }

static void account(size_t size)
{
    stats.live_bytes += size;
    stats.live_blocks++;
    stats.allocation_calls++;
    stats.requested_total += size;
    if (size > stats.largest_request) stats.largest_request = size;
    if (stats.live_bytes > stats.peak_bytes) stats.peak_bytes = stats.live_bytes;
    if (stats.live_blocks > stats.peak_blocks) stats.peak_blocks = stats.live_blocks;
}

void *ap_malloc(size_t size)
{
    if (size > SIZE_MAX - sizeof(Header)) {
        if (active) stats.failures++;
        return NULL;
    }
    Header *h = malloc(sizeof(*h) + size);
    if (!h) { if (active) stats.failures++; return NULL; }
    h->h.size = size;
    h->h.magic = AP_MAGIC;
    h->h.tracked = active;
    if (active) account(size);
    return h + 1;
}

void *ap_calloc(size_t count, size_t size)
{
    if (size && count > SIZE_MAX / size) {
        if (active) stats.failures++;
        return NULL;
    }
    size_t bytes = count * size;
    void *p = ap_malloc(bytes);
    if (p) memset(p, 0, bytes);
    return p;
}

void ap_free(void *ptr)
{
    if (!ptr) return;
    Header *h = (Header *)ptr - 1;
    assert(h->h.magic == AP_MAGIC);
    if (h->h.tracked) {
        stats.live_bytes -= h->h.size;
        stats.live_blocks--;
        stats.free_calls++;
    }
    h->h.magic = 0;
    free(h);
}

void *ap_realloc(void *ptr, size_t size)
{
    if (!ptr) return ap_malloc(size);
    if (!size) { ap_free(ptr); return NULL; }
    Header *h = (Header *)ptr - 1;
    assert(h->h.magic == AP_MAGIC);
    const size_t previous = h->h.size;
    const int tracked = h->h.tracked;
    if (tracked) stats.realloc_calls++;
    if (size > SIZE_MAX - sizeof(Header)) {
        if (tracked) stats.failures++;
        return NULL;
    }
    Header *next = realloc(h, sizeof(*h) + size);
    if (!next) { if (tracked) stats.failures++; return NULL; }
    next->h.size = size;
    if (tracked) {
        stats.live_bytes -= previous;
        stats.live_blocks--;
        account(size);
    }
    return next + 1;
}
