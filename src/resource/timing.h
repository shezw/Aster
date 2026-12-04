/* Aster | HTTP resource timing | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_RESOURCE_TIMING_H
#define ASTER_RESOURCE_TIMING_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Monotonic nanoseconds; a zero network milestone means unavailable. */
typedef struct {
    uint64_t connect_start,connect_end,tls_start,request_start,interim,headers,end;
    size_t encoded;
    bool http11,cached,validated;
} ResourceWireTiming;
typedef struct {
    uint64_t start,redirect_end,fetch_start;
    ResourceWireTiming wire;
    const char *server_timing; /* Borrowed final response field, after timing access checks. */
    size_t decoded;
    unsigned status;
    bool timing_hidden,body_hidden;
} ResourceTiming;
typedef void (*ResourceTimingReport)(void *,const char *,const char *,const ResourceTiming *);
#endif
