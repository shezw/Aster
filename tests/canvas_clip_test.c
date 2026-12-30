/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main canvas_paint_original_main
#include "canvas_paint_test.c"
#undef main
#include "clip.h"
static void clip_rect(CanvasPaint *p,double x,double y,double w,double h)
{double v[]={x,y,w,h};OK(canvas_paint_build(p,CANVAS_PATH_BEGIN,NULL));OK(canvas_paint_build(p,CANVAS_PATH_RECT,v));OK(canvas_paint_clip(p,ASTER_FILL_NONZERO));}
static void clip_circle(CanvasPaint *p)
{double v[]={32,24,21,21,0,0,6.283185307179586,0};OK(canvas_paint_build(p,CANVAS_PATH_BEGIN,NULL));OK(canvas_paint_build(p,CANVAS_PATH_ELLIPSE,v));OK(canvas_paint_clip(p,ASTER_FILL_NONZERO));}
static void snapshots(Aster *a,TestMemory *m)
{
    CanvasPath path={.owner=a};CanvasClip *clip=NULL;uint64_t serial=0;double v[]={2,2,56,40};
    OK(canvas_path_build(&path,CANVAS_MATRIX_IDENTITY,CANVAS_PATH_RECT,v));
    OK(canvas_clip_intersect(&clip,&path,ASTER_FILL_NONZERO,64,48,&serial));CHECK(clip->depth==1 && clip->rectangle);
    CanvasClip *initial=clip;canvas_clip_retain(initial);size_t live=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<1000;++i){OK(canvas_clip_intersect(&clip,&path,ASTER_FILL_NONZERO,64,48,&serial));CHECK(clip==initial && aster_memory_stats(a).live_bytes==live);}
    canvas_path_clear(&path);v[0]=8;v[1]=6;v[2]=24;v[3]=16;OK(canvas_path_build(&path,CANVAS_MATRIX_IDENTITY,CANVAS_PATH_RECT,v));
    for(unsigned fail=1;fail<=2;++fail){m->fail_at=m->calls+fail;CHECK(canvas_clip_intersect(&clip,&path,ASTER_FILL_NONZERO,64,48,&serial)==ASTER_NOMEM);m->fail_at=0;CHECK(clip==initial && serial==1 && aster_memory_stats(a).live_bytes==live);}
    OK(canvas_clip_intersect(&clip,&path,ASTER_FILL_NONZERO,64,48,&serial));CHECK(clip->rectangle && clip->depth==1 && !clip->parent && serial==2);
    CHECK(initial->left==2 && initial->right==58 && clip->left==8 && clip->right==32);
    canvas_clip_release(initial);canvas_clip_release(clip);clip=NULL;
    /* Distinct overlapping triangles reach the bounded nesting limit without
     * being simplified as rectangles; a failed intersection is atomic. */
    for(unsigned i=0;i<CANVAS_CLIP_DEPTH+1;++i){
        canvas_path_clear(&path);double p[]={0,0};OK(canvas_path_build(&path,CANVAS_MATRIX_IDENTITY,CANVAS_PATH_MOVE,p));
        p[0]=60;p[1]=i*.01;OK(canvas_path_build(&path,CANVAS_MATRIX_IDENTITY,CANVAS_PATH_LINE,p));
        p[0]=30;p[1]=44;OK(canvas_path_build(&path,CANVAS_MATRIX_IDENTITY,CANVAS_PATH_LINE,p));
        CanvasClip *old=clip;AsterStatus status=canvas_clip_intersect(&clip,&path,ASTER_FILL_NONZERO,64,48,&serial);
        CHECK(status==(i==CANVAS_CLIP_DEPTH?ASTER_LIMIT:ASTER_OK));if(i==CANVAS_CLIP_DEPTH)CHECK(clip==old);
    }
    CHECK(clip->depth==CANVAS_CLIP_DEPTH);canvas_clip_release(clip);canvas_path_dispose(&path);
}
static void images(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;snapshots(a,&m);CHECK(aster_memory_stats(a).live_bytes==base);
    uint32_t page_pixels[256];AsterGraphics *g=page(a,backend,page_pixels);CanvasPaint *p;OK(canvas_paint_create(a,64,48,&p));
    color(p,(AsterColor){255,0,0,255},1);OK(canvas_paint_rect(p,0,0,64,48,false));AsterBitmap *red=snapshot(p);
    OK(canvas_paint_reset(p,64,48));clip_rect(p,8,6,40,32);OK(canvas_paint_image(p,red));
    OK(canvas_paint_save(p));clip_rect(p,20,10,20,20);color(p,(AsterColor){0,0,255,255},1);OK(canvas_paint_rect(p,0,0,64,48,false));
    OK(canvas_paint_restore(p));color(p,(AsterColor){0,255,0,255},1);OK(canvas_paint_rect(p,10,12,32,8,false));
    AsterBitmap *out=snapshot(p);
    for(unsigned y=0;y<48;++y)for(unsigned x=0;x<64;++x){uint32_t expected=x>=8&&x<48&&y>=6&&y<38?0xffff0000:0;
        if(x>=20&&x<40&&y>=10&&y<30)expected=0xff0000ff;if(x>=10&&x<42&&y>=12&&y<20)expected=0xff00ff00;
        CHECK(aster_bitmap_pixels(out)[y*64+x]==expected);}
    aster_bitmap_release(out);OK(canvas_paint_reset(p,64,48));
    /* Repeated save/clip/restore/image/flush must not retain old clip groups. */
    size_t stable=0;for(unsigned i=0;i<1000;++i){OK(canvas_paint_save(p));clip_rect(p,8,6,40,32);OK(canvas_paint_image(p,red));OK(canvas_paint_restore(p));OK(canvas_paint_flush(p));
        size_t current=aster_memory_stats(a).live_bytes;if(!i)stable=current;else CHECK(current==stable);}
    aster_bitmap_release(red);canvas_paint_destroy(p);aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS immutable clips, duplicate/rectangle simplification, limit/atomic failure, bitmap/order oracle and 1000 clip lifecycle updates");
}
static void failure(AsterBackend backend,unsigned phase)
{
    size_t reached=0;
    for(size_t offset=1;offset<1000;++offset){
        TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;uint32_t page_pixels[256];AsterGraphics *g=page(a,backend,page_pixels);
        CanvasPaint *p;OK(canvas_paint_create(a,64,48,&p));color(p,(AsterColor){255,0,0,255},1);OK(canvas_paint_rect(p,0,0,64,48,false));AsterBitmap *old=snapshot(p);
        clip_rect(p,2,2,60,44);OK(canvas_paint_save(p));
        if(phase==4)clip_rect(p,6.25,3.5,50,40.25);else clip_circle(p);color(p,(AsterColor){0,0,255,255},.5);
        double rect[]={20,10,20,20};if(!phase){OK(canvas_paint_build(p,CANVAS_PATH_BEGIN,NULL));OK(canvas_paint_build(p,CANVAS_PATH_RECT,rect));}
        m.fail_at=m.calls+offset;AsterStatus status;
        if(!phase)status=canvas_paint_clip(p,ASTER_FILL_NONZERO);
        else if(phase==2 || phase==4)status=canvas_paint_clear_rect(p,0,0,64,48);
        else {status=phase==1?canvas_paint_rect(p,0,0,64,48,false):canvas_paint_image(p,old);if(status==ASTER_OK)status=canvas_paint_flush(p);}
        bool injected=m.calls>=m.fail_at;m.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));for(unsigned i=0;i<64*48;++i)CHECK(aster_bitmap_pixels(old)[i]==0xffff0000);
        if(!phase){CHECK(!canvas_paint_info(p).lost);OK(canvas_paint_clear_rect(p,0,0,64,48));AsterBitmap *now=snapshot(p);
            CHECK(aster_bitmap_pixels(now)[24*64+14]==(injected?0:0xffff0000));aster_bitmap_release(now);}
        OK(canvas_paint_reset(p,64,48));color(p,(AsterColor){0,0,255,255},.5);OK(canvas_paint_rect(p,0,0,64,48,false));AsterBitmap *now=snapshot(p);
        for(unsigned i=0;i<64*48;++i)near_pixel(aster_bitmap_pixels(now)[i],0x80000080,1);aster_bitmap_release(now);
        aster_bitmap_release(old);canvas_paint_destroy(p);aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
        if(!injected){reached=offset-1;break;}
    }
    CHECK(reached);printf("backend=%d clip_phase=%u failure_positions=%zu\n",backend,phase,reached);
}
static void fractional(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);uint32_t page_pixels[256];AsterGraphics *g=page(a,backend,page_pixels);
    CanvasPaint *p;OK(canvas_paint_create(a,64,48,&p));
    for(unsigned clear=0;clear<2;++clear){
        OK(canvas_paint_reset(p,64,48));color(p,(AsterColor){255,0,0,255},1);
        if(clear)OK(canvas_paint_rect(p,0,0,64,48,false));
        double left=clear?6.25:8.25,top=clear?3.5:6.5,right=clear?56.25:40.75,bottom=clear?43.75:30.75;
        clip_rect(p,left,top,right-left,bottom-top);
        if(clear)OK(canvas_paint_clear_rect(p,0,0,64,48));else OK(canvas_paint_rect(p,0,0,64,48,false));
        AsterBitmap *b=snapshot(p);
        for(unsigned y=0;y<48;++y)for(unsigned x=0;x<64;++x){
            /* Independent pixel-square area intersection; includes both tile
             * boundaries and fractional corners, no image-derived waiver. */
            double area=fmax(0,fmin(x+1,right)-fmax(x,left))*fmax(0,fmin(y+1,bottom)-fmax(y,top));
            uint32_t alpha=(uint32_t)lround(area*255);if(clear)alpha=255-alpha;
            near_pixel(aster_bitmap_pixels(b)[y*64+x],(alpha<<24)|(alpha<<16),2);
        }
        aster_bitmap_release(b);
    }
    canvas_paint_destroy(p);aster_graphics_destroy(g);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS fractional rectangle fill/clear exact area oracle, including tile seams");
}
int main(int argc,char **argv)
{CHECK(argc==2);AsterBackend backend=(!strcmp(argv[1],"roman")?ASTER_ROMAN:(!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG));images(backend);fractional(backend);for(unsigned phase=0;phase<5;++phase)failure(backend,phase);return 0;}
