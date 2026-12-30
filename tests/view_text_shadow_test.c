/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "test_memory.h"
#include <math.h>
enum {W=240,H=180};
static uint64_t now=1;
static uint64_t clock_ns(void *unused){(void)unused;return now;}
static AsterView *create(Aster *a,AsterBackend backend,const char *style,const char *body,AsterDocument **out)
{
    char source[8192];int n=snprintf(source,sizeof(source),"<!doctype html><meta charset=utf-8><style>html{scrollbar-width:none}body{margin:0;font-family:Test;font-size:24px;line-height:36px}div{position:absolute;left:20px;top:20px}button,input,textarea,select{font-family:Test;font-size:24px;line-height:36px;border:1px solid gray;background:white}%s</style>%s",style,body);
    CHECK(n>0&&(size_t)n<sizeof(source));OK(aster_document_create(a,out));AsterHTMLParser *parser;
    OK(aster_html_parser_create(*out,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,source,(size_t)n,true));OK(aster_html_parser_destroy(parser));
    AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"},{.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"},{.path="NotoSansCJKsc-Regular.otf",.family="CJK"}};
    AsterViewConfig config;aster_view_config_init(&config);config.width=W;config.height=H;config.backend=backend;config.fonts=fonts;config.font_count=3;
    AsterView *v;OK(aster_view_create(*out,&config,&v));return v;
}
static void render(AsterView *v,uint32_t *pixels)
{OK(aster_view_render(v,(AsterDrawTarget){pixels,W,H,W}));}
static unsigned ink(const uint32_t *pixels)
{unsigned n=0;for(unsigned i=0;i<W*H;++i)n+=pixels[i]!=0xffffffff;return n;}
static void equal(const uint32_t *a,const uint32_t *b)
{unsigned bad=0,maximum=0;for(unsigned i=0;i<W*H;++i)for(unsigned s=0;s<32;s+=8){unsigned delta=(unsigned)abs((int)((a[i]>>s)&255)-(int)((b[i]>>s)&255));if(delta>2)++bad;if(delta>maximum)maximum=delta;}
 if(bad)fprintf(stderr,"text shadow image differences=%u maximum=%u\n",bad,maximum);CHECK(!bad);}
static void equivalent(Aster *a,AsterBackend backend,const char *left,const char *right,const char *body)
{
    AsterDocument *doc;uint32_t shadow[W*H],text[W*H];AsterView *v=create(a,backend,left,body,&doc);render(v,shadow);CHECK(ink(shadow)>20);OK(aster_document_destroy(doc));
    v=create(a,backend,right,body,&doc);render(v,text);equal(shadow,text);OK(aster_document_destroy(doc));
}
static void semantics(Aster *a,AsterBackend backend)
{
    const char *text="<div>office e&#x301; العربية 你好</div>";
    equivalent(a,backend,"div{color:transparent;text-shadow:10px 6px red}","div{color:red;left:30px;top:26px}",text);
    equivalent(a,backend,"div{color:transparent;left:-200px;text-shadow:220px 0 red}","div{color:red}","<div>outside</div>");
    equivalent(a,backend,"div{color:transparent;text-shadow:0 0 red}","div{color:red}","<div>wrap<br>e&#x301; العربية<br>你好</div>");
    equivalent(a,backend,"div{color:transparent;text-shadow:0 0 red;transform:rotate(12deg);opacity:.5}","div{color:red;transform:rotate(12deg);opacity:.5}","<div>transform</div>");
    equivalent(a,backend,"div{color:transparent;text-shadow:0 0 red}span{position:relative;left:8px;top:5px}","div{color:red}span{position:relative;left:8px;top:5px}","<div>one <span>two</span></div>");
    equivalent(a,backend,"button,input,textarea,select{color:transparent;text-shadow:0 0 red}","button,input,textarea,select{color:red}","<button>Button</button><input value=Input><textarea>Text</textarea><select><option>Choice</option></select>");
    /* Same visible caster pixels with or without the extra distant text. The
     * second line is deliberately beyond the finite blur support. */
    equivalent(a,backend,"div{color:transparent;text-shadow:3px 2px 6px red}span{position:relative;left:10000px}","div{color:transparent;text-shadow:3px 2px 6px red}span{visibility:hidden}","<div>visible<br><span>distant</span></div>");
}
static void layers(Aster *a,AsterBackend backend)
{
    /* Independent source-over arithmetic, including antialiased glyph edges:
     * first listed red shadow is above blue, neither knocks out the glyph. */
    uint32_t plain[W*H],actual[W*H],expected[W*H];AsterDocument *doc;
    AsterView *v=create(a,backend,"div{color:black}","<div>Layers e&#x301;</div>",&doc);render(v,plain);OK(aster_document_destroy(doc));
    v=create(a,backend,"div{color:transparent;text-shadow:0 0 red,0 0 blue}","<div>Layers e&#x301;</div>",&doc);render(v,actual);OK(aster_document_destroy(doc));
    for(unsigned i=0;i<W*H;++i){unsigned inverse=plain[i]&255,alpha=255-inverse;
        unsigned red=alpha+(inverse*inverse+127)/255,green=(inverse*inverse+127)/255;
        expected[i]=0xff000000|(red<<16)|(green<<8)|inverse;
    }
    equal(actual,expected);
}
static void lifetime(Aster *a,TestMemory *m,AsterBackend backend)
{
    size_t base=m->bytes;uint32_t p[W*H],reference[W*H];
    for(unsigned cycle=0;cycle<20;++cycle){AsterDocument *doc;AsterView *v=create(a,backend,"div{color:transparent;text-shadow:2px 3px 6px red,-4px -2px 3px blue}","<div id=target>Shadow العربية</div>",&doc);
        render(v,p);CHECK(ink(p)>100);memcpy(reference,p,sizeof(p));size_t stable=m->bytes,calls=m->calls;
        for(unsigned frame=0;frame<10;++frame){OK(aster_view_update(v));CHECK(m->calls==calls);render(v,p);CHECK(m->bytes==stable);calls=m->calls;equal(p,reference);}
        if(!cycle){
            uint64_t revision=css_document_geometry_revision(v->styles);AsterNode *element=NULL;
            for(AsterNode *n=doc->nodes;n;n=n->all_next){AsterStringView id=aster_node_attribute(n,"id",NULL);if(id.data&&!strcmp(id.data,"target"))element=n;}
            CHECK(element);const char style[]="text-shadow:4px 0 2px green";OK(aster_node_set_attribute(element,"style",style,sizeof(style)-1));render(v,p);
            CHECK(css_document_geometry_revision(v->styles)==revision&&memcmp(p,reference,sizeof(p)));
            OK(aster_node_set_attribute(element,"style","",0));render(v,p);equal(p,reference);
            v->paint_dirty=true;calls=m->calls;render(v,p);size_t positions=m->calls-calls;CHECK(positions>5&&positions<5000);
            for(size_t failure=1;failure<=positions;++failure){v->paint_dirty=true;m->fail_at=m->calls+failure;
                AsterStatus status=aster_view_render(v,(AsterDrawTarget){p,W,H,W});bool injected=m->calls>=m->fail_at;m->fail_at=0;
                CHECK(status==ASTER_OK||(injected&&status==ASTER_NOMEM));render(v,p);equal(p,reference);
            }
            printf("text shadow paint OOM positions=%zu\n",positions);
        }
        OK(aster_document_destroy(doc));CHECK(m->bytes==base);
    }
}
static void animation(Aster *a,AsterBackend backend)
{
    AsterDocument *doc;AsterView *v=create(a,backend,"@keyframes ink{from{color:rgba(255,0,0,0)}to{color:blue}}div{animation:ink 1s linear both;text-shadow:10px 2px 4px}","<div>moving color</div>",&doc);
    uint32_t p[W*H];render(v,p);CHECK(!ink(p)&&v->text_shadow_draws);struct ViewTextShadowDraw *record=v->text_shadow_draws;ViewNode *nodes=v->nodes;
    now+=500000000;render(v,p);CHECK(ink(p)>20&&record==v->text_shadow_draws&&nodes==v->nodes);
    now+=500000000;render(v,p);CHECK(record==v->text_shadow_draws&&nodes==v->nodes);OK(aster_document_destroy(doc));
}
int main(int argc,char **argv)
{
    CHECK(argc==3);(void)test_instance;TestMemory m={0};AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();config.platform.context=&m;config.platform.allocate=test_allocate;config.platform.deallocate=test_free;config.platform.now_ns=clock_ns;
    Aster *a;OK(aster_create(&config,&a));OK(aster_mount(a,argv[1]));size_t base=m.bytes;AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    semantics(a,backend);layers(a,backend);CHECK(m.bytes==base);lifetime(a,&m,backend);animation(a,backend);CHECK(m.bytes==base);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    puts("PASS text shadow offsets, inheritance, transparent source, offscreen caster, controls, bounded clip, geometry, lifecycle, OOM, currentColor animation");return 0;
}
