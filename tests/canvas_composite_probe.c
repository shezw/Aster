/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paint.h"
#include "test_memory.h"
#include <time.h>
static double now_ms(void)
{struct timespec t;CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));return t.tv_sec*1000.+t.tv_nsec/1e6;}
static void run(AsterBackend backend,const char *name,unsigned kind)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t base=aster_memory_stats(a).live_bytes;
    AsterGraphics *graphics;OK(aster_graphics_create(a,backend,&graphics));CanvasPaint *p;OK(canvas_paint_create(a,800,480,&p));
    CanvasPaintState state=canvas_paint_state(p);state.fill=(CanvasColor){180,100,40,255};OK(canvas_paint_set_state(p,&state));
    OK(canvas_paint_rect(p,0,0,800,480,false));OK(canvas_paint_flush(p));
    if(kind==3){double v[6]={0,0};OK(canvas_paint_build(p,CANVAS_PATH_MOVE,v));v[0]=800;OK(canvas_paint_build(p,CANVAS_PATH_LINE,v));v[0]=0;v[1]=480;OK(canvas_paint_build(p,CANVAS_PATH_LINE,v));OK(canvas_paint_build(p,CANVAS_PATH_CLOSE,v));OK(canvas_paint_clip(p,ASTER_FILL_NONZERO));}
    state=canvas_paint_state(p);state.fill=(CanvasColor){80,120,200,128};
    state.composite=kind==0?CANVAS_SOURCE_OVER:kind==1?CANVAS_MULTIPLY:CANVAS_COPY;OK(canvas_paint_set_state(p,&state));
    double first=0,start=0;size_t calls=0,stable=0;
    for(unsigned i=0;i<105;++i){
        if(i==5){start=now_ms();calls=memory.calls;stable=aster_memory_stats(a).live_bytes;}
        double before=i==0?now_ms():0;
        OK(canvas_paint_rect(p,kind==1?300:0,kind==1?200:0,kind==1?32:800,kind==1?32:480,false));OK(canvas_paint_flush(p));
        if(!i)first=now_ms()-before;
        if(i>=5)CHECK(aster_memory_stats(a).live_bytes==stable);
    }
    double elapsed=now_ms()-start;AsterMemoryStats stats=aster_memory_stats(a);
    printf("backend=%s case=%s canvas=800x480 iterations=100 first_ms=%.6f mean_ms=%.6f allocations_per_draw=%.2f live_bytes=%zu peak_bytes=%zu transient_above_live=%zu\n",name,
        (const char*[]){"source-over-full","multiply-32x32","copy-full","copy-triangle-clip"}[kind],first,elapsed/100.,(memory.calls-calls)/100.,stats.live_bytes,stats.peak_bytes,stats.peak_bytes-stats.live_bytes);
    canvas_paint_destroy(p);aster_graphics_destroy(graphics);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
}
int main(int argc,char **argv)
{CHECK(argc==2);AsterBackend b=!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG;for(unsigned k=0;k<4;++k)run(b,argv[1],k);return 0;}
