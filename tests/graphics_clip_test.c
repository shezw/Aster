/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/graphics.h"
#include "test_memory.h"
static void frame(AsterGraphics *g,uint32_t *pixels,unsigned x,unsigned y,unsigned w,unsigned h)
{
    OK(aster_graphics_render(g,(AsterColor){255,255,255,255}));
    for(unsigned row=0;row<128;++row)for(unsigned col=0;col<128;++col)
        CHECK(pixels[row*128+col]==(col>=x && col<x+w && row>=y && row<y+h?0xffff0000u:0xffffffffu));
}
int main(int argc,char **argv)
{
    CHECK(argc==2);TestMemory memory={0};Aster *a=test_instance(&memory);size_t base=aster_memory_stats(a).live_bytes;
    AsterBackend backend=!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG;AsterGraphics *g;OK(aster_graphics_create(a,backend,&g));
    uint32_t *pixels=malloc(128*128*4);CHECK(pixels);OK(aster_graphics_target(g,(AsterDrawTarget){pixels,128,128,128}));
    AsterDrawNode *outer,*inner,*draw;AsterPath *shape,*clip;
    OK(aster_draw_group(g,&outer));OK(aster_draw_append(aster_graphics_root(g),outer));
    OK(aster_draw_transform(outer,(AsterTransform){1,0,0,1,16,8}));
    OK(aster_draw_group(g,&inner));OK(aster_draw_append(outer,inner));
    OK(aster_draw_transform(inner,(AsterTransform){1,0,0,1,20,20}));
    OK(aster_path_create(g,&shape));OK(aster_path_round_rect(shape,-10,-10,50,50,0));
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color={255,0,0,255}}};
    OK(aster_draw_path(g,shape,&style,&draw));OK(aster_draw_append(inner,draw));
    OK(aster_path_create(g,&clip));OK(aster_path_round_rect(clip,0,0,20,20,0));
    OK(aster_draw_clip(inner,clip,ASTER_FILL_NONZERO));frame(g,pixels,36,28,20,20);
    /* In-place transform and clip revision changes must update the vendor clip. */
    OK(aster_draw_transform(inner,(AsterTransform){0,1,-1,0,80,20}));frame(g,pixels,76,28,20,20);
    OK(aster_path_round_rect(clip,0,0,10,20,0));frame(g,pixels,76,28,20,10);
    OK(aster_draw_transform(outer,(AsterTransform){1,0,0,1,8,16}));frame(g,pixels,68,36,20,10);
    /* Clip on a transformed leaf, under a transformed ancestor. */
    OK(aster_draw_clip(inner,NULL,ASTER_FILL_NONZERO));
    OK(aster_draw_transform(inner,ASTER_TRANSFORM_IDENTITY));
    OK(aster_draw_transform(draw,(AsterTransform){2,0,0,1,20,20}));
    OK(aster_draw_clip(draw,clip,ASTER_FILL_NONZERO));frame(g,pixels,28,36,20,20);
    OK(aster_draw_transform(draw,(AsterTransform){1,0,0,2,20,20}));frame(g,pixels,28,36,10,40);
    OK(aster_draw_clip(draw,NULL,ASTER_FILL_NONZERO));frame(g,pixels,18,16,50,100);
    aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==base);free(pixels);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    printf("%s local clip/ancestor/leaf transform and dynamic revision checks passed\n",argv[1]);return 0;
}
