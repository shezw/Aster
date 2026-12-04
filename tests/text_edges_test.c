/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/text.h"
#include "test_memory.h"
#include <math.h>
static AsterText *fonts(Aster *a)
{
    AsterText *t; OK(aster_text_create(a,4096,&t)); OK(aster_text_add_font(t,"NotoSans-Regular.ttf",NULL));
    OK(aster_text_add_font(t,"NotoNaskhArabic-Regular.ttf",NULL)); return t;
}
static float plain_width(AsterText *t,const char *text,AsterTextStyle style)
{
    style.max_width=0; AsterTextLayout *l; OK(aster_text_layout(t,text,strlen(text),&style,&l));
    float width=aster_text_metrics(l).width; aster_text_layout_destroy(l); return width;
}
static void boundaries(AsterText *t)
{
    AsterTextStyle style={.size=20,.line_height=30,.trim_spaces=true}; AsterTextLayout *l;
    AsterTextSpan spans[]={
        {.begin=0,.end=2,.style=style},
        {.begin=2,.end=2,.style=style,.kind=ASTER_TEXT_INLINE_START,.advance=5},
        {.begin=2,.end=4,.style=style},
        {.begin=4,.end=4,.style=style,.kind=ASTER_TEXT_INLINE_END,.advance=7},
        {.begin=4,.end=6,.style=style}};
    OK(aster_text_layout_spans(t,"office",6,&style,spans,5,&l));
    float width=plain_width(t,"of",style)+plain_width(t,"fi",style)+plain_width(t,"ce",style)+12;
    CHECK(fabsf(aster_text_metrics(l).width-width)<.001f);
    const AsterGlyph *glyphs=aster_text_glyphs(l); size_t edges=0;
    for (size_t i=0;i<aster_text_metrics(l).glyphs;++i) if (glyphs[i].font==ASTER_TEXT_EDGE_FONT) {
        CHECK(glyphs[i].span==(edges ? 3u : 1u)); ++edges;
    }
    CHECK(edges==2); aster_text_layout_destroy(l);
    spans[1].advance=0;
    OK(aster_text_layout_spans(t,"office",6,&style,spans,5,&l));
    CHECK(fabsf(aster_text_metrics(l).width-plain_width(t,"offi",style)-plain_width(t,"ce",style)-7)<.001f);
    glyphs=aster_text_glyphs(l); edges=0;
    for (size_t i=0;i<aster_text_metrics(l).glyphs;++i) if (glyphs[i].font==ASTER_TEXT_EDGE_FONT) {
        CHECK(glyphs[i].span==(edges ? 3u : 1u)); ++edges;
    }
    CHECK(edges==2); aster_text_layout_destroy(l);
    spans[1].break_shaping=true;
    OK(aster_text_layout_spans(t,"office",6,&style,spans,5,&l));
    CHECK(fabsf(aster_text_metrics(l).width-width+5)<.001f); aster_text_layout_destroy(l);
    spans[1].advance=5; spans[1].break_shaping=false;
    style.max_width=10; OK(aster_text_layout_spans(t,"office",6,&style,spans,5,&l));
    CHECK(aster_text_metrics(l).lines==1); aster_text_layout_destroy(l); /* No invented break opportunity. */
    style.max_width=0;
    AsterTextSpan empty[]={
        {.style=style,.kind=ASTER_TEXT_INLINE_START,.advance=4},
        {.style=style,.kind=ASTER_TEXT_INLINE_END,.advance=6}};
    for (unsigned rtl=0;rtl<2;++rtl) {
        style.direction=rtl ? ASTER_DIRECTION_RTL : ASTER_DIRECTION_LTR;
        OK(aster_text_layout_spans(t,"",0,&style,empty,2,&l));
        AsterTextMetrics m=aster_text_metrics(l); glyphs=aster_text_glyphs(l);
        CHECK(m.lines==1 && m.glyphs==2 && m.width==10 && m.height==30);
        CHECK(glyphs[0].span==(rtl ? 1u : 0u) && glyphs[0].x==0 && glyphs[1].x==(rtl ? 6 : 4)); aster_text_layout_destroy(l);
    }
    const char *arabic="مرحبا"; uint32_t length=(uint32_t)strlen(arabic);
    AsterTextSpan rtl[]={empty[0],{.begin=0,.end=length,.style=style},empty[1]}; rtl[2].begin=rtl[2].end=length;
    OK(aster_text_layout_spans(t,arabic,length,&style,rtl,3,&l)); glyphs=aster_text_glyphs(l);
    CHECK(glyphs[0].span==2 && glyphs[0].font==ASTER_TEXT_EDGE_FONT);
    CHECK(glyphs[aster_text_metrics(l).glyphs-1].span==0 && fabsf(aster_text_metrics(l).width-plain_width(t,arabic,style)-10)<.001f);
    aster_text_layout_destroy(l);
    AsterTextStyle html={.size=20,.line_height=30,.line_height_set=true,.pixel_metrics=true};
    OK(aster_text_layout(t,arabic,length,&html,&l)); CHECK(aster_text_metrics(l).height==30); aster_text_layout_destroy(l);
    html.line_height=0; html.line_height_set=false;
    OK(aster_text_layout(t,arabic,length,&html,&l)); CHECK(aster_text_metrics(l).height>30); aster_text_layout_destroy(l);
    style.direction=ASTER_DIRECTION_LTR; style.max_width=70;
    AsterTextSpan wrap[]={
        {.begin=0,.end=4,.style=style},
        {.begin=4,.end=4,.style=style,.kind=ASTER_TEXT_INLINE_START,.advance=5},
        {.begin=4,.end=7,.style=style},
        {.begin=7,.end=7,.style=style,.kind=ASTER_TEXT_INLINE_END,.advance=7}};
    OK(aster_text_layout_spans(t,"one two",7,&style,wrap,4,&l));
    CHECK(aster_text_metrics(l).lines==2 && fabsf(aster_text_lines(l)[1].width-plain_width(t,"two",style)-12)<.001f); aster_text_layout_destroy(l);
    AsterTextSpan trim[]={
        {.style=style,.kind=ASTER_TEXT_INLINE_START,.advance=5},
        {.begin=0,.end=4,.style=style},
        {.begin=4,.end=4,.style=style,.kind=ASTER_TEXT_INLINE_END,.advance=7},
        {.begin=4,.end=7,.style=style}};
    style.max_width=60; OK(aster_text_layout_spans(t,"one two",7,&style,trim,4,&l));
    CHECK(aster_text_metrics(l).lines==2 && fabsf(aster_text_lines(l)[0].width-plain_width(t,"one",style)-12)<.001f); aster_text_layout_destroy(l);
    style.max_width=0;
    for (unsigned leading=0;leading<2;++leading) {
        OK(aster_text_layout_spans(t,leading ? " one" : "one ",4,&style,trim,3,&l));
        CHECK(fabsf(aster_text_metrics(l).width-plain_width(t,"one",style)-12)<.001f); aster_text_layout_destroy(l);
    }
    empty[1].advance=-2; style.max_width=0;
    OK(aster_text_layout_spans(t,"",0,&style,empty,2,&l)); CHECK(aster_text_metrics(l).width==2); aster_text_layout_destroy(l);
    empty[0].advance=NAN; CHECK(aster_text_layout_spans(t,"",0,&style,empty,2,&l)==ASTER_INVALID && !l);
}
static void faults(const char *path)
{
    size_t reached=0;
    for (size_t fail=1;fail<2000;++fail) {
        TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,path)); size_t baseline=aster_memory_stats(a).live_bytes;
        AsterText *t=fonts(a); const char *text="ab مرحبا cd\ne\xcc\x81 xyz"; uint32_t length=(uint32_t)strlen(text);
        AsterTextStyle normal={.size=24,.max_width=90};
        AsterTextSpan spans[]={{.begin=0,.end=7,.style=normal},
            {.begin=7,.end=7,.style=normal,.kind=ASTER_TEXT_INLINE_START,.advance=3},
            {.begin=7,.end=length,.style=normal},
            {.begin=length,.end=length,.style=normal,.kind=ASTER_TEXT_INLINE_END,.advance=5}};
        AsterTextLayout *l=NULL; memory.fail_at=memory.calls+fail;
        AsterStatus status=aster_text_layout_spans(t,text,length,&normal,spans,4,&l);
        bool injected=memory.calls>=memory.fail_at; memory.fail_at=0;
        CHECK(status==(injected ? ASTER_NOMEM : ASTER_OK)); aster_text_layout_destroy(l);
        OK(aster_text_layout_spans(t,text,length,&normal,spans,4,&l)); aster_text_layout_destroy(l);
        aster_text_destroy(t); CHECK(aster_memory_stats(a).live_bytes==baseline); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached); printf("inline edges recovered allocation failures=%zu\n",reached);
}
int main(int argc,char **argv)
{
    CHECK(argc==2); TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,argv[1]));
    AsterText *t=fonts(a); boundaries(t); size_t stable=aster_memory_stats(a).live_bytes;
    for (unsigned i=0;i<100;++i) { boundaries(t); CHECK(aster_memory_stats(a).live_bytes==stable); }
    aster_text_destroy(t); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks); faults(argv[1]);
    puts("Aster inline edge shaping, bidi, wrapping and recovery: PASS"); return 0;
}
