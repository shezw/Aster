/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main aster_canvas_paint_original_main
#include "canvas_paint_test.c"
#undef main
#include "../src/canvas/pattern.h"
AsterStatus aster_pixels_pattern(Aster *,const CanvasPattern *,CanvasMatrix,uint8_t,bool,AsterDrawTarget,uint32_t,uint32_t);
static uint32_t sample_native(const CanvasPattern *p,CanvasMatrix m,double x,double y,bool smooth)
{
    uint32_t dst=0xffffffff;
    m.e+=x-.5;m.f+=y-.5;
    OK(aster_pixels_pattern(p->owner,p,m,255,smooth,(AsterDrawTarget){&dst,1,1,1},0,0));
    return dst;
}
static AsterBitmap *tile_bitmap(Aster *a)
{
    CanvasSurface source;OK(canvas_surface_init(&source,a,2,2));
    uint8_t bytes[]={255,0,0,255,0,255,0,255,0,0,255,255,255,255,255,255};
    OK(canvas_surface_put_rgba(&source,0,0,2,2,bytes,8,16));AsterBitmap *bitmap;OK(canvas_surface_snapshot(&source,&bitmap));canvas_surface_dispose(&source);return bitmap;
}
static void set_pattern(CanvasPaint *p,CanvasPattern *pattern)
{CanvasPaintState s=canvas_paint_state(p);s.fill_gradient=s.stroke_gradient=NULL;s.fill_pattern=s.stroke_pattern=pattern;s.image_smoothing=false;OK(canvas_paint_set_state(p,&s));}
static uint32_t scale_color(uint32_t color,double amount)
{uint32_t out=0;for(unsigned s=0;s<32;s+=8)out|=(uint32_t)(((color>>s)&255)*amount+.5)<<s;return out;}
static double positive_square(double v){return v>0?v*v:0;}
static void pixels(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
    uint32_t page_pixels[256];AsterGraphics *g=page(a,backend,page_pixels);AsterBitmap *image=tile_bitmap(a);CanvasPattern *pattern;
    OK(canvas_pattern_create(a,image,2,2,3,&pattern));aster_bitmap_release(image);
    const uint32_t colors[]={0xffff0000,0xff00ff00,0xff0000ff,0xffffffff};
    CHECK(sample_native(pattern,CANVAS_MATRIX_IDENTITY,.5,.5,false)==colors[0]);
    CHECK(sample_native(pattern,CANVAS_MATRIX_IDENTITY,-.5,-.5,false)==colors[3]);
    near_pixel(sample_native(pattern,CANVAS_MATRIX_IDENTITY,0,0,true),0xff808080,1);
    pattern->repeat=0;near_pixel(sample_native(pattern,CANVAS_MATRIX_IDENTITY,0,0,true),0x40202020,1);
    CHECK(!sample_native(pattern,CANVAS_MATRIX_IDENTITY,3,3,false));pattern->repeat=3;
    CanvasPaint *p;OK(canvas_paint_create(a,288,96,&p));set_pattern(p,pattern);
    OK(canvas_paint_rect(p,0,0,288,96,false));AsterBitmap *b=snapshot(p);
    for(unsigned y=0;y<96;++y)for(unsigned x=0;x<288;++x)CHECK(aster_bitmap_pixels(b)[y*288+x]==colors[(y%2)*2+x%2]);
    aster_bitmap_release(b);OK(canvas_paint_reset(p,288,96));set_pattern(p,pattern);
    AsterPathCommand triangle[]={{ASTER_MOVE,{0,0}},{ASTER_LINE,{288,0}},{ASTER_LINE,{0,96}},{ASTER_CLOSE,{0}}};
    OK(canvas_paint_path(p,triangle,4,false,ASTER_FILL_NONZERO));b=snapshot(p);unsigned maximum=0;
    for(unsigned y=0;y<96;++y)for(unsigned x=0;x<288;++x){
        /* Integrate clamp(96 - x/3 - y, 0, 1) over the unit pixel. */
        double top=96-x/3.-y,bottom=96-(x+1)/3.-y;
        double area=1.5*(positive_square(top)-positive_square(bottom)-positive_square(top-1)+positive_square(bottom-1));area=fmax(0,fmin(1,area));
        uint32_t actual=aster_bitmap_pixels(b)[y*288+x],want=scale_color(colors[(y%2)*2+x%2],area);
        unsigned delta=(unsigned)abs((int)(actual>>24)-(int)(want>>24));if(delta>maximum)maximum=delta;
        near_pixel(actual,want,area>1e-8 && area<1-1e-8?16:1);
    }
    printf("backend=%d triangle_max_alpha_error=%u coverage_buffer_bound=%u\n",backend,maximum,CANVAS_PATTERN_TILE_WIDTH*CANVAS_PATTERN_TILE_HEIGHT*4);
    aster_bitmap_release(b);OK(canvas_paint_reset(p,288,96));set_pattern(p,pattern);
    CanvasPaintState s=canvas_paint_state(p);s.line_width=16;OK(canvas_paint_set_state(p,&s));
    AsterPathCommand line[]={{ASTER_MOVE,{0,48}},{ASTER_LINE,{288,48}}};OK(canvas_paint_path(p,line,2,true,ASTER_FILL_NONZERO));b=snapshot(p);
    for(unsigned y=0;y<96;++y)for(unsigned x=0;x<288;++x)near_pixel(aster_bitmap_pixels(b)[y*288+x],y>=40&&y<56?colors[(y%2)*2+x%2]:0,1);
    aster_bitmap_release(b);
    for(unsigned mode=0;mode<4;++mode)for(unsigned translucent=0;translucent<2;++translucent){
        OK(canvas_paint_reset(p,288,96));pattern->repeat=mode;OK(canvas_pattern_transform(pattern,(CanvasMatrix){1,0,0,1,-3,5}));set_pattern(p,pattern);
        CanvasPaintState state=canvas_paint_state(p);state.alpha=translucent?.5:1;state.image_smoothing=true;OK(canvas_paint_set_state(p,&state));
        OK(canvas_paint_rect(p,0,0,288,96,false));b=snapshot(p);
        for(int y=0;y<96;++y)for(int x=0;x<288;++x){int sx=x+3,sy=y-5;
            bool visible=((mode&1)||(sx>=0&&sx<2))&&((mode&2)||(sy>=0&&sy<2));
            uint32_t want=visible?colors[((sy%2+2)%2)*2+(sx%2+2)%2]:0;
            if(translucent)want=scale_color(want,128/255.);near_pixel(aster_bitmap_pixels(b)[y*288+x],want,1);
        }
        aster_bitmap_release(b);
    }
    CHECK(pattern->references==3);OK(canvas_paint_save(p));CHECK(pattern->references==5);
    OK(canvas_paint_reset(p,288,96));CHECK(pattern->references==1);canvas_pattern_release(pattern);canvas_paint_destroy(p);page_ok(g,page_pixels);aster_graphics_destroy(g);
    CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    puts("PASS pattern wrap/filter oracle, finite coverage, tiled triangle/stroke, state references and cleanup");
}
#ifdef ASTER_CANVAS_PATTERN_PROBE
#define main aster_canvas_pattern_original_main
#endif
int main(int argc,char **argv){CHECK(argc==2);pixels(!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG);return 0;}
