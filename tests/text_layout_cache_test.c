/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main aster_uncached_text_spans_main
#include "text_spans_test.c"
#undef main
#include "../src/text/layout_cache.h"
static void variation(AsterText *t,const char *text,AsterTextStyle *s,AsterTextSpan *spans,size_t count)
{
    AsterTextLayout *first,*again,*plain;size_t length=strlen(text);
    text_layout_cache_limit(t,65536);
    OK(aster_text_layout_spans(t,text,length,s,spans,count,&first));
    uint64_t hits=text_layout_cache_stats(t).hits;
    OK(aster_text_layout_spans(t,text,length,s,spans,count,&again));
    CHECK(first==again && text_layout_cache_stats(t).hits==hits+1);
    aster_text_layout_destroy(first);
    text_layout_cache_limit(t,0);CHECK(!text_layout_cache_stats(t).bytes);
    OK(aster_text_layout_spans(t,text,length,s,spans,count,&plain));equivalent(again,plain,true);
    AsterTextMetrics a=aster_text_metrics(again),b=aster_text_metrics(plain);
    CHECK(a.width==b.width && a.height==b.height && a.first_baseline==b.first_baseline);
    const AsterGlyph *ga=aster_text_glyphs(again),*gb=aster_text_glyphs(plain);
    for(size_t i=0;i<a.glyphs;++i)CHECK(ga[i].span==gb[i].span && ga[i].size_26_6==gb[i].size_26_6 && ga[i].invisible==gb[i].invisible && ga[i].bidi_level==gb[i].bidi_level);
    aster_text_layout_destroy(again);aster_text_layout_destroy(plain);
}
int main(int argc,char **argv)
{
    CHECK(argc==2);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));AsterText *t=fonts(a);
    text_layout_cache_limit(t,65536);correctness(t);aster_text_trim_cache(t);size_t stable=memory.bytes;
    for(unsigned cycle=0;cycle<100;++cycle){
        AsterTextStyle s={.size=24,.max_width=90,.caret_mapping=true,.language="und"};
        const char *text="office e\xcc\x81 مرحبا 123";
        for(unsigned kind=0;kind<8;++kind){
            s.size=20+kind;s.max_width=50+kind*13;s.direction=(AsterTextDirection)(kind%3);
            s.align=(AsterTextAlign)(kind%3);s.trim_spaces=kind&1;s.nowrap=kind&2;s.pixel_metrics=kind&4;
            variation(t,text,&s,NULL,0);
        }
        s=(AsterTextStyle){.size=24,.max_width=90};AsterTextObject object={30,20,10};
        AsterTextSpan spans[]={{.begin=0,.end=1,.style=s},{.begin=1,.end=4,.style=s},{.begin=4,.end=6,.style=s}};
        spans[1].style.object=&object;variation(t,"a\xef\xbf\xbc b",&s,spans,3);
        object.advance=75;variation(t,"a\xef\xbf\xbc b",&s,spans,3);
        text_layout_cache_limit(t,65536);AsterTextLayout *l,*visible;
        TextHiddenRange hidden={0,1};OK(aster_text_layout_spans_hidden(t,"abc",3,&s,NULL,0,&hidden,1,&l));
        OK(aster_text_layout(t,"abc",3,&s,&visible));CHECK(aster_text_glyphs(l)[0].invisible && !aster_text_glyphs(visible)[0].invisible);
        aster_text_layout_destroy(l);aster_text_layout_destroy(visible);
        /* Canvas single-line requests and DOM paragraphs may contain the same
         * controls. Alternating them must not reuse the other line geometry. */
        const char separator[]="A\xe2\x80\xa8" "B";
        s.single_line=false;OK(aster_text_layout(t,separator,sizeof(separator)-1,&s,&l));
        s.single_line=true;OK(aster_text_layout(t,separator,sizeof(separator)-1,&s,&visible));
        CHECK(aster_text_metrics(l).height>aster_text_metrics(visible).height);
        AsterTextLayout *single;OK(aster_text_layout(t,separator,sizeof(separator)-1,&s,&single));
        CHECK(single==visible);aster_text_layout_destroy(single);
        aster_text_layout_destroy(l);aster_text_layout_destroy(visible);s.single_line=false;
        /* Caller buffers are temporary; changing their contents must miss. */
        char buffer[]="abc";uint32_t ids[]={0};s.fonts=ids;s.font_count=1;
        OK(aster_text_layout(t,buffer,3,&s,&l));buffer[0]='z';
        OK(aster_text_layout(t,buffer,3,&s,&visible));CHECK(aster_text_glyphs(l)[0].glyph!=aster_text_glyphs(visible)[0].glyph);
        aster_text_layout_destroy(l);aster_text_layout_destroy(visible);aster_text_trim_cache(t);
        /* The first complete corpus warms HarfBuzz's per-face tables too. */
        if(!cycle)stable=memory.bytes;else CHECK(memory.bytes==stable);
    }
    text_layout_cache_limit(t,65536);AsterTextStyle s={.size=20};AsterTextLayout *l,*again;
    OK(aster_text_layout(t,"abc",3,&s,&l));OK(aster_text_layout(t,"abc",3,&s,&again));
    CHECK(aster_text_remove_font(t,0)==ASTER_BUSY);aster_text_layout_destroy(l);aster_text_layout_destroy(again);
    OK(aster_text_remove_font(t,0));uint32_t added;OK(aster_text_add_font(t,"NotoSans-Regular.ttf",&added));CHECK(added!=0);
    OK(aster_text_layout(t,"abc",3,&s,&l));OK(aster_text_add_font(t,"NotoSans-Regular.ttf",NULL));CHECK(!text_layout_cache_stats(t).bytes);
    aster_text_layout_destroy(l);aster_text_destroy(t);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS layout cache equivalence, caller ownership, font generations, eviction, 100 cycles");return 0;
}
