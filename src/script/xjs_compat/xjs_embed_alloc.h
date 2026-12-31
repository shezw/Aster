/*
 * XJS Engine — Embedded Host Allocator Redirection (`xjs_embed_alloc.h`)
 * projects/xjs/bridge/qjs_compat/xjs_embed_alloc.h
 *
 * Redirects internal compiler/bytecode/shim allocations through the active
 * host JSRuntime allocator when XJS_ASTER_EMBED is enabled on target builds,
 * ensuring zero direct libc heap symbols in libaster_quickjs.a.
 */
#ifndef XJS_EMBED_ALLOC_H
#define XJS_EMBED_ALLOC_H

#if defined(XJS_ASTER_EMBED) && !defined(ASTER_QJS_HOST_COMPILER)
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "xjs.h"
#include "xjs_stdlib.h"

void *xjs_embed_malloc(size_t size);
void *xjs_embed_calloc(size_t count, size_t size);
void *xjs_embed_realloc(void *ptr, size_t size);
void  xjs_embed_free(void *ptr);
char *xjs_embed_strdup(const char *s);

#undef malloc
#undef calloc
#undef realloc
#undef free
#undef strdup

#define malloc(sz)        xjs_embed_malloc(sz)
#define calloc(cnt, sz)   xjs_embed_calloc((cnt), (sz))
#define realloc(p, sz)    xjs_embed_realloc((p), (sz))
#define free(p)           xjs_embed_free(p)
#define strdup(s)         xjs_embed_strdup(s)
#endif

#endif /* XJS_EMBED_ALLOC_H */
