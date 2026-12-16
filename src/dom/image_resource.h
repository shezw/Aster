/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_IMAGE_RESOURCE_H
#define ASTER_DOM_IMAGE_RESOURCE_H
#include "dom_internal.h"
#include "aster/image.h"
typedef struct DomImageAsset DomImageAsset;
typedef struct DomImageLoad DomImageLoad;
typedef void (*DomImageLoaded)(DomImageLoad *,AsterStatus,void *);
typedef struct {
    const char *base; /* Consuming stylesheet or document, not variable definition. */
    AsterStringView url;
    AsterReferrerPolicy referrer_policy;
    bool block_document_load,css,anonymous,cors_credentials;
} DomImageOptions;
/* No callback is synchronous. Policy is checked before joining either a
 * decoded cache entry or an in-flight request. Local resources use the file
 * decoder; HTTP(S) uses the optional bounded resource loader. */
AsterStatus dom_image_load_create(AsterDocument *,const DomImageOptions *,DomImageLoaded,void *,DomImageLoad **);
/* Cancels only this consumer, suppressing an undelivered callback. The last
 * asset reference cancels its transfer. Load handles are invalidated when the
 * document is destroyed; ordinary owners release them before that point. */
void dom_image_load_release(DomImageLoad *);
AsterStringView dom_image_load_url(const DomImageLoad *);
/* Borrowed; non-NULL only for successfully decoded content, including an
 * immediate cache hit before its deferred callback. */
DomImageAsset *dom_image_load_asset(const DomImageLoad *);
/* An explicitly retained decoded asset may outlive its document. Release it
 * before destroying the owning Aster instance; the document cache is weak. */
AsterStatus dom_image_asset_retain(DomImageAsset *);
void dom_image_asset_release(DomImageAsset *);
AsterBitmap *dom_image_asset_bitmap(const DomImageAsset *);
AsterBitmap *dom_image_asset_ensure_resolution(DomImageAsset *,uint32_t need_w,uint32_t need_h);
#if SVG_ENABLE && XML_ENABLE
AsterDocument *dom_image_asset_vector(const DomImageAsset *);
#endif
void dom_image_cache_trim(AsterDocument *,size_t remaining);
void dom_image_loads_destroy(AsterDocument *);
#endif
