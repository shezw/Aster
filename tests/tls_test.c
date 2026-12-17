/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "aster/net.h"
#include "net.h"
#include "internal.h"
#include "test_memory.h"
#include <time.h>
typedef struct {unsigned calls;AsterStatus status;AsterTlsError tls_error;size_t bytes;} Result;
static void complete(Aster *a,const AsterHttpResult *r,void *context)
{(void)a;Result *out=context;++out->calls;out->status=r->status;out->tls_error=r->tls_error;out->bytes=r->body_length;}
static void pause_tick(void){struct timespec delay={0,1000000};nanosleep(&delay,NULL);}
static void run(Aster *a,Result *r)
{
    uint64_t deadline=aster_now_ns(a)+UINT64_C(5000000000);
    while(!r->calls && aster_now_ns(a)<deadline){OK(aster_pump(a,64,NULL));pause_tick();}
    CHECK(r->calls==1);
}
static uint64_t start(Aster *a,const char *url,Result *r)
{uint64_t id;AsterHttpRequest q={.url=url,.timeout_ns=UINT64_C(3000000000)};OK(aster_http_start(a,&q,complete,r,&id));return id;}
static Aster *instance(TestMemory *m,const AsterTlsConfig *ca)
{Aster *a=test_instance(m);OK(aster_posix_network_install(a,NULL,NULL));if(ca)OK(aster_tls_configure(a,ca));return a;}
/* Simulate a busy GUI that grants transport one poll per frame. The peer is
 * an independent TLS 1.3 server on loopback with a ready five-byte body. */
static void sparse_pumps(const AsterTlsConfig *ca,const char *url)
{
    TestMemory memory={0};
    Aster *a=instance(&memory,ca);
    Result result={0};
    start(a,url,&result);
    const struct timespec frame={0,60000000};
    unsigned pumps=0;
    while(!result.calls && pumps<32){
        OK(aster_pump(a,64,NULL));
        ++pumps;
        if(!result.calls)nanosleep(&frame,NULL);
    }
    printf("Loopback TLS 1.3, 60 ms pump interval: %u pumps, status %d\n",pumps,result.status);
    CHECK(result.calls==1 && result.status==ASTER_OK && result.bytes==5);
    CHECK(pumps<=14);
    OK(aster_destroy(a));
    CHECK(!memory.blocks && !memory.bytes);
}

static void replace_trust_while_idle(const AsterTlsConfig *ca,const char *url)
{
    TestMemory m={0};Aster *a=instance(&m,ca);Result result={0};
    OK(aster_http_set_idle_timeout(a,UINT64_C(1000000000)));
    start(a,url,&result);run(a,&result);
    CHECK(result.status==ASTER_OK && aster_network_stats(a).connections==1);
    AsterTlsConfig corrupt={"invalid",7,ASTER_TLS_CA_PEM};
    CHECK(aster_tls_configure(a,&corrupt)==ASTER_CORRUPT && aster_network_stats(a).connections==1);
    OK(aster_tls_configure(a,ca));CHECK(!aster_network_stats(a).connections);
    result=(Result){0};start(a,url,&result);run(a,&result);CHECK(result.status==ASTER_OK);
    OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
}
static void isolated(const AsterTlsConfig *ca,const char *url,const char *slow)
{
    TestMemory am={0},bm={0};Aster *a=instance(&am,ca),*b=instance(&bm,ca);
    size_t base=aster_memory_stats(b).live_bytes;Result ar={0},br={0};start(a,url,&ar);start(b,slow,&br);
    for(unsigned i=0;i<5000 && !ar.calls;++i){OK(aster_pump(a,64,NULL));OK(aster_pump(b,64,NULL));pause_tick();}
    CHECK(ar.calls==1 && ar.status==ASTER_OK && !br.calls);
    CHECK(aster_tls_configure(b,ca)==ASTER_BUSY);
    OK(aster_destroy(a));CHECK(!am.blocks && !am.bytes);
    run(b,&br);CHECK(br.status==ASTER_OK && br.bytes==5);CHECK(aster_memory_stats(b).live_bytes==base);
    br=(Result){0};start(b,url,&br);run(b,&br);CHECK(br.status==ASTER_OK);
    OK(aster_destroy(b));CHECK(!bm.blocks && !bm.bytes);
}
static void concurrent(const AsterTlsConfig *ca,const char *url)
{
    TestMemory m={0};Aster *a=instance(&m,ca);size_t base=aster_memory_stats(a).live_bytes;Result r[4]={{0}};
    for(unsigned i=0;i<4;++i)start(a,url,&r[i]);
    for(unsigned i=0;i<4;++i){if(!r[i].calls)run(a,&r[i]);CHECK(r[i].calls==1 && r[i].status==ASTER_OK);}
    CHECK(aster_memory_stats(a).live_bytes==base);
    printf("TLS four connections: peak=%zu base=%zu\n",aster_memory_stats(a).peak_bytes,base);
    OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
}
#if !(defined(MCU_OPTIMIZE) && MCU_OPTIMIZE)
/* Desktop hosts allow 16 simultaneous HTTPS requests. Ensure TLS 1.3 PSA key
 * slots handle 16 concurrent handshakes and active sessions without -141. */
static void concurrent_desktop(const AsterTlsConfig *ca,char *const urls[3])
{
    TestMemory m={0};AsterConfig cfg;aster_config_init(&cfg);cfg.memory_limit=SIZE_MAX;
    cfg.platform=aster_posix_platform();cfg.platform.context=&m;cfg.platform.allocate=test_allocate;cfg.platform.deallocate=test_free;
    Aster *a=NULL;OK(aster_create(&cfg,&a));
    AsterNetLimits limits;aster_net_limits_init(&limits);limits.requests=16;
    OK(aster_posix_network_install(a,&limits,NULL));OK(aster_tls_configure(a,ca));
    size_t base=aster_memory_stats(a).live_bytes;Result r[16]={{0}};
    /* Keep all 16 handshakes in flight without exceeding the six
     * concurrent HTTP/1.1 requests allowed per origin. */
    for(unsigned i=0;i<16;++i)start(a,urls[i%3],&r[i]);
    for(unsigned i=0;i<16;++i){
        if(!r[i].calls)run(a,&r[i]);
        if(r[i].calls!=1 || r[i].status!=ASTER_OK || r[i].bytes!=5)
            fprintf(stderr,"desktop tls[%u]: calls=%u status=%d tls_error=%d bytes=%zu\n",i,r[i].calls,r[i].status,r[i].tls_error,r[i].bytes);
        CHECK(r[i].calls==1 && r[i].status==ASTER_OK && r[i].bytes==5);
    }
    CHECK(aster_memory_stats(a).live_bytes==base);
    printf("TLS sixteen desktop connections: peak=%zu base=%zu\n",aster_memory_stats(a).peak_bytes,base);
    OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
}
#endif
static int64_t invalid_clock(void *unused){(void)unused;return -1;}
static int64_t future_clock(void *unused){(void)unused;return INT64_C(2524608000000);}
static int64_t past_clock(void *unused){(void)unused;return INT64_C(946684800000);}
static AsterStatus broken_random(void *unused,void *data,size_t bytes){(void)unused;(void)data;(void)bytes;return ASTER_IO;}
static void prerequisites(const AsterTlsConfig *ca,const char *url)
{
    TestMemory m={0};Aster *a=instance(&m,NULL);size_t base=aster_memory_stats(a).live_bytes;
    a->config.platform.random_bytes=NULL;CHECK(aster_tls_configure(a,ca)==ASTER_UNSUPPORTED);
    a->config.platform.random_bytes=aster_posix_platform().random_bytes;
    a->config.platform.wall_time_ms=invalid_clock;CHECK(aster_tls_configure(a,ca)==ASTER_DENIED);
    CHECK(aster_memory_stats(a).live_bytes==base);
    a->config.platform.wall_time_ms=aster_posix_platform().wall_time_ms;OK(aster_tls_configure(a,ca));base=aster_memory_stats(a).live_bytes;
    AsterTlsConfig corrupt={"invalid",7,ASTER_TLS_CA_PEM};CHECK(aster_tls_configure(a,&corrupt)==ASTER_CORRUPT);
    CHECK(aster_memory_stats(a).live_bytes==base);
    Result r={0};start(a,url,&r);run(a,&r);CHECK(r.status==ASTER_OK);
    a->config.platform.wall_time_ms=future_clock;r=(Result){0};start(a,url,&r);run(a,&r);CHECK(r.status==ASTER_DENIED && r.tls_error==ASTER_TLS_ERROR_CERTIFICATE);
    a->config.platform.wall_time_ms=past_clock;r=(Result){0};start(a,url,&r);run(a,&r);CHECK(r.status==ASTER_DENIED && r.tls_error==ASTER_TLS_ERROR_CERTIFICATE);
    a->config.platform.wall_time_ms=aster_posix_platform().wall_time_ms;
    a->config.platform.random_bytes=broken_random;r=(Result){0};start(a,url,&r);run(a,&r);CHECK(r.status==ASTER_IO && r.tls_error==ASTER_TLS_ERROR_ENTROPY);
    a->config.platform.random_bytes=aster_posix_platform().random_bytes;r=(Result){0};start(a,url,&r);run(a,&r);CHECK(r.status==ASTER_OK);
    CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
}
static void allocation_failures(const AsterTlsConfig *ca,const char *url)
{
    for(size_t offset=1;offset<=128;++offset){
        TestMemory m={0};Aster *a=instance(&m,NULL);size_t base=aster_memory_stats(a).live_bytes;
        m.fail_at=m.calls+offset;AsterStatus st=aster_tls_configure(a,ca);CHECK(st==ASTER_OK || st==ASTER_NOMEM);
        m.fail_at=0;if(st!=ASTER_OK){CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_tls_configure(a,ca));}
        OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
    }
    TestMemory m={0};Aster *a=instance(&m,ca);size_t base=aster_memory_stats(a).live_bytes;
    for(size_t offset=1;offset<=128;++offset){
        m.fail_at=m.calls+offset;Result r={0};uint64_t id;AsterHttpRequest q={.url=url,.timeout_ns=UINT64_C(3000000000)};
        AsterStatus st=aster_http_start(a,&q,complete,&r,&id);CHECK(st==ASTER_OK || st==ASTER_NOMEM);
        if(st==ASTER_OK){run(a,&r);CHECK(r.status==ASTER_OK || r.status==ASTER_NOMEM);}
        m.fail_at=0;CHECK(aster_memory_stats(a).live_bytes==base);
    }
    Result r={0};start(a,url,&r);run(a,&r);CHECK(r.status==ASTER_OK);
    printf("TLS allocation recovery: peak=%zu base=%zu\n",aster_memory_stats(a).peak_bytes,base);
    OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
}
int main(int argc,char **argv)
{
    CHECK(argc==7);unsigned char pem[8192],der[8192];FILE *file=fopen(argv[1],"rb");CHECK(file);
    size_t pn=fread(pem,1,sizeof(pem),file);CHECK(feof(file));fclose(file);
    file=fopen(argv[2],"rb");CHECK(file);size_t dn=fread(der,1,sizeof(der),file);CHECK(feof(file));fclose(file);
    AsterTlsConfig ca={pem,pn,ASTER_TLS_CA_PEM};sparse_pumps(&ca,argv[3]);replace_trust_while_idle(&ca,argv[3]);isolated(&ca,argv[3],argv[4]);concurrent(&ca,argv[4]);
#if !(defined(MCU_OPTIMIZE) && MCU_OPTIMIZE)
    concurrent_desktop(&ca,&argv[4]);
#endif
    prerequisites(&ca,argv[3]);allocation_failures(&ca,argv[3]);
    ca=(AsterTlsConfig){der,dn,ASTER_TLS_CA_DER};TestMemory m={0};Aster *a=instance(&m,&ca);Result r={0};start(a,argv[3],&r);run(a,&r);CHECK(r.status==ASTER_OK);
    r=(Result){0};start(a,argv[4],&r);for(unsigned i=0;i<10;++i){OK(aster_pump(a,64,NULL));pause_tick();}
    aster_close(a);CHECK(!r.calls);CHECK(aster_tls_configure(a,&ca)==ASTER_CLOSED);OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
    puts("PASS: native TLS multi-instance isolation, transactional CA, clock/entropy failures, 256 OOM positions, pending close and DER");return 0;
}
