/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_RESOURCE_H
#define ASTER_RESOURCE_H
#include "aster.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct AsterResourceLoad AsterResourceLoad;
typedef enum {
    ASTER_REFERRER_DEFAULT, ASTER_REFERRER_NONE, ASTER_REFERRER_DOWNGRADE,
    ASTER_REFERRER_ORIGIN, ASTER_REFERRER_ORIGIN_WHEN_CROSS, ASTER_REFERRER_SAME_ORIGIN,
    ASTER_REFERRER_STRICT_ORIGIN, ASTER_REFERRER_STRICT_ORIGIN_WHEN_CROSS, ASTER_REFERRER_UNSAFE_URL
} AsterReferrerPolicy;
typedef struct {
    const char *url, *base; /* NULL base selects the mounted application's root. */
    bool remote_initiator; /* Trusted document provenance, independent of target. */
    size_t max_bytes; /* Zero uses the instance's resource_limit_bytes. */
    uint64_t timeout_ns; /* Zero selects 15 seconds for the whole load. */
    const char *referrer; /* Optional source URL for navigation, distinct from the resolution base. */
    AsterReferrerPolicy referrer_policy; /* DEFAULT uses strict-origin-when-cross-origin. */
} AsterResourceLoadOptions;
typedef struct {
    AsterStatus status;
    const char *url, *content_type; /* Final URL; local content_type is empty. */
    const unsigned char *data;
    size_t length;
    unsigned http_status; /* Zero for local resources or no HTTP response. */
    bool remote;
} AsterResourceLoadResult;
typedef void (*AsterResourceLoaded)(Aster *,const AsterResourceLoadResult *,void *);
/* Resolve HTTP(S) and application-rooted file URLs; result is aster_free-owned.
 * ASCII hosts, UTF-8 paths, query, dot segments; no IDNA or user credentials.
 * URL fragments are omitted. File URLs never name the host filesystem root. */
AsterStatus aster_resource_resolve(Aster *,const char *base,const char *reference,char **url,bool *remote);
/* Owner thread. Successful start owns copied inputs and promises one later
 * callback unless released or the instance closes. At most 16 live handles.
 * All result pointers are borrowed for the callback, including after release
 * from within that callback. Caller must release the handle when finished. */
AsterStatus aster_resource_load(Aster *,const AsterResourceLoadOptions *,AsterResourceLoaded,void *,AsterResourceLoad **);
bool aster_resource_load_cancel(AsterResourceLoad *);
/* Stop underlying I/O and suppress callbacks. Safe from within the callback. */
void aster_resource_load_release(AsterResourceLoad *);
typedef struct {
    uint32_t active;
    uint32_t started;
    uint32_t completed;
} AsterResourceLoadStats;
AsterResourceLoadStats aster_resource_load_stats(const Aster *instance);
#ifdef __cplusplus
}
#endif
#endif
