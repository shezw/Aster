/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/text.h"
#include "test_memory.h"
#include <math.h>
static AsterText *fonts(Aster *a)
{
    AsterText *t; OK(aster_text_create(a,4096,&t));
    OK(aster_text_add_font(t,"NotoSans-Regular.ttf",NULL));
    OK(aster_text_add_font(t,"NotoNaskhArabic-Regular.ttf",NULL)); return t;
}
static void equivalent(const AsterTextLayout *a,const AsterTextLayout *b,bool geometry)
{
    AsterTextMetrics ma=aster_text_metrics(a),mb=aster_text_metrics(b); CHECK(ma.glyphs==mb.glyphs && ma.lines==mb.lines);
    const AsterGlyph *ga=aster_text_glyphs(a),*gb=aster_text_glyphs(b);
    for (size_t i=0;i<ma.glyphs;++i) {
        CHECK(ga[i].cluster==gb[i].cluster && ga[i].glyph==gb[i].glyph && ga[i].font==gb[i].font);
        if (geometry) CHECK(fabsf(ga[i].x-gb[i].x)<.001f && fabsf(ga[i].y-gb[i].y)<.001f && fabsf(ga[i].advance-gb[i].advance)<.001f);
    }
}
static void correctness(AsterText *t)
{
    AsterTextStyle normal={.size=24,.line_height=40};
    const char *source="office ffi e\xcc\x81 مرحبا 123"; uint32_t length=(uint32_t)strlen(source);
    AsterTextLayout *whole,*split;
    OK(aster_text_layout(t,source,length,&normal,&whole));
    /* Splits inside a Latin ligature and before a combining mark may not
     * change shaping when the font/language/size are unchanged. */
    AsterTextSpan spans[]={{.begin=0,.end=2,.style=normal},{.begin=2,.end=12,.style=normal},{.begin=12,.end=length,.style=normal}};
    OK(aster_text_layout_spans(t,source,length,&normal,spans,3,&split)); equivalent(whole,split,true);
    aster_text_layout_destroy(whole); aster_text_layout_destroy(split);
    source="مرحبا"; length=(uint32_t)strlen(source);
    spans[0]=(AsterTextSpan){.begin=0,.end=4,.style=normal}; spans[1]=(AsterTextSpan){.begin=4,.end=length,.style=normal}; spans[1].style.size=36;
    OK(aster_text_layout(t,source,length,&normal,&whole));
    OK(aster_text_layout_spans(t,source,length,&normal,spans,2,&split)); equivalent(whole,split,false);
    const AsterGlyph *glyphs=aster_text_glyphs(split);
    for (size_t i=0;i<aster_text_metrics(split).glyphs;++i) CHECK(glyphs[i].size_26_6==(glyphs[i].cluster<4 ? 24u : 36u)*64);
    aster_text_layout_destroy(whole); aster_text_layout_destroy(split);
    source="abc (مرحبا 123) xyz"; length=(uint32_t)strlen(source);
    spans[0]=(AsterTextSpan){.begin=0,.end=9,.style=normal}; spans[1]=(AsterTextSpan){.begin=9,.end=length,.style=normal}; spans[1].style.size=36;
    OK(aster_text_layout(t,source,length,&normal,&whole));
    OK(aster_text_layout_spans(t,source,length,&normal,spans,2,&split)); equivalent(whole,split,false);
    aster_text_layout_destroy(whole); aster_text_layout_destroy(split);
    /* A combining mark follows the base's style, even across DOM runs. */
    source="e\xcc\x81"; spans[0]=(AsterTextSpan){.begin=0,.end=1,.style=normal}; spans[1]=(AsterTextSpan){.begin=1,.end=3,.style=normal}; spans[1].style.size=48;
    OK(aster_text_layout(t,source,3,&normal,&whole));
    OK(aster_text_layout_spans(t,source,3,&normal,spans,2,&split)); equivalent(whole,split,true);
    aster_text_layout_destroy(whole); aster_text_layout_destroy(split);
    spans[0].end=2; spans[1].begin=2;
    CHECK(aster_text_layout_spans(t,source,3,&normal,spans,2,&split)==ASTER_INVALID && !split);
    spans[0].end=1; spans[1].begin=0;
    CHECK(aster_text_layout_spans(t,source,3,&normal,spans,2,&split)==ASTER_INVALID && !split);
    normal.line_height=30; spans[0]=(AsterTextSpan){.begin=0,.end=1,.style=normal}; spans[1]=(AsterTextSpan){.begin=1,.end=2,.style=normal}; spans[2]=(AsterTextSpan){.begin=2,.end=4,.style=normal};
    spans[1].style.size=48; spans[1].style.line_height=60;
    OK(aster_text_layout_spans(t,"ab\nc",4,&normal,spans,3,&split));
    AsterTextMetrics metrics=aster_text_metrics(split); const AsterTextLine *lines=aster_text_lines(split);
    CHECK(metrics.lines==2 && fabsf(metrics.height-90)<.001f && fabsf(metrics.line_height-60)<.001f);
    CHECK(fabsf(lines[0].baseline-48.624f)<.001f && fabsf(lines[1].baseline-84.312f)<.001f);
    CHECK(lines[0].begin==0 && lines[0].end==2 && lines[0].first_glyph==0 && lines[0].glyph_count==2);
    CHECK(lines[1].begin==3 && lines[1].end==4 && lines[1].first_glyph==2 && lines[1].glyph_count==1);
    aster_text_layout_destroy(split);
    normal.line_height=0; normal.line_height_set=true;
    OK(aster_text_layout(t,"ab\ncd",5,&normal,&split)); CHECK(aster_text_metrics(split).height==0); aster_text_layout_destroy(split);
    normal.line_height_set=false; normal.max_width=70;
    OK(aster_text_layout(t,"one two three four",18,&normal,&split)); metrics=aster_text_metrics(split); lines=aster_text_lines(split);
    CHECK(metrics.lines>2);
    for (size_t i=1;i<metrics.lines;++i) CHECK(lines[i].begin==lines[i-1].end && lines[i].top==lines[i-1].top+lines[i-1].height);
    aster_text_layout_destroy(split);
    normal=(AsterTextStyle){.size=24,.line_height=40};
    AsterTextObject object={.advance=75,.ascent=40,.descent=20};
    spans[0]=(AsterTextSpan){.begin=0,.end=1,.style=normal}; spans[1]=(AsterTextSpan){.begin=1,.end=4,.style=normal}; spans[2]=(AsterTextSpan){.begin=4,.end=6,.style=normal};
    spans[1].style.object=&object;
    OK(aster_text_layout_spans(t,"a\xef\xbf\xbc b",6,&normal,spans,3,&split));
    metrics=aster_text_metrics(split); glyphs=aster_text_glyphs(split);
    CHECK(metrics.lines==1 && metrics.glyphs==4 && metrics.height==60 && metrics.first_baseline==40);
    CHECK(glyphs[1].font==UINT32_MAX && glyphs[1].advance==75 && glyphs[1].cluster==1 && glyphs[1].span==1);
    aster_text_layout_destroy(split);
    CHECK(aster_text_layout_spans(t,"aabc b",6,&normal,spans,3,&split)==ASTER_INVALID && !split);
}
static void faults(const char *path)
{
    size_t reached=0;
    for (size_t fail=1;fail<2000;++fail) {
        TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,path)); size_t baseline=aster_memory_stats(a).live_bytes;
        AsterText *t=fonts(a); const char *text="ab مرحبا cd\ne\xcc\x81 xyz";
        AsterTextStyle normal={.size=24,.max_width=90};
        AsterTextSpan spans[]={{.begin=0,.end=7,.style=normal},{.begin=7,.end=(uint32_t)strlen(text),.style=normal}}; spans[1].style.size=32;
        AsterTextLayout *l=NULL; memory.fail_at=memory.calls+fail;
        AsterStatus status=aster_text_layout_spans(t,text,strlen(text),&normal,spans,2,&l);
        bool injected=memory.calls>=memory.fail_at; memory.fail_at=0;
        CHECK(status==(injected ? ASTER_NOMEM : ASTER_OK)); aster_text_layout_destroy(l);
        OK(aster_text_layout_spans(t,text,strlen(text),&normal,spans,2,&l)); aster_text_layout_destroy(l);
        aster_text_destroy(t); CHECK(aster_memory_stats(a).live_bytes==baseline); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached); printf("styled text recovered allocation failures=%zu\n",reached);
}
int main(int argc,char **argv)
{
    CHECK(argc==2); TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,argv[1]));
    AsterText *t=fonts(a); correctness(t); size_t stable=aster_memory_stats(a).live_bytes;
    for (int i=0;i<100;++i) { correctness(t); CHECK(aster_memory_stats(a).live_bytes==stable); }
    aster_text_destroy(t); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks); faults(argv[1]);
    puts("Aster styled paragraph text: PASS"); return 0;
}
