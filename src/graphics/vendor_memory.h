/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VENDOR_MEMORY_H
#define ASTER_VENDOR_MEMORY_H
#include "aster/aster.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { Aster *owner; void *tag; bool failed; } AsterVendorScope;
/* Only synchronous vendor calls may execute in this owner-thread scope. */
AsterVendorScope *aster_vendor_enter(AsterVendorScope *scope);
void aster_vendor_leave(AsterVendorScope *previous);
void *aster_vendor_malloc(size_t bytes);
void *aster_vendor_calloc(size_t count, size_t bytes);
void *aster_vendor_realloc(void *memory, size_t bytes);
void aster_vendor_free(void *memory);
char *aster_vendor_strdup(const char *text);
char *aster_vendor_strndup(const char *text, size_t length);
void *aster_vendor_lock_acquire(void);
void aster_vendor_lock_release(void *token);
#ifdef __cplusplus
}
#endif
#endif
