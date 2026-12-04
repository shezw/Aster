/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "document_style_internal.h"
#include "test_memory.h"
#if NET_ENABLE && HTTP_ENABLE
#include "net.h"
#endif
#include <time.h>
#include <unistd.h>
static bool inline_source;
typedef struct {Aster *owner;unsigned events,mode;const char *replacement;} Result;
static AsterStatus event(void *context,AsterNode *node,const char *name,const DomUIEvent *detail,bool *cancel)
{
    (void)detail;(void)cancel;Result *r=context;CHECK(!strcmp(name,"load"));++r->events;
    if(r->events==1 && r->mode==5){
        if(inline_source){char text[1024];int size=snprintf(text,sizeof(text),"@import '%s';",r->replacement);CHECK(size>0 && (size_t)size<sizeof(text));OK(aster_node_set_data(node->first,text,(size_t)size));}
        else OK(aster_node_set_attribute(node,"href",r->replacement,strlen(r->replacement)));}
    if(r->mode==6)aster_close(r->owner);
    return ASTER_OK;
}
static AsterNode *find(AsterDocument *d,const char *name)
{for(AsterNode *n=d->nodes;n;n=n->all_next)if(dom_is(n,name))return n;return NULL;}
static void pump(Aster *a,AsterDocument *d)
{
    uint64_t deadline=aster_now_ns(a)+UINT64_C(5000000000);
    do {
        AsterStatus status=css_document_resources_update(d);CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        status=aster_pump(a,100,NULL);CHECK(status==ASTER_OK || status==ASTER_NOMEM || (status==ASTER_CLOSED && a->closed));
        if(a->closed)return;
        status=css_document_resources_update(d);CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
        CHECK(aster_now_ns(a)<deadline);
    }while(css_document_resources_pending(d,false));
}
static Aster *create(TestMemory *m,const char *app,const char *url,AsterDocument **out,Result *r)
{
    Aster *a=test_instance(m);OK(aster_mount(a,app));
#if NET_ENABLE && HTTP_ENABLE
    OK(aster_posix_network_install(a,NULL,NULL));
#endif
    OK(aster_document_create(a,out));AsterDocument *d=*out;
    AsterHTMLParser *p;OK(aster_html_parser_create(d,NULL,NULL,&p));
    char html[1024];int count=snprintf(html,sizeof(html),inline_source?"<!doctype html><style>@import '%s';</style><p>styled</p>":"<!doctype html><link rel=stylesheet href='%s'><p>styled</p>",url);
    CHECK(count>0 && (size_t)count<sizeof(html));OK(aster_html_parser_feed(p,html,(size_t)count,true));OK(aster_html_parser_destroy(p));
    if(r){r->owner=a;d->script=r;d->script_ui_event=event;}
    return a;
}
static void clean(Aster *a,TestMemory *m)
{aster_close(a);CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));OK(aster_destroy(a));CHECK(!m->bytes && !m->blocks);}
static void lifecycle(const char *app,const char *url,const char *replacement)
{
    for(unsigned i=0;i<100;++i){
        TestMemory m={0};AsterDocument *d;Result r={.mode=i%7,.replacement=replacement};Aster *a=create(&m,app,url,&d,&r);
        OK(css_document_resources_update(d));CHECK(css_document_resources_pending(d,true));
        AsterNode *link=find(d,inline_source?"style":"link");CHECK(link);
        if(r.mode==0){pump(a,d);CHECK(r.events==1);}
        else if(r.mode==1){OK(aster_node_remove(link));OK(aster_pump(a,100,NULL));pump(a,d);CHECK(!r.events);}
        else if(r.mode==2){AsterDocument *other;OK(aster_document_create(a,&other));OK(aster_node_insert(aster_document_node(other),link,NULL));CHECK(!css_document_resources_pending(d,false));pump(a,d);CHECK(!r.events);}
        else if(r.mode==3){css_document_style_destroy(d->style);CHECK(!a->resource_loads && !a->deferred_head);}
        else if(r.mode==5){pump(a,d);CHECK(r.events==2);}
        else if(r.mode==6){pump(a,d);CHECK(r.events==1 && a->closed);}
        clean(a,&m);
    }
}
static void failures(const char *app,const char *url)
{
    size_t required=0;
    for(size_t offset=0;!offset || offset<=required;++offset){
        TestMemory m={0};AsterDocument *d;Aster *a=create(&m,app,url,&d,NULL);
        CssDocumentStyle *style;OK(css_document_style_acquire(d,&style));
        size_t start=m.calls;if(offset)m.fail_at=start+offset;
        AsterStatus status=css_document_resources_update(d);CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        if(!offset)required=m.calls-start;
        m.fail_at=0;pump(a,d);
        const CssComputed *computed;OK(css_document_style_get(style,find(d,"p"),&computed));
        CHECK(computed->values[CSS_COLOR].data.color[2]==1);
        CHECK(!css_document_resources_pending(d,false) && !a->resource_loads);
        clean(a,&m);
    }
    printf("CSS request creation OOM positions recovered: %zu\n",required);
    for(size_t offset=1;offset<=128;++offset){
        TestMemory m={0};AsterDocument *d;Aster *a=create(&m,app,url,&d,NULL);
        OK(css_document_resources_update(d));m.fail_at=m.calls+offset;pump(a,d);m.fail_at=0;
        pump(a,d);CHECK(!a->resource_loads);clean(a,&m);
    }
}
static void syntax(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);
    static const struct {const char *source;size_t count;} cases[]={
        {"@import 'a';@import url(b) screen;",2},
        {"@media screen{@import 'a';} @import 'late';",0},
        {"p{color:red}@import 'late';",0},
        {"p:unsupported{}@unknown;@import 'a';",1},
        {"@import url('escaped\\2e css') supports((display:block)) screen;",1},
        {"@import 'a' supports(display:unknown);",1},
        {"@import 'a' layer(theme);@import 'b' layer;",2},
        {"@import url(a b);@import 42;",0},
        {"@layer a,b; @import 'a' layer(a.b); @import 'b' layer;",2},
        {"@import 'a'; @layer a,b; @import 'b';",1},
        {"@layer a {} @import 'a';",0},
        {"@import 'a' layer(inherit); @import 'b' layer(a . b);",0},
    };
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){CssSheet *sheet;OK(css_sheet_parse(a,cases[i].source,strlen(cases[i].source),&sheet));
        CHECK(sheet->import_count==cases[i].count);if(i==5)CHECK(!sheet->imports[0].enabled);css_sheet_destroy(sheet);}
    const char *source="@import 'a' supports(display:block);@import url(b) print;@import 'c';p{color:blue}";
    size_t required=0,baseline=m.bytes;
    for(size_t offset=0;!offset || offset<=required;++offset){size_t start=m.calls;if(offset)m.fail_at=start+offset;CssSheet *sheet=NULL;
        AsterStatus status=css_sheet_parse(a,source,strlen(source),&sheet);if(!offset){CHECK(status==ASTER_OK);required=m.calls-start;}
        m.fail_at=0;CHECK(status==ASTER_OK || status==ASTER_NOMEM);css_sheet_destroy(sheet);CHECK(m.bytes==baseline);}
    printf("Import syntax OOM positions cleaned: %zu\n",required);clean(a,&m);
}
static void layered_imports(const char *path)
{
    char file[256];snprintf(file,sizeof(file),"%s/layers.css",path);
    const char *source=
        "@layer base,theme;@import 'leaf.css' layer(base);"
        "@layer theme{ p{color:revert-layer; width:revert-layer!important; height:45px; --w:77px} }"
        "@layer base{ p{width:61px;height:34px!important;--w:11px} }"
        "p{width:99px!important; height:22px!important; margin-left:var(--w)}";
    FILE *f=fopen(file,"wb");CHECK(f);CHECK(fwrite(source,1,strlen(source),f)==strlen(source));CHECK(!fclose(f));
    TestMemory m={0};AsterDocument *d;Aster *a=create(&m,path,"layers.css",&d,NULL);
    CssDocumentStyle *style;OK(css_document_style_acquire(d,&style));OK(css_document_resources_update(d));pump(a,d);
    const CssComputed *c;AsterNode *p=find(d,"p");OK(css_document_style_get(style,p,&c));
    CHECK(c->values[CSS_COLOR].data.color[2]==1);
    CHECK(css_computed_length(c,CSS_WIDTH,0,0)==61 && css_computed_length(c,CSS_HEIGHT,0,0)==34);
    CHECK(css_computed_length(c,CSS_MARGIN_LEFT,0,0)==77);
    const char *inline_css="width:revert-layer!important;height:94px!important";
    OK(aster_node_set_attribute(p,"style",inline_css,strlen(inline_css)));
    OK(css_document_style_get(style,p,&c));
    CHECK(css_computed_length(c,CSS_WIDTH,0,0)==61 && css_computed_length(c,CSS_HEIGHT,0,0)==94);
    clean(a,&m);CHECK(!unlink(file));
}
static void conditions(const char *path)
{
    char file[256];snprintf(file,sizeof(file),"%s/media.css",path);FILE *f=fopen(file,"wb");CHECK(f);
    const char *source="@import 'leaf.css' screen and (min-width:500px);p{width:100px}";CHECK(fwrite(source,1,strlen(source),f)==strlen(source));CHECK(!fclose(f));
    TestMemory m={0};AsterDocument *d;Aster *a=create(&m,path,"media.css",&d,NULL);CssDocumentStyle *style;
    OK(css_document_style_acquire(d,&style));CssComputeEnvironment env={.width=800,.height=480};
    css_document_style_configure(style,&env,NULL);OK(css_document_resources_update(d));pump(a,d);
    const CssComputed *computed;OK(css_document_style_get(style,find(d,"p"),&computed));CHECK(computed->values[CSS_COLOR].data.color[2]==1);
    env.width=100;css_document_style_configure(style,&env,NULL);OK(css_document_style_get(style,find(d,"p"),&computed));CHECK(computed->values[CSS_COLOR].data.color[2]==0);
    env.width=800;css_document_style_configure(style,&env,NULL);OK(css_document_style_get(style,find(d,"p"),&computed));CHECK(computed->values[CSS_COLOR].data.color[2]==1);
    clean(a,&m);CHECK(!unlink(file));
}
static void limits(const char *path)
{
    char file[256],source[80];
    for(unsigned i=0;i<34;++i){snprintf(file,sizeof(file),"%s/deep%u.css",path,i);FILE *f=fopen(file,"wb");CHECK(f);
        int size=snprintf(source,sizeof(source),"@import 'deep%u.css';p{width:%upx}",i+1,i);CHECK(fwrite(source,1,(size_t)size,f)==(size_t)size);CHECK(!fclose(f));}
    TestMemory m={0};AsterDocument *d;Aster *a=create(&m,path,"deep0.css",&d,NULL);
    CHECK(css_document_resources_update(d)==ASTER_LIMIT);clean(a,&m);
    for(unsigned i=0;i<34;++i){snprintf(file,sizeof(file),"%s/deep%u.css",path,i);CHECK(!unlink(file));}
    snprintf(file,sizeof(file),"%s/wide.css",path);FILE *f=fopen(file,"wb");CHECK(f);
    for(unsigned i=0;i<256;++i)CHECK(fputs("@import 'leaf.css';",f)>=0);CHECK(!fclose(f));
    m=(TestMemory){0};a=create(&m,path,"wide.css",&d,NULL);CHECK(css_document_resources_update(d)==ASTER_LIMIT);clean(a,&m);CHECK(!unlink(file));
}
#if NET_ENABLE && HTTP_ENABLE
static void held(Aster *a,const AsterResourceLoadResult *result,void *opaque)
{(void)a;CHECK(result->status==ASTER_OK);++*(unsigned *)opaque;}
static void saturation(const char *path,const char *base)
{
    char url[512];snprintf(url,sizeof(url),"%sroot-blue.css",base);TestMemory m={0};AsterDocument *d;Result result={0};
    Aster *a=create(&m,path,url,&d,&result);snprintf(url,sizeof(url),"%sheld-direct.css",base);
    AsterResourceLoadOptions options={.url=url};AsterResourceLoad *loads[4]={0};unsigned done=0;
    for(unsigned i=0;i<4;++i)OK(aster_resource_load(a,&options,held,&done,&loads[i]));
    OK(css_document_resources_update(d));pump(a,d);CHECK(result.events==1 && done>0 && done<=4);
    for(unsigned i=0;i<4;++i)aster_resource_load_release(loads[i]);clean(a,&m);
}
#endif
int main(int argc,char **argv)
{
    CHECK(argc<=2);syntax();char path[]="/tmp/aster-css-resource-XXXXXX";CHECK(mkdtemp(path));
    const char *files[]={"root-blue.css","green.css","index.html","child.css","leaf.css"},
        *sources[]={"@import 'child.css';p{width:100px}","p{color:green}","<!doctype html><p>mount</p>","@import 'leaf.css';p{height:20px}","p{color:blue}"};
    for(unsigned i=0;i<5;++i){char file[256];snprintf(file,sizeof(file),"%s/%s",path,files[i]);FILE *f=fopen(file,"wb");CHECK(f);CHECK(fwrite(sources[i],1,strlen(sources[i]),f)==strlen(sources[i]));CHECK(!fclose(f));}
    char url[512]="root-blue.css",replacement[512]="green.css";
    if(argc==2){snprintf(url,sizeof(url),"%sroot-blue.css",argv[1]);snprintf(replacement,sizeof(replacement),"%sdynamic.css",argv[1]);}
    layered_imports(path);conditions(path);limits(path);
#if NET_ENABLE && HTTP_ENABLE
    if(argc==2)saturation(path,argv[1]);
#endif
    for(unsigned kind=0;kind<2;++kind){inline_source=kind!=0;lifecycle(path,url,replacement);failures(path,url);}
    for(unsigned i=0;i<5;++i){char file[256];snprintf(file,sizeof(file),"%s/%s",path,files[i]);CHECK(!unlink(file));}CHECK(!rmdir(path));
    puts("PASS200 imported CSS complete/detach/adopt/destroy/replacement/close lifecycles and256 pump OOM positions");return 0;
}
