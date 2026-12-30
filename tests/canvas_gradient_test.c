/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main aster_canvas_paint_original_main
#include "canvas_paint_test.c"
#undef main
#include "../src/canvas/gradient.h"
static void gradient_state(CanvasPaint *p,CanvasGradient *gradient)
{CanvasPaintState state=canvas_paint_state(p);state.fill_gradient=gradient;OK(canvas_paint_set_state(p,&state));}
static CanvasGradient *gradient(Aster *a,bool radial,const double *v)
{
    CanvasGradient *g;OK(canvas_gradient_create(a,radial,v,&g));
    OK(canvas_gradient_stop(g,0,(AsterColor){255,0,0,255}));OK(canvas_gradient_stop(g,1,(AsterColor){0,0,255,255}));return g;
}
static uint32_t expected(double t)
{t=fmax(0,fmin(1,t));unsigned b=(unsigned)(255*t+.5),r=(unsigned)(255*(1-t)+.5);return 0xff000000|(r<<16)|b;}
static void gradients(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;uint32_t page_pixels[256];AsterGraphics *graphics=page(a,backend,page_pixels);
    CanvasPaint *p;OK(canvas_paint_create(a,64,48,&p));double line[]={0,0,64,0};CanvasGradient *g=gradient(a,false,line);gradient_state(p,g);
    OK(canvas_paint_rect(p,0,0,64,24,false));OK(canvas_gradient_stop(g,.5,(AsterColor){0,255,0,255}));OK(canvas_paint_rect(p,0,24,64,24,false));
    AsterBitmap *b=snapshot(p);const uint32_t *pixels=aster_bitmap_pixels(b);
    for(unsigned x=0;x<64;++x)near_pixel(pixels[8*64+x],expected((x+.5)/64),3);
    near_pixel(pixels[32*64+31],0xff04fb00,3);aster_bitmap_release(b);
    OK(canvas_paint_save(p));CHECK(g->references==3);OK(canvas_paint_save(p));CHECK(g->references==4);
    OK(canvas_paint_reset(p,64,48));CHECK(g->references==1);canvas_gradient_release(g);
    for(unsigned shrink=0;shrink<2;++shrink){
        double circles[]={32,24,shrink?20:4,32,24,shrink?4:20};g=gradient(a,true,circles);gradient_state(p,g);
        OK(canvas_paint_rect(p,0,0,64,48,false));b=snapshot(p);pixels=aster_bitmap_pixels(b);
        for(unsigned y=0;y<48;++y)for(unsigned x=0;x<64;++x){double d=hypot(x+.5-32,y+.5-24);near_pixel(pixels[y*64+x],expected((d-circles[2])/(circles[5]-circles[2])),3);}
        aster_bitmap_release(b);OK(canvas_paint_reset(p,64,48));canvas_gradient_release(g);
    }
    g=gradient(a,false,line);while(g->count<g->capacity)OK(canvas_gradient_stop(g,.5,(AsterColor){0,255,0,255}));
    size_t count=g->count,bytes=aster_memory_stats(a).live_bytes;m.fail_at=m.calls+1;
    CHECK(canvas_gradient_stop(g,.2,(AsterColor){255,255,0,255})==ASTER_NOMEM);m.fail_at=0;CHECK(g->count==count&&aster_memory_stats(a).live_bytes==bytes);
    OK(canvas_gradient_stop(g,.2,(AsterColor){255,255,0,255}));
    while(g->count<CANVAS_GRADIENT_STOPS)OK(canvas_gradient_stop(g,1,(AsterColor){0,0,255,255}));
    CHECK(canvas_gradient_stop(g,0,(AsterColor){0})==ASTER_LIMIT);canvas_gradient_release(g);
    canvas_paint_destroy(p);page_ok(graphics,page_pixels);aster_graphics_destroy(graphics);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    puts("PASS gradient pixel oracle, mutable command snapshot, state lifetime, growth OOM atomicity and stop bound");
}
int main(int argc,char **argv){CHECK(argc==2);gradients((!strcmp(argv[1],"roman")?ASTER_ROMAN:(!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG)));return 0;}
