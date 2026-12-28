/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define ASTER_CANVAS_PATTERN_PROBE
#include "canvas_pattern_test.c"
#undef main
#include <time.h>
static double now_ms(void)
{struct timespec t;CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));return t.tv_sec*1000.+t.tv_nsec/1e6;}
int main(int argc,char **argv)
{
    CHECK(argc==2);AsterBackend backend=!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG;
    TestMemory memory={0};Aster *a=test_instance(&memory);uint32_t pp[256];AsterGraphics *g=page(a,backend,pp);
    AsterBitmap *image=tile_bitmap(a);CanvasPattern *pattern;OK(canvas_pattern_create(a,image,2,2,3,&pattern));aster_bitmap_release(image);
    CanvasPaint *p;OK(canvas_paint_create(a,800,480,&p));
    for(unsigned kind=0;kind<4;++kind){
        OK(canvas_paint_reset(p,800,480));set_pattern(p,pattern);
        OK(canvas_pattern_transform(pattern,kind==2?(CanvasMatrix){1.2,.2,-.3,1.1,8,12}:CANVAS_MATRIX_IDENTITY));
        CanvasPaintState s=canvas_paint_state(p);s.alpha=kind==1?.5:1;OK(canvas_paint_set_state(p,&s));
        AsterPathCommand triangle[]={{ASTER_MOVE,{0,0}},{ASTER_LINE,{800,0}},{ASTER_LINE,{0,480}},{ASTER_CLOSE,{0}}};
        double first=0,start=0;size_t calls=0;
        for(unsigned i=0;i<55;++i){
            if(i==5){start=now_ms();calls=memory.calls;}
            double before=i==0?now_ms():0;
            if(kind==3)OK(canvas_paint_path(p,triangle,4,false,ASTER_FILL_NONZERO));else OK(canvas_paint_rect(p,0,0,800,480,false));
            if(i==0)first=now_ms()-before;
        }
        double elapsed=now_ms()-start;AsterMemoryStats stats=aster_memory_stats(a);
        printf("backend=%s case=%s size=800x480 iterations=50 first_ms=%.6f mean_ms=%.6f allocations_per_draw=%.2f live_bytes=%zu peak_bytes=%zu\n",
            argv[1],(const char*[]){"integer-opaque","integer-alpha","affine-nearest","triangle-mask"}[kind],first,elapsed/50.,(memory.calls-calls)/50.,stats.live_bytes,stats.peak_bytes);
    }
    canvas_pattern_release(pattern);canvas_paint_destroy(p);aster_graphics_destroy(g);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);return 0;
}
