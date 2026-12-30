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
    uint32_t bg=pixels[8*240+60],filled=pixels[16*240+60],thumb=pixels[16*240+212];
    CHECK(filled!=bg && filled==pixels[13*240+60]);
    CHECK(filled==pixels[16*240+24]);
    CHECK(thumb!=bg && thumb!=filled && pixels[9*240+212]!=bg);
    evaluate(s,"a.value='0';");
    render(s,pixels);
    uint32_t track=pixels[16*240+60];
    CHECK(track!=filled && track!=bg && pixels[13*240+60]!=bg);
    CHECK(pixels[16*240+28]==thumb && pixels[16*240+28]!=track && pixels[9*240+28]!=bg);
    CHECK(pixels[16*240+212]==track);
    destroy(s);
}
static void load_doc(State *s,AsterBackend backend,const char *html)
{
    OK(aster_document_create(s->owner,&s->document));AsterScriptConfig js={.context=s,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    js.stack_limit=4*1024*1024;
#endif
    OK(aster_script_create(s->document,&js,&s->script));
    const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"}};AsterViewConfig c;aster_view_config_init(&c);c.width=240;c.height=100;c.backend=backend;c.fonts=fonts;c.font_count=1;
    OK(aster_view_create(s->document,&c,&s->view));
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,strlen(html),true));OK(aster_html_parser_destroy(p));
}
static void themes_custom_and_semantics(State *s,AsterBackend backend,uint32_t *pixels)
{
    /* 1. Dark theme on recessed dark surface (#0f1211): unfilled track outline,
     * filled value, and thumb must all remain visually distinguishable. */
    load_doc(s,backend,"<!doctype html><style>"
        "html{color-scheme:dark;background:#0f1211}body{margin:0;background:#0f1211}"
        "input[type=range]{position:fixed;left:20px;width:200px;height:20px;margin:0}"
        "#d0{top:10px}#d50{top:40px}#ddis{top:70px}"
        "</style><input id=d0 type=range value=0><input id=d50 type=range value=50>"
        "<input id=ddis type=range value=50 disabled>");
    render(s,pixels);
    uint32_t dbg=pixels[2*240+100];
    CHECK(pixels[17*240+120]!=dbg); /* dark unfilled track top hairline visible on #0f1211 */
    CHECK(pixels[20*240+28]!=dbg);  /* dark thumb at value=0 visible */
    CHECK(pixels[50*240+60]!=dbg && pixels[50*240+60]!=pixels[50*240+120]); /* filled vs thumb */
    CHECK(pixels[47*240+170]!=dbg); /* unfilled right side hairline visible */
    /* Hovering a disabled range must not change its computed color. */
    evaluate(s,"var dis=document.getElementById('ddis'),beforeColor=getComputedStyle(dis).color;"
        "if(getComputedStyle(document.getElementById('d0')).appearance!=='auto')throw Error('default appearance');");
    OK(post(s,(AsterInput){.type=ASTER_POINTER_MOVE,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.x=120,.y=80,.buttons=0}));
    evaluate(s,"if(getComputedStyle(dis).color!==beforeColor)throw Error('disabled hover shifted color');");
    destroy(s);

    /* 2. Web self-drawn scenarios: appearance:none with author background/border
     * preserves author track, keeps 16px thumb on thin 8px tracks with clean
     * partial-damage repaint; transparent appearance:none keeps fallback track;
     * opacity:0 overlay stays transparent yet interactive. */
    load_doc(s,backend,"<!doctype html><style>"
        "body{margin:0;background:#ffffff}"
        "#w1{position:fixed;left:20px;top:16px;width:200px;height:8px;margin:0;-webkit-appearance:none;appearance:none;"
        "background:linear-gradient(90deg,#ff5500 50%,#cccccc 50%);border-radius:4px}"
        "#w2{position:fixed;left:20px;top:40px;width:200px;height:20px;margin:0;-webkit-appearance:none;appearance:none;background:transparent}"
        "#wrap{position:fixed;left:20px;top:70px;width:200px;height:20px;background:#224488}"
        "#w3{position:absolute;left:0;top:0;width:100%;height:100%;margin:0;opacity:0}"
        "</style><input id=w1 type=range min=0 max=100 step=1 value=50>"
        "<input id=w2 type=range min=0 max=100 value=50>"
        "<div id=wrap><input id=w3 type=range min=0 max=100 step=1 value=50></div>");
    render(s,pixels);
    uint32_t wbg=pixels[2*240+100];
    /* W1: custom orange left & gray right not overwritten by native track/fill,
     * and 16px thumb overhangs above 8px track (y=14 < top=16) at x=120. */
    uint32_t w1_left=pixels[20*240+60],w1_right=pixels[20*240+170];
    CHECK(((w1_left>>16)&255)>220 && ((w1_left>>8)&255)<120 && (w1_left&255)<40);
    CHECK(((w1_right>>16)&255)>180 && ((w1_right>>8)&255)>180 && (w1_right&255)>180);
    CHECK(pixels[14*240+120]!=wbg); /* overhanging thumb visible above 8px box */
    /* Move W1 from 50 to 100 and verify old overhanging thumb pixels at x=120,y=14 are cleanly cleared. */
    evaluate(s,"document.getElementById('w1').value='100';");
    render(s,pixels);
    CHECK(pixels[14*240+120]==wbg && pixels[14*240+212]!=wbg);
    /* W2: transparent appearance:none keeps fallback native track/fill/thumb visible. */
    CHECK(pixels[50*240+60]!=wbg && pixels[50*240+170]!=wbg && pixels[50*240+120]!=pixels[50*240+60]);
    /* W3: opacity:0 overlay does not paint over #224488 custom bar, yet pointer click updates value. */
    uint32_t w3_px=pixels[80*240+120];
    CHECK(((w3_px>>16)&255)==0x22 && ((w3_px>>8)&255)==0x44 && (w3_px&255)==0x88);
    evaluate(s,"var w3=document.getElementById('w3'),ev=[];"
        "for(const t of ['input','change'])w3.addEventListener(t,()=>ev.push([t,w3.value]));");
    pointer(s,ASTER_POINTER_DOWN,166,80,false,1);
    pointer(s,ASTER_POINTER_UP,166,80,false,1);
    evaluate(s,"if(w3.value!=='75'||ev.length!==2||ev[0][0]!=='input'||ev[1][0]!=='change')throw Error('opacity:0 interaction failed:'+JSON.stringify(ev));");
    destroy(s);

    /* 3. Interaction semantics: drag-and-return emits no change, step=any, non-divisible
     * step End/Home, modifier keys ignored, fieldset disabled, keyboard :focus-visible. */
    load_doc(s,backend,"<!doctype html><style>body{margin:0}input{display:block;width:200px;height:20px;margin:0}</style>"
        "<input id=s1 type=range min=0 max=100 step=1 value=50>"
        "<fieldset disabled><input id=s2 type=range min=0 max=100 value=50></fieldset>"
        "<input id=s3 type=range min=0 max=100 step=any value=50>"
        "<input id=s4 type=range min=0 max=10 step=3 value=3>");
    evaluate(s,"var s1=document.getElementById('s1'),s2=document.getElementById('s2'),"
        "s3=document.getElementById('s3'),s4=document.getElementById('s4'),ev=[];"
        "for(const el of [s1,s2,s3,s4])for(const t of ['input','change'])el.addEventListener(t,()=>ev.push([el.id,t,el.value]));");
    render(s,pixels);
    /* Drag s1 right then back to 50 before release -> input only, zero change. */
    pointer(s,ASTER_POINTER_DOWN,100,10,false,1);
    pointer(s,ASTER_POINTER_MOVE,146,10,false,1);
    pointer(s,ASTER_POINTER_MOVE,100,10,false,1);
    pointer(s,ASTER_POINTER_UP,100,10,false,1);
    evaluate(s,"if(s1.value!=='50'||ev.filter(e=>e[1]==='change').length!==0||ev.length<2)throw Error('drag return:'+JSON.stringify(ev));ev=[];");
    /* Tab moves from s1 straight to s3 (skipping fieldset-disabled s2) with :focus-visible. */
    key(s,"Tab");
    evaluate(s,"if(document.activeElement!==s3||!s3.matches(':focus-visible'))throw Error('tab skip/focus-visible');");
    /* Ctrl+ArrowRight is ignored on s3; plain ArrowRight (+1%) and PageUp (+10%) work on step=any. */
    {AsterInput m={.type=ASTER_KEY_DOWN,.modifiers=ASTER_MOD_CONTROL};snprintf(m.key,sizeof(m.key),"%s","ArrowRight");OK(post(s,m));CHECK(!s->errors);}
    evaluate(s,"if(s3.value!=='50'||ev.length!==0)throw Error('modifier key should be ignored');");
    key(s,"ArrowRight");key(s,"PageUp");
    evaluate(s,"if(s3.value!=='61'||ev.length!==4)throw Error('step=any keys:'+s3.value);ev=[];");
    /* Non-divisible step (min=0, max=10, step=3): End clamps to valid step 9, Home to 0. */
    key(s,"Tab");key(s,"End");
    evaluate(s,"if(document.activeElement!==s4||s4.value!=='9')throw Error('step=3 End:'+s4.value);");
    key(s,"Home");
    evaluate(s,"if(s4.value!=='0')throw Error('step=3 Home:'+s4.value);");
    /* Fieldset-disabled s2 ignores pointer. */
    pointer(s,ASTER_POINTER_DOWN,150,30,false,1);pointer(s,ASTER_POINTER_UP,150,30,false,1);
    evaluate(s,"if(s2.value!=='50')throw Error('fieldset disabled reacted');");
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
    CHECK(argc==3||argc==4);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));uint32_t *pixels=calloc(240*100,4);CHECK(pixels);
    size_t baseline=aster_memory_stats(s.owner).live_bytes;for(unsigned i=0;i<100;++i){behavior(&s,backend,pixels);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    drag_geometry(&s,backend,pixels);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    themes_custom_and_semantics(&s,backend,pixels);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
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
