/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "internal.h"
typedef struct { TestMemory memory; uint64_t now; Aster *owner; AsterView *view; size_t errors; bool expected_error; size_t failure_position; } TestState;
static uint64_t now(void *opaque) { return ((TestState *)opaque)->now; }
static void log_message(void *opaque,bool error,const char *message,size_t length)
{
    TestState *s=opaque;
    if (error) { ++s->errors; if (!s->expected_error) fprintf(stderr,"failure-position=%zu: %.*s\n",s->failure_position,(int)length,message); }
    if (length==7 && !memcmp(message,"destroy",7)) CHECK(aster_view_destroy(s->view)==ASTER_BUSY);
    if (length==5 && !memcmp(message,"close",5)) aster_close(s->owner);
}
static void eval(AsterScript *s,const char *code)
{ AsterStatus status=aster_script_evaluate(s,code,strlen(code),"scroll-events.js",false);if(status!=ASTER_OK)fprintf(stderr,"Failed source: %s\n",code);OK(status); }
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView s=aster_node_attribute(n,"id",NULL);if(s.length==strlen(id)&&!memcmp(s.data,id,s.length))return n;
    for(AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)){AsterNode *r=find(c,id);if(r)return r;}return NULL;
}
static void create(TestState *t,AsterBackend backend,AsterDocument **document,AsterScript **script)
{
    Aster *a=t->owner; OK(aster_document_create(a,document));
    AsterScriptConfig js={.context=t,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(*document,&js,script));
    static const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    AsterViewConfig vc;aster_view_config_init(&vc);vc.backend=backend;vc.fonts=&font;vc.font_count=1;vc.width=320;vc.height=240;
    OK(aster_view_create(*document,&vc,&t->view));
    const char html[]="<!doctype html><body style='margin:0'><div id=s style='width:100px;height:80px;overflow:hidden'><div id=c style='width:400px;height:600px;background-color:red'></div></div>"
        "<div id=q style='width:100px;height:80px;overflow:hidden'><div style='height:600px'></div></div>";
    AsterHTMLParser *p;OK(aster_html_parser_create(*document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    eval(*script,"var s=document.getElementById('s'),q=document.getElementById('q'),events=[];"
        "function check(v){if(!v)throw Error('scroll assertion '+JSON.stringify(events));}"
        "function record(e){check(e.isTrusted&&!e.cancelable&&!e.bubbles);events.push(e.target.id+':'+e.type);}"
        "for(var n of [s,q]){n.addEventListener('scroll',record);n.addEventListener('scrollend',record);}"
        "function expect(a){check(JSON.stringify(events)===JSON.stringify(a));events=[];}");
}
static void pump(TestState *s,size_t budget) { OK(aster_pump(s->owner,budget,NULL));CHECK(!s->errors); }
typedef struct { unsigned count; uint64_t timer; } Flood;
static void timer_flood(Aster *a,void *opaque)
{ Flood *f=opaque; ++f->count; OK(aster_timer_start(a,0,0,timer_flood,f,&f->timer)); }
static void lifecycle(TestState *t,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(t,backend,&d,&js);
    eval(js,"s.scrollTop=10;s.scrollTop=20;Promise.resolve().then(()=>events.push('micro'));check(!events.length);");
    pump(t,64);eval(js,"expect(['micro','s:scroll','s:scrollend']);s.scrollTop=20;");pump(t,64);eval(js,"expect([])");
    eval(js,"s.scrollTop=30;q.scrollTop=10;");
    uint64_t delay;OK(aster_pump(t->owner,1,&delay));CHECK(!delay);eval(js,"expect(['s:scroll']);");
    pump(t,1);eval(js,"expect(['s:scrollend']);");pump(t,1);eval(js,"expect(['q:scroll']);");pump(t,1);eval(js,"expect(['q:scrollend']);");
    Flood flood={0};OK(aster_timer_start(t->owner,0,0,timer_flood,&flood,&flood.timer));
    eval(js,"s.scrollTop=31;");pump(t,1);eval(js,"expect([]);");pump(t,1);eval(js,"expect(['s:scroll']);");
    pump(t,1);pump(t,1);eval(js,"expect(['s:scrollend']);");CHECK(flood.count==2);CHECK(aster_timer_cancel(t->owner,flood.timer));
    eval(js,"s.onscroll=()=>{if(s.scrollTop===10)s.scrollTop=40;};s.scrollTop=10;");pump(t,64);
    eval(js,"expect(['s:scroll','s:scrollend']);check(s.scrollTop===40);");pump(t,64);eval(js,"expect(['s:scroll','s:scrollend']);s.onscroll=null;");
    eval(js,"s.scrollTop=25;s.remove();");pump(t,64);eval(js,"expect(['s:scroll','s:scrollend']);document.body.append(s);check(s.scrollTop===0);");
    eval(js,"s.onscroll=()=>console.log('destroy');s.scrollTop=30;");pump(t,64);eval(js,"expect(['s:scroll','s:scrollend']);s.onscroll=null;");
    eval(js,"s.scrollTo({top:100,behavior:'smooth'});check(s.scrollTop===30);check(!events.length);");
    pump(t,64);eval(js,"expect([]);");t->now+=50000000;pump(t,64);eval(js,"check(s.scrollTop>30&&s.scrollTop<100);expect(['s:scroll']);");
    t->now+=150000000;pump(t,64);eval(js,"check(s.scrollTop===100);expect(['s:scroll','s:scrollend']);");
    pump(t,64);eval(js,"expect([]);");
    eval(js,"s.scrollTo({top:300,behavior:'smooth'});");t->now+=50000000;pump(t,64);eval(js,"expect(['s:scroll']);s.scrollTo({top:50,behavior:'smooth'});");
    t->now+=50000000;pump(t,64);eval(js,"check(s.scrollTop>50);expect(['s:scroll']);s.scrollTo(0,5);");
    t->now+=300000000;pump(t,64);eval(js,"check(s.scrollTop===5);expect(['s:scroll','s:scrollend']);");
    eval(js,"s.scrollTo({top:300,behavior:'smooth'});");t->now+=50000000;pump(t,64);
    eval(js,"expect(['s:scroll']);s.scrollTo({top:s.scrollTop,behavior:'smooth'});");t->now+=300000000;pump(t,64);eval(js,"expect([]);");
    eval(js,"s.onscroll=()=>{events.push('listener');Promise.resolve().then(()=>events.push('job'));};"
        "s.addEventListener('scroll',function second(){events.push('second');s.removeEventListener('scroll',second);});s.scrollTop=0;");
    pump(t,64);eval(js,"expect(['s:scroll','listener','job','second','s:scrollend']);s.onscroll=null;");
    eval(js,"s.scrollTop=0;");pump(t,64);eval(js,"events=[];");aster_script_collect(js);
    AsterNode *node=find(aster_document_node(d),"s");CHECK(node);
    size_t stable=aster_memory_stats(t->owner).live_bytes;
    for(size_t fail=1;fail<=3;++fail){
        t->memory.fail_at=t->memory.calls+fail;CHECK(aster_view_scroll_to(t->view,node,0,50)==ASTER_NOMEM);t->memory.fail_at=0;
        AsterScrollMetrics m;OK(aster_view_scroll_metrics(t->view,node,&m));CHECK(!m.y);CHECK(aster_memory_stats(t->owner).live_bytes==stable);
        pump(t,64);eval(js,"expect([]);");aster_script_collect(js);stable=aster_memory_stats(t->owner).live_bytes;
    }
    for(size_t fail=1;fail<=2;++fail){
        t->memory.fail_at=t->memory.calls+fail;CHECK(aster_view_scroll(t->view,node,0,100,ASTER_SCROLL_SMOOTH)==ASTER_NOMEM);t->memory.fail_at=0;
        CHECK(aster_memory_stats(t->owner).live_bytes==stable);
    }
    eval(js,"s.scrollTop=40;");OK(aster_view_destroy(t->view));pump(t,64);eval(js,"expect([]);check(s.scrollTop===0);");
    OK(aster_script_destroy(js));OK(aster_document_destroy(d));t->view=NULL;
}
static void realm_lifecycle(TestState *t,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(t,backend,&d,&js);
    eval(js,"s.scrollTop=40;");OK(aster_script_destroy(js));
    AsterScriptConfig config={.context=t,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(d,&config,&js));
    eval(js,"var count=0,s=document.getElementById('s');s.onscroll=()=>++count;s.onscrollend=()=>++count;");
    pump(t,64);eval(js,"if(count!==0 || s.scrollTop!==40)throw Error('stale realm event');s.scrollTop=50;");
    pump(t,64);eval(js,"if(count!==2)throw Error('new realm event');");
    OK(aster_view_destroy(t->view));t->view=NULL;OK(aster_script_destroy(js));OK(aster_document_destroy(d));
}
static void dispatch_failures(TestState *t,AsterBackend backend)
{
    size_t calls=0,baseline=aster_memory_stats(t->owner).live_bytes;
    for(size_t failure=0;failure<=calls;++failure){
        AsterDocument *d;AsterScript *js;create(t,backend,&d,&js);eval(js,"s.onscroll=()=>{const keep=[new ArrayBuffer(65536)];for(let i=0;i<100;i++)keep.push(new Event('allocation'));};"
            "s.scrollTop=20;check(s.scrollTop===20);check(!events.length);");
        CHECK(t->owner->view_pump && t->owner->view==t->view);
        size_t before=t->memory.calls;
        t->failure_position=failure;
        if(failure)t->memory.fail_at=before+failure;
        t->expected_error=true;AsterStatus status=aster_pump(t->owner,64,NULL);t->expected_error=false;
        if(!failure){CHECK(status==ASTER_OK);calls=t->memory.calls-before;eval(js,"expect(['s:scroll','s:scrollend']);");CHECK(calls && calls<5000);}
        else CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        t->memory.fail_at=0;t->errors=0;
        /* A failed dispatch can leave the tail of the frozen event batch.
         * Drain that previous operation before measuring a new scroll: one
         * pump intentionally does not merge a pending batch into its snapshot. */
        for(unsigned retry=0;retry<8;++retry){uint64_t delay;OK(aster_pump(t->owner,64,&delay));CHECK(!t->errors);if(delay)break;CHECK(retry<7);}
        eval(js,"events=[];s.scrollTop=60;");pump(t,64);eval(js,"expect(['s:scroll','s:scrollend']);");
        OK(aster_view_destroy(t->view));t->view=NULL;OK(aster_script_destroy(js));OK(aster_document_destroy(d));
        CHECK(aster_memory_stats(t->owner).live_bytes==baseline);
    }
    printf("PASS: event dispatch/listener backing allocation failures at %zu positions, recovery and full cleanup\n",calls);
}
static void queue_resources(TestState *t,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(t,backend,&d,&js);OK(aster_view_update(t->view));
    AsterNode *s=find(aster_document_node(d),"s");CHECK(s);
    size_t before=aster_memory_stats(t->owner).live_bytes;
    OK(aster_view_scroll_to(t->view,s,0,20));size_t instant=aster_memory_stats(t->owner).live_bytes-before;
    size_t calls=t->memory.calls;
    for(unsigned i=0;i<1000;++i)OK(aster_view_scroll_to(t->view,s,0,20+i%100));
    CHECK(t->memory.calls==calls);pump(t,64);eval(js,"expect(['s:scroll','s:scrollend']);s.scrollTop=0;");pump(t,64);eval(js,"events=[];");
    before=aster_memory_stats(t->owner).live_bytes;
    OK(aster_view_scroll(t->view,s,0,120,ASTER_SCROLL_SMOOTH));size_t smooth=aster_memory_stats(t->owner).live_bytes-before;
    printf("RESOURCES: instant state+pending events=%zu bytes; smooth state+motion=%zu bytes; 1000 coalesced updates=0 allocations\n",instant,smooth);
    OK(aster_view_destroy(t->view));t->view=NULL;OK(aster_script_destroy(js));OK(aster_document_destroy(d));
}
static void paint_motion(TestState *t,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(t,backend,&d,&js);
    eval(js,"document.getElementById('c').innerHTML=\"<div style='height:40px;background-color:blue'></div>\";");
    uint32_t *pixels=calloc(320*240,sizeof(*pixels));CHECK(pixels); /* External display target. */
    AsterDrawTarget target={pixels,320,240,320};OK(aster_view_render(t->view,target));CHECK(pixels[10*320+10]==0xff0000ff);
    eval(js,"s.scrollTo({top:120,behavior:'smooth'});");t->now+=50000000;pump(t,64);OK(aster_view_render(t->view,target));
    CHECK(pixels[10*320+10]==0xffff0000);CHECK(pixels[10*320+110]==0xffffffff);
    t->now+=150000000;pump(t,64);OK(aster_view_render(t->view,target));eval(js,"check(s.scrollTop===120);");
    free(pixels);OK(aster_view_destroy(t->view));t->view=NULL;OK(aster_script_destroy(js));OK(aster_document_destroy(d));
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestState t={0};t.owner=test_instance(&t.memory);t.owner->config.platform.now_ns=now;
    OK(aster_mount(t.owner,argv[1]));size_t baseline=aster_memory_stats(t.owner).live_bytes;
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    for(unsigned i=0;i<100;++i){lifecycle(&t,backend);CHECK(aster_memory_stats(t.owner).live_bytes==baseline);}
    dispatch_failures(&t,backend);queue_resources(&t,backend);paint_motion(&t,backend);
    realm_lifecycle(&t,backend);CHECK(aster_memory_stats(t.owner).live_bytes==baseline);
    AsterDocument *d;AsterScript *js;create(&t,backend,&d,&js);eval(js,"s.onscroll=()=>console.log('close');s.scrollTop=10;");
    CHECK(aster_pump(t.owner,64,NULL)==ASTER_CLOSED);CHECK(!t.errors);OK(aster_destroy(t.owner));CHECK(!t.memory.bytes&&!t.memory.blocks);
    puts("PASS: coalescing, quota, microtasks, reentrancy, detached events, smooth motion, cancellation, OOM and 100 clean lifecycles");return 0;
}
