/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "script_internal.h"
#include "tree_internal.h"
#include "net.h"
#include "test_memory.h"
#include <time.h>
typedef struct {size_t errors,completed;AsterStatus status;} Result;
static void log_message(void *context,bool error,const char *text,size_t length)
{(void)text;(void)length;if(error)++((Result *)context)->errors;}
static void loaded(AsterDocument *d,AsterStatus status,void *context)
{(void)d;Result *r=context;++r->completed;r->status=status;}
static Aster *create(TestMemory *m,const char *app,AsterDocument **d,AsterScript **s,Result *r)
{
    Aster *a=test_instance(m);OK(aster_mount(a,app));OK(aster_posix_network_install(a,NULL,NULL));
    OK(aster_document_create(a,d));AsterScriptConfig config={.context=r,.log=log_message,.stack_limit=4194304};
    OK(aster_script_create(*d,&config,s));return a;
}
static void pump(Aster *a)
{AsterStatus status=aster_pump(a,100,NULL);CHECK(status==ASTER_OK || status==ASTER_NOMEM);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);}
static void wait_parser(Aster *a,AsterHTMLParser *p)
{
    uint64_t end=aster_now_ns(a)+UINT64_C(5000000000);
    while(aster_html_parser_paused(p) && aster_now_ns(a)<end)pump(a);
    CHECK(!aster_html_parser_paused(p));
}
static void clean(Aster *a,TestMemory *m)
{aster_close(a);CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));OK(aster_destroy(a));CHECK(!m->bytes && !m->blocks);}
int main(int argc,char **argv)
{
    CHECK(argc==3);char html[1024];int length=snprintf(html,sizeof(html),"<!doctype html><script src=\"%stiny.js\"></script><p id=tail>after</p>",argv[2]);
    CHECK(length>0 && (size_t)length<sizeof(html));AsterHTMLOptions options={.scripting=true};
    for(unsigned i=0;i<100;++i){
        TestMemory m={0};AsterDocument *d;AsterScript *s;Result r={0};Aster *a=create(&m,argv[1],&d,&s,&r);
        AsterHTMLParser *p;OK(aster_html_parser_create(d,NULL,&options,&p));OK(aster_html_parser_feed(p,html,(size_t)length,true));
        CHECK(aster_html_parser_paused(p) && s->blocking_scripts);
        CHECK(aster_html_parser_feed(p,"ignored",7,false)==ASTER_BUSY);
        if(i%4==0){wait_parser(a,p);CHECK(!r.errors && p->complete && !s->blocking_scripts && !a->resource_loads);
            const char *check="if(runs!==1 || !document.getElementById('tail'))throw Error('resume failed')";
            OK(aster_script_evaluate(s,check,strlen(check),"check.js",false));OK(aster_html_parser_destroy(p));}
        else if(i%4==1){OK(aster_html_parser_destroy(p));CHECK(!s->blocking_scripts && !a->resource_loads);}
        else if(i%4==2){OK(aster_script_destroy(s));CHECK(!aster_html_parser_paused(p) && !a->resource_loads);
            CHECK(aster_html_parser_feed(p,NULL,0,true)==ASTER_CANCELLED);OK(aster_html_parser_destroy(p));}
        clean(a,&m);
    }
    for(size_t offset=1;offset<=128;++offset){
        TestMemory m={0};AsterDocument *d;AsterScript *s;Result r={0};Aster *a=create(&m,argv[1],&d,&s,&r);
        AsterHTMLParser *p;OK(aster_html_parser_create(d,NULL,&options,&p));m.fail_at=m.calls+offset;
        AsterStatus status=aster_html_parser_feed(p,html,(size_t)length,true);CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        wait_parser(a,p);m.fail_at=0;OK(aster_html_parser_destroy(p));CHECK(!a->resource_loads && !s->blocking_scripts);clean(a,&m);
    }
    /* Cancel after an actual HTTP document has paused on another HTTP request. */
    for(unsigned i=0;i<10;++i){
        TestMemory m={0};AsterDocument *d;AsterScript *s;Result r={0};Aster *a=create(&m,argv[1],&d,&s,&r);
        AsterResourceLoadOptions source={.base=argv[2],.url="hold.html"};OK(aster_document_load_async(d,&source,NULL,loaded,&r));
        uint64_t end=aster_now_ns(a)+UINT64_C(5000000000);
        while(!s->blocking_scripts && aster_now_ns(a)<end)pump(a);
        CHECK(s->blocking_scripts && !r.completed);CHECK(aster_document_load_cancel(d));CHECK(!aster_document_load_cancel(d));
        while(!r.completed && aster_now_ns(a)<end)pump(a);
        CHECK(r.completed==1 && r.status==ASTER_CANCELLED && !s->blocking_scripts && !a->resource_loads && !d->loading);clean(a,&m);
    }
    puts("PASS100 paused parser lifecycles,128 OOM positions,10 actual HTTP document cancellations");return 0;
}
