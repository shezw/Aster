/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "aster/resource.h"
#include "internal.h"
#include "test_memory.h"
#include <time.h>
#if NET_ENABLE && HTTP_ENABLE
#include "net.h"
#endif
typedef struct {AsterResourceLoad *load;size_t calls,length;AsterStatus status;char text[128],url[256];bool remote,release,close;} Result;
static void loaded(Aster *a,const AsterResourceLoadResult *result,void *context)
{
    Result *r=context;++r->calls;r->status=result->status;r->remote=result->remote;r->length=result->length;
    CHECK(strlen(result->url)<sizeof(r->url));strcpy(r->url,result->url);
    if(r->release){aster_resource_load_release(r->load);r->load=NULL;}
    if(r->close)aster_close(a);
    if(result->length<sizeof(r->text)){if(result->length)memcpy(r->text,result->data,result->length);r->text[result->length]=0;}
    CHECK(aster_pump(a,1,NULL)==(r->close?ASTER_CLOSED:ASTER_BUSY));
}
static void run(Aster *a,Result *r)
{
    uint64_t deadline=aster_now_ns(a)+UINT64_C(5000000000);
    while(!r->calls && aster_now_ns(a)<deadline){
        AsterStatus st=aster_pump(a,100,NULL);CHECK(st==ASTER_OK || (r->close && st==ASTER_CLOSED));
        if(!r->calls)nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
    }
    CHECK(r->calls==1);
}
static void url(Aster *a,const char *base,const char *input,const char *expected,AsterStatus status)
{
    char *out=NULL;bool remote=false;CHECK(aster_resource_resolve(a,base,input,&out,&remote)==status);
    if(status==ASTER_OK){CHECK(!strcmp(out,expected));CHECK(remote==!strncmp(expected,"http",4));}
    else CHECK(!out);
    aster_free(a,out);
}
static void urls(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
    url(a,NULL,"index.html","file:///index.html",ASTER_OK);
    url(a,"ui/main.html","../image%20one.png?q=1#x","file:///image%20one.png?q=1",ASTER_OK);
    url(a,"https://EXAMPLE.com:0443/a/b?q=old","../c?x=新#f","https://example.com/c?x=%E6%96%B0",ASTER_OK);
    url(a,"http://host/a/b","%2e%2e/c","http://host/c",ASTER_OK);
    url(a,"http://host/a","//OTHER:080/x","http://other/x",ASTER_OK);
    url(a,"http://[::1]:8080/a/b","?q=1","http://[::1]:8080/a/b?q=1",ASTER_OK);
    url(a,"http://host/a?x=1","#fragment","http://host/a?x=1",ASTER_OK);
    url(a,NULL,"file://localhost/a/./b/../c/","file:///a/c/",ASTER_OK);
    url(a,"http://host/a//b///","http://host/a//b///","http://host/a//b///",ASTER_OK);
    url(a,NULL,"https://example.com:/a/b","https://example.com/a/b",ASTER_OK);
    url(a,NULL,"http://[::1]:/x","http://[::1]/x",ASTER_OK);
    {
        char long_url[5200];
        memcpy(long_url,"https://example.test/signed?sig=",32);
        memset(long_url+32,'a',5000);
        long_url[5032]=0;
        url(a,NULL,long_url,long_url,ASTER_OK);
    }
    url(a,NULL,"file:///../secret",NULL,ASTER_DENIED);
    url(a,NULL,"file://server/file",NULL,ASTER_DENIED);
    url(a,NULL,"http://user:pass@host/",NULL,ASTER_INVALID);
    url(a,NULL,"http://host:65536/",NULL,ASTER_INVALID);
    url(a,NULL,"data:text/plain,x",NULL,ASTER_UNSUPPORTED);
    for(size_t offset=1;offset<=12;++offset){char *out=NULL;bool remote;
        m.fail_at=m.calls+offset;AsterStatus st=aster_resource_resolve(a,"https://example.test/a/","../b",&out,&remote);
        CHECK(st==ASTER_OK || st==ASTER_NOMEM);m.fail_at=0;aster_free(a,out);CHECK(aster_memory_stats(a).live_bytes==base);}
    OK(aster_destroy(a));CHECK(!m.blocks);
}
static Aster *instance(TestMemory *m,const char *path)
{Aster *a=test_instance(m);OK(aster_mount(a,path));return a;}
static void local(const char *path)
{
    TestMemory m={0};Aster *a=instance(&m,path);size_t base=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<100;++i){Result r={.release=true};AsterResourceLoadOptions options={.url="index.html"};
        OK(aster_resource_load(a,&options,loaded,&r,&r.load));CHECK(!r.calls);run(a,&r);
        CHECK(r.status==ASTER_OK && !r.remote && strstr(r.text,"Aster"));CHECK(aster_memory_stats(a).live_bytes==base);}
    const char *paths[]={"empty.txt","missing.txt","stored.bin","large.txt","file:///a%2fb","file:///%00"};
    AsterStatus expected[]={ASTER_OK,ASTER_NOT_FOUND,ASTER_OK,ASTER_LIMIT,ASTER_DENIED,ASTER_DENIED};
    for(size_t i=0;i<sizeof(paths)/sizeof(*paths);++i){Result r={.release=true};AsterResourceLoadOptions options={.url=paths[i]};
        OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);CHECK(r.status==expected[i]);CHECK(aster_memory_stats(a).live_bytes==base);}
    Result r={0};AsterResourceLoadOptions options={.url="index.html",.remote_initiator=true};
    a->config.policy.remote_to_local=false;CHECK(aster_resource_load(a,&options,loaded,&r,&r.load)==ASTER_DENIED);
    options.remote_initiator=false;OK(aster_resource_load(a,&options,loaded,&r,&r.load));
    CHECK(aster_resource_load_cancel(r.load));run(a,&r);CHECK(r.status==ASTER_CANCELLED && !r.length);
    CHECK(!aster_resource_load_cancel(r.load));aster_resource_load_release(r.load);
    options.timeout_ns=1;r=(Result){.release=true};OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);CHECK(r.status==ASTER_TIMEOUT);
    options.timeout_ns=0;r=(Result){0};OK(aster_resource_load(a,&options,loaded,&r,&r.load));aster_resource_load_release(r.load);OK(aster_pump(a,100,NULL));CHECK(!r.calls);
    for(size_t offset=1;offset<=24;++offset){
        r=(Result){.release=true};m.fail_at=m.calls+offset;AsterStatus st=aster_resource_load(a,&options,loaded,&r,&r.load);
        CHECK(st==ASTER_OK || st==ASTER_NOMEM);
        if(st==ASTER_OK){run(a,&r);CHECK(r.status==ASTER_OK || r.status==ASTER_NOMEM);}
        m.fail_at=0;CHECK(aster_memory_stats(a).live_bytes==base);
    }
    Result held[16]={0}, extra={0};
    for(unsigned i=0;i<16;++i)
        OK(aster_resource_load(a,&options,loaded,&held[i],&held[i].load));
    run(a,&held[15]);
    CHECK(aster_resource_load(a,&options,loaded,&extra,&extra.load)==ASTER_LIMIT && !extra.load);
    for(unsigned i=0;i<16;++i)aster_resource_load_release(held[i].load);
    CHECK(aster_memory_stats(a).live_bytes==base);
    r=(Result){.release=true,.close=true};OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    a=instance(&m,path);r=(Result){0};OK(aster_resource_load(a,&options,loaded,&r,&r.load));OK(aster_destroy(a));CHECK(!r.calls && !m.blocks);
}
#if NET_ENABLE && HTTP_ENABLE
static void queued_lifecycle(Aster *a,const char *url)
{
    Result blockers[4]={0}, waiting[4]={0};
    size_t base=aster_memory_stats(a).live_bytes;
    AsterResourceLoadOptions opt={.base=url,.url="/slow"};
    for(size_t i=0;i<4;++i)
        OK(aster_resource_load(a,&opt,loaded,&blockers[i],&blockers[i].load));
    OK(aster_pump(a,50,NULL));
    CHECK(aster_network_stats(a).requests==4);
    opt.url="/ok";
    for(size_t i=0;i<4;++i){
        opt.timeout_ns=i==2?UINT64_C(10000000):0;
        waiting[i].release=true;
        OK(aster_resource_load(a,&opt,loaded,&waiting[i],&waiting[i].load));
    }
    OK(aster_pump(a,50,NULL));
    CHECK(a->http_wait_head && a->http_wait_head->context==waiting[0].load && a->http_wait_tail && a->http_wait_tail->context==waiting[3].load);
    CHECK(aster_resource_load_cancel(waiting[1].load));
    aster_resource_load_release(waiting[3].load);
    run(a,&waiting[2]);
    CHECK(waiting[2].status==ASTER_TIMEOUT && waiting[1].status==ASTER_CANCELLED);
    CHECK(!waiting[0].calls && !waiting[3].calls && a->http_wait_head && a->http_wait_head->context==waiting[0].load);
    for(size_t i=0;i<4;++i)aster_resource_load_release(blockers[i].load);
    run(a,&waiting[0]);
    CHECK(waiting[0].status==ASTER_OK && !strcmp(waiting[0].text,"hello"));
    CHECK(!a->http_wait_head && !a->http_wait_tail && !a->timers &&
          aster_memory_stats(a).live_bytes==base);
}
#endif
static void network(const char *path,const char *base_url)
{
    TestMemory m={0};Aster *a=instance(&m,path);Result r={0};AsterResourceLoadOptions options={.base=base_url,.url="/ok"};
#if NET_ENABLE && HTTP_ENABLE
    OK(aster_posix_network_install(a,NULL,NULL));queued_lifecycle(a,base_url);size_t base=aster_memory_stats(a).live_bytes;
    const char *paths[]={"/ok","/redirect","/loop","/file","/missing","/broken","/large","/gzip","/deflate","/members","/optional","/stacked","/repeated","/unknown-chain",
                         "/crc","/size","/truncated","/header-crc","/no-filename-end","/damaged-zlib"};
    AsterStatus expected[]={ASTER_OK,ASTER_OK,ASTER_LIMIT,ASTER_DENIED,ASTER_NOT_FOUND,ASTER_CORRUPT,ASTER_LIMIT,
        ASTER_OK,ASTER_OK,ASTER_OK,ASTER_OK,ASTER_OK,ASTER_OK,ASTER_OK,
        ASTER_CORRUPT,ASTER_CORRUPT,ASTER_CORRUPT,ASTER_CORRUPT,ASTER_CORRUPT,ASTER_CORRUPT};
    for(size_t i=0;i<sizeof(paths)/sizeof(*paths);++i){r=(Result){.release=true};options.url=paths[i];
        OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);
        if(r.status!=expected[i])fprintf(stderr,"%s: got %s expected %s\n",paths[i],aster_status_string(r.status),aster_status_string(expected[i]));
        CHECK(r.status==expected[i] && r.remote);if(r.status==ASTER_OK)CHECK(!strcmp(r.text,"hello"));
        CHECK(aster_memory_stats(a).live_bytes==base);}
    options.max_bytes=1024;options.url="/expanded-limit";r=(Result){.release=true};
    OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);CHECK(r.status==ASTER_LIMIT);
    options.url="/exact-limit";r=(Result){.release=true};
    OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);CHECK(r.status==ASTER_OK && r.length==1024);
    CHECK(aster_memory_stats(a).live_bytes==base);
    /* Per-resource upper bounds intersect the transport bound. Large allowed
     * size must not reject small responses or bypass the global body cap. */
    options.max_bytes=2u*1024u*1024u;options.url="/ok";r=(Result){.release=true};
    OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);CHECK(r.status==ASTER_OK && !strcmp(r.text,"hello"));
    options.url="/large";r=(Result){.release=true};OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);CHECK(r.status==ASTER_LIMIT);
    options.max_bytes=4;options.url="/ok";r=(Result){.release=true};OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);CHECK(r.status==ASTER_LIMIT);
    CHECK(aster_memory_stats(a).live_bytes==base);options.max_bytes=0;
    options.url="/slow";options.timeout_ns=UINT64_C(10000000);r=(Result){.release=true};
    OK(aster_resource_load(a,&options,loaded,&r,&r.load));run(a,&r);CHECK(r.status==ASTER_TIMEOUT);
    options.timeout_ns=0;r=(Result){.release=true};OK(aster_resource_load(a,&options,loaded,&r,&r.load));
    OK(aster_pump(a,1,NULL));CHECK(aster_resource_load_cancel(r.load));run(a,&r);CHECK(r.status==ASTER_CANCELLED);
    options.url="/ok";a->config.policy.remote_resources=false;CHECK(aster_resource_load(a,&options,loaded,&r,&r.load)==ASTER_DENIED);
    a->config.policy.remote_resources=true;a->config.policy.network=false;CHECK(aster_resource_load(a,&options,loaded,&r,&r.load)==ASTER_DENIED);
    a->config.policy.network=true;
    for(size_t n=1;n<=96;++n){r=(Result){.release=true};m.fail_at=m.calls+n;
        AsterStatus st=aster_resource_load(a,&options,loaded,&r,&r.load);CHECK(st==ASTER_OK || st==ASTER_NOMEM);
        if(st==ASTER_OK){run(a,&r);CHECK(r.status==ASTER_OK || r.status==ASTER_NOMEM);}
        m.fail_at=0;CHECK(aster_memory_stats(a).live_bytes==base);}
    r=(Result){0};options.url="/slow";OK(aster_resource_load(a,&options,loaded,&r,&r.load));OK(aster_pump(a,1,NULL));
#else
    CHECK(aster_resource_load(a,&options,loaded,&r,&r.load)==ASTER_UNSUPPORTED);
#endif
    OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
}
int main(int argc,char **argv)
{CHECK(argc==4);urls();local(argv[1]);local(argv[2]);network(argv[1],argv[3]);puts("PASS resource URLs, directory/ZIP, policies, redirects, cancel/timeout/close, 100 load cycles and OOM");return 0;}
