/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paint.h"
#include "test_memory.h"
#include <math.h>

static void color(CanvasPaint *p,AsterColor fill,float alpha)
{CanvasPaintState state=canvas_paint_state(p);state.fill=(CanvasColor){fill.r,fill.g,fill.b,fill.a};state.alpha=alpha;OK(canvas_paint_set_state(p,&state));}
static void translate(CanvasPaint *p,float x,float y)
{CanvasPaintState state=canvas_paint_state(p);state.transform=(CanvasMatrix){1,0,0,1,x,y};OK(canvas_paint_set_state(p,&state));}
static AsterBitmap *snapshot(CanvasPaint *p)
{AsterBitmap *b=NULL;OK(canvas_paint_snapshot(p,&b));return b;}
static void near_pixel(uint32_t actual,uint32_t expected,unsigned tolerance)
{
    for(unsigned channel=0;channel<32;channel+=8){
        int delta=(int)((actual>>channel)&255)-(int)((expected>>channel)&255);
        if(abs(delta)>(int)tolerance)fprintf(stderr,"actual=%08x expected=%08x tolerance=%u\n",actual,expected,tolerance);
        CHECK(abs(delta)<=(int)tolerance);
    }
}
static AsterGraphics *page(Aster *a,AsterBackend backend,uint32_t *pixels)
{
    AsterGraphics *g=NULL;OK(aster_graphics_create(a,backend,&g));
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,16,16,16}));
    AsterPath *path;OK(aster_path_create(g,&path));OK(aster_path_round_rect(path,2,2,12,12,0));
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color={0,255,0,255}}};AsterDrawNode *node;
    OK(aster_draw_path(g,path,&style,&node));OK(aster_draw_append(aster_graphics_root(g),node));
    OK(aster_graphics_render(g,(AsterColor){0,0,0,255}));return g;
}
static void page_ok(AsterGraphics *g,uint32_t *pixels)
{
    OK(aster_graphics_render(g,(AsterColor){0,0,0,255}));
    for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x)
        CHECK(pixels[y*16+x]==(x>=2 && x<14 && y>=2 && y<14?0xff00ff00:0xff000000));
}
static void basic(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
    uint32_t pixels[256];AsterGraphics *g=page(a,backend,pixels);size_t before=aster_memory_stats(a).live_bytes;
    CanvasPaint *p;OK(canvas_paint_create(a,32,24,&p));
    printf("backend=%d empty_canvas_bytes=%zu\n",backend,aster_memory_stats(a).live_bytes-before);
    size_t calls=m.calls;CHECK(!snapshot(p) && m.calls==calls);
    color(p,(AsterColor){255,0,0,255},1);OK(canvas_paint_rect(p,2,2,12,12,false));
    OK(canvas_paint_save(p));color(p,(AsterColor){0,0,255,255},.5f);translate(p,8,4);
    OK(canvas_paint_rect(p,0,0,12,12,false));OK(canvas_paint_restore(p));
    CanvasPaintState state=canvas_paint_state(p);CHECK(state.fill.r==255 && state.alpha==1 && state.transform.e==0);
    CHECK(canvas_paint_info(p).pending_operations==2);AsterBitmap *b=snapshot(p);CHECK(b);
    const uint32_t *q=aster_bitmap_pixels(b);
    /* Interior/outer pixels have an independent source-over oracle. Rectangles
     * align to pixel edges; only alpha quantization has a one-unit tolerance. */
    for(unsigned y=0;y<24;++y)for(unsigned x=0;x<32;++x){
        bool red=x>=2 && x<14 && y>=2 && y<14,blue=x>=8 && x<20 && y>=4 && y<16;
        uint32_t expected=blue?(red?0xff7f0080:0x80000080):(red?0xffff0000:0);
        near_pixel(q[y*32+x],expected,1);
    }
    uint32_t original[32*24];memcpy(original,q,sizeof(original));
    uint64_t revision=canvas_paint_info(p).revision;calls=m.calls;
    for(unsigned i=0;i<100;++i)OK(canvas_paint_flush(p));
    CHECK(canvas_paint_info(p).revision==revision && m.calls==calls);
    OK(canvas_paint_rect(p,30,22,-4,-4,false));AsterBitmap *newer=snapshot(p);
    CHECK(newer!=b && !memcmp(original,aster_bitmap_pixels(b),sizeof(original)));
    CHECK(aster_bitmap_pixels(newer)[20*32+28]==0xffff0000);
    aster_bitmap_release(newer);
    /* Unchanged-size reset clears state and pixels without allocating, while
     * an externally held snapshot survives both reset and context destruction. */
    OK(canvas_paint_save(p));calls=m.calls;OK(canvas_paint_reset(p,32,24));
    CHECK(m.calls==calls && !snapshot(p));state=canvas_paint_state(p);
    CHECK(state.fill.r==0 && state.fill.a==255 && state.line_width==1 && !canvas_paint_info(p).saved_states);
    CHECK(canvas_paint_reset(p,UINT32_MAX,1)==ASTER_LIMIT && canvas_paint_info(p).width==32);
    state.alpha=NAN;CHECK(canvas_paint_set_state(p,&state)==ASTER_INVALID);
    CHECK(canvas_paint_rect(p,0,0,INFINITY,1,false)==ASTER_INVALID && !canvas_paint_info(p).lost);
    OK(canvas_paint_reset(p,0,24));calls=m.calls;OK(canvas_paint_rect(p,0,0,3,3,false));
    CHECK(m.calls==calls && !snapshot(p));
    canvas_paint_destroy(p);aster_graphics_destroy(g);
    CHECK(!memcmp(original,aster_bitmap_pixels(b),sizeof(original)));aster_bitmap_release(b);
    CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS paint-state capture, save/restore, independent alpha oracle, single execution, COW, reset");
}
static void batches(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);uint32_t pixels[256];AsterGraphics *g=page(a,backend,pixels);
    CanvasPaint *p;OK(canvas_paint_create(a,64,32,&p));
    for(unsigned i=0;i<1000;++i){
        color(p,(AsterColor){(uint8_t)i,(uint8_t)(i>>2),71,255},1);
        OK(canvas_paint_rect(p,(float)(i%64),(float)(i/64),1,1,false));
        CanvasPaintInfo info=canvas_paint_info(p);
        CHECK(info.pending_operations<CANVAS_PAINT_BATCH_OPERATIONS && info.pending_payload<CANVAS_PAINT_BATCH_BYTES);
    }
    AsterBitmap *b=snapshot(p);const uint32_t *q=aster_bitmap_pixels(b);
    for(unsigned i=0;i<2048;++i)CHECK(q[i]==(i<1000?0xff000047u|((i&255)<<16)|(((i>>2)&255)<<8):0));
    aster_bitmap_release(b);
    /* One path larger than the batch target must execute immediately rather
     * than permanently retaining an unbounded command list. */
    AsterPathCommand *path=calloc(2000,sizeof(*path));CHECK(path);
    path[0]=(AsterPathCommand){ASTER_MOVE,{1,1}};
    for(unsigned i=1;i<2000;++i)path[i]=(AsterPathCommand){ASTER_LINE,{(float)(1+i%10),2}};
    OK(canvas_paint_path(p,path,2000,false,ASTER_FILL_EVENODD));free(path);
    CHECK(!canvas_paint_info(p).pending_operations);
    CHECK(canvas_paint_path(p,NULL,CANVAS_PAINT_PATH_COMMANDS+1,false,ASTER_FILL_NONZERO)==ASTER_LIMIT);
    CHECK(!canvas_paint_info(p).lost);
    OK(canvas_paint_reset(p,16,16));
    for(unsigned i=0;i<CANVAS_PAINT_SAVED_STATES;++i)OK(canvas_paint_save(p));
    CHECK(canvas_paint_save(p)==ASTER_LIMIT);
    for(unsigned i=0;i<CANVAS_PAINT_SAVED_STATES+1;++i)OK(canvas_paint_restore(p));
    CHECK(!canvas_paint_info(p).saved_states);canvas_paint_destroy(p);aster_graphics_destroy(g);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS 1000 ordered operations, bounded automatic batches, oversized path flush and saved-state limit");
}
static void alias_and_pixels(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);uint32_t pixels[256];AsterGraphics *g=page(a,backend,pixels);
    CanvasPaint *p;OK(canvas_paint_create(a,16,16,&p));
    color(p,(AsterColor){255,0,0,128},1);OK(canvas_paint_rect(p,0,0,8,16,false));
    AsterBitmap *first=snapshot(p);translate(p,4,0);OK(canvas_paint_image(p,first));
    AsterBitmap *second=snapshot(p);CHECK(first!=second);
    for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){
        CHECK(aster_bitmap_pixels(first)[y*16+x]==(x<8?0x80800000:0));
        near_pixel(aster_bitmap_pixels(second)[y*16+x],x<4?0x80800000:x<8?0xc0c00000:x<12?0x80800000:0,1);
    }
    aster_bitmap_release(first);aster_bitmap_release(second);
    /* Pixel replacement ignores current alpha/transform and flushes older
     * operations first. Readback exposes straight RGBA, not premultiplied. */
    color(p,(AsterColor){0,0,255,255},.5f);OK(canvas_paint_rect(p,0,0,2,2,false));
    const uint8_t green[]={0,255,0,128};OK(canvas_paint_put_rgba(p,0,0,1,1,green,4,4));
    uint8_t out[4];OK(canvas_paint_read_rgba(p,0,0,1,1,out,4,4));CHECK(!memcmp(out,green,4));
    /* A snapshot retained solely by the queued image must still force COW. */
    first=snapshot(p);translate(p,1,0);OK(canvas_paint_image(p,first));aster_bitmap_release(first);
    OK(canvas_paint_flush(p));OK(canvas_paint_read_rgba(p,1,0,1,1,out,4,4));CHECK(out[1]>0 && out[3]>=128);
    /* The primary can be replaced/destroyed while this context owns a sibling. */
    aster_graphics_destroy(g);OK(canvas_paint_rect(p,0,0,1,1,false));OK(canvas_paint_flush(p));
    g=page(a,backend,pixels);page_ok(g,pixels);canvas_paint_destroy(p);aster_graphics_destroy(g);
    CanvasPaint *absent=(void *)1;CHECK(canvas_paint_create(a,1,1,&absent)==ASTER_UNSUPPORTED && !absent);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS snapshot self-drawing, queued-source lifetime, raw pixels, source scene replacement");
}
static void geometry_and_memory(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
    uint32_t pixels[256];AsterGraphics *g=page(a,backend,pixels);CanvasPaint *p;
    OK(canvas_paint_create(a,32,24,&p));
    AsterPathCommand rings[]={
        {ASTER_MOVE,{2,2}},{ASTER_LINE,{14,2}},{ASTER_LINE,{14,14}},{ASTER_LINE,{2,14}},{ASTER_CLOSE,{0}},
        {ASTER_MOVE,{6,6}},{ASTER_LINE,{10,6}},{ASTER_LINE,{10,10}},{ASTER_LINE,{6,10}},{ASTER_CLOSE,{0}}};
    color(p,(AsterColor){255,0,0,255},1);OK(canvas_paint_path(p,rings,10,false,ASTER_FILL_EVENODD));
    /* The caller can release/change its path and state after submission. */
    rings[0].p[0]=30;CanvasPaintState state=canvas_paint_state(p);
    state.stroke=(CanvasColor){0,0,255,255};state.line_width=2;state.cap=ASTER_CAP_BUTT;
    state.transform=(CanvasMatrix){0,1,-1,0,24,0};OK(canvas_paint_set_state(p,&state));
    AsterPathCommand line[]={{ASTER_MOVE,{2,4}},{ASTER_LINE,{14,4}}};
    OK(canvas_paint_path(p,line,2,true,ASTER_FILL_NONZERO));
    AsterBitmap *b=snapshot(p);const uint32_t *q=aster_bitmap_pixels(b);
    for(unsigned y=0;y<24;++y)for(unsigned x=0;x<32;++x){
        bool ring=x>=2 && x<14 && y>=2 && y<14 && !(x>=6 && x<10 && y>=6 && y<10);
        bool stroke=x>=19 && x<21 && y>=2 && y<14;
        CHECK(q[y*32+x]==(stroke?0xff0000ff:ring?0xffff0000:0));
    }
    aster_bitmap_release(b);OK(canvas_paint_reset(p,800,480));
    size_t empty=aster_memory_stats(a).live_bytes,calls=m.calls;
    CHECK(!snapshot(p) && calls==m.calls);
    color(p,(AsterColor){255,0,0,255},1);OK(canvas_paint_rect(p,0,0,800,480,false));b=snapshot(p);
    size_t one=aster_memory_stats(a).live_bytes-empty;
    OK(canvas_paint_rect(p,0,0,1,1,false));OK(canvas_paint_flush(p));
    size_t two=aster_memory_stats(a).live_bytes-empty;
    CHECK(one>=800*480*4 && one<800*480*4+1024);
    CHECK(two-one>=800*480*4 && two-one<800*480*4+256);
    aster_bitmap_release(b);CHECK(aster_memory_stats(a).live_bytes==empty+one);
    size_t stable=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<1000;++i){OK(canvas_paint_rect(p,(float)(i%800),0,1,1,false));OK(canvas_paint_flush(p));CHECK(aster_memory_stats(a).live_bytes==stable);}
    printf("backend=%d canvas_800x480_pixel_and_cache_bytes=%zu shared_write_peak_delta=%zu updates=1000 stable=yes\n",backend,one,two);
    OK(canvas_paint_reset(p,100000,100000));OK(canvas_paint_rect(p,0,0,1,1,false));
    CHECK(canvas_paint_flush(p)==ASTER_NOMEM && canvas_paint_info(p).lost);
    OK(canvas_paint_reset(p,16,16));OK(canvas_paint_rect(p,0,0,1,1,false));OK(canvas_paint_flush(p));
    canvas_paint_destroy(p);aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==base);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS evenodd holes, transformed stroke, submitted path copy, lazy 800x480, real budget exhaustion/recovery");
}
static AsterStatus operation(CanvasPaint *p,AsterBitmap *old,unsigned phase)
{
    if(phase==0)return canvas_paint_rect(p,4,4,8,8,false);
    if(phase==1 || phase==2 || phase==6)return canvas_paint_flush(p);
    if(phase==3)return canvas_paint_save(p);
    if(phase==5)return canvas_paint_image(p,old);
    const uint8_t pixel[]={12,24,36,255};return canvas_paint_put_rgba(p,1,1,1,1,pixel,4,4);
}
static void faults(AsterBackend backend,unsigned phase)
{
    size_t reached=0;
    for(size_t offset=1;offset<1000;++offset){
        TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
        uint32_t pixels[256];AsterGraphics *g=page(a,backend,pixels);CanvasPaint *p;
        OK(canvas_paint_create(a,16,16,&p));AsterBitmap *old=NULL;
        if(phase!=1){color(p,(AsterColor){255,0,0,255},1);OK(canvas_paint_rect(p,0,0,16,16,false));old=snapshot(p);}
        color(p,(AsterColor){0,0,255,255},.5f);
        if(phase==1 || phase==2)OK(canvas_paint_rect(p,4,4,8,8,false));
        if(phase==6)OK(canvas_paint_image(p,old));
        m.fail_at=m.calls+offset;AsterStatus status=operation(p,old,phase);bool injected=m.calls>=m.fail_at;m.fail_at=0;
        if(status!=(injected?ASTER_NOMEM:ASTER_OK))fprintf(stderr,"backend=%d phase=%u offset=%zu status=%d injected=%d\n",backend,phase,offset,status,injected);
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(old)for(unsigned i=0;i<256;++i)CHECK(aster_bitmap_pixels(old)[i]==0xffff0000);
        page_ok(g,pixels);
        if(injected && (phase<=2 || phase>=5)){
            CHECK(canvas_paint_info(p).lost && !canvas_paint_info(p).pending_operations);
            AsterBitmap *invalid=(void *)1;CHECK(canvas_paint_snapshot(p,&invalid)==ASTER_IO && !invalid);
            CHECK(canvas_paint_rect(p,0,0,1,1,false)==ASTER_IO);
            OK(canvas_paint_reset(p,16,16));CHECK(!snapshot(p));
            color(p,(AsterColor){0,0,255,255},.5f);OK(canvas_paint_rect(p,0,0,16,16,false));
            AsterBitmap *recovered=snapshot(p);
            for(unsigned i=0;i<256;++i)near_pixel(aster_bitmap_pixels(recovered)[i],0x80000080,1);
            aster_bitmap_release(recovered);
        }else if(injected){CHECK(!canvas_paint_info(p).lost);AsterBitmap *same=snapshot(p);CHECK(same==old);aster_bitmap_release(same);}
        aster_bitmap_release(old);aster_close(a);CHECK(aster_memory_stats(a).live_bytes==base);
        OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
        if(!injected){reached=offset-1;break;}
    }
    CHECK(reached);printf("backend=%d phase=%u fault_positions=%zu\n",backend,phase,reached);
}
static void create_and_close(AsterBackend backend)
{
    size_t reached=0;
    for(size_t offset=1;offset<100;++offset){
        TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
        uint32_t pixels[256];AsterGraphics *g=page(a,backend,pixels);size_t before=aster_memory_stats(a).live_bytes;
        CanvasPaint *p=(void *)1;m.fail_at=m.calls+offset;
        AsterStatus status=canvas_paint_create(a,16,16,&p);bool injected=m.calls>=m.fail_at;m.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(injected)CHECK(!p && aster_memory_stats(a).live_bytes==before);
        page_ok(g,pixels);aster_close(a);CHECK(aster_memory_stats(a).live_bytes==base);
        OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
        if(!injected){reached=offset-1;break;}
    }
    CHECK(reached);printf("backend=%d create_fault_positions=%zu\n",backend,reached);
    for(unsigned cycle=0;cycle<100;++cycle){
        TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
        uint32_t pixels[256];(void)page(a,backend,pixels);CanvasPaint *p,*other;
        OK(canvas_paint_create(a,16,16,&p));OK(canvas_paint_create(a,32,32,&other));
        OK(canvas_paint_rect(p,0,0,16,16,false));OK(canvas_paint_flush(p));
        OK(canvas_paint_save(other));OK(canvas_paint_rect(other,0,0,32,32,false));
        if(cycle%2)canvas_paint_destroy(p);
        aster_close(a);CHECK(aster_memory_stats(a).live_bytes==base);
        OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    }
    puts("PASS 100 owner-close cycles with pending and completed contexts");
}
int main(int argc,char **argv)
{
    CHECK(argc==2);AsterBackend backend=!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG;
    basic(backend);batches(backend);alias_and_pixels(backend);geometry_and_memory(backend);
    for(unsigned phase=0;phase<7;++phase)faults(backend,phase);
    create_and_close(backend);return 0;
}
