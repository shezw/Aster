/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "number.h"
typedef struct {TestMemory memory;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;size_t errors;bool expected;} State;
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error){++s->errors;if(!s->expected)fprintf(stderr,"%.*s\n",(int)length,message);}if(length==5&&!memcmp(message,"close",5))aster_close(s->owner);}
static void evaluate(State *s,const char *code)
{OK(aster_script_evaluate(s->script,code,strlen(code),"range-test.js",false));CHECK(!s->errors);}
static void create(State *s,AsterBackend backend)
{
    OK(aster_document_create(s->owner,&s->document));AsterScriptConfig js={.context=s,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    js.stack_limit=4*1024*1024;
#endif
    OK(aster_script_create(s->document,&js,&s->script));
    const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"}};AsterViewConfig c;aster_view_config_init(&c);c.width=240;c.height=100;c.backend=backend;c.fonts=fonts;c.font_count=1;
    OK(aster_view_create(s->document,&c,&s->view));
    const char html[]="<!doctype html><style>body{margin:0}input{display:block;width:200px;height:20px;margin:0 0 10px}</style><input id=a type=range min=0 max=100 step=10 value=50><input id=b type=range min=0 max=100 step=10 value=50 dir=rtl><input id=c type=range disabled>";
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    evaluate(s,"var a=document.getElementById('a'),b=document.getElementById('b'),c=document.getElementById('c'),events=[];function check(x,m){if(!x)throw Error(m)};for(const type of ['input','change','beforeinput'])document.addEventListener(type,e=>events.push([e.type,e.target.id,e.target.value,e.isTrusted,e.bubbles,e.cancelable,e.composed,e instanceof InputEvent]));");
}
static void destroy(State *s)
{OK(aster_view_destroy(s->view));if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));s->view=NULL;s->script=NULL;s->document=NULL;}
static AsterStatus post(State *s,AsterInput input)
{AsterStatus status=aster_input_post(s->owner,&input);return status==ASTER_OK?aster_pump(s->owner,512,NULL):status;}
static void pointer(State *s,AsterInputType type,float x,float y,bool touch,uint64_t id)
{OK(post(s,(AsterInput){.type=type,.pointer_type=touch?ASTER_POINTER_TOUCH:ASTER_POINTER_MOUSE,.pointer_id=id,.x=x,.y=y,.buttons=type<=ASTER_POINTER_MOVE?1:0}));CHECK(!s->errors);}
static void key(State *s,const char *name)
{AsterInput e={.type=ASTER_KEY_DOWN};snprintf(e.key,sizeof(e.key),"%s",name);OK(post(s,e));CHECK(!s->errors);}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,240,100,240}));}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    create(s,backend);render(s,pixels);uint32_t before=pixels[4*240+100];
    pointer(s,ASTER_POINTER_DOWN,100,10,false,1);evaluate(s,"check(events.length===0,'thumb press does not change');");
    pointer(s,ASTER_POINTER_MOVE,210,10,false,1);evaluate(s,"check(a.value==='100','drag beyond track');check(events.length===1&&events[0][0]==='input','input during drag');");
    pointer(s,ASTER_POINTER_UP,210,10,false,1);evaluate(s,"check(events.length===2&&events[1][0]==='change','single release change');check(events.every(e=>e[3]&&e[4]&&!e[5]&&!e[7]),'trusted noncancelable Event');check(events[0][6]&&!events[1][6],'input composed/change not composed');events=[];");
    render(s,pixels);CHECK(before!=pixels[4*240+100]);
    key(s,"ArrowLeft");evaluate(s,"check(a.value==='90','left step');check(events.map(e=>e[0]).join(',')==='input,change','keyboard commit');a.onkeydown=e=>e.preventDefault();");key(s,"ArrowLeft");evaluate(s,"check(a.value==='90','cancel key');a.onkeydown=null;");
    key(s,"Home");evaluate(s,"check(a.value==='0','home');");key(s,"PageUp");evaluate(s,"check(a.value==='10','page step');");key(s,"End");evaluate(s,"check(a.value==='100','end');a.value='50';a.onpointerdown=e=>e.preventDefault();events=[];");
    pointer(s,ASTER_POINTER_DOWN,8,10,false,1);pointer(s,ASTER_POINTER_UP,8,10,false,1);evaluate(s,"check(a.value==='50'&&events.length===0,'cancel pointer default');a.onpointerdown=null;");
    pointer(s,ASTER_POINTER_DOWN,100,40,false,1);pointer(s,ASTER_POINTER_UP,100,40,false,1);key(s,"ArrowLeft");evaluate(s,"check(b.value==='60','rtl left increases');b.value='50';a.readOnly=true;events=[];");
    pointer(s,ASTER_POINTER_DOWN,54,10,true,11);pointer(s,ASTER_POINTER_DOWN,54,40,true,12);
    evaluate(s,"check(a.value==='30'&&b.value==='80','two touches, readonly does not apply to range');");
    pointer(s,ASTER_POINTER_MOVE,192,10,true,11);pointer(s,ASTER_POINTER_MOVE,192,40,true,12);pointer(s,ASTER_POINTER_UP,192,10,true,11);pointer(s,ASTER_POINTER_UP,192,40,true,12);
    evaluate(s,"check(a.value==='100'&&b.value==='0','independent touch drags');check(events.filter(e=>e[0]==='change').length===2,'two commits');events=[];");
    evaluate(s,"a.value='50';");pointer(s,ASTER_POINTER_DOWN,100,10,true,13);pointer(s,ASTER_POINTER_MOVE,192,10,true,13);pointer(s,ASTER_POINTER_CANCEL,192,10,true,13);
    evaluate(s,"check(a.value==='100','cancel retains last value');check(events.map(e=>e[0]).join(',')==='input','cancel does not commit');events=[];");
    pointer(s,ASTER_POINTER_DOWN,8,70,false,1);pointer(s,ASTER_POINTER_UP,8,70,false,1);evaluate(s,"check(c.value==='50'&&events.length===0,'disabled ignores pointer');a.focus();events=[];");
    AsterRect caret;CHECK(aster_view_caret_rect(s->view,&caret)==ASTER_NOT_FOUND);OK(post(s,(AsterInput){.type=ASTER_TEXT_INPUT,.text="12",.text_length=2}));
    OK(post(s,(AsterInput){.type=ASTER_COMPOSITION_START}));OK(post(s,(AsterInput){.type=ASTER_COMPOSITION_END,.text="中",.text_length=3}));evaluate(s,"check(a.value==='100'&&events.length===0,'range ignores text editing');a.oninput=()=>a.remove();");
    pointer(s,ASTER_POINTER_DOWN,8,10,false,1);pointer(s,ASTER_POINTER_MOVE,192,10,false,1);pointer(s,ASTER_POINTER_UP,192,10,false,1);
    evaluate(s,"check(!a.isConnected,'detachment during input');check(events.filter(e=>e[0]==='change').length===0,'no detached change');");destroy(s);
}
static void drag_geometry(State *s,AsterBackend backend,uint32_t *pixels)
{
    create(s,backend);
    evaluate(s,"a.style.height='auto';check(a.getBoundingClientRect().height===16,'intrinsic thumb height');");
    evaluate(s,"a.step=b.step='1';a.style.height='32px';a.style.transform='translateX(20px)';");
    render(s,pixels);
    for(int edge=-6;edge<=6;edge+=12){
        evaluate(s,"a.value='50';events=[];");
        pointer(s,ASTER_POINTER_DOWN,120+edge,16,false,1);
        evaluate(s,"check(a.value==='50' && events.length===0,'grab preserves value');");
        pointer(s,ASTER_POINTER_MOVE,163,16,false,1);
        pointer(s,ASTER_POINTER_UP,163,16,false,1);
        evaluate(s,"check(a.value==='73','same destination from either edge');"
                   "check(events.map(e=>e[0]).join(',')==='input,change','drag then commit');");
    }
    evaluate(s,"a.value='50';events=[];");
    pointer(s,ASTER_POINTER_DOWN,126,3,false,1);
    evaluate(s,"check(a.value==='53' && events.length===1,'track above thumb reacts on press');");
    pointer(s,ASTER_POINTER_UP,126,3,false,1);
    evaluate(s,"check(events[1][0]==='change','track click commits');events=[];");
    pointer(s,ASTER_POINTER_DOWN,106,52,false,1);
    pointer(s,ASTER_POINTER_MOVE,143,52,false,1);
    pointer(s,ASTER_POINTER_UP,143,52,false,1);
    evaluate(s,"check(b.value==='27','rtl drag from thumb edge');");
    evaluate(s,"a.blur();a.value='100';");
    render(s,pixels);
    uint32_t filled=pixels[16*240+60];
    CHECK(filled!=pixels[8*240+60] && filled==pixels[13*240+60]);
    CHECK(filled==pixels[16*240+24]);
    evaluate(s,"a.value='0';");
    render(s,pixels);
    CHECK(filled!=pixels[16*240+60] && filled==pixels[16*240+28]);
    destroy(s);
}
static void failures(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;
    for(size_t fail=0;fail<=positions;++fail){
        create(s,backend);evaluate(s,"a.focus();");render(s,pixels);
        size_t start=s->memory.calls;s->memory.fail_at=fail?start+fail:0;s->expected=true;
        AsterInput input={.type=ASTER_KEY_DOWN};snprintf(input.key,sizeof(input.key),"%s","ArrowRight");
        AsterStatus status=post(s,input);CHECK(status==ASTER_OK||status==ASTER_NOMEM||status==ASTER_INVALID);
        if(!fail){positions=s->memory.calls-start;CHECK(positions>0&&positions<5000);}
        s->memory.fail_at=0;s->expected=false;s->errors=0;
        evaluate(s,"events=[];a.focus();a.value='50';");key(s,"End");
        evaluate(s,"check(a.value==='100','native input recovery');check(events.map(e=>e[0]).join(',')==='input,change','event recovery');");render(s,pixels);
        destroy(s);CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
    }
    printf("PASS: range native input/event recovery at %zu allocation positions\n",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3||argc==4);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));AsterBackend backend=!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO;uint32_t *pixels=calloc(240*100,4);CHECK(pixels);
    size_t baseline=aster_memory_stats(s.owner).live_bytes;for(unsigned i=0;i<100;++i){behavior(&s,backend,pixels);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    drag_geometry(&s,backend,pixels);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    failures(&s,backend,pixels);
    create(&s,backend);OK(aster_script_destroy(s.script));s.script=NULL;
    pointer(&s,ASTER_POINTER_DOWN,192,10,false,1);pointer(&s,ASTER_POINTER_UP,192,10,false,1);AsterNode *n=NULL;
    for(AsterNode *p=s.document->nodes;p;p=p->all_next){AsterStringView id=aster_node_attribute(p,"id",NULL);if(id.length==1&&id.data[0]=='a')n=p;}
    double value;CHECK(n);OK(dom_number_get(n,&value));CHECK(value==100);render(&s,pixels);
    if(argc==4){FILE *f=fopen(argv[3],"wb");CHECK(f);CHECK(fwrite(pixels,4,240*100,f)==240*100);CHECK(!fclose(f));}
    destroy(&s);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);create(&s,backend);evaluate(&s,"a.oninput=()=>console.log('close');");
    CHECK(post(&s,(AsterInput){.type=ASTER_POINTER_DOWN,.x=8,.y=10,.buttons=1})==ASTER_CLOSED);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);free(pixels);puts("PASS: shared range paint, mouse, keyboard, concurrent touch, events, 100 lifecycles, no-JS input and close in callback");return 0;
}
