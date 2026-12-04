/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paint.h"
#include "surface.h"
#include "test_memory.h"
int main(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);CanvasPaint *p=(void *)1;
    size_t bytes=aster_memory_stats(a).live_bytes,calls=memory.calls;
    CHECK(canvas_paint_create(a,300,150,&p)==ASTER_UNSUPPORTED && !p);
    CHECK(memory.calls==calls && aster_memory_stats(a).live_bytes==bytes);
    CHECK(canvas_paint_create(a,UINT32_MAX,1,&p)==ASTER_LIMIT && !p);
    CanvasSurface surface;OK(canvas_surface_init(&surface,a,2,2));
    const uint8_t red[]={255,0,0,255};OK(canvas_surface_put_rgba(&surface,0,0,1,1,red,4,4));
    canvas_surface_dispose(&surface);aster_close(a);
    CHECK(canvas_paint_create(a,2,2,&p)==ASTER_CLOSED && !p);
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS Canvas native library links/runs without a graphics backend");return 0;
}
