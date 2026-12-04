/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "cmemory.h"
#include "vendor_memory.h"
/* The slice replaces ICU's platform allocation module, not its algorithms.
 * Every allocation belongs to the active Aster instance and its budget. */
U_CAPI void *U_EXPORT2 uprv_malloc(size_t n) { return aster_vendor_malloc(n); }
U_CAPI void *U_EXPORT2 uprv_realloc(void *p,size_t n) { return aster_vendor_realloc(p,n); }
U_CAPI void U_EXPORT2 uprv_free(void *p) { aster_vendor_free(p); }
