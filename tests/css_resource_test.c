/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "document_style_internal.h"
#include "constructed.h"
#include "test_memory.h"
#if NET_ENABLE && HTTP_ENABLE
#include "net.h"
#endif
#include <time.h>
#include <unistd.h>
typedef struct {Aster *owner;unsigned events,mode;const char *replacement;} Result;
static AsterStatus event(void *context,AsterNode *node,const char *name,const DomUIEvent *detail,bool *cancel)
{
    (void)detail;(void)cancel;Result *r=context;CHECK(!strcmp(name,"load"));++r->events;
    if(r->events==1 && r->mode==5)OK(aster_node_set_attribute(node,"href",r->replacement,strlen(r->replacement)));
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
    char html[1024];int count=snprintf(html,sizeof(html),"<!doctype html><link rel=stylesheet href='%s'><p>styled</p>",url);
    CHECK(count>0 && (size_t)count<sizeof(html));OK(aster_html_parser_feed(p,html,(size_t)count,true));OK(aster_html_parser_destroy(p));
    if(r){r->owner=a;d->script=r;d->script_ui_event=event;}
    return a;
}
static void clean(Aster *a,TestMemory *m)
{aster_close(a);CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));OK(aster_destroy(a));CHECK(!m->bytes && !m->blocks);}
static void empty_link_catalog(const char *app)
{
    TestMemory memory={0};AsterDocument *doc;Result events={0};
    Aster *a=create(&memory,app,"",&doc,&events);
    CssDocumentStyle *style;OK(css_document_style_acquire(doc,&style));
    OK(css_document_style_flush(style));
    AsterNode **owners,*link=find(doc,"link");size_t count;
    OK(css_sheet_catalog(doc->root,&owners,&count));
    CHECK(!count && !css_document_style_needs_update(style));
    OK(aster_node_set_attribute(link,"href","blue.css",8));
    /* Local parsing commits immediately and the load event is a later task.
     * A synchronous read between them must not need a second cascade. */
    OK(css_document_resources_update(doc));CHECK(css_document_resources_pending(doc,false));
    const CssComputed *computed;
    OK(css_document_style_get(style,find(doc,"p"),&computed));
    CHECK(computed->values[CSS_COLOR].data.color[2]==1 && events.events==0);
    uint64_t revision=doc->revision;
    pump(a,doc);
    CHECK(doc->revision==revision && !css_document_style_needs_update(style));
    OK(css_document_style_get(style,find(doc,"p"),&computed));
    CHECK(computed->values[CSS_COLOR].data.color[2]==1 && events.events==1);
    OK(css_sheet_catalog(doc->root,&owners,&count));CHECK(count==1 && owners[0]==link);
    CssConstructed *sheet;OK(css_sheet_associate(link,&sheet));++sheet->references;
    OK(aster_node_remove_attribute(link,"href"));
    OK(css_document_style_get(style,find(doc,"p"),&computed));
    CHECK(computed->values[CSS_COLOR].data.color[2]==0 && !sheet->owner_node);
    css_constructed_release(sheet);
    OK(css_sheet_catalog(doc->root,&owners,&count));CHECK(!count && !css_document_style_needs_update(style));
    CHECK(events.events==1 && !css_document_resources_pending(doc,false));
    clean(a,&memory);
}
static void lifecycle(const char *app,const char *url,const char *replacement)
{
    for(unsigned i=0;i<100;++i){
        TestMemory m={0};AsterDocument *d;Result r={.mode=i%7,.replacement=replacement};Aster *a=create(&m,app,url,&d,&r);
        OK(css_document_resources_update(d));CHECK(css_document_resources_pending(d,true));
        AsterNode *link=find(d,"link");CHECK(link);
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
int main(int argc,char **argv)
{
    CHECK(argc<=2);char path[]="/tmp/aster-css-resource-XXXXXX";CHECK(mkdtemp(path));
    const char *files[]={"blue.css","green.css","index.html"},*sources[]={"p{color:blue}","p{color:green}","<!doctype html><p>mount</p>"};
    for(unsigned i=0;i<3;++i){char file[256];snprintf(file,sizeof(file),"%s/%s",path,files[i]);FILE *f=fopen(file,"wb");CHECK(f);CHECK(fwrite(sources[i],1,strlen(sources[i]),f)==strlen(sources[i]));CHECK(!fclose(f));}
    char url[512]="blue.css",replacement[512]="green.css";
    if(argc==2){snprintf(url,sizeof(url),"%sblue.css",argv[1]);snprintf(replacement,sizeof(replacement),"%sdynamic.css",argv[1]);}
    empty_link_catalog(path);
    lifecycle(path,url,replacement);failures(path,url);
    for(unsigned i=0;i<3;++i){char file[256];snprintf(file,sizeof(file),"%s/%s",path,files[i]);CHECK(!unlink(file));}CHECK(!rmdir(path));
    puts("PASS100 CSS complete/detach/adopt/destroy/replacement/close lifecycles and128 pump OOM positions");return 0;
}
