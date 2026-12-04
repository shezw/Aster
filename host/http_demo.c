/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif
#include "posix.h"
#include "net.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <inttypes.h>
#include <sys/resource.h>
typedef struct {bool done;AsterStatus status;unsigned code;size_t bytes,headers;} Result;
static void completed(Aster *a,const AsterHttpResult *r,void *context)
{
    (void)a;Result *out=context;*out=(Result){.done=true,.status=r->status,.code=r->http_status,.bytes=r->body_length,.headers=r->header_count};
    printf("{\"status\":%u,\"http_status\":%u,\"length\":%zu,\"headers\":%zu,\"hex\":\"",r->status,r->http_status,r->body_length,r->header_count);
    const unsigned char *p=r->body;for(size_t i=0;i<r->body_length;++i)printf("%02x",p[i]);printf("\",\"tls_error\":%u}\n",r->tls_error);
}
static bool number(const char *text,size_t *out)
{char *end;errno=0;unsigned long long value=strtoull(text,&end,10);if(errno || !*text || *end || value>SIZE_MAX)return false;*out=(size_t)value;return true;}
int main(int argc,char **argv)
{
    if(argc<2)return 2;
    AsterHttpRequest request={.url=argv[1]};AsterPosixNetOptions options={0};size_t cycles=1,cancel_ms=0,timeout_ms=2000,dns_timeout_ms=1000;const char *ca_path=NULL;
    for(int i=2;i<argc;++i){
        if(!strcmp(argv[i],"--ca") && i+1<argc)ca_path=argv[++i];
        else if(!strcmp(argv[i],"--post") && i+1<argc){request.method=ASTER_HTTP_POST;request.body=argv[++i];request.body_length=strlen(request.body);}
        else if(!strcmp(argv[i],"--head"))request.method=ASTER_HTTP_HEAD;
        else if(!strcmp(argv[i],"--dns") && i+1<argc)options.dns_server=argv[++i];
        else if(!strcmp(argv[i],"--connect-proxy") && i+1<argc)options.connect_proxy=argv[++i];
        else if(!strcmp(argv[i],"--dns-port") && i+1<argc){size_t port;if(!number(argv[++i],&port)||!port||port>65535)return 2;options.dns_port=(uint16_t)port;}
        else if(!strcmp(argv[i],"--dns-timeout-ms") && i+1<argc){if(!number(argv[++i],&dns_timeout_ms)||dns_timeout_ms>600000)return 2;}
        else if(!strcmp(argv[i],"--cycles") && i+1<argc){if(!number(argv[++i],&cycles)||!cycles||cycles>1000)return 2;}
        else if(!strcmp(argv[i],"--cancel-ms") && i+1<argc){if(!number(argv[++i],&cancel_ms)||cancel_ms>600000)return 2;}
        else if(!strcmp(argv[i],"--timeout-ms") && i+1<argc){if(!number(argv[++i],&timeout_ms)||!timeout_ms||timeout_ms>600000)return 2;}
        else if(!strcmp(argv[i],"--limit") && i+1<argc){if(!number(argv[++i],&request.response_limit))return 2;}
        else return 2;
    }
    request.timeout_ns=timeout_ms*UINT64_C(1000000);options.dns_timeout_ns=dns_timeout_ms*UINT64_C(1000000);
    AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();Aster *a=NULL;AsterStatus st=aster_create(&config,&a);
    size_t instance=aster_memory_stats(a).live_bytes;if(st==ASTER_OK)st=aster_posix_network_install(a,NULL,&options);
    if(st==ASTER_OK && ca_path){
        FILE *file=fopen(ca_path,"rb");if(!file)st=ASTER_IO;
        else{
            long size=-1;if(!fseek(file,0,SEEK_END))size=ftell(file);
            unsigned char *ca=NULL;size_t length=0;
            if(size<=0 || size>262144 || fseek(file,0,SEEK_SET))st=ASTER_IO;
            else{ca=aster_allocate(a,(size_t)size);if(!ca)st=ASTER_NOMEM;else length=fread(ca,1,(size_t)size,file);}
            if(st==ASTER_OK && (ferror(file) || length!=(size_t)size))st=ASTER_IO;
            if(st==ASTER_OK){AsterTlsConfig tls={ca,length,ASTER_TLS_CA_PEM};st=aster_tls_configure(a,&tls);}
            aster_free(a,ca);fclose(file);
        }
    }
    size_t base=aster_memory_stats(a).live_bytes,dns_bytes=0;bool clean=true;
    for(size_t i=0;i<cycles && st==ASTER_OK;++i){
        Result result={0};uint64_t id=0,start=aster_now_ns(a);st=aster_http_start(a,&request,completed,&result,&id);
        if(st!=ASTER_OK){printf("{\"start_status\":%u}\n",st);break;}
        bool cancelled=false;
        while(!result.done && st==ASTER_OK){
            uint64_t delay;if(cancel_ms && !cancelled && aster_now_ns(a)-start>=cancel_ms*UINT64_C(1000000)){cancelled=aster_http_cancel(a,id);}
            st=aster_pump(a,64,&delay);
            if(result.done || st!=ASTER_OK)break;
            if(delay>1000000)delay=1000000;
            struct timespec wait={0,(long)delay};while(nanosleep(&wait,&wait)<0 && errno==EINTR){}
        }
        if(!result.done)clean=false;
        dns_bytes=aster_posix_dns_cache_bytes(a);
        if(aster_memory_stats(a).live_bytes!=base+dns_bytes || aster_network_stats(a).requests || aster_network_stats(a).connections)clean=false;
    }
    AsterMemoryStats memory=aster_memory_stats(a);aster_close(a);size_t after=aster_memory_stats(a).live_bytes;
    struct rusage usage={0};getrusage(RUSAGE_SELF,&usage);
#if defined(__APPLE__)
    uint64_t rss=(uint64_t)usage.ru_maxrss;
#else
    uint64_t rss=(uint64_t)usage.ru_maxrss*1024;
#endif
    printf("{\"kind\":\"summary\",\"status\":%u,\"cycles\":%zu,\"peak\":%zu,\"base\":%zu,\"dns_cache_bytes\":%zu,\"closed_live\":%zu,\"instance_live\":%zu,\"clean\":%s,\"process_peak_rss\":%" PRIu64 "}\n",st,cycles,memory.peak_bytes,base,dns_bytes,after,instance,clean?"true":"false",rss);
    aster_destroy(a);return clean && after==instance && st==ASTER_OK?0:1;
}
