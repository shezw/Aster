/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "icon_fixture.h"
#include "view_internal.h"
#include "test_memory.h"
#include <math.h>
typedef struct {AsterDocument *document;AsterView *view;} Page;
static AsterNode *find(Page *p,const char *id)
{for(AsterNode *n=p->document->nodes;n;n=n->all_next){AsterStringView v=aster_node_attribute(n,"id",NULL);if(v.length==strlen(id) && !memcmp(v.data,id,v.length))return n;}return NULL;}
static Page create(Aster *a,AsterBackend backend,const char *css,const char *body)
{
    Page p={0};OK(aster_document_create(a,&p.document));AsterHTMLParser *parser;
    OK(aster_html_parser_create(p.document,NULL,NULL,&parser));const char *head="<!doctype html><style>body{margin:0}span{display:inline-block;font-size:40px}";
    OK(aster_html_parser_feed(parser,head,strlen(head),false));OK(aster_html_parser_feed(parser,css,strlen(css),false));
    OK(aster_html_parser_feed(parser,"</style>",8,false));OK(aster_html_parser_feed(parser,body,strlen(body),true));OK(aster_html_parser_destroy(parser));
    AsterViewFont host={.path="NotoSans-Regular.ttf",.family="serif",.generic=true};AsterViewConfig config;aster_view_config_init(&config);
    config.backend=backend;config.width=320;config.height=180;config.fonts=&host;config.font_count=1;OK(aster_view_create(p.document,&config,&p.view));return p;
}
static double width(Page *p,const char *id)
{AsterRect r;OK(aster_view_node_rect(p->view,find(p,id),&r));return r.width;}
static void count(Page *p,size_t expected)
{OK(aster_view_update(p->view));size_t n=aster_text_font_count(p->view->text);if(n!=expected)fprintf(stderr,"fonts=%zu expected=%zu\n",n,expected);CHECK(n==expected);}
static void close_page(Aster *a,Page *p,size_t baseline)
{OK(aster_document_destroy(p->document));CHECK(aster_memory_stats(a).live_bytes==baseline);}
static void demand(Aster *a,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(a).live_bytes;
    Page p=create(a,backend,
        "@font-face{font-family:Empty;src:url(AsterIcons.ttf)}@font-face{font-family:Hidden;src:url(AsterIcons.otf)}"
        "@font-face{font-family:Later;src:url(AsterIcons.ttf)}",
        "<div style='font-family:Empty'></div><span style='font-family:Empty;font-size:0'>home</span><span id=hidden style='font-family:Hidden;display:none'>home</span>"
        "<span id=fallback style='font-family:serif,Later'>home</span>");
    count(&p,1);CHECK(width(&p,"fallback")>90);OK(aster_node_set_attribute(find(&p,"hidden"),"style","font-family:Hidden",18));
    CHECK(width(&p,"hidden")==ICON_HOME_WIDTH_40);count(&p,2);close_page(a,&p,baseline);
    p=create(a,backend,
        "@font-face{font-family:Split;src:url(AsterIcons.ttf);unicode-range:U+61-7A}"
        "@font-face{font-family:Split;src:url(AsterIcons.otf);unicode-range:U+E000-E002}"
        "@font-face{font-family:Split;src:url(NotoSans-Regular.ttf);unicode-range:U+4E00-9FFF}",
        "<span id=icon style='font-family:Split'>home</span>");
    CHECK(width(&p,"icon")==ICON_HOME_WIDTH_40);count(&p,2);
    OK(aster_node_set_data(aster_node_first_child(find(&p,"icon")),"\xee\x80\x80",3));CHECK(width(&p,"icon")==40);count(&p,3);close_page(a,&p,baseline);
    p=create(a,backend,
        "@font-face{font-family:First;src:url(AsterIcons.ttf)}@font-face{font-family:Later;src:url(AsterIcons.otf)}",
        "<span id=icon style='font-family:First,Later'>home</span>");CHECK(width(&p,"icon")==ICON_HOME_WIDTH_40);count(&p,2);close_page(a,&p,baseline);
    p=create(a,backend,
        "@font-face{font-family:Base;src:url(NotoSans-Regular.ttf)}"
        "@font-face{font-family:Marks;src:url(AsterIcons.otf);unicode-range:U+300-36F}span{display:inline}",
        "<div><span style='font-family:Base'>e</span><span style='font-family:Marks'>&#x301;</span></div>");
    count(&p,2);close_page(a,&p,baseline);
    /* A later face that lacks the requested glyph must not prevent an earlier
     * matching face from supplying it. */
    p=create(a,backend,
        "@font-face{font-family:MissingGlyph;src:url(NotoSans-Regular.ttf)}"
        "@font-face{font-family:MissingGlyph;src:url(AsterIcons.ttf)}",
        "<span id=icon style='font-family:MissingGlyph'>A</span>");CHECK(width(&p,"icon")>20);count(&p,3);close_page(a,&p,baseline);
}
static void partitioned(Aster *a,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(a).live_bytes;HtmlBuffer css={0};
    for(unsigned i=0;i<64;++i){char rule[160];int n=snprintf(rule,sizeof(rule),
        "@font-face{font-family:Partitioned;src:url(AsterIcons.ttf);unicode-range:U+%X}",0xe000+i);
        CHECK(n>0 && (size_t)n<sizeof(rule));CHECK(html_buffer_append(a,&css,rule,(size_t)n));}
    Page p=create(a,backend,html_string(&css),"<span id=icon style='font-family:Partitioned'>&#xE001;</span>");
    html_buffer_free(a,&css);CHECK(width(&p,"icon")==40);count(&p,2);
    printf("64 font partitions, one used: registered=%zu live=%zu\n",aster_text_font_count(p.view->text),aster_memory_stats(a).live_bytes);
    close_page(a,&p,baseline);
}
static void metrics(Aster *a,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(a).live_bytes;const char *css="@font-face{font-family:Metric;src:url(AsterIcons.ttf)}";
    Page p=create(a,backend,css,"<span id=metric style='font-family:Metric;width:10ch'></span>");
    CHECK(width(&p,"metric")==200);count(&p,2);close_page(a,&p,baseline);
    p=create(a,backend,css,"<div style='font-family:Metric;font-size:40px'><span id=metric style='font-size:2ex;width:1em'></span></div>");
    CHECK(width(&p,"metric")==40);count(&p,2);close_page(a,&p,baseline);
    p=create(a,backend,"@font-face{font-family:Metric;src:url(AsterIcons.ttf)}html{font-family:Metric;font-size:40px}",
        "<span id=metric style='width:1rlh'></span>");CHECK(width(&p,"metric")==40);count(&p,2);close_page(a,&p,baseline);
    p=create(a,backend,css,"<span id=metric style='font-family:Metric;--step:3ch;width:calc(var(--step)*2)'></span>");
    CHECK(width(&p,"metric")==120);count(&p,2);close_page(a,&p,baseline);
    p=create(a,backend,css,"<div style='font-family:Metric;font-size:40px'><span id=metric style='font-family:serif;font-size:16px;line-height:2lh'></span></div>");
    /* Style-only DOM reads must demand parent metrics without relying on a
     * later layout pass to discover the parent's font from its line strut. */
    OK(p.document->view_flush(p.view,false));const CssComputed *computed;
    OK(css_document_style_get(p.view->styles,find(&p,"metric"),&computed));
    if(computed->used_line_height!=80)fprintf(stderr,"computed parent lh=%g expected=80\n",computed->used_line_height);
    CHECK(computed->used_line_height==80);count(&p,2);close_page(a,&p,baseline);
    p=create(a,backend,css,"<span id=metric style='display:none;font-family:Metric;width:10ch'></span>");
    OK(p.document->view_flush(p.view,false));OK(css_document_style_get(p.view->styles,find(&p,"metric"),&computed));
    CHECK(css_computed_length(computed,CSS_WIDTH,0,0)==200);count(&p,2);close_page(a,&p,baseline);
    p=create(a,backend,"@font-face{font-family:Pua;src:url(AsterIcons.ttf);unicode-range:U+E000-E002}",
        "<span id=metric style='font-family:Pua;width:10ch'></span><span id=icon style='font-family:Pua'>&#xE000;</span>");
    CHECK(fabs(width(&p,"metric")-228.8)<.01);CHECK(width(&p,"icon")==40);count(&p,2);close_page(a,&p,baseline);
}
static void controls(Aster *a,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(a).live_bytes;
    Page p=create(a,backend,
        "@font-face{font-family:InputIcon;src:url(AsterIcons.ttf);unicode-range:U+E000}"
        "@font-face{font-family:AreaIcon;src:url(AsterIcons.ttf);unicode-range:U+E000}"
        "@font-face{font-family:SelectIcon;src:url(AsterIcons.ttf);unicode-range:U+E000}"
        "@font-face{font-family:ImageIcon;src:url(AsterIcons.ttf);unicode-range:U+E000}",
        "<input style='font-family:InputIcon' placeholder='&#xE000;'><textarea style='font-family:AreaIcon'>&#xE000;</textarea>"
        "<select style='font-family:SelectIcon;width:100px'><option>&#xE000;</option></select><img alt='&#xE000;' style='font-family:ImageIcon'>");
    count(&p,5);close_page(a,&p,baseline);
    p=create(a,backend,"@font-face{font-family:Secret;src:url(AsterIcons.ttf);unicode-range:U+61-7A}",
        "<input type=password value=home style='font-family:Secret'>");count(&p,1);close_page(a,&p,baseline);
}
static void failures(Aster *a,TestMemory *memory,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(a).live_bytes;
    for(unsigned style_only=0;style_only<2;++style_only){size_t required=0;
    for(size_t offset=0;!offset || offset<=required;++offset){
        Page p=create(a,backend,"@font-face{font-family:Metric;src:url(AsterIcons.ttf)}",
            "<div style='font-family:Metric;font-size:40px'><span id=metric style='font-size:2ex;width:10ch'>home</span></div>");
        size_t begin=memory->calls;if(offset)memory->fail_at=begin+offset;
        AsterStatus status=style_only?p.document->view_flush(p.view,false):aster_view_update(p.view);
        bool injected=offset && memory->calls>=memory->fail_at;memory->fail_at=0;
        if(!offset)required=memory->calls-begin;
        CHECK(status==ASTER_OK || (injected && status==ASTER_NOMEM));
        if(style_only){OK(p.document->view_flush(p.view,false));const CssComputed *computed;
            OK(css_document_style_get(p.view->styles,find(&p,"metric"),&computed));
            CHECK(css_computed_length(computed,CSS_WIDTH,0,0)==200);}
        double actual=width(&p,"metric");
        if(actual!=200)fprintf(stderr,"demand fail offset=%zu status=%d width=%g fonts=%zu\n",offset,status,actual,aster_text_font_count(p.view->text));CHECK(actual==200);
        close_page(a,&p,baseline);
    }
    printf("font demand/metric convergence style_only=%u allocation failures recovered=%zu\n",style_only,required);
    }
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    demand(a,backend);partitioned(a,backend);metrics(a,backend);controls(a,backend);failures(a,&m,backend);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS font demand: render tree, ranges, fallback coverage, cross-span graphemes, CSS metric dependencies and controls");return 0;
}
