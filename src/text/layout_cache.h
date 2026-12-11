/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_LAYOUT_CACHE_H
#define ASTER_TEXT_LAYOUT_CACHE_H
#include "visibility.h"
/* Optional, bounded cache of immutable layouts. Keys copy all input values;
 * caller strings/font arrays/objects never escape a shaping call. */
void text_layout_cache_limit(AsterText *,size_t);
void text_layout_cache_trim(AsterText *);
void text_layout_cache_clear(AsterText *);
typedef struct {size_t bytes,limit;uint64_t hits,misses;} TextLayoutCacheStats;
TextLayoutCacheStats text_layout_cache_stats(const AsterText *);
AsterTextLayout *text_layout_cache_get(AsterText *,const char *,size_t,
    const AsterTextStyle *,const AsterTextSpan *,size_t,const TextHiddenRange *,size_t);
void text_layout_cache_put(AsterText *,const char *,size_t,
    const AsterTextStyle *,const AsterTextSpan *,size_t,const TextHiddenRange *,size_t,AsterTextLayout *);
#endif
