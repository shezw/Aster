/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/text.h"
#include "gfx_internal.h"
#include "test_memory.h"
#include <math.h>
static void equal(const AsterImage *image,float x,float y,const AsterImage *fresh,float fx,float fy)
{
    for(uint32_t row=0;row<image->height;++row)for(uint32_t col=0;col<image->width;++col){
        int64_t dx=(int64_t)col+(int64_t)x-(int64_t)fx,dy=(int64_t)row+(int64_t)y-(int64_t)fy;
        uint32_t wanted=dx>=0&&dy>=0&&dx<fresh->width&&dy<fresh->height?fresh->pixels[(size_t)dy*fresh->width+(size_t)dx]:0;
        CHECK(image->pixels[(size_t)row*image->width+col]==wanted);
    }
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    size_t baseline=aster_memory_stats(a).live_bytes;AsterGraphics *g;OK(aster_graphics_create(a,(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG)),&g));
    AsterText *t;OK(aster_text_create(a,128*1024,&t));
    OK(aster_text_add_font(t,"NotoSans-Regular.ttf",NULL));OK(aster_text_add_font(t,"NotoNaskhArabic-Regular.ttf",NULL));OK(aster_text_add_font(t,"NotoSansCJKsc-Regular.otf",NULL));
    const char *source="office e\xcc\x81 العربية 你好";uint32_t first=7,second=(uint32_t)strlen("office e\xcc\x81 العربية "),length=(uint32_t)strlen(source);
    AsterTextStyle style={.size=24,.line_height=36,.max_width=240};
    AsterTextSpan spans[]={{.begin=0,.end=first,.style=style},{.begin=first,.end=second,.style=style},{.begin=second,.end=length,.style=style}};
    AsterTextLayout *layout;OK(aster_text_layout_spans(t,source,length,&style,spans,3,&layout));
    size_t queries=memory.calls;
    for(uint32_t span=0;span<3;++span){
        CHECK(aster_text_span_may_intersect(layout,span,(AsterRect){-1000,-1000,2000,2000}));
        CHECK(!aster_text_span_may_intersect(layout,span,(AsterRect){10000,10000,10,10}));
        CHECK(!aster_text_span_may_intersect(layout,span,(AsterRect){0,0,0,0}));
    }
    CHECK(memory.calls==queries);
    AsterTextPaint paints[]={{{255,0,0,255},0,0},{{0,255,0,255},-3,2},{{0,0,255,255},5,-2}};
    AsterImage *image;float x,y;OK(aster_text_image_positioned(layout,g,paints,3,&image,&x,&y));
    uint32_t *pixels=image->pixels;uint32_t width=image->width,height=image->height;size_t calls=memory.calls;
    for(unsigned frame=0;frame<1000;++frame){
        paints[0].color=(AsterColor){(uint8_t)frame,90,100,(uint8_t)(frame%255)};
        paints[1].color=(AsterColor){15,(uint8_t)frame,255,(uint8_t)((frame*3)%255)};
        paints[2].color=(AsterColor){200,10,(uint8_t)frame,(uint8_t)((frame*7)%255)};
        OK(aster_text_image_repaint_positioned(layout,image,paints,3,x,y));CHECK(image->pixels==pixels&&image->width==width&&image->height==height);
    }
    CHECK(memory.calls==calls);
    for(unsigned frame=0;frame<20;++frame){
        for(unsigned i=0;i<3;++i)paints[i].color=(AsterColor){(uint8_t)(frame*13),(uint8_t)(i*90),210,(uint8_t)(frame%4==i?0:128)};
        OK(aster_text_image_repaint_positioned(layout,image,paints,3,x,y));
        AsterImage *fresh;float fx,fy;OK(aster_text_image_positioned(layout,g,paints,3,&fresh,&fx,&fy));equal(image,x,y,fresh,fx,fy);OK(aster_image_destroy(fresh));
    }
    uint64_t revision=image->revision;
    CHECK(aster_text_image_repaint_positioned(layout,image,paints,2,x,y)==ASTER_INVALID);
    CHECK(aster_text_image_repaint(layout,image,(AsterColor){0},NAN,y)==ASTER_INVALID);CHECK(image->revision==revision);
    for(unsigned i=0;i<3;++i)paints[i].color=(AsterColor){40,90,180,255};
    OK(aster_text_image_repaint_positioned(layout,image,paints,3,x,y));
    AsterImage *reference;float rx,ry;OK(aster_text_image_positioned(layout,g,paints,3,&reference,&rx,&ry));
    AsterImage *cropped=NULL;float cx,cy;bool clipped=false;
    OK(aster_text_image_positioned_clipped(layout,g,paints,3,(AsterRect){10,0,35,30},&cropped,&cx,&cy,&clipped));CHECK(cropped&&clipped);equal(cropped,cx,cy,reference,rx,ry);OK(aster_image_destroy(cropped));
    calls=memory.calls;OK(aster_text_image_positioned_clipped(layout,g,paints,3,(AsterRect){10000,10000,10,10},&cropped,&cx,&cy,&clipped));CHECK(!cropped&&clipped&&!cx&&!cy&&memory.calls==calls);
    OK(aster_text_image_positioned_clipped(layout,g,paints,3,(AsterRect){-1000,-1000,2000,2000},&cropped,&cx,&cy,&clipped));CHECK(cropped&&!clipped);equal(cropped,cx,cy,reference,rx,ry);OK(aster_image_destroy(cropped));
    aster_text_trim_cache(t);calls=memory.calls;OK(aster_text_image_repaint_positioned(layout,image,paints,3,x,y));size_t positions=memory.calls-calls;CHECK(positions&&positions<1000);
    for(size_t failure=1;failure<=positions;++failure){
        aster_text_trim_cache(t);memory.fail_at=memory.calls+failure;
        CHECK(aster_text_image_repaint_positioned(layout,image,paints,3,x,y)==ASTER_NOMEM);memory.fail_at=0;
        CHECK(image->pixels==pixels);OK(aster_text_image_repaint_positioned(layout,image,paints,3,x,y));equal(image,x,y,reference,rx,ry);
    }
    OK(aster_image_destroy(reference));OK(aster_image_destroy(image));
    AsterRect clip={8.5f,4.2f,80.3f,24.5f};AsterColor ink={255,0,0,255};
    OK(aster_text_image_clipped(layout,g,ink,clip,&image,&x,&y));
    ink=(AsterColor){15,90,180,128};OK(aster_text_image_repaint(layout,image,ink,x,y));
    OK(aster_text_image_clipped(layout,g,ink,clip,&reference,&rx,&ry));equal(image,x,y,reference,rx,ry);
    OK(aster_text_image_repaint(layout,image,(AsterColor){0},x,y));
    for(size_t i=0;i<(size_t)image->width*image->height;++i)CHECK(!image->pixels[i]);
    OK(aster_text_image_repaint(layout,image,ink,x,y));equal(image,x,y,reference,rx,ry);
    OK(aster_image_destroy(reference));OK(aster_image_destroy(image));aster_text_layout_destroy(layout);aster_text_destroy(t);aster_graphics_destroy(g);
    CHECK(aster_memory_stats(a).live_bytes==baseline);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
    printf("PASS: retained text pixels/origin, mixed scripts, transparent spans, clip,1000 allocation-free warm updates,%zu OOM positions recovered\n",positions);return 0;
}
