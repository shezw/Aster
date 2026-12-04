/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEST_JSON_RUNTIME_H
#define ASTER_TEST_JSON_RUNTIME_H
#include "quickjs.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
/* JSON transport belongs to the test harness, outside the measured Aster app. */
typedef union { max_align_t align; size_t size; } JsonBlock;
static size_t json_usable(const void *ptr) { return ptr ? ((const JsonBlock *)ptr-1)->size : 0; }
static void *json_allocate(JSMallocState *m,size_t size)
{
    if (size>SIZE_MAX-sizeof(JsonBlock) || size>m->malloc_limit || m->malloc_size>m->malloc_limit-size) return NULL;
    JsonBlock *b=malloc(sizeof(*b)+size); if (!b) return NULL;
    b->size=size; ++m->malloc_count; m->malloc_size+=size; return b+1;
}
static void json_free(JSMallocState *m,void *ptr)
{
    if (!ptr) return;
    m->malloc_size-=json_usable(ptr); --m->malloc_count; free((JsonBlock *)ptr-1);
}
static void *json_resize(JSMallocState *m,void *ptr,size_t size)
{
    if (!size) { json_free(m,ptr); return NULL; }
    void *next=json_allocate(m,size); if (!next) return NULL;
    size_t old=json_usable(ptr); if (old) memcpy(next,ptr,old<size ? old : size);
    json_free(m,ptr); return next;
}
static JSRuntime *json_runtime(void)
{
    const JSMallocFunctions memory={json_allocate,json_free,json_resize,json_usable};
    return JS_NewRuntime2(&memory,NULL);
}
#endif
