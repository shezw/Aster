/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "internal.h"
typedef struct { TestMemory memory;uint64_t now;Aster *owner;AsterView *view;size_t errors,failure,start;bool expected_error; } State;
static uint64_t now(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{
    State *s=opaque;if(error){++s->errors;if(!s->expected_error)fprintf(stderr,"%.*s\n",(int)length,message);}
    if(length==5&&!memcmp(message,"fault",5)){s->start=s->memory.calls;if(s->failure)s->memory.fail_at=s->start+s->failure;}
    if(length==7&&!memcmp(message,"destroy",7)){OK(aster_view_destroy(s->view));s->view=NULL;}
    if(length==5&&!memcmp(message,"close",5))aster_close(s->owner);
}
static void eval(AsterScript *s,const char *source){OK(aster_script_evaluate(s,source,strlen(source),"promise-test.js",false));}
static void create(State *s,AsterBackend backend,AsterDocument **document,AsterScript **script)
{
    OK(aster_document_create(s->owner,document));
    AsterScriptConfig js={.context=s,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(*document,&js,script));
    static const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
    config.width=160;config.height=120;config.backend=backend;config.fonts=&font;config.font_count=1;OK(aster_view_create(*document,&config,&s->view));
    const char html[]="<!doctype html><body><div id=s style='height:80px;width:100px;overflow:hidden'><div style='height:1000px;width:500px'></div></div>";
    AsterHTMLParser *p;OK(aster_html_parser_create(*document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    eval(*script,"var s=document.getElementById('s'),done=[];function check(v){if(!v)throw Error('promise assertion '+JSON.stringify(done));}"
        "function track(name,p){check(p instanceof Promise);p.then(v=>done.push([name,v.interrupted]));}"
        "function expect(a){check(JSON.stringify(done)===JSON.stringify(a));done=[];}");
}
static void pump(State *s){OK(aster_pump(s->owner,64,NULL));CHECK(!s->errors);}
static void destroy(State *s,AsterDocument *d,AsterScript *js)
{if(s->view)OK(aster_view_destroy(s->view));s->view=NULL;OK(aster_script_destroy(js));OK(aster_document_destroy(d));}
static void lifecycle(State *s,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(s,backend,&d,&js);
    eval(js,"track('smooth',s.scrollTo({top:200,behavior:'smooth'}));check(!done.length);");pump(s);eval(js,"expect([]);");
    s->now+=50000000;pump(s);eval(js,"check(s.scrollTop>0&&s.scrollTop<200);expect([]);");
    s->now+=150000000;pump(s);eval(js,"check(s.scrollTop===200);expect([['smooth',false]]);");
    eval(js,"track('old',s.scrollTo({top:300,behavior:'smooth'}));track('new',s.scrollTo(0,40));");pump(s);eval(js,"expect([['old',true],['new',false]]);");
    eval(js,"track('native',s.scrollTo({top:300,behavior:'smooth'}));");
    /* Element can be found through the public subtree API without JS internals. */
    AsterNode *root=aster_document_node(d),*node=NULL,*stack[32];size_t count=0;stack[count++]=root;
    while(count){AsterNode *n=stack[--count];AsterStringView id=aster_node_attribute(n,"id",NULL);if(id.length==1&&id.data[0]=='s')node=n;
        for(AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)){CHECK(count<32);stack[count++]=c;}}
    CHECK(node);OK(aster_view_scroll_to(s->view,node,0,50));pump(s);eval(js,"expect([['native',true]]);");
    eval(js,"track('gone',s.scrollTo({top:250,behavior:'smooth'}));s.remove();");pump(s);eval(js,"expect([['gone',true]]);document.body.append(s);");
    eval(js,"track('view',s.scrollTo({top:250,behavior:'smooth'}));");OK(aster_view_destroy(s->view));s->view=NULL;
    pump(s);eval(js,"expect([['view',true]]);check(s.scrollTop===0);");destroy(s,d,js);
}
static void realm(State *s,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(s,backend,&d,&js);eval(js,"s.scrollTo({top:100,behavior:'smooth'}).then(()=>{throw Error('old realm');});");
    OK(aster_script_destroy(js));AsterScriptConfig cfg={.context=s,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(d,&cfg,&js));
    s->now+=300000000;pump(s);eval(js,"if(document.getElementById('s').scrollTop!==100)throw Error('motion lost');");destroy(s,d,js);
}
static void resolver_reentry(State *s,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(s,backend,&d,&js);
    eval(js,"var reads=0;Object.defineProperty(Object.prototype,'then',{configurable:true,get(){"
        "if(Object.prototype.hasOwnProperty.call(this,'interrupted')){delete Object.prototype.then;reads++;console.log('destroy');}return undefined;}});"
        "track('result',s.scrollTo(0,20));");pump(s);eval(js,"check(reads===1);expect([['result',false]]);");CHECK(!s->view);destroy(s,d,js);
}
static void failures(State *s,AsterBackend backend,bool nested)
{
    size_t positions=0,baseline=aster_memory_stats(s->owner).live_bytes;
    for(size_t fail=0;fail<=positions;++fail){
        AsterDocument *d;AsterScript *js;create(s,backend,&d,&js);
        if(nested){
            eval(js,"s.innerHTML='<div style=height:300px></div><div id=inner style=height:70px;overflow:hidden>"
                    "<div style=height:200px></div><div id=goal style=height:70px></div></div>';"
                    "var goal=document.getElementById('goal');goal.getBoundingClientRect();"
                    "function request(){return goal.scrollIntoView({behavior:'smooth'});}");
        }else eval(js,"function request(){return s.scrollTo({top:100,behavior:'smooth'});}");
        eval(js,"var settled=0;function start(){console.log('fault');request().then(()=>settled++,()=>settled++);}");
        s->failure=fail;s->expected_error=true;
        AsterStatus status=aster_script_evaluate(js,"start()",7,"start.js",false);
        CHECK(status==ASTER_OK||status==ASTER_NOMEM||status==ASTER_INVALID);s->now+=300000000;
        status=aster_pump(s->owner,64,NULL);CHECK(status==ASTER_OK||status==ASTER_NOMEM||status==ASTER_INVALID);
        if(!fail){
            positions=s->memory.calls-s->start;CHECK(positions&&positions<5000);
            eval(js,"check(settled===1);");
            if(nested)eval(js,"check(s.scrollTop>0 && document.getElementById('inner').scrollTop===200);");
        }
        s->memory.fail_at=0;s->failure=0;s->expected_error=false;s->errors=0;
        pump(s);eval(js,"s.scrollTop=0;done=[];track('recovered',s.scrollTo({top:60,behavior:'smooth'}));");s->now+=300000000;pump(s);
        eval(js,"expect([['recovered',false]]);check(s.scrollTop===60);");destroy(s,d,js);CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
    }
    printf("PASS: %s failure sweep at %zu backing allocation positions\n",nested?"scrollIntoView":"scrollTo",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);s.owner->config.platform.now_ns=now;OK(aster_mount(s.owner,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));size_t baseline=aster_memory_stats(s.owner).live_bytes;
    for(unsigned i=0;i<100;++i){lifecycle(&s,backend);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    realm(&s,backend);resolver_reentry(&s,backend);failures(&s,backend,false);failures(&s,backend,true);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    AsterDocument *d;AsterScript *js;create(&s,backend,&d,&js);eval(js,"s.scrollTo({top:120,behavior:'smooth'}).then(()=>console.log('close'));");
    s.now+=300000000;CHECK(aster_pump(s.owner,64,NULL)==ASTER_CLOSED);CHECK(!s.errors);OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);
    puts("PASS: promise completion, native cancellation, detach/view/realm teardown, resolver reentry and100 clean lifecycles");return 0;
}
