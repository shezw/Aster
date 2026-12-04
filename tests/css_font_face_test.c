/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "font_face.h"
#include "test_memory.h"
static CssFontFace parse(Aster *a,const char *body)
{
    char source[4096];int n=snprintf(source,sizeof(source),"@font-face{%s}",body);CHECK(n>0 && (size_t)n<sizeof(source));
    CssSheet *sheet;OK(css_sheet_parse(a,source,(size_t)n,&sheet));CHECK(sheet->rule_count==1);
    CssFontFace f;OK(css_font_face_parse(sheet,0,&f));css_sheet_destroy(sheet);return f;
}
static void behavior(Aster *a)
{
    CssFontFace f=parse(a,"font-family:Aster Icons;src:local('AsterIcons-Regular'),url(icons.ttf) format(truetype),url('icons.otf') format('opentype') tech(features-opentype);font-weight:300 700;font-style:oblique -10deg 20deg;unicode-range:U+E000-E0FF,U+1F??;font-display:swap");
    CHECK(f.valid && !strcmp(html_string(&f.family),"Aster Icons") && f.source_count==(MCU_OPTIMIZE?2u:3u));
    CHECK(f.sources[0].local && !strcmp(html_string(&f.sources[0].value),"AsterIcons-Regular"));
    CHECK(!f.sources[1].local && !strcmp(html_string(&f.sources[1].value),"icons.ttf"));
    CHECK(f.weight[0]==300 && f.weight[1]==700 && f.style==CSS_FACE_OBLIQUE && f.angle[0]== -10 && f.angle[1]==20);
    CHECK(f.display==CSS_FONT_SWAP && f.range_count==2 && f.ranges[0].first==0xe000 && f.ranges[0].last==0xe0ff && f.ranges[1].last==0x1fff);
    css_font_face_destroy(&f);
    f=parse(a,"font-family:initial Aster;src:url(x.ttf);font-style:italic;font-style:oblique 0");
    CHECK(f.valid && !strcmp(html_string(&f.family),"initial Aster") && f.style==CSS_FACE_ITALIC);css_font_face_destroy(&f);
    f=parse(a,"font-family:Aster serif;src:url(x.ttf)");CHECK(f.valid && !strcmp(html_string(&f.family),"Aster serif"));css_font_face_destroy(&f);
    const char *invalid[]={"src:url(x.ttf)","font-family:Aster", "font-family:serif;src:url(x.ttf)",
        "font-family:inherit;src:url(x.ttf)","font-family:'bad' name;src:url(x.ttf)","font-family:ok!important;src:url(x.ttf)",
        "font-family:ok;src:url(x.ttf) tech(variations)",
        "font-family:ok;src:local(serif)","font-family:a,b;src:url(x.ttf)","font-family:a;src:url(x.ttf) format('TrueType')"};
    for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);++i){f=parse(a,invalid[i]);CHECK(!f.valid);css_font_face_destroy(&f);}
    f=parse(a,"font-family:Icons;src:url(x.woff2) format('woff2'),url(y.woff2) format(WOFF2),url(z.otf) format(opentype)");
    CHECK(f.valid && f.source_count==(WOFF2_ENABLE?3u:1u));
    CHECK(!strcmp(html_string(&f.sources[0].value),WOFF2_ENABLE?"x.woff2":"z.otf"));
    css_font_face_destroy(&f);
    f=parse(a,"font-family:'serif';src:bad(),url(x.ttf) format(TrueType),url(x.otf) format(opentype) format(opentype),url(x.ttf) tech(features-opentype,unknown),url(y.otf)");
    CHECK(f.valid && f.source_count==2 && !strcmp(html_string(&f.sources[1].value),"y.otf"));css_font_face_destroy(&f);
    f=parse(a,"font-family:good;src:url(good.ttf);src:url(new.woff) format(woff);src:bad();font-family:bad,other;unicode-range:U+41;unicode-range:U+1234567;unicode-range:U+??????;unicode-range:U+10FFFF-10FFFE;unicode-range:U+42,;font-weight:700;font-weight:bolder;font-weight:900 200;font-style:italic;font-style:oblique 91deg;font-display:optional;font-display:unknown");
    CHECK(f.valid && !strcmp(html_string(&f.family),"good") && f.source_count==1 && !strcmp(html_string(&f.sources[0].value),"good.ttf"));
    CHECK(f.range_count==1 && f.ranges[0].first==0x41 && f.weight[0]==700 && f.style==CSS_FACE_ITALIC && f.display==CSS_FONT_OPTIONAL);css_font_face_destroy(&f);
    f=parse(a,"font-family:'A\\73 ter';src:url('first.ttf');src:url('last.otf');font-style:oblique .125turn;font-stretch:75% 125%;unicode-range:u+0-10ffff");
    CHECK(f.valid && !strcmp(html_string(&f.family),"Aster") && !strcmp(html_string(&f.sources[0].value),"last.otf"));
    CHECK(f.angle[0]==45 && f.stretch[0]==75 && f.stretch[1]==125 && f.ranges[0].last==0x10ffff);css_font_face_destroy(&f);
}
static void failures(Aster *a,TestMemory *m)
{
    const char *source="@font-face{font-family:'Aster Icons';src:local('Aster Icons Regular'),url(x.ttf),url(y.otf);unicode-range:U+41,U+E000-E0FF}";
    CssSheet *sheet;OK(css_sheet_parse(a,source,strlen(source),&sheet));size_t base=m->bytes,required=0;
    for(size_t fail=1;fail<500;++fail){
        CssFontFace f;m->fail_at=m->calls+fail;AsterStatus s=css_font_face_parse(sheet,0,&f);
        bool injected=m->calls>=m->fail_at;m->fail_at=0;
        CHECK(s==(injected?ASTER_NOMEM:ASTER_OK));if(injected)CHECK(!f.valid && !f.sources && !f.family.data && !f.ranges);
        css_font_face_destroy(&f);CHECK(m->bytes==base);
        if(!injected){required=fail-1;break;}
    }
    CHECK(required);printf("font descriptor recovered allocation failures=%zu\n",required);css_sheet_destroy(sheet);
}
int main(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=m.bytes;
    behavior(a);failures(a,&m);CHECK(m.bytes==base);
    for(int i=0;i<100;++i){behavior(a);CHECK(m.bytes==base);}
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);puts("Aster CSS font descriptors: PASS");return 0;
}
