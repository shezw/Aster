/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif
#include "aster/script.h"
#if defined(ASTER_EMB_DEMO)
#include "aster/emb_mock.h"
#endif
#if defined(ASTER_DOCUMENT_VIEW)
#include "aster/view.h"
#endif
#include "posix.h"
#ifdef ASTER_DESKTOP_STORAGE
#include "storage.h"
#endif
#if defined(ASTER_NETWORK_HOST)
#include "network.h"
#endif
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>
#if defined(ASTER_SCRIPT_ENGINE_TEST)
AsterStatus aster_test_engine_hooks(AsterScript *);
#endif

static void json_string(const char *text,size_t length)
{
    putchar('"');
    for (size_t i=0;i<length;++i) {
        unsigned char c=(unsigned char)text[i];
        if (c=='"' || c=='\\') { putchar('\\'); putchar(c); }
        else if (c<32) printf("\\u%04x",c);
        else if (c==0xed && i+2<length && (unsigned char)text[i+1]>=0xa0 && (unsigned char)text[i+1]<=0xbf) {
            unsigned point=((c&15)<<12)|(((unsigned char)text[i+1]&63)<<6)|((unsigned char)text[i+2]&63);
            printf("\\u%04x",point); i+=2;
        } else putchar(c);
    }
    putchar('"');
}
static void log_message(void *opaque,bool error,const char *text,size_t length)
{
    size_t *errors=opaque; if (error) ++*errors;
    printf("{\"kind\":\"%s\",\"message\":",error ? "exception" : "console");
    json_string(text,length); puts("}");
}
static bool number(const char *text,size_t *result)
{
    if (*text<'0' || *text>'9') return false;
    char *end; errno=0; unsigned long long value=strtoull(text,&end,10); size_t scale=1;
    if (*end=='M' && !end[1]) scale=1024*1024;
    else if (*end) return false;
    if (errno || value>SIZE_MAX/scale) return false;
    *result=(size_t)value*scale; return true;
}
typedef struct {bool done;AsterStatus status;} DocumentLoadState;
static void document_loaded(AsterDocument *document,AsterStatus status,void *context)
{(void)document;DocumentLoadState *load=context;load->done=true;load->status=status;}
int main(int argc,char **argv)
{
#ifdef ASTER_DESKTOP_STORAGE
    const char *profile_path=NULL;AsterStorageProvider storage={0};
#ifdef ASTER_INDEXED_DB
    AsterPosixIdbProfile idb={.web=&storage};
#endif
#endif
#if defined(ASTER_NETWORK_HOST)
    const char *connect_proxy=NULL,*ca_path=NULL;size_t timeout_ms=15000;
#endif
    const char *app=NULL,*entry=NULL,*fragment=NULL; size_t run_ms=100,stack_limit=0,execution_ms=0,turn_budget_ms=0,turn_max_microtasks=0;
#if defined(ASTER_DOCUMENT_VIEW)
    const char *font="NotoSans-Regular.ttf"; AsterBackend backend=ASTER_DOCUMENT_VIEW_BACKEND;
#endif
    AsterConfig config; aster_config_init(&config); config.platform=aster_posix_platform();
    bool valid=aster_posix_apply_environment(&config)==ASTER_OK;
    for (int i=1;i<argc && valid;++i) {
        if (!strcmp(argv[i],"--app") && i+1<argc) app=argv[++i];
#ifdef ASTER_DESKTOP_STORAGE
        else if (!strcmp(argv[i],"--storage-profile") && i+1<argc)profile_path=argv[++i];
#endif
        else if (!strcmp(argv[i],"--language") && i+1<argc)config.preferred_language=argv[++i];
        else if (!strcmp(argv[i],"--fps") && i+1<argc) {
            AsterFpsTier tier;
            valid=aster_fps_parse_tier(argv[++i],&tier)==ASTER_OK;
            if (valid) { config.fps_tier=tier; config.frame_interval_ns=0; }
        }
        else if (!strcmp(argv[i],"--fixed-js-fps") && i+1<argc) {
            AsterFpsTier tier;
            valid=aster_fps_parse_tier(argv[++i],&tier)==ASTER_OK;
            if (valid) { config.fixed_js_frames=true; config.fixed_js_fps=tier; }
        }
        else if (!strcmp(argv[i],"--deny-script-fps")) config.allow_script_fps_control=false;
        else if (!strcmp(argv[i],"--scrollbar-mode") && i+1<argc) {
            const char *m=argv[++i];
            if (!strcmp(m,"overlay")) config.scrollbar_mode=ASTER_SCROLLBAR_OVERLAY;
            else if (!strcmp(m,"classic")) config.scrollbar_mode=ASTER_SCROLLBAR_CLASSIC;
            else valid=false;
        }
        else if (!strcmp(argv[i],"--classic-scrollbar-width") && i+1<argc) {
            size_t w=0;
            valid=number(argv[++i],&w) && w>=1 && w<=64;
            if (valid) config.classic_scrollbar_width=(uint8_t)w;
        }
#if defined(ASTER_DOCUMENT_VIEW)
        else if (!strcmp(argv[i],"--font") && i+1<argc) font=argv[++i];
        else if (!strcmp(argv[i],"--backend") && i+1<argc) {
            const char *name=argv[++i];
            backend=!strcmp(name,"roman") ? ASTER_ROMAN : (!strcmp(name,"cairo") ? ASTER_CAIRO : ASTER_THORVG);
            valid=!strcmp(name,"roman") || !strcmp(name,"cairo") || !strcmp(name,"thorvg");
        }
#endif
#if defined(ASTER_NETWORK_HOST)
        else if (!strcmp(argv[i],"--cache-dir") && i+1<argc)config.network_cache_directory=argv[++i];
        else if (!strcmp(argv[i],"--connect-proxy") && i+1<argc)connect_proxy=argv[++i];
        else if (!strcmp(argv[i],"--ca") && i+1<argc)ca_path=argv[++i];
        else if (!strcmp(argv[i],"--network-timeout-ms") && i+1<argc)valid=number(argv[++i],&timeout_ms) && timeout_ms>0 && timeout_ms<=600000;
#endif
        else if (!strcmp(argv[i],"--deny-network"))config.policy.network=false;
        else if (!strcmp(argv[i],"--deny-remote-local"))config.policy.remote_to_local=false;
        else if (!strcmp(argv[i],"--deny-remote-resources"))config.policy.remote_resources=false;
        else if (!strcmp(argv[i],"--entry") && i+1<argc) entry=argv[++i];
        else if (!strcmp(argv[i],"--fragment") && i+1<argc) fragment=argv[++i];
        else if (!strcmp(argv[i],"--memory-limit") && i+1<argc) {
            const char *limit=argv[++i];
            if (!strcmp(limit,"unlimited")) config.memory_limit=SIZE_MAX;
            else valid=number(limit,&config.memory_limit);
        }
        else if (!strcmp(argv[i],"--reserved") && i+1<argc) valid=number(argv[++i],&config.reserved_bytes);
        else if (!strcmp(argv[i],"--stack-limit") && i+1<argc) valid=number(argv[++i],&stack_limit);
        else if (!strcmp(argv[i],"--execution-limit-ms") && i+1<argc) valid=number(argv[++i],&execution_ms) && execution_ms<=600000;
        else if (!strcmp(argv[i],"--turn-budget-ms") && i+1<argc) valid=number(argv[++i],&turn_budget_ms) && turn_budget_ms<=600000;
        else if (!strcmp(argv[i],"--turn-max-microtasks") && i+1<argc) valid=number(argv[++i],&turn_max_microtasks);
        else if (!strcmp(argv[i],"--run-ms") && i+1<argc) valid=number(argv[++i],&run_ms) && run_ms<=600000;
        else valid=false;
    }
    if (!valid || !app) {
        fputs("usage: aster_document --app directory|file.astp [--entry path|http(s)://url|file:///path] [--run-ms 100] "
#ifdef ASTER_DESKTOP_STORAGE
              "[--storage-profile file] "
#endif
#if defined(ASTER_NETWORK_HOST)
              "[--cache-dir directory] [--connect-proxy http://host:port] "
#endif
              "[--memory-limit 8M|unlimited] [--reserved bytes] [--stack-limit bytes] [--execution-limit-ms 1000] [--turn-budget-ms ms] [--turn-max-microtasks count] [--fragment decoded-id] [--deny-network] [--language BCP47-tag] [--deny-remote-local] [--deny-remote-resources]\n",stderr);
        return 2;
    }
    Aster *a=NULL; AsterDocument *d=NULL; AsterScript *script=NULL; size_t errors=0;
    AsterScriptConfig js={.context=&errors,.log=log_message,.stack_limit=stack_limit,.execution_limit_ns=(uint64_t)execution_ms*1000000};
#if defined(ASTER_SANITIZED_HOST)
    if (!js.stack_limit) js.stack_limit=4*1024*1024; /* Instrumentation increases native stack use. */
#endif
    AsterStatus status=aster_create(&config,&a);
#ifdef ASTER_DESKTOP_STORAGE
    if(status==ASTER_OK && profile_path){
        status=aster_posix_storage_open(profile_path,&storage);
        if(status==ASTER_OK)js.local_storage=&storage;
    }
#ifdef ASTER_INDEXED_DB
    js.open_indexed_db=aster_posix_idb_acquire;js.indexed_db_context=&idb;
#endif
#endif
    size_t instance_live=aster_memory_stats(a).live_bytes;
#if defined(ASTER_NETWORK_HOST)
    if(status==ASTER_OK)status=host_network_install(a,config.policy.network,ca_path,connect_proxy,timeout_ms,&config);
#endif
#if defined(ASTER_EMB_DEMO)
    if(status==ASTER_OK)status=aster_emb_mock_install(a,1000000);
#endif
    if (status==ASTER_OK) status=aster_mount(a,app);
    if (status==ASTER_OK) status=aster_document_create(a,&d);
    if (status==ASTER_OK && fragment) status=aster_document_set_fragment(d,fragment,strlen(fragment));
    if (status==ASTER_OK) status=aster_script_create(d,&js,&script);
#if defined(ASTER_DOCUMENT_VIEW)
    AsterView *view=NULL; AsterViewFont face={.path=font,.family="serif",.generic=true};
    AsterViewConfig vc; aster_view_config_init(&vc); vc.fonts=&face; vc.font_count=1; vc.backend=backend;
    if (status==ASTER_OK) status=aster_view_create(d,&vc,&view);
#endif
#if defined(ASTER_SCRIPT_ENGINE_TEST)
    if (status==ASTER_OK) status=aster_test_engine_hooks(script);
#endif
    bool remote_entry=entry && strstr(entry,"://");DocumentLoadState load={.done=!remote_entry};
    if(status==ASTER_OK && remote_entry){AsterResourceLoadOptions source={.url=entry};
        status=aster_document_load_async(d,&source,NULL,document_loaded,&load);}
    else if (status==ASTER_OK) status=aster_document_load(d,entry,NULL);
    uint64_t started=config.platform.now_ns(config.platform.context),duration=(uint64_t)run_ms*1000000;
    bool use_turn_budget=turn_budget_ms>0 || turn_max_microtasks>0;
    size_t turn_calls=0,turn_yields=0,total_microtasks=0,max_turn_microtasks=0;
    uint64_t max_turn_ns=0;
    AsterTurnState last_turn_state=ASTER_TURN_COMPLETE;
    uint32_t last_turn_pending=ASTER_TURN_PENDING_NONE;
    while (status==ASTER_OK) {
        uint64_t delay=UINT64_MAX;
        if (use_turn_budget) {
            AsterTurnBudget tb; aster_turn_budget_init(&tb);
            tb.max_tasks=64;
            tb.max_microtasks=turn_max_microtasks;
            tb.time_budget_ns=(uint64_t)turn_budget_ms*1000000;
            AsterTurnReport tr={0};
            last_turn_state=aster_pump_turn(a,&tb,&tr);
            last_turn_pending=tr.pending;
            ++turn_calls;
            if (last_turn_state==ASTER_TURN_YIELDED) ++turn_yields;
            total_microtasks+=tr.microtasks_run;
            if (tr.microtasks_run>max_turn_microtasks) max_turn_microtasks=tr.microtasks_run;
            if (tr.elapsed_ns>max_turn_ns) max_turn_ns=tr.elapsed_ns;
            status=tr.status;
            delay=tr.next_delay_ns;
        } else {
            status=aster_pump(a,64,&delay);
        }
        if(status==ASTER_OK && load.done && load.status!=ASTER_OK)status=load.status;
        uint64_t elapsed=config.platform.now_ns(config.platform.context)-started;
        if (status!=ASTER_OK || delay==UINT64_MAX || elapsed>=duration) break;
        if (delay>duration-elapsed) delay=duration-elapsed;
        if (delay) {
            struct timespec wait={(time_t)(delay/1000000000),(long)(delay%1000000000)};
            while (nanosleep(&wait,&wait)<0 && errno==EINTR) {}
        }
    }
    if(status==ASTER_OK && use_turn_budget && last_turn_state==ASTER_TURN_YIELDED)status=ASTER_TIMEOUT;
    if(status==ASTER_OK && (!load.done || aster_document_loading(d)))status=ASTER_TIMEOUT;
    if (status==ASTER_OK) {
        char *html=NULL; size_t length=0;
        status=aster_node_serialize(aster_document_node(d),false,&html,&length);
        if (status==ASTER_OK) { fputs("{\"kind\":\"dom\",\"html\":",stdout); json_string(html,length); puts("}"); }
        aster_free(a,html);
    }
    if (use_turn_budget) {
        printf("{\"kind\":\"turn_summary\",\"last_state\":\"%s\",\"pending\":%" PRIu32 ",\"turns\":%zu,\"yields\":%zu,"
               "\"total_microtasks\":%zu,\"max_turn_microtasks\":%zu,\"max_turn_ns\":%" PRIu64 "}\n",
               aster_turn_state_string(last_turn_state),last_turn_pending,turn_calls,turn_yields,
               total_microtasks,max_turn_microtasks,max_turn_ns);
    }
    if(status==ASTER_OK && script)status=aster_document_set_visibility(d,false);
    AsterScriptLimits script_limits=script ? aster_script_limits(script) : (AsterScriptLimits){0};
    AsterMemoryStats memory=aster_memory_stats(a);
    if (a) aster_close(a);
    size_t closed_live=aster_memory_stats(a).live_bytes;
    struct rusage usage={0}; getrusage(RUSAGE_SELF,&usage);
#if defined(__APPLE__)
    uint64_t rss=(uint64_t)usage.ru_maxrss;
#else
    uint64_t rss=(uint64_t)usage.ru_maxrss*1024;
#endif
    printf("{\"kind\":\"result\",\"status\":\"%s\",\"exceptions\":%zu,\"heap_peak\":%zu,"
           "\"heap_live\":%zu,\"closed_live\":%zu,\"budget\":%zu,\"reserved\":%zu,\"instance_live\":%zu,\"process_peak_rss\":%" PRIu64
           ",\"js_stack_limit\":%zu,\"js_gc_threshold\":%zu,\"js_stack_clamped\":%s}\n",
           aster_status_string(status),errors,memory.peak_bytes,memory.live_bytes,closed_live,
           memory.limit_bytes,memory.reserved_bytes,instance_live,rss,
           script_limits.stack_limit,script_limits.gc_threshold,script_limits.stack_clamped?"true":"false");
    aster_destroy(a);
#ifdef ASTER_DESKTOP_STORAGE
#ifdef ASTER_INDEXED_DB
    aster_posix_idb_close(&idb.database);
#endif
    aster_posix_storage_close(&storage);
#endif
    return status==ASTER_OK && !errors && !ferror(stdout) ? 0 : 1;
}
