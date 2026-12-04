/* Aster | A S T E R | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 * Portable precompiled CSS stylesheet bundle (.astc) with transparent fallback. */
#ifndef ASTER_CSS_SHEET_CACHE_H
#define ASTER_CSS_SHEET_CACHE_H
#include "sheet.h"
typedef struct CssSheetCache CssSheetCache;
uint32_t css_astc_schema_hash(void);
uint64_t css_pbt_schema_hash(void);
void css_astc_content_hash(const char *data,size_t length,uint64_t out[2]);
/* Serialize a list of already-parsed sheets (and their exact source bytes) into one .astc bundle. */
AsterStatus css_astc_bundle_serialize(Aster *owner,const char *const *sources,const size_t *lengths,
                                      CssSheet *const *sheets,size_t count,
                                      unsigned char **out_bytes,size_t *out_size);
/* Serialize one parsed stylesheet (pre-expanding & classifying static declarations) into a 1-to-1 CSSB image. */
AsterStatus css_pbt_serialize_cssb(Aster *owner,const char *source,size_t length,CssSheet *sheet,
                                   unsigned char **out_bytes,size_t *out_size,
                                   uint32_t *out_static_count,uint32_t *out_dynamic_count);
/* Load a PBTB (app.pbt), CSSB (styles.cssb), or legacy ASTC (styles.astc) image (owned by the cache until destroyed). */
AsterStatus css_sheet_cache_create(Aster *owner,unsigned char *bytes,size_t size,CssSheetCache **out);
/* Create a non-owning zero-copy cache view over an externally mapped buffer (e.g. mmap'd app.pbt). */
AsterStatus css_sheet_cache_create_borrowed(Aster *owner,const unsigned char *bytes,size_t size,CssSheetCache **out);
void css_sheet_cache_destroy(CssSheetCache *cache);
/* Lookup by exact CSS source bytes; returns ASTER_OK + sheet on hit, ASTER_NOT_FOUND on miss. */
AsterStatus css_sheet_cache_lookup(const CssSheetCache *cache,Aster *owner,const char *text,size_t length,CssSheet **out);
#endif
