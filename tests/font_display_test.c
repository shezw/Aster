/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "icon_fixture.h"
#include "view_internal.h"
#include "control.h"
#include "net.h"
#include "test_memory.h"
#include <time.h>
#include <unistd.h>
typedef struct {TestMemory memory;uint64_t now;} Host;
typedef struct {AsterDocument *document;AsterView *view;AsterNode *icon,*style;} Page;
static const char *base,*gates;
static uint64_t now(void *p){return ((Host *)p)->now;}
static AsterNode *find(AsterDocument *d,const char *id)
{for(AsterNode *n=d->nodes;n;n=n->all_next){AsterStringView v=aster_node_attribute(n,"id",NULL);if(v.length==strlen(id) && !memcmp(v.data,id,v.length))return n;}return NULL;}
static Page page(Aster *a,AsterBackend backend,const char *css,const char *body)
{
    Page p={0};OK(aster_document_create(a,&p.document));AsterHTMLParser *parser;
    OK(aster_html_parser_create(p.document,NULL,NULL,&parser));
    const char *head="<!doctype html><style id=faces>body{margin:0;color:black;background-color:white}span{display:inline-block;font-size:40px;font-family:Remote}";
    OK(aster_html_parser_feed(parser,head,strlen(head),false));OK(aster_html_parser_feed(parser,css,strlen(css),false));
    OK(aster_html_parser_feed(parser,"</style>",8,false));OK(aster_html_parser_feed(parser,body,strlen(body),true));OK(aster_html_parser_destroy(parser));
    p.icon=find(p.document,"icon");p.style=aster_node_first_child(find(p.document,"faces"));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="serif",.generic=true};AsterViewConfig config;aster_view_config_init(&config);
    config.backend=backend;config.width=320;config.height=180;config.fonts=&font;config.font_count=1;
    OK(aster_view_create(p.document,&config,&p.view));return p;
}
static void rule(char *out,size_t capacity,const char *display,const char *token,const char *extra)
{
    int n=snprintf(out,capacity,"@font-face{font-family:Remote;src:url('%s/font.ttf?%s');font-display:%s;%s}",base,token,display,extra?extra:"");
    CHECK(n>0 && (size_t)n<capacity);
}
static void gate(const char *prefix,const char *token)
{char path[1024];CHECK(snprintf(path,sizeof(path),"%s/%s-%s",gates,prefix,token)<(int)sizeof(path));FILE *f=fopen(path,"wb");CHECK(f);CHECK(!fclose(f));}
static void received(Aster *a,const char *token)
{
    char path[1024];CHECK(snprintf(path,sizeof(path),"%s/seen-%s",gates,token)<(int)sizeof(path));
    uint64_t deadline=aster_posix_platform().now_ns(NULL)+UINT64_C(5000000000);
    while(access(path,F_OK)){++((Host *)a->config.platform.context)->now;OK(aster_pump(a,100,NULL));CHECK(aster_posix_platform().now_ns(NULL)<deadline);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);}
}
static void idle(Aster *a)
{
    uint64_t deadline=aster_posix_platform().now_ns(NULL)+UINT64_C(5000000000);
    while(a->resource_loads){++((Host *)a->config.platform.context)->now;OK(aster_pump(a,100,NULL));CHECK(aster_posix_platform().now_ns(NULL)<deadline);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);}
}
static double width(Page *p)
{AsterRect r;OK(aster_view_node_rect(p->view,p->icon,&r));return r.width;}
static size_t ink(Page *p)
{
    uint32_t *pixels=malloc(320*180*4);CHECK(pixels);
    OK(aster_view_render(p->view,(AsterDrawTarget){pixels,320,180,320}));
    size_t count=0;for(size_t i=0;i<320*180;++i)if(pixels[i]!=UINT32_C(0xffffffff))++count;
    free(pixels);return count;
}
static void close_page(Aster *a,Page *p,size_t baseline)
{OK(aster_document_destroy(p->document));CHECK(!a->resource_loads && !a->timers);CHECK(aster_memory_stats(a).live_bytes==baseline);}
static void advance(Aster *a,Host *h,uint64_t start,uint64_t ms)
{uint64_t next=start+ms*UINT64_C(1000000);CHECK(next>=h->now);h->now=next;OK(aster_pump(a,100,NULL));}
static void timelines(Aster *a,Host *h,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(a).live_bytes;char css[1800];const char *body="<span id=icon>home</span>";
    rule(css,sizeof(css),"block","block",NULL);
    strcat(css,"@font-face{font-family:Later;src:url('");strcat(css,base);strcat(css,"/font.ttf?unused')}#icon{font-family:Remote,Later}");
    uint64_t start=h->now;Page p=page(a,backend,css,body);double fallback=width(&p);CHECK(fallback>90 && !ink(&p));received(a,"block");
    advance(a,h,start,2999);CHECK(!ink(&p) && width(&p)==fallback);
    advance(a,h,start,3000);CHECK(ink(&p)>0 && width(&p)==fallback);
    gate("release","block");idle(a);CHECK(width(&p)==ICON_HOME_WIDTH_40 && ink(&p)>0);close_page(a,&p,baseline);
    const char *immediate[]={"auto","swap"};
    for(size_t i=0;i<2;++i){rule(css,sizeof(css),immediate[i],immediate[i],NULL);start=h->now;p=page(a,backend,css,body);
        fallback=width(&p);CHECK(fallback>90 && ink(&p)>0);received(a,immediate[i]);
        advance(a,h,start,5000);CHECK(width(&p)==fallback && ink(&p)>0);
        gate("release",immediate[i]);idle(a);CHECK(width(&p)==ICON_HOME_WIDTH_40);close_page(a,&p,baseline);}
    for(unsigned expired=0;expired<2;++expired){const char *token=expired?"expired":"fallback";
        rule(css,sizeof(css),"fallback",token,NULL);start=h->now;p=page(a,backend,css,body);fallback=width(&p);CHECK(!ink(&p));received(a,token);
        advance(a,h,start,99);CHECK(!ink(&p));advance(a,h,start,100);CHECK(ink(&p)>0 && width(&p)==fallback);
        advance(a,h,start,expired?3100:3099);gate("release",token);idle(a);
        CHECK(width(&p)==(expired?fallback:ICON_HOME_WIDTH_40));CHECK(aster_text_font_count(p.view->text)==(expired?1u:2u));
        advance(a,h,start,5000);CHECK(width(&p)==(expired?fallback:ICON_HOME_WIDTH_40));close_page(a,&p,baseline);
    }
    rule(css,sizeof(css),"block","early",NULL);p=page(a,backend,css,body);CHECK(!ink(&p));received(a,"early");
    gate("release","early");idle(a);CHECK(width(&p)==ICON_HOME_WIDTH_40 && ink(&p)>0);CHECK(!a->timers);close_page(a,&p,baseline);
    rule(css,sizeof(css),"fallback","removed",NULL);p=page(a,backend,css,body);CHECK(!ink(&p));received(a,"removed");
    OK(aster_node_set_data(p.style,"",0));CHECK(ink(&p)>0 && !a->resource_loads && !a->timers);
    gate("release","removed");close_page(a,&p,baseline);
    CHECK(snprintf(css,sizeof(css),"@font-face{font-family:Remote;src:url('%s/bad.ttf?chain1'),url('%s/font.ttf?chain2');font-display:fallback}",base,base)<(int)sizeof(css));
    start=h->now;p=page(a,backend,css,body);fallback=width(&p);received(a,"chain1");advance(a,h,start,2000);gate("release","chain1");received(a,"chain2");
    advance(a,h,start,3100);CHECK(!a->resource_loads && width(&p)==fallback);gate("release","chain2");close_page(a,&p,baseline);
    rule(css,sizeof(css),"optional","optional",NULL);p=page(a,backend,css,body);CHECK(ink(&p)>0 && width(&p)>90 && !a->resource_loads);close_page(a,&p,baseline);
    CHECK(snprintf(css,sizeof(css),"@font-face{font-family:Remote;src:url('%s/font.ttf?optional-local'),url(AsterIcons.ttf);font-display:optional}",base)<(int)sizeof(css));
    p=page(a,backend,css,body);CHECK(width(&p)==ICON_HOME_WIDTH_40 && ink(&p)>0 && !a->resource_loads);close_page(a,&p,baseline);
    p=page(a,backend,"@font-face{font-family:Remote;src:url(AsterIcons.ttf);font-display:optional}",body);
    CHECK(width(&p)==ICON_HOME_WIDTH_40 && ink(&p)>0);close_page(a,&p,baseline);
    puts("PASS font-display timelines: block/swap/fallback/optional, early/late load, source-chain clock, expiry cancel and rule removal");
}
/* Hold the transport while two demanded swap faces share its single font
 * slot. A retry with unchanged font state must not recascade this document. */
static void pending_pair(Aster *a,Host *h,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(a).live_bytes;
    char css[1024];
    int n=snprintf(css,sizeof(css),
        "@font-face{font-family:Remote;src:url('%s/font.ttf?pair-a');font-display:swap}"
        "@font-face{font-family:Second;src:url('%s/font.ttf?pair-b');font-display:swap}",base,base);
    CHECK(n>0 && (size_t)n<sizeof(css));
    Page p=page(a,backend,css,"<span id=icon>home</span><span style='font-family:Second'>home</span>");
    (void)width(&p);
    struct AsterUpdateProbe probe={0};
    a->update_probe=&probe;
    for(unsigned i=0;i<12;++i){
        h->now+=UINT64_C(1000000);
        OK(aster_pump(a,100,NULL));
        OK(aster_view_update(p.view));
    }
    a->update_probe=NULL;
    printf("Pending font retries: style nodes=%llu\n",(unsigned long long)probe.style_nodes);
    CHECK(probe.style_nodes==0 && aster_text_font_count(p.view->text)==1);
    gate("release","pair-a");gate("release","pair-b");
    uint64_t end=aster_posix_platform().now_ns(NULL)+UINT64_C(5000000000);
    while(aster_text_font_count(p.view->text)<3){
        CHECK(aster_posix_platform().now_ns(NULL)<end);
        h->now+=UINT64_C(1000000);OK(aster_pump(a,100,NULL));OK(aster_view_update(p.view));
        nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
    }
    CHECK(width(&p)==ICON_HOME_WIDTH_40);
    close_page(a,&p,baseline);
}
static void glyphs(const AsterTextLayout *l,size_t *visible,size_t *hidden)
{
    for(size_t i=0;i<aster_text_metrics(l).glyphs;++i){const AsterGlyph *g=&aster_text_glyphs(l)[i];
        if(g->font==UINT32_MAX || g->font==ASTER_TEXT_EDGE_FONT)continue;
        if(g->invisible)++*hidden;else ++*visible;}
}
static void content(Aster *a,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(a).live_bytes;char css[1000];
    rule(css,sizeof(css),"block","partial","unicode-range:U+69");Page p=page(a,backend,css,"<span id=icon>ffi</span>");
    CHECK(ink(&p)>0);size_t visible=0,hidden=0;
    for(size_t i=0;i<p.view->count;++i)for(ViewParagraph *q=p.view->nodes[i].paragraphs;q;q=q->next)glyphs(q->layout,&visible,&hidden);
    CHECK(visible && hidden==1);close_page(a,&p,baseline);
    rule(css,sizeof(css),"block","grapheme","unicode-range:U+65,U+301");
    strcat(css,"span{display:inline}");p=page(a,backend,css,"<span id=icon>e</span><span style='font-family:serif'>&#x301;</span><span style='font-family:serif'>X</span>");
    CHECK(ink(&p)>0);visible=hidden=0;
    for(size_t i=0;i<p.view->count;++i)for(ViewParagraph *q=p.view->nodes[i].paragraphs;q;q=q->next)glyphs(q->layout,&visible,&hidden);
    CHECK(visible && hidden);close_page(a,&p,baseline);
    rule(css,sizeof(css),"block","controls",NULL);strcat(css,"input,textarea,select,img{font-family:Remote;font-size:20px}");
    p=page(a,backend,css,"<input id=icon value=home><textarea>home</textarea><select><option>home</option></select><img alt=home>");
    CHECK(ink(&p)>0); /* Default control frames remain visible. */
    size_t controls=0;for(size_t i=0;i<p.view->count;++i){ViewNode *n=&p.view->nodes[i];
        if(n->control && n->control->layout){visible=hidden=0;glyphs(n->control->layout,&visible,&hidden);CHECK(!visible && hidden);++controls;
            AsterTextCaret caret;OK(aster_text_caret(n->control->layout,(AsterTextPosition){1,ASTER_TEXT_DOWNSTREAM},&caret));CHECK(caret.height>0);}
        if(dom_is(n->node,"img") && n->paragraphs){visible=hidden=0;glyphs(n->paragraphs->layout,&visible,&hidden);CHECK(!visible && hidden);}}
    CHECK(controls==2);close_page(a,&p,baseline);
    /* select labels are temporary layouts owned by paint. Check their actual
     * pixels as well as the retained layouts of the other controls. */
    rule(css,sizeof(css),"block","select-label",NULL);
    strcat(css,"select{font-family:Remote;font-size:20px;width:140px;height:36px}");
    p=page(a,backend,css,"<select id=icon><option>home</option></select>");
    uint32_t pixels[320*50];OK(aster_view_resize(p.view,320,50));
    OK(aster_view_render(p.view,(AsterDrawTarget){pixels,320,50,320}));
    for(unsigned y=4;y<32;++y)for(unsigned x=4;x<110;++x)CHECK(pixels[y*320+x]==UINT32_C(0xffffffff));
    close_page(a,&p,baseline);
    puts("PASS invisible fallback: partial ligature range, cross-span grapheme, form text/carets, select and image alt");
}
static void failures(Aster *a,Host *h,AsterBackend backend)
{
    char css[512];rule(css,sizeof(css),"block","faults",NULL);size_t baseline=aster_memory_stats(a).live_bytes,required=0;
    for(size_t offset=0;!offset || offset<=required;++offset){
        Page p=page(a,backend,css,"<span id=icon>home</span>");size_t begin=h->memory.calls;if(offset)h->memory.fail_at=begin+offset;
        AsterStatus status=aster_view_update(p.view);bool injected=offset && h->memory.calls>=h->memory.fail_at;h->memory.fail_at=0;
        if(!offset)required=h->memory.calls-begin;
        CHECK(status==ASTER_OK || (injected && status==ASTER_NOMEM));CHECK(width(&p)>90 && !ink(&p));close_page(a,&p,baseline);
    }
    for(unsigned i=0;i<100;++i){Page p=page(a,backend,css,"<span id=icon>home</span>");CHECK(!ink(&p));close_page(a,&p,baseline);}
    /* Failure to allocate the next phase timer must be reported and recover
     * on the next layout; the original absolute deadline is retained. */
    rule(css,sizeof(css),"fallback","timer-fault",NULL);uint64_t start=h->now;
    Page p=page(a,backend,css,"<span id=icon>home</span>");double fallback=width(&p);CHECK(!ink(&p));
    h->now=start+UINT64_C(100000000);h->memory.fail_at=h->memory.calls+1;
    CHECK(aster_pump(a,100,NULL)==ASTER_NOMEM);h->memory.fail_at=0;
    CHECK(width(&p)==fallback && ink(&p)>0);advance(a,h,start,3100);
    CHECK(!a->resource_loads && width(&p)==fallback);close_page(a,&p,baseline);
    printf("PASS font display recovered allocation positions=%zu, 100 pending-font lifecycles\n",required);
}
int main(int argc,char **argv)
{
    (void)test_instance;CHECK(argc==5);base=argv[3];gates=argv[4];Host h={.now=UINT64_C(1000000000)};
    AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();config.platform.context=&h;
    config.platform.allocate=test_allocate;config.platform.deallocate=test_free;config.platform.now_ns=now;
    Aster *a;OK(aster_create(&config,&a));OK(aster_mount(a,argv[1]));
    /* Advance transport timers by one virtual nanosecond per real I/O poll.
     * HTTP completion is gated by the server; font deadlines remain exact. */
    AsterNetLimits limits;aster_net_limits_init(&limits);limits.poll_interval_ns=1;
    OK(aster_posix_network_install(a,&limits,NULL));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    pending_pair(a,&h,backend);timelines(a,&h,backend);content(a,backend);failures(a,&h,backend);OK(aster_destroy(a));CHECK(!h.memory.bytes && !h.memory.blocks);return 0;
}
