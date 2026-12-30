/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "icon_fixture.h"
#include "view_internal.h"
#include "net.h"
#include "test_memory.h"
#include <time.h>
typedef struct {TestMemory memory;uint64_t jump;} Host;
typedef struct {AsterDocument *document;AsterView *view;AsterNode *style,*icon;} Page;
static uint64_t now(void *context)
{return aster_posix_platform().now_ns(NULL)+((Host *)context)->jump;}
static Aster *create(Host *host,const char *path,bool remote_local)
{
    AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();
    config.platform.context=host;config.platform.allocate=test_allocate;config.platform.deallocate=test_free;config.platform.now_ns=now;
    config.policy.remote_to_local=remote_local;Aster *a;OK(aster_create(&config,&a));OK(aster_mount(a,path));
    OK(aster_posix_network_install(a,NULL,NULL));return a;
}
static AsterNode *find(AsterDocument *d,const char *name)
{for(AsterNode *n=d->nodes;n;n=n->all_next){AsterStringView id=aster_node_attribute(n,"id",NULL);if(id.length==strlen(name) && !memcmp(id.data,name,id.length))return n;}return NULL;}
static Page page(Aster *a,AsterBackend backend,const char *css,size_t limit)
{
    Page p={0};OK(aster_document_create(a,&p.document));AsterHTMLParser *parser;
    OK(aster_html_parser_create(p.document,NULL,NULL,&parser));
    const char *head="<!doctype html><style id=faces>",*tail="</style><style>span{display:inline-block;font-family:Remote;font-size:40px}</style><span id=icon>home</span>";
    OK(aster_html_parser_feed(parser,head,strlen(head),false));OK(aster_html_parser_feed(parser,css,strlen(css),false));
    OK(aster_html_parser_feed(parser,tail,strlen(tail),true));OK(aster_html_parser_destroy(parser));
    p.style=aster_node_first_child(find(p.document,"faces"));p.icon=find(p.document,"icon");CHECK(p.style && p.icon);
    AsterViewFont font={.path="NotoSans-Regular.ttf"};AsterViewConfig config;aster_view_config_init(&config);
    config.backend=backend;config.width=320;config.height=180;config.fonts=&font;config.font_count=1;config.font_download_bytes=limit;
    OK(aster_view_create(p.document,&config,&p.view));return p;
}
static void source(char *out,size_t capacity,const char *base,const char *name,const char *fallback)
{
    int n=snprintf(out,capacity,"@font-face{font-family:Remote;src:url('%s%s')%s; font-display:swap}",base,name,fallback?fallback:"");
    CHECK(n>0 && (size_t)n<capacity);
}
static void pump(Aster *a,Page *p)
{
    AsterStatus status=aster_pump(a,100,NULL);CHECK(status==ASTER_OK || status==ASTER_NOMEM);
    status=aster_view_update(p->view);CHECK(status==ASTER_OK || status==ASTER_NOMEM);
}
static void loaded(Aster *a,Page *p)
{
    uint64_t end=aster_posix_platform().now_ns(NULL)+UINT64_C(5000000000);AsterRect r;
    do{
        pump(a,p);OK(aster_view_node_rect(p->view,p->icon,&r));
        if(aster_text_font_count(p->view->text)==2 && r.width==ICON_HOME_WIDTH_40 && !a->resource_loads)break;
        CHECK(aster_posix_platform().now_ns(NULL)<end);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
    }while(true);
    CHECK(!aster_network_stats(a).requests);
}
static void idle(Aster *a,Page *p)
{
    uint64_t end=aster_posix_platform().now_ns(NULL)+UINT64_C(5000000000);
    do{pump(a,p);CHECK(aster_posix_platform().now_ns(NULL)<end);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);}while(a->resource_loads);
}
static void close_page(Aster *a,Page *p,size_t base)
{OK(aster_document_destroy(p->document));CHECK(!a->resource_loads && !aster_network_stats(a).requests && aster_memory_stats(a).live_bytes==base);}
static void unused(Aster *a,const AsterResourceLoadResult *r,void *context)
{(void)a;(void)r;(void)context;CHECK(false);}
static void cancelled(Aster *a,const AsterHttpResult *r,void *context)
{(void)a;(void)context;CHECK(r->status==ASTER_CANCELLED || r->status==ASTER_OK);}
static void behavior(Aster *a,Host *host,AsterBackend backend,const char *base)
{
    size_t baseline=aster_memory_stats(a).live_bytes;char css[1024];
    const char *names[]={"good.ttf","good.otf","redirect.ttf","corrupt.ttf","truncated.ttf","oversize.ttf","transport-limit.ttf"};
    for(size_t i=0;i<sizeof(names)/sizeof(*names);++i){
        source(css,sizeof(css),base,names[i],i>=3?",url(AsterIcons.ttf)":NULL);
        Page p=page(a,backend,css,i==5?4096:0);loaded(a,&p);close_page(a,&p,baseline);
    }
    /* The transfer cap must advance to a subsequent source, not re-fetch the
     * same oversized resource on every layout. */
    source(css,sizeof(css),base,"oversize.ttf",NULL);Page p=page(a,backend,css,4096);idle(a,&p);
    CHECK(aster_text_font_count(p.view->text)==1);size_t calls=host->memory.calls;
    for(unsigned i=0;i<20;++i)pump(a,&p);CHECK(host->memory.calls==calls);close_page(a,&p,baseline);
    /* Bounded request capacity is temporary pressure, not a font-source error. */
    AsterResourceLoad *held[16];for(unsigned i=0;i<16;++i){AsterResourceLoadOptions o={.url="file:///index.html"};OK(aster_resource_load(a,&o,unused,NULL,&held[i]));}
    source(css,sizeof(css),base,"good.ttf",NULL);p=page(a,backend,css,0);OK(aster_view_update(p.view));CHECK(aster_text_font_count(p.view->text)==1);
    for(unsigned i=0;i<16;++i)aster_resource_load_release(held[i]);loaded(a,&p);close_page(a,&p,baseline);
    /* HTTP slots have their own smaller cap. A resource accepted by the
     * loader can subsequently receive BUSY from the transport scheduler. */
    uint64_t requests[4];char url[256];CHECK(snprintf(url,sizeof(url),"%sslow.ttf",base)<(int)sizeof(url));
    for(unsigned i=0;i<4;++i){AsterHttpRequest request={.url=url};OK(aster_http_start(a,&request,cancelled,NULL,&requests[i]));}
    source(css,sizeof(css),base,"good.ttf",NULL);p=page(a,backend,css,0);OK(aster_view_update(p.view));
    OK(aster_pump(a,100,NULL));CHECK(aster_text_font_count(p.view->text)==1);
    for(unsigned i=0;i<4;++i)CHECK(aster_http_cancel(a,requests[i]));loaded(a,&p);close_page(a,&p,baseline);
    /* Timeouts are driven by the runtime clock, without a real 15-second wait. */
    source(css,sizeof(css),base,"slow.ttf",",url(AsterIcons.ttf)");p=page(a,backend,css,0);OK(aster_view_update(p.view));
    OK(aster_pump(a,100,NULL));CHECK(a->resource_loads);host->jump+=UINT64_C(16000000000);loaded(a,&p);close_page(a,&p,baseline);
    for(unsigned action=0;action<5;++action){
        source(css,sizeof(css),base,"slow.ttf",NULL);p=page(a,backend,css,0);OK(aster_view_update(p.view));
        OK(aster_pump(a,100,NULL));CHECK(a->resource_loads);
        if(action==0){source(css,sizeof(css),base,"good.otf",NULL);OK(aster_node_set_data(p.style,css,strlen(css)));loaded(a,&p);}
        else if(action==1){OK(aster_node_set_data(p.style,"",0));OK(aster_view_update(p.view));CHECK(!a->resource_loads && aster_text_font_count(p.view->text)==1);}
        else if(action==2){
            /* Remove without view update: the completion must revalidate the
             * rule before parsing/allocating a no-longer-referenced font. */
            OK(aster_node_set_data(p.style,"",0));
            uint64_t end=aster_posix_platform().now_ns(NULL)+UINT64_C(5000000000);
            while(a->resource_loads){OK(aster_pump(a,100,NULL));CHECK(aster_posix_platform().now_ns(NULL)<end);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);}
            CHECK(aster_text_font_count(p.view->text)==1);
        }else if(action==3){OK(aster_view_destroy(p.view));p.view=NULL;CHECK(!a->resource_loads);}
        close_page(a,&p,baseline);
    }
    for(unsigned i=0;i<100;++i){source(css,sizeof(css),base,i&1?"good.otf":"good.ttf",NULL);p=page(a,backend,css,0);loaded(a,&p);close_page(a,&p,baseline);}
    printf("remote fonts: source fallback, cap, queue pressure, timeout, stale completion, cancel and 100 lifecycles; peak=%zu\n",aster_memory_stats(a).peak_bytes);
}
static void demand(Aster *a,AsterBackend backend,const char *base)
{
    size_t baseline=aster_memory_stats(a).live_bytes;char css[1400];
    for(unsigned fail=0;fail<2;++fail){
        int n=snprintf(css,sizeof(css),
            "@font-face{font-family:First;src:url('%s%s');unicode-range:U+61-7A}"
            "@font-face{font-family:Second;src:url('%s%s');unicode-range:U+61-7A}"
            "#icon{font-family:First,Second}",base,fail?"corrupt.ttf":"demand-first.ttf",base,fail?"demand-fallback.ttf":"never-needed.ttf");
        CHECK(n>0 && (size_t)n<sizeof(css));Page p=page(a,backend,css,0);loaded(a,&p);close_page(a,&p,baseline);
    }
    source(css,sizeof(css),base,"never-hidden.ttf",NULL);strcat(css,"#icon{display:none}");
    Page p=page(a,backend,css,0);for(unsigned i=0;i<10;++i)pump(a,&p);
    CHECK(!a->resource_loads && aster_text_font_count(p.view->text)==1);close_page(a,&p,baseline);
    puts("remote font demand: one pending candidate, fallback after failure, no hidden-text request");
}
static void failures(Aster *a,Host *host,AsterBackend backend,const char *base)
{
    char css[512];source(css,sizeof(css),base,"good.ttf",NULL);size_t baseline=aster_memory_stats(a).live_bytes;
    for(size_t offset=1;offset<=128;++offset){
        Page p=page(a,backend,css,0);OK(aster_view_update(p.view));CHECK(a->resource_loads);host->memory.fail_at=host->memory.calls+offset;
        uint64_t end=aster_posix_platform().now_ns(NULL)+UINT64_C(5000000000);
        while(a->resource_loads){AsterStatus status=aster_pump(a,100,NULL);CHECK(status==ASTER_OK || status==ASTER_NOMEM);
            CHECK(aster_posix_platform().now_ns(NULL)<end);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);}
        host->memory.fail_at=0;loaded(a,&p);close_page(a,&p,baseline);
    }
    puts("remote font completion:128 allocation failure positions recovered");
}
static void permissions(const char *app,AsterBackend backend,const char *base)
{
    for(unsigned allow=0;allow<2;++allow){Host host={0};Aster *a=create(&host,app,allow!=0);size_t baseline=aster_memory_stats(a).live_bytes;
        char css[512];CHECK(snprintf(css,sizeof(css),"@import '%spolicy.css';",base)<(int)sizeof(css));
        Page p=page(a,backend,css,0);idle(a,&p);
        CHECK(aster_text_font_count(p.view->text)==(allow?2u:1u));
        AsterRect rect;OK(aster_view_node_rect(p.view,p.icon,&rect));CHECK(allow?rect.width==ICON_HOME_WIDTH_40:rect.width>90);
        close_page(a,&p,baseline);OK(aster_destroy(a));CHECK(!host.memory.bytes && !host.memory.blocks);
    }
}
static void https(const char *app,AsterBackend backend,const char *base,const char *ca_path,const char *wrong_host)
{
    Host host={0};Aster *a=create(&host,app,true);char css[1024];
    /* Without a trust anchor, no remote font may be installed. */
    source(css,sizeof(css),base,"good.ttf",NULL);Page p=page(a,backend,css,0);idle(a,&p);
    CHECK(aster_text_font_count(p.view->text)==1);OK(aster_document_destroy(p.document));
    FILE *file=fopen(ca_path,"rb");CHECK(file);CHECK(!fseek(file,0,SEEK_END));long length=ftell(file);CHECK(length>0 && length<16384);rewind(file);
    unsigned char bytes[16384];CHECK(fread(bytes,1,(size_t)length,file)==(size_t)length);CHECK(!fclose(file));
    AsterTlsConfig ca={.ca_data=bytes,.ca_length=(size_t)length,.format=ASTER_TLS_CA_PEM};OK(aster_tls_configure(a,&ca));
    size_t baseline=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<3;++i){source(css,sizeof(css),base,i==0?"good.ttf":i==1?"good.otf":"redirect.ttf",NULL);
        p=page(a,backend,css,0);loaded(a,&p);close_page(a,&p,baseline);}
    source(css,sizeof(css),wrong_host,"good.ttf",NULL);p=page(a,backend,css,0);idle(a,&p);
    CHECK(aster_text_font_count(p.view->text)==1);close_page(a,&p,baseline);
    printf("HTTPS fonts: explicit CA, TTF/OTF, redirect, absent CA and hostname rejection; peak=%zu\n",aster_memory_stats(a).peak_bytes);
    OK(aster_destroy(a));CHECK(!host.memory.bytes && !host.memory.blocks);
}
int main(int argc,char **argv)
{
    (void)test_instance;CHECK(argc==4 || argc==6);AsterBackend backend=(!strcmp(argv[3],"roman")?ASTER_ROMAN:(!strcmp(argv[3],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    if(argc==6){https(argv[1],backend,argv[2],argv[4],argv[5]);return 0;}
    Host host={0};Aster *a=create(&host,argv[1],true);
    behavior(a,&host,backend,argv[2]);demand(a,backend,argv[2]);failures(a,&host,backend,argv[2]);OK(aster_destroy(a));CHECK(!host.memory.bytes && !host.memory.blocks);
    permissions(argv[1],backend,argv[2]);puts("PASS remote application fonts");return 0;
}
