/*
 * Aster | A S T E R
 * Playground/Cairo/src/allocator_redirect.h | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#ifndef ASTER_CAIRO_ALLOCATOR_REDIRECT_H
#define ASTER_CAIRO_ALLOCATOR_REDIRECT_H
/* Forced into only the instrumented Cairo/Pixman translation units.
 * Include libc declarations first; never interpose the process allocator. */
#include <stdlib.h>
#include <string.h>
#include "profile.h"
char *ac_strdup(const char *s);
char *ac_strndup(const char *s, size_t n);
void *ac_malloc(size_t n);
void *ac_calloc(size_t n, size_t size);
void *ac_realloc(void *p, size_t n);
#define malloc ac_malloc
#define calloc ac_calloc
#define realloc ac_realloc
#define free ap_free
#define strdup ac_strdup
#define strndup ac_strndup
#endif
