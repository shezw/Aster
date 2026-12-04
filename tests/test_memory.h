/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEST_MEMORY_H
#define ASTER_TEST_MEMORY_H
#include "aster/aster.h"
#include "posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); } } while (0)
#define OK(x) do { AsterStatus test_s=(x); if (test_s!=ASTER_OK) { fprintf(stderr,"%s:%d: %s: %s\n",__FILE__,__LINE__,#x,aster_status_string(test_s)); exit(1); } } while (0)
typedef union { max_align_t alignment; size_t bytes; } TestBlock;
typedef struct { size_t calls, fail_at, bytes, blocks; } TestMemory;
static void *test_allocate(void *context, size_t bytes)
{
    TestMemory *m=context;
    if (++m->calls==m->fail_at) return NULL;
    TestBlock *b=malloc(sizeof(*b)+bytes); CHECK(b); b->bytes=bytes;
    m->bytes+=bytes; ++m->blocks; return b+1;
}
static void test_free(void *context, void *pointer)
{
    if (!pointer) return;
    TestMemory *m=context; TestBlock *b=(TestBlock *)pointer-1;
    CHECK(m->blocks && m->bytes>=b->bytes); m->bytes-=b->bytes; --m->blocks; free(b);
}
static Aster *test_instance(TestMemory *memory)
{
    AsterConfig config; aster_config_init(&config); config.platform=aster_posix_platform();
    config.platform.context=memory; config.platform.allocate=test_allocate; config.platform.deallocate=test_free;
    Aster *a=NULL; OK(aster_create(&config,&a)); return a;
}
#endif
