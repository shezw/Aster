/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "fonts.h"
#include "test_memory.h"
#include <math.h>
static CssComputed *compute(Aster *a,ViewFonts *set,const char *text)
{
    CssSheet *sheet; OK(css_sheet_parse(a,text,strlen(text),&sheet)); CHECK(sheet->rule_count==1);
    CssCascade *cascade; OK(css_cascade_create(a,&cascade));
    OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result; OK(css_cascade_resolve(cascade,NULL,&result));
    CssComputeEnvironment env={.width=800,.height=480,.font_metrics=view_fonts_metrics,.context=set};
    CssComputed *style; OK(css_computed_create(a,result,NULL,NULL,&env,&style));
    css_cascade_result_destroy(result); css_cascade_destroy(cascade); css_sheet_destroy(sheet); return style;
}
static void bind(ViewFonts *set,uint32_t font,const char *name,bool generic,double weight,ViewFontStyle style,double angle)
{ OK(view_fonts_bind(set,font,(AsterStringView){name,strlen(name)},generic,weight,style,angle)); }
static uint32_t selected(Aster *a,ViewFonts *set,const char *text)
{
    CssComputed *style=compute(a,set,text); uint32_t fonts[32]; size_t count=0;
    OK(view_fonts_select(set,style,fonts,32,&count)); CHECK(count); css_computed_destroy(style); return fonts[0];
}
static void behavior(Aster *a,AsterText *text)
{
    ViewFonts *set; OK(view_fonts_create(a,text,&set));
    bind(set,0,"serif",true,400,VIEW_FONT_NORMAL,0); bind(set,1,"serif",false,400,VIEW_FONT_NORMAL,0);
    bind(set,1,"Straße",false,400,VIEW_FONT_NORMAL,0); bind(set,2,"ΟΣ",false,400,VIEW_FONT_NORMAL,0);
    bind(set,1,"Å",false,400,VIEW_FONT_NORMAL,0); bind(set,2,"中文",false,400,VIEW_FONT_NORMAL,0);
    CHECK(selected(a,set,"*{font-family:serif}")==0 && selected(a,set,"*{font-family:'serif'}")==1);
    CHECK(selected(a,set,"*{font-family:STRASSE}")==1 && selected(a,set,"*{font-family:ος}")==2);
    CHECK(selected(a,set,"*{font-family:å}")==1 && selected(a,set,"*{font-family:'a\xcc\x8a'}")==0);
    CHECK(selected(a,set,"*{font-family:中文}")==2);
    bind(set,0,"Weight",false,300,VIEW_FONT_NORMAL,0); bind(set,1,"Weight",false,500,VIEW_FONT_NORMAL,0); bind(set,2,"Weight",false,700,VIEW_FONT_NORMAL,0);
    const struct { int weight; uint32_t font; } weights[]={{1,0},{299,0},{350,0},{400,1},{450,1},{500,1},{501,2},{600,2},{800,2},{1000,2}};
    for (size_t i=0;i<sizeof(weights)/sizeof(*weights);++i) {
        char css[100]; snprintf(css,sizeof(css),"*{font-family:Weight;font-weight:%d}",weights[i].weight);
        CHECK(selected(a,set,css)==weights[i].font);
    }
    bind(set,0,"Slant",false,400,VIEW_FONT_NORMAL,0); bind(set,1,"Slant",false,400,VIEW_FONT_ITALIC,0); bind(set,2,"Slant",false,400,VIEW_FONT_OBLIQUE,15);
    CHECK(selected(a,set,"*{font-family:Slant;font-style:normal}")==0);
    CHECK(selected(a,set,"*{font-family:Slant;font-style:italic}")==1);
    CHECK(selected(a,set,"*{font-family:Slant;font-style:oblique 15deg}")==2);
    CHECK(selected(a,set,"*{font-family:Slant;font-style:oblique -20deg}")==0);
    bind(set,2,"Latin",false,400,VIEW_FONT_NORMAL,0);
    CssComputed *style=compute(a,set,"*{font-family:missing,STRASSE,'serif',中文,serif; font-size:20px}"); uint32_t fonts[32]; size_t count=0;
    OK(view_fonts_select(set,style,fonts,32,&count)); CHECK(count==3 && fonts[0]==1 && fonts[1]==2 && fonts[2]==0);
    CHECK(view_fonts_select(set,style,fonts,2,&count)==ASTER_LIMIT && !count); css_computed_destroy(style);
    style=compute(a,set,"*{font-family:serif;font-size:24px;width:2ex;height:3cap;margin-top:1lh;line-height:normal}");
    CHECK(fabs(css_computed_length(style,CSS_WIDTH,0,0)-25.728)<.001);
    CHECK(fabs(css_computed_length(style,CSS_HEIGHT,0,0)-51.408)<.001);
    CHECK(fabs(css_computed_length(style,CSS_MARGIN_TOP,0,0)-33)<.001);
    AsterTextStyle actual; OK(view_fonts_style(set,style,"en",fonts,32,&actual)); CHECK(actual.fonts==fonts && actual.font_count==1 && fonts[0]==0);
    AsterTextLayout *layout; OK(aster_text_layout(text,"hello",5,&actual,&layout));
    CHECK(fabs(aster_text_metrics(layout).height-33)<.001); aster_text_layout_destroy(layout); css_computed_destroy(style);
    style=compute(a,set,"*{font-family:中文;font-size:20px;width:2ex;height:3cap;margin-top:1lh;line-height:normal}");
    CHECK(fabs(css_computed_length(style,CSS_WIDTH,0,0)-21.72)<.001);
    CHECK(fabs(css_computed_length(style,CSS_HEIGHT,0,0)-43.98)<.001);
    CHECK(fabs(css_computed_length(style,CSS_MARGIN_TOP,0,0)-29)<.001); css_computed_destroy(style);
    view_fonts_destroy(set);
}
static void faults(Aster *a,AsterText *text,TestMemory *memory)
{
    ViewFonts *set; OK(view_fonts_create(a,text,&set)); bind(set,0,"serif",true,400,VIEW_FONT_NORMAL,0);
    CssComputed *style=compute(a,set,"*{font-family:STRASSE,serif; font-size:24px}");
    view_fonts_trim_cache(set);size_t baseline=aster_memory_stats(a).live_bytes,reached=0;
    for (size_t fail=1;fail<500;++fail) {
        view_fonts_trim_cache(set); /* Exercise cold parsing, not a warmed cache hit. */
        uint32_t fonts[32]; size_t count=0; memory->fail_at=memory->calls+fail;
        AsterStatus status=view_fonts_select(set,style,fonts,32,&count); bool injected=memory->calls>=memory->fail_at; memory->fail_at=0;
        CHECK(status==(injected ? ASTER_NOMEM : ASTER_OK)); if (injected) CHECK(!count);
        view_fonts_trim_cache(set);CHECK(aster_memory_stats(a).live_bytes==baseline);
        OK(view_fonts_select(set,style,fonts,32,&count)); CHECK(count==1 && fonts[0]==0);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached); printf("CSS font selection recovered failures=%zu\n",reached); css_computed_destroy(style); view_fonts_destroy(set);
    baseline=aster_memory_stats(a).live_bytes; reached=0;
    for (size_t fail=1;fail<500;++fail) {
        OK(view_fonts_create(a,text,&set)); memory->fail_at=memory->calls+fail;
        AsterStatus status=view_fonts_bind(set,1,(AsterStringView){"Straße",7},false,400,VIEW_FONT_NORMAL,0);
        bool injected=memory->calls>=memory->fail_at; memory->fail_at=0;
        CHECK(status==(injected ? ASTER_NOMEM : ASTER_OK));
        if (injected) CHECK(selected(a,set,"*{font-family:STRASSE}")==0);
        bind(set,1,"Straße",false,400,VIEW_FONT_NORMAL,0); CHECK(selected(a,set,"*{font-family:STRASSE}")==1);
        view_fonts_destroy(set); CHECK(aster_memory_stats(a).live_bytes==baseline);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached); printf("CSS font binding recovered failures=%zu\n",reached);
}
int main(int argc,char **argv)
{
    CHECK(argc==2); TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,argv[1]));
    AsterText *text; OK(aster_text_create(a,4096,&text));
    OK(aster_text_add_font(text,"NotoSans-Regular.ttf",NULL)); OK(aster_text_add_font(text,"NotoNaskhArabic-Regular.ttf",NULL));
    OK(aster_text_add_font(text,"NotoSansCJKsc-Regular.otf",NULL));
    behavior(a,text); size_t stable=aster_memory_stats(a).live_bytes;
    for (int i=0;i<100;++i) { behavior(a,text); CHECK(aster_memory_stats(a).live_bytes==stable); }
    faults(a,text,&memory); aster_text_destroy(text); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("Aster CSS font selection and metrics: PASS"); return 0;
}
