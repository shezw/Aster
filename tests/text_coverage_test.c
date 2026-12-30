/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "coverage.h"
#include "gfx_internal.h"
#include "test_memory.h"
static void compare(AsterTextLayout *l,AsterGraphics *g,AsterTextPaint *p,size_t count,const AsterRect *clip)
{
    TextCoverage mask;OK(text_coverage(l,p,count,clip,&mask));AsterImage *image=NULL;float x,y;bool clipped=false;
    if(clip)OK(aster_text_image_positioned_clipped(l,g,p,count,*clip,&image,&x,&y,&clipped));
    else OK(aster_text_image_positioned(l,g,p,count,&image,&x,&y));
    if(!mask.pixels){CHECK(!image||(image->width==1&&image->height==1&&!image->pixels[0]));}
    else{
        CHECK(image&&image->width==mask.width&&image->height==mask.height&&x==mask.x&&y==mask.y);
        for(size_t i=0;i<(size_t)mask.width*mask.height;++i)CHECK(mask.pixels[i]==(image->pixels[i]>>24));
        if(clip)CHECK(mask.clipped==clipped);
    }
    text_coverage_clear(&mask);if(image)OK(aster_image_destroy(image));
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,argv[1]));size_t base=m.bytes;
    AsterGraphics *g;OK(aster_graphics_create(a,(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG)),&g));
    AsterText *t;OK(aster_text_create(a,128*1024,&t));
    OK(aster_text_add_font(t,"NotoSans-Regular.ttf",NULL));OK(aster_text_add_font(t,"NotoNaskhArabic-Regular.ttf",NULL));OK(aster_text_add_font(t,"NotoSansCJKsc-Regular.otf",NULL));
    const char *s="office e\xcc\x81 العربية 你好";uint32_t split=7,length=(uint32_t)strlen(s);
    AsterTextStyle style={.size=24,.line_height=36,.max_width=240};
    AsterTextSpan spans[]={{.begin=0,.end=split,.style=style},{.begin=split,.end=length,.style=style}};
    AsterTextLayout *l;OK(aster_text_layout_spans(t,s,length,&style,spans,2,&l));
    AsterTextPaint paints[]={{{255,0,0,255},0,0},{{0,0,255,255},-7.25f,2.5f}};
    const AsterRect clips[]={{8.5f,4.2f,80.3f,24.5f},{-1000,-1000,2000,2000},{10000,10000,10,10},{0,0,0,0}};
    for(unsigned selection=0;selection<4;++selection){paints[0].color.a=selection&1?0:255;paints[1].color.a=selection&2?0:255;
        compare(l,g,paints,2,NULL);for(size_t i=0;i<4;++i)compare(l,g,paints,2,clips+i);
    }
    paints[0].color.a=paints[1].color.a=255;TextCoverage opaque,partial;
    OK(text_coverage(l,paints,2,NULL,&opaque));paints[0].color.a=1;paints[1].color.a=128;
    OK(text_coverage(l,paints,2,NULL,&partial));CHECK(opaque.width==partial.width&&opaque.height==partial.height);
    CHECK(!memcmp(opaque.pixels,partial.pixels,(size_t)opaque.width*opaque.height));text_coverage_clear(&opaque);text_coverage_clear(&partial);
    size_t calls=m.calls;OK(text_coverage(l,NULL,0,clips+2,&partial));CHECK(!partial.pixels&&m.calls==calls);
    aster_text_trim_cache(t);calls=m.calls;OK(text_coverage(l,paints,2,NULL,&opaque));size_t positions=m.calls-calls;text_coverage_clear(&opaque);CHECK(positions>1&&positions<1000);
    for(size_t failure=1;failure<=positions;++failure){aster_text_trim_cache(t);m.fail_at=m.calls+failure;
        CHECK(text_coverage(l,paints,2,NULL,&partial)==ASTER_NOMEM);m.fail_at=0;CHECK(!partial.pixels&&!partial.owner);
        OK(text_coverage(l,paints,2,NULL,&partial));text_coverage_clear(&partial);
    }
    CHECK(text_coverage(l,NULL,1,NULL,&partial)==ASTER_INVALID);
    aster_text_layout_destroy(l);aster_text_destroy(t);aster_graphics_destroy(g);CHECK(m.bytes==base);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    printf("PASS A8 equals opaque text alpha across scripts, relative offsets, selection and clips; opacity independent; %zu OOM positions\n",positions);return 0;
}
