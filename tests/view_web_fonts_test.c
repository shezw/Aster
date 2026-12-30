/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "icon_fixture.h"
#include "view_internal.h"
#include "test_memory.h"
#include <math.h>
static size_t fault_offset;
static const char css[]=
    "@font-face{font-family:Icons;src:local('Missing'),url(missing.ttf),url(invalid.png),url(AsterIcons.ttf) format(truetype)}"
    "@font-face{font-family:Cff;src:url(AsterIcons.otf) format(opentype)}"
    "@font-face{font-family:Unused;src:url(AsterIcons.ttf)}"
    "@font-face{font-family:Split;src:url(AsterIcons.ttf);unicode-range:U+E000}"
    "@font-face{font-family:Split;src:url(AsterIcons.otf);unicode-range:U+E001-E002}"
    "@media(min-width:400px){@font-face{font-family:Wide;src:url(AsterIcons.otf)}}"
    "@supports(display:made-up-layout){@font-face{font-family:Hidden;src:url(AsterIcons.otf)}}"
    "body{margin:0}span{display:inline-block;font-size:40px;line-height:40px}"
    "#ttf{font-family:Icons}#otf{font-family:Cff}#split{font-family:Split}#wide{font-family:Wide}";
static AsterNode *find(AsterDocument *d,const char *id)
{for(AsterNode *n=d->nodes;n;n=n->all_next){AsterStringView value=aster_node_attribute(n,"id",NULL);if(value.length==strlen(id) && !memcmp(value.data,id,value.length))return n;}return NULL;}
static AsterDocument *document(Aster *a)
{
    AsterDocument *d;OK(aster_document_create(a,&d));AsterHTMLParser *parser;OK(aster_html_parser_create(d,NULL,NULL,&parser));
    const char *head="<!doctype html><style id=fonts>";
    const char *tail="</style><span id=ttf>home</span><span id=otf>&#xE000;</span><span id=split>&#xE000;&#xE001;</span><span id=wide>home</span>";
    OK(aster_html_parser_feed(parser,head,strlen(head),false));OK(aster_html_parser_feed(parser,css,strlen(css),false));
    OK(aster_html_parser_feed(parser,tail,strlen(tail),true));OK(aster_html_parser_destroy(parser));return d;
}
static AsterView *view(AsterDocument *d,AsterBackend backend)
{
    AsterViewFont font={.path="NotoSans-Regular.ttf"};AsterViewConfig config;
    aster_view_config_init(&config);config.backend=backend;config.width=320;config.height=180;config.fonts=&font;config.font_count=1;
    AsterView *v;OK(aster_view_create(d,&config,&v));return v;
}
static void geometry(AsterView *v)
{
    AsterRect ttf,otf,split,wide;OK(aster_view_node_rect(v,find(v->document,"ttf"),&ttf));
    OK(aster_view_node_rect(v,find(v->document,"otf"),&otf));OK(aster_view_node_rect(v,find(v->document,"split"),&split));
    OK(aster_view_node_rect(v,find(v->document,"wide"),&wide));
    if(!(ttf.width==ICON_HOME_WIDTH_40 && otf.width==40 && split.width==80 && wide.width>90))fprintf(stderr,"fault=%zu widths=%g,%g,%g,%g fonts=%zu\n",fault_offset,ttf.width,otf.width,split.width,wide.width,aster_text_font_count(v->text));
    CHECK(ttf.width==ICON_HOME_WIDTH_40 && otf.width==40 && split.width==80 && wide.width>90);
    CHECK(aster_text_font_count(v->text)==5); /* host + Icons/Cff + two Split faces; unused rules stay unloaded */
}
static void unavailable_remote(Aster *a,AsterBackend backend)
{
    const char *modes[]={"auto","swap","block","fallback","optional"};
    for(size_t mode=0;mode<sizeof(modes)/sizeof(*modes);++mode)for(unsigned remote=0;remote<2;++remote){
    size_t baseline=aster_memory_stats(a).live_bytes;AsterDocument *d=document(a);
    AsterNode *style=aster_node_first_child(find(d,"fonts"));HtmlBuffer all={0};
    CHECK(html_buffer_append(a,&all,css,strlen(css)));
    char rule[256];CHECK(snprintf(rule,sizeof(rule),"@font-face{font-family:Icons;src:%surl(AsterIcons.ttf);font-display:%s}",
        remote?"url(https://unavailable.invalid/font.ttf),":"",modes[mode])<(int)sizeof(rule));
    CHECK(html_buffer_append(a,&all,rule,strlen(rule)));OK(aster_node_set_data(style,html_string(&all),all.length));html_buffer_free(a,&all);
    AsterView *v=view(d,backend);
    /* Both NET-off and NET-on without an installed transport take the
     * unavailable-source path. Completion can be deferred to the event loop. */
    if(remote)for(unsigned i=0;i<10;++i){OK(aster_view_update(v));OK(aster_pump(a,100,NULL));}
    AsterRect rect;OK(aster_view_node_rect(v,find(d,"ttf"),&rect));CHECK(rect.width==ICON_HOME_WIDTH_40);
    CHECK(!a->resource_loads && !a->timers);
    for(size_t i=0;i<v->count;++i)for(ViewParagraph *p=v->nodes[i].paragraphs;p;p=p->next)
        for(size_t j=0;j<aster_text_metrics(p->layout).glyphs;++j)CHECK(!aster_text_glyphs(p->layout)[j].invisible);
    OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
}
static void lifecycle(Aster *a,TestMemory *memory,AsterBackend backend)
{
    size_t mounted=aster_memory_stats(a).live_bytes;uint32_t *pixels=calloc(320*180,4);CHECK(pixels);
    AsterDocument *d=document(a);AsterView *v=view(d,backend);geometry(v);
    OK(aster_view_render(v,(AsterDrawTarget){pixels,320,180,320}));size_t ink=0;
    for(size_t i=0;i<320*180;++i)ink+=pixels[i]!=0xffffffff;CHECK(ink>500);
    size_t stable=aster_memory_stats(a).live_bytes,calls=0;
    for(unsigned i=0;i<=100;++i){
        AsterNode *style=find(d,"fonts"),*text=aster_node_first_child(style);CHECK(text);
        OK(aster_node_set_data(text,"",0));OK(aster_view_update(v));CHECK(aster_text_font_count(v->text)==1);
        OK(aster_node_set_data(text,css,strlen(css)));geometry(v);
        OK(aster_view_render(v,(AsterDrawTarget){pixels,320,180,320}));
        if(!i)stable=aster_memory_stats(a).live_bytes;else CHECK(aster_memory_stats(a).live_bytes==stable);
    }
    calls=memory->calls;
    for(unsigned i=0;i<20;++i)OK(aster_view_update(v));CHECK(memory->calls==calls);
    printf("font-face backend=%d live=%zu peak=%zu\n",backend,stable,aster_memory_stats(a).peak_bytes);
    OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==mounted);free(pixels);
}
static void matching(Aster *a,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(a).live_bytes;AsterDocument *d=document(a);AsterView *v=view(d,backend);geometry(v);
    for(unsigned i=0;i<20;++i){
        OK(aster_view_resize(v,480,180));AsterRect rect;OK(aster_view_node_rect(v,find(d,"wide"),&rect));
        CHECK(rect.width==ICON_HOME_WIDTH_40 && aster_text_font_count(v->text)==6);
        OK(aster_view_resize(v,320,180));geometry(v);
    }
    /* Same family/style: later rules win; a different weight changes which
     * actual outline font is used. The host Latin font has no home ligature. */
    const char *changes[]={
        "@font-face{font-family:Icons;src:url(NotoSans-Regular.ttf)}",
        "@font-face{font-family:Icons;src:url(NotoSans-Regular.ttf);font-weight:500}#ttf{font-weight:500}",
        "@font-face{font-family:Icons;src:url(NotoSans-Regular.ttf);font-weight:500}#ttf{font-weight:400}",
        "@font-face{font-family:Icons;src:url(NotoSans-Regular.ttf);font-style:italic}#ttf{font-style:italic}",
        "@font-face{font-family:Icons;src:url(NotoSans-Regular.ttf);font-style:italic}#ttf{font-style:normal}",
    };
    AsterNode *style=aster_node_first_child(find(d,"fonts"));
    for(unsigned i=0;i<sizeof(changes)/sizeof(*changes);++i){HtmlBuffer all={0};
        CHECK(html_buffer_append(a,&all,css,strlen(css)));CHECK(html_buffer_append(a,&all,changes[i],strlen(changes[i])));
        OK(aster_node_set_data(style,html_string(&all),all.length));html_buffer_free(a,&all);
        AsterRect rect;OK(aster_view_node_rect(v,find(d,"ttf"),&rect));CHECK(i==2 || i==4?rect.width==ICON_HOME_WIDTH_40:rect.width>90);
    }
    OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
}
static void faults(Aster *a,TestMemory *memory,AsterBackend backend)
{
    size_t required=0,mounted=aster_memory_stats(a).live_bytes;
    for(size_t offset=0;!offset || offset<=required;++offset){
        fault_offset=offset;AsterDocument *d=document(a);AsterView *v=view(d,backend);size_t start=memory->calls;
        if(offset)memory->fail_at=start+offset;
        AsterStatus status=aster_view_update(v);bool injected=offset && memory->calls>=memory->fail_at;memory->fail_at=0;
        if(!offset)required=memory->calls-start;
        CHECK(status==ASTER_OK || (injected && status==ASTER_NOMEM));geometry(v);
        OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==mounted);
    }
    printf("font-face update allocation failures recovered=%zu\n",required);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    unavailable_remote(a,backend);lifecycle(a,&memory,backend);matching(a,backend);faults(a,&memory,backend);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("Aster application font-face: PASS");return 0;
}
