/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/graphics.h"
#include "surface.h"
#include "test_memory.h"
int main(int argc,char **argv)
{
    CHECK(argc==2);AsterBackend backend=(!strcmp(argv[1],"roman")?ASTER_ROMAN:(!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
    AsterGraphics *g;OK(aster_graphics_create(a,backend,&g));
    uint32_t pixels[64*32];OK(aster_graphics_target(g,(AsterDrawTarget){pixels,64,32,64}));
    CanvasSurface canvas;OK(canvas_surface_init(&canvas,a,16,12));uint8_t rgba[16*12*4];
    for(unsigned p=0;p<16*12;++p){rgba[p*4]=255;rgba[p*4+1]=rgba[p*4+2]=0;rgba[p*4+3]=255;}
    OK(canvas_surface_put_rgba(&canvas,0,0,16,12,rgba,16*4,sizeof(rgba)));
    AsterBitmap *first;OK(canvas_surface_snapshot(&canvas,&first));
    AsterImage *image;OK(aster_image_from_bitmap(g,first,&image));
    aster_bitmap_release(first); /* The drawing resource alone pins old pixels. */
    AsterDrawNode *n;OK(aster_draw_image(g,image,&n));OK(aster_draw_append(aster_graphics_root(g),n));
    for(unsigned p=0;p<16*12;++p){rgba[p*4]=0;rgba[p*4+2]=255;}
    OK(canvas_surface_put_rgba(&canvas,0,0,16,12,rgba,16*4,sizeof(rgba)));
    AsterBitmap *second;OK(canvas_surface_snapshot(&canvas,&second));
    CHECK(first!=second);OK(aster_image_from_bitmap(g,second,&image));aster_bitmap_release(second);
    OK(aster_draw_image(g,image,&n));OK(aster_draw_append(aster_graphics_root(g),n));
    OK(aster_draw_transform(n,(AsterTransform){1,0,0,1,20,0}));
    OK(canvas_surface_reset(&canvas,16,12));CHECK(!canvas.bitmap);
    OK(aster_graphics_render(g,(AsterColor){255,255,255,255}));
    CHECK(pixels[6*64+8]==0xffff0000 && pixels[6*64+28]==0xff0000ff && pixels[6*64+50]==0xffffffff);
    for(unsigned i=0;i<100;++i)OK(aster_graphics_render(g,(AsterColor){255,255,255,255}));
    CHECK(pixels[6*64+8]==0xffff0000 && pixels[6*64+28]==0xff0000ff);
    canvas_surface_dispose(&canvas);aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==base);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    printf("PASS %s: Canvas bitmap snapshots -> shared graphics images, mutation/reset lifetime,100 renders\n",argv[1]);
    return 0;
}
