/*
 * Aster | A S T E R
 * Playground/ThorVG/src/profile.h | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#ifndef ASTER_PROFILE_H
#define ASTER_PROFILE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint64_t live_bytes, peak_bytes, live_blocks, peak_blocks;
    uint64_t allocation_calls, free_calls, realloc_calls, requested_total;
    uint64_t failures, largest_request;
} ApStats;
void ap_scope(int enabled);
int ap_scope_enabled(void);
ApStats ap_stats(void);
void *ap_malloc(size_t size);
void *ap_calloc(size_t count, size_t size);
void *ap_realloc(void *ptr, size_t size);
void ap_free(void *ptr);
#ifdef __cplusplus
}
#endif
#endif
