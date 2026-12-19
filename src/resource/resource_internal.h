/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_RESOURCE_INTERNAL_H
#define ASTER_RESOURCE_INTERNAL_H
#include "aster/resource.h"
#include "timing.h"
#include "internal.h"
#include "../core/pbt_format.h"
enum { RESOURCE_URL_LIMIT=16384 };
/* Shared demand-paged app.pbt bundle (1 open + 1 mmap per Aster instance). */
const PbtMappedFile *aster_pbt_bundle(Aster *a);
bool aster_pbt_map_local(Aster *a, const char *rel_path, PbtMappedFile *out);
void aster_pbt_unmap(Aster *a, PbtMappedFile *f);
/* Match a serialized, lowercase host (no port), including a final DNS root dot. */
bool resource_loopback_host(const char *host,size_t length);
bool resource_mounted_archive(const Aster *);
bool resource_overlay_lookup(const Aster *a, const char *rel_path,
                             bool *out_deleted, uint64_t *out_size);
#if ASTER_INSPECTOR_ENABLE
typedef void (*AsterArchiveEntryVisitor)(void *ctx, const char *rel_path, uint64_t size, bool is_dir);
AsterStatus resource_list_archive(const Aster *, AsterArchiveEntryVisitor visitor, void *ctx);
#endif
AsterStatus resource_local_path(Aster *,const char *url,char **path);
/* Remote document dependencies wait for transport capacity under the instance
 * budget. Local loading and the public native handle limit keep their bounds. */
AsterStatus resource_document_load(Aster *,const AsterResourceLoadOptions *,const char *initiator,bool navigation,
                                  AsterResourceLoaded,void *,AsterResourceLoad **);
/* Document navigation inherits its fragment across HTTP redirects unless a
 * Location header supplies a new one. The transport URL stays fragment-free. */
AsterStatus resource_track_navigation_fragment(AsterResourceLoad *,const char *url);
AsterReferrerPolicy resource_referrer_policy(const char *,size_t);
AsterStatus resource_prepare_referrer(Aster *,const char *,char **out);
#if NET_ENABLE && HTTP_ENABLE
void resource_filter_referrer(Aster *,char **source,AsterReferrerPolicy,const char *destination);
#endif
char *resource_take_referrer(AsterResourceLoad *);
AsterReferrerPolicy resource_request_policy(const AsterResourceLoad *);
AsterReferrerPolicy resource_response_policy(const AsterResourceLoad *);
const char *resource_navigation_fragment(const AsterResourceLoad *);
ResourceTiming resource_navigation_timing(const AsterResourceLoad *,unsigned *redirects);
void resource_observe_timing(AsterResourceLoad *,const char *kind,ResourceTimingReport,void *context);
bool resource_origin_clean(const AsterResourceLoad *);
void resource_set_cors(AsterResourceLoad *,bool credentials);
void resource_retain_navigation_body(AsterResourceLoad *);
unsigned char *resource_take_navigation_body(AsterResourceLoad *);
#if ENABLE_IFRAME && NET_ENABLE && HTTP_ENABLE
#include "aster/net.h"
typedef bool (*ResourceFrameCheck)(void *ctx,const char *final_url,const AsterHttpHeader *headers,size_t header_count);
void resource_set_frame_check(AsterResourceLoad *,ResourceFrameCheck,void *ctx);
#endif
#endif
