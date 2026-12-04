/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include <stdlib.h>
#include "vendor_memory.h"

/* Keep upstream's multiplication checks, CPU detection and decoder intact.
 * This translation unit owns the pinned decoder's libc allocation sites. */
#define malloc aster_vendor_malloc
#define calloc aster_vendor_calloc
#define free aster_vendor_free
#include "src/utils/utils.c"
