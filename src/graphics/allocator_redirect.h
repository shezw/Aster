/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_ALLOCATOR_REDIRECT_H
#define ASTER_ALLOCATOR_REDIRECT_H
#include <stdlib.h>
#include <string.h>
#include "vendor_memory.h"
#define malloc aster_vendor_malloc
#define calloc aster_vendor_calloc
#define realloc aster_vendor_realloc
#define free aster_vendor_free
#define strdup aster_vendor_strdup
#define strndup aster_vendor_strndup
#endif
