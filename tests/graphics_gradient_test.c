/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/graphics.h"
#include "test_memory.h"
#include <math.h>
static void sample(uint32_t pixel,unsigned red,unsigned green,unsigned blue)
{
    if(abs((int)((pixel>>16)&255)-(int)red)>3 || abs((int)((pixel>>8)&255)-(int)green)>3 || abs((int)(pixel&255)-(int)blue)>3)
        fprintf(stderr,"pixel %08x expected %u,%u,%u\n",pixel,red,green,blue);
    CHECK((pixel>>24)==255 && abs((int)((pixel>>16)&255)-(int)red)<=3 &&
        abs((int)((pixel>>8)&255)-(int)green)<=3 && abs((int)(pixel&255)-(int)blue)<=3);
}
static void render(AsterGraphics *g){OK(aster_graphics_render(g,(AsterColor){255,255,255,255}));}
int main(int argc,char **argv)
{
    CHECK(argc==2);TestMemory memory={0};Aster *a=test_instance(&memory);size_t baseline=aster_memory_stats(a).live_bytes;
    AsterBackend backend=!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"thorvg")?ASTER_THORVG:ASTER_CAIRO;AsterGraphics *g;OK(aster_graphics_create(a,backend,&g));
    uint32_t *pixels=malloc(64*64*4),*expected=malloc(64*64*4);CHECK(pixels && expected);
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,64,64,64}));AsterPath *path;AsterDrawNode *draw;
    OK(aster_path_create(g,&path));OK(aster_path_round_rect(path,0,0,64,64,0));
    AsterColorStop stops[]={{0,{255,0,0,255}},{1,{0,0,255,255}}};
    AsterGradientOptions options={.has_transform=true,.transform={1,0,0,1,8,0}};
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_LINEAR,.x2=32,.stops=stops,.stop_count=2,.gradient=&options}};
    OK(aster_draw_path(g,path,&style,&draw));OK(aster_draw_append(aster_graphics_root(g),draw));
    /* Submission owns both arrays/options; modifying the caller's storage must
     * not change deferred rendering, even through a subsequent render retry. */
    options.transform.a=0;stops[0].color=(AsterColor){0,255,0,255};render(g);
    sample(pixels[32*64+0],255,0,0);sample(pixels[32*64+24],124,0,131);sample(pixels[32*64+60],0,0,255);
    memcpy(expected,pixels,64*64*4);
    memory.fail_at=memory.calls+1;CHECK(aster_draw_style(draw,&style)==ASTER_NOMEM);memory.fail_at=0;render(g);CHECK(!memcmp(expected,pixels,64*64*4));
    stops[0].color=(AsterColor){255,0,0,255};options=(AsterGradientOptions){.spread=ASTER_SPREAD_REPEAT};style.fill.x2=16;
    OK(aster_draw_style(draw,&style));render(g);sample(pixels[32*64+8],120,0,135);sample(pixels[32*64+40],120,0,135);
    options.spread=ASTER_SPREAD_REFLECT;OK(aster_draw_style(draw,&style));render(g);sample(pixels[32*64+24],135,0,120);
    options=(AsterGradientOptions){.has_transform=true,.transform={0,0,0,0,0,0}};OK(aster_draw_style(draw,&style));render(g);
    for(size_t i=0;i<64*64;++i)CHECK(pixels[i]==0xffffffff);
    options=(AsterGradientOptions){.has_focal=true,.focal_x=48,.focal_y=32};
    style.fill=(AsterBrush){.kind=ASTER_BRUSH_RADIAL,.x1=24,.y1=32,.radius=16,.stops=stops,.stop_count=2,.gradient=&options};
    OK(aster_draw_style(draw,&style));render(g);sample(pixels[32*64+4],0,0,255);sample(pixels[4*64+60],255,255,255);
    options.focal_x=24;options.focal_radius=16;OK(aster_draw_style(draw,&style));render(g);
    for(size_t i=0;i<64*64;++i)CHECK(pixels[i]==0xffffffff);
    options.focal_radius=32;OK(aster_draw_style(draw,&style));render(g);
    sample(pixels[32*64+24],0,0,255);sample(pixels[32*64+63],255,0,0);
    size_t stable=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<100;++i){options.focal_radius=i%2?32:24;OK(aster_draw_style(draw,&style));render(g);CHECK(aster_memory_stats(a).live_bytes==stable);}
    options.focal_radius=-1;CHECK(aster_draw_style(draw,&style)==ASTER_INVALID);
    options.focal_radius=1;options.focal_x=NAN;CHECK(aster_draw_style(draw,&style)==ASTER_INVALID);
    aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==baseline);free(pixels);free(expected);
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);printf("PASS %s gradient copy/update/spread/two-circle/invalid/OOM/lifecycle\n",argv[1]);return 0;
}
