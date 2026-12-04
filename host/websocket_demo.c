/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif
#include "posix.h"
#include "net.h"
#include "aster/websocket.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <inttypes.h>
#include <sys/resource.h>
typedef struct {
    bool done,passive,binary,close_after_send,close_app;
    size_t size;const char *text;AsterStatus action;
} Result;
static uint32_t hash(const void *data,size_t length)
{const unsigned char *p=data;uint32_t h=2166136261u;for(size_t i=0;i<length;++i)h=(h^p[i])*16777619u;return h;}
static void event(Aster *a,const AsterWebSocketEvent *e,void *context)
{
    Result *r=context;
    printf("{\"event\":%u,\"status\":%u,\"tls_error\":%u,\"binary\":%s,\"length\":%zu,\"hash\":%" PRIu32 ",\"code\":%u,\"clean\":%s,\"protocol\":\"%s\"}\n",
        e->type,e->status,e->tls_error,e->binary?"true":"false",e->length,hash(e->data,e->length),e->close_code,e->was_clean?"true":"false",e->protocol);
    if(e->type==ASTER_WS_EVENT_OPEN){
        if(r->close_app){aster_close(a);r->done=true;return;}
        if(!r->passive){
            if(r->binary){
                unsigned char *p=aster_allocate(a,r->size?r->size:1);
                if(!p)r->action=ASTER_NOMEM;
                else{for(size_t i=0;i<r->size;++i)p[i]=(unsigned char)(i%251);r->action=aster_websocket_send(a,e->id,true,p,r->size);aster_free(a,p);}
            }else r->action=aster_websocket_send(a,e->id,false,r->text,strlen(r->text));
            if(r->action==ASTER_OK && r->close_after_send)r->action=aster_websocket_close(a,e->id,1000,"done",4);
            if(r->action!=ASTER_OK)aster_websocket_abort(a,e->id);
        }
    }
    if(e->type==ASTER_WS_EVENT_CLOSE)r->done=true;
}
static bool number(const char *text,size_t *out)
{char *end;errno=0;unsigned long long n=strtoull(text,&end,10);if(errno || !*text || *end || n>SIZE_MAX)return false;*out=(size_t)n;return true;}
static AsterStatus trust(Aster *a,const char *path)
{
    if(!path)return ASTER_OK;FILE *f=fopen(path,"rb");if(!f)return ASTER_IO;
    long size=-1;if(!fseek(f,0,SEEK_END))size=ftell(f);AsterStatus st=ASTER_IO;void *data=NULL;
    if(size>0 && size<=262144 && !fseek(f,0,SEEK_SET)){
        data=aster_allocate(a,(size_t)size);if(!data)st=ASTER_NOMEM;
        else if(fread(data,1,(size_t)size,f)==(size_t)size && !ferror(f)){
            AsterTlsConfig tls={data,(size_t)size,ASTER_TLS_CA_PEM};st=aster_tls_configure(a,&tls);
        }
    }
    aster_free(a,data);fclose(f);return st;
}
int main(int argc,char **argv)
{
    if(argc<2)return 2;
    const char *ca=NULL,*protocols[16];size_t cycles=1,cancel_ms=0,timeout_ms=2000,close_ms=200;
    Result mode={.text="Aster WS"};AsterWebSocketConfig ws={.url=argv[1],.protocols=protocols};
    for(int i=2;i<argc;++i){
        if(!strcmp(argv[i],"--ca") && i+1<argc)ca=argv[++i];
        else if(!strcmp(argv[i],"--protocol") && i+1<argc && ws.protocol_count<16)protocols[ws.protocol_count++]=argv[++i];
        else if(!strcmp(argv[i],"--origin") && i+1<argc)ws.origin=argv[++i];
        else if(!strcmp(argv[i],"--text") && i+1<argc)mode.text=argv[++i];
        else if(!strcmp(argv[i],"--size") && i+1<argc){mode.binary=true;if(!number(argv[++i],&mode.size)||mode.size>262144)return 2;}
        else if(!strcmp(argv[i],"--passive"))mode.passive=true;
        else if(!strcmp(argv[i],"--close-after-send"))mode.close_after_send=true;
        else if(!strcmp(argv[i],"--close-app"))mode.close_app=true;
        else if(!strcmp(argv[i],"--cycles") && i+1<argc){if(!number(argv[++i],&cycles)||!cycles||cycles>1000)return 2;}
        else if(!strcmp(argv[i],"--cancel-ms") && i+1<argc){if(!number(argv[++i],&cancel_ms)||cancel_ms>600000)return 2;}
        else if(!strcmp(argv[i],"--timeout-ms") && i+1<argc){if(!number(argv[++i],&timeout_ms)||!timeout_ms||timeout_ms>600000)return 2;}
        else if(!strcmp(argv[i],"--close-ms") && i+1<argc){if(!number(argv[++i],&close_ms)||!close_ms||close_ms>600000)return 2;}
        else if(!strcmp(argv[i],"--limit") && i+1<argc){if(!number(argv[++i],&ws.message_limit))return 2;}
        else return 2;
    }
    ws.timeout_ns=timeout_ms*UINT64_C(1000000);ws.close_timeout_ns=close_ms*UINT64_C(1000000);
    AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();Aster *a=NULL;
    AsterStatus st=aster_create(&config,&a);if(st!=ASTER_OK)return 1;
    size_t instance=aster_memory_stats(a).live_bytes;st=aster_posix_network_install(a,NULL,NULL);
    if(st==ASTER_OK)st=trust(a,ca);size_t base=aster_memory_stats(a).live_bytes;bool clean=true;size_t completed=0;
    for(size_t i=0;i<cycles && st==ASTER_OK;++i){
        Result result=mode;uint64_t id=0,start=aster_now_ns(a);st=aster_websocket_connect(a,&ws,event,&result,&id);
        if(st!=ASTER_OK){printf("{\"start_status\":%u}\n",st);break;}
        bool cancelled=false;
        while(!result.done && st==ASTER_OK){
            if(cancel_ms && !cancelled && aster_now_ns(a)-start>=cancel_ms*UINT64_C(1000000))cancelled=aster_websocket_abort(a,id);
            uint64_t delay=0;st=aster_pump(a,64,&delay);
            if(result.done || st!=ASTER_OK)break;
            /* External harness deadline also catches an accidentally idle OPEN. */
            if(aster_now_ns(a)-start>UINT64_C(10000000000)){aster_websocket_abort(a,id);clean=false;}
            if(delay>1000000)delay=1000000;struct timespec wait={0,(long)delay};while(nanosleep(&wait,&wait)<0 && errno==EINTR){}
        }
        if(mode.close_app && st==ASTER_CLOSED)st=ASTER_OK;
        if(!result.done || result.action!=ASTER_OK)clean=false;else ++completed;
        if(aster_memory_stats(a).live_bytes!=(mode.close_app?instance:base+aster_posix_dns_cache_bytes(a)) || aster_network_stats(a).requests || aster_network_stats(a).connections)clean=false;
        if(mode.close_app)break;
    }
    AsterMemoryStats memory=aster_memory_stats(a);aster_close(a);size_t after=aster_memory_stats(a).live_bytes;
    struct rusage usage={0};getrusage(RUSAGE_SELF,&usage);
#if defined(__APPLE__)
    uint64_t rss=(uint64_t)usage.ru_maxrss;
#else
    uint64_t rss=(uint64_t)usage.ru_maxrss*1024;
#endif
    printf("{\"kind\":\"summary\",\"status\":%u,\"cycles\":%zu,\"peak\":%zu,\"base\":%zu,\"closed_live\":%zu,\"instance_live\":%zu,\"clean\":%s,\"process_peak_rss\":%" PRIu64 "}\n",
        st,completed,memory.peak_bytes,base,after,instance,clean?"true":"false",rss);
    aster_destroy(a);return clean && after==instance && st==ASTER_OK?0:1;
}
