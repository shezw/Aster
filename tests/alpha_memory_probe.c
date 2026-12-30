/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Desktop diagnostic only. Reuses the exact acceptance fixture and startup.
 * Host-side stack records are separate from the unchanged runtime allocator. */
#define main aster_full_baseline_test_main
#include "alpha_application_test.c"
#undef main
#include <execinfo.h>
#include "document_style_internal.h"
enum {PROFILE_BUCKETS=4096,PROFILE_DEPTH=16};
typedef struct AllocationRecord {
    struct AllocationRecord *next;
    void *address,*frames[PROFILE_DEPTH];
    size_t bytes;
    int depth;
} AllocationRecord;
typedef struct {
    State state;
    AllocationRecord *records[PROFILE_BUCKETS];
    size_t record_bytes,record_peak;
} Profile;
static size_t bucket(void *p){return ((uintptr_t)p>>4)%PROFILE_BUCKETS;}
static void *profile_allocate(void *context,size_t bytes)
{
    Profile *p=context;void *address=test_allocate(&p->state.memory,bytes);if(!address)return NULL;
    AllocationRecord *r=calloc(1,sizeof(*r));CHECK(r);r->address=address;r->bytes=bytes;
    r->depth=backtrace(r->frames,PROFILE_DEPTH);size_t b=bucket(address);r->next=p->records[b];p->records[b]=r;
    p->record_bytes+=sizeof(*r);if(p->record_peak<p->record_bytes)p->record_peak=p->record_bytes;return address;
}
static void profile_free(void *context,void *address)
{
    if(!address)return;Profile *p=context;AllocationRecord **r=&p->records[bucket(address)];
    while(*r && (*r)->address!=address)r=&(*r)->next;CHECK(*r);
    AllocationRecord *old=*r;*r=old->next;free(old);p->record_bytes-=sizeof(*old);test_free(&p->state.memory,address);
}
typedef struct {const AllocationRecord *sample;size_t bytes,count,max;} Group;
static int by_size(const void *a,const void *b)
{size_t x=((const Group*)a)->bytes,y=((const Group*)b)->bytes;return x<y?1:x>y?-1:0;}
static void snapshot(Profile *p,Aster *a,const char *phase)
{
    size_t count=0,total=0,groups=0;
    for(size_t b=0;b<PROFILE_BUCKETS;++b)for(AllocationRecord *r=p->records[b];r;r=r->next)++count;
    Group *g=calloc(count,sizeof(*g));CHECK(g);
    for(size_t b=0;b<PROFILE_BUCKETS;++b)for(AllocationRecord *r=p->records[b];r;r=r->next){
        total+=r->bytes;size_t i=0;
        for(;i<groups;++i)if(g[i].sample->depth==r->depth && !memcmp(g[i].sample->frames,r->frames,(size_t)r->depth*sizeof(void*)))break;
        if(i==groups){g[i].sample=r;++groups;}
        g[i].bytes+=r->bytes;++g[i].count;if(g[i].max<r->bytes)g[i].max=r->bytes;
    }
    AsterMemoryStats m=aster_memory_stats(a);CHECK(total==m.live_bytes && total==p->state.memory.bytes);
    AsterView *view=a->view;size_t styles=0;
    if(view)for(NodeStyle *node=view->styles->ordered;node;node=node->style_next)if(node->computed)++styles;
    printf("STYLES phase=%s nodes=%zu pooled_tables=%zu\n",phase,styles,view?view->styles->value_pool.count:0);
    printf("PROFILE %s live=%zu peak=%zu blocks=%zu groups=%zu host_records=%zu host_record_peak=%zu\n",
        phase,total,m.peak_bytes,count,groups,p->record_bytes,p->record_peak);
    qsort(g,groups,sizeof(*g),by_size);
    for(size_t i=0;i<groups;++i){
        printf("GROUP bytes=%zu blocks=%zu max=%zu\n",g[i].bytes,g[i].count,g[i].max);
        char **symbols=backtrace_symbols(g[i].sample->frames,g[i].sample->depth);CHECK(symbols);
        for(int n=0;n<g[i].sample->depth;++n)printf("  %s\n",symbols[n]);free(symbols);
    }
    free(g);fflush(stdout);
}
int main(int argc,char **argv)
{
    CHECK(argc==4);Profile profile={.state={.now=1}};AsterConfig config;aster_config_init(&config);
    config.memory_limit=(size_t)strtoul(argv[3],NULL,10)*1024*1024;CHECK(config.memory_limit==8*1024*1024 || config.memory_limit==16*1024*1024);
    config.platform=aster_posix_platform();config.platform.context=&profile;
    config.platform.allocate=profile_allocate;config.platform.deallocate=profile_free;config.platform.now_ns=now;
    Aster *a;OK(aster_create(&config,&a));OK(aster_mount(a,argv[1]));AsterDocument *d;OK(aster_document_create(a,&d));
    AsterScriptConfig jc={.context=&profile.state,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    jc.stack_limit=4*1024*1024;
#endif
    AsterScript *js;OK(aster_script_create(d,&jc,&js));
    const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"},{.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"},{.path="NotoSansCJKsc-Regular.otf",.family="CJK"}};
    AsterViewConfig vc;aster_view_config_init(&vc);vc.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));vc.fonts=fonts;vc.font_count=3;
    AsterView *view;OK(aster_view_create(d,&vc,&view));snapshot(&profile,a,"created");
    OK(aster_document_load(d,NULL,NULL));snapshot(&profile,a,"loaded");
    AsterStatus status=aster_pump(a,256,NULL);snapshot(&profile,a,"pumped");
    if(status==ASTER_OK)status=aster_view_update(view);snapshot(&profile,a,"layout");
    uint32_t *pixels=calloc(800*480,4);CHECK(pixels);
    if(status==ASTER_OK)status=aster_view_render(view,(AsterDrawTarget){pixels,800,480,800});snapshot(&profile,a,"paint");
    printf("RESULT status=%s errors=%zu sizeof_computed=%zu properties=%u sizeof_value=%zu\n",aster_status_string(status),profile.state.errors,sizeof(CssComputed),(unsigned)CSS_CORE_PROPERTY_COUNT,sizeof(CssComputedValue));
    free(pixels);OK(aster_destroy(a));CHECK(!profile.state.memory.bytes && !profile.record_bytes);
    return status==ASTER_OK?0:1;
}
