/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../src/svg/scene.h"
#include "aster/script.h"
#include "test_memory.h"
typedef struct {TestMemory memory;Aster *owner;AsterDocument *document;AsterView *view;AsterScript *script;unsigned errors;} State;
static void log_message(void *opaque,bool error,const char *message,size_t length)
{
    State *s=opaque;if(error)++s->errors;fprintf(error?stderr:stdout,"%.*s\n",(int)length,message);
    if(length==9 && !memcmp(message,"SVG_CLOSE",9))aster_close(s->owner);
}
static void eval(State *s,const char *source)
{OK(aster_script_evaluate(s->script,source,strlen(source),"svg-input.js",false));CHECK(!s->errors);}
static void create(State *s,AsterBackend backend)
{
    OK(aster_document_create(s->owner,&s->document));
    AsterScriptConfig js={.context=s,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s->document,&js,&s->script));
    const char html[]="<!doctype html><style>html,body{margin:0}svg{display:block}button{position:absolute;top:160px;width:60px;height:20px}#after{left:80px}#left:hover{fill:blue}</style><body>"
        "<button id=before>Before</button><svg id=svg width=220 height=150><defs><rect id=prototype width=30 height=20 /></defs>"
        "<g id=group transform='translate(10 10)'><rect id=left width=50 height=40 tabindex=0 /><circle id=right cx=100 cy=30 r=20 tabindex=1 /></g>"
        "<use id=use href=#prototype x=140 y=90 tabindex=0 /></svg><button id=after>After</button>";
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
    config.width=240;config.height=180;config.backend=backend;config.fonts=&font;config.font_count=1;OK(aster_view_create(s->document,&config,&s->view));
    eval(s,"var left=document.getElementById('left'),right=document.getElementById('right'),instance=document.getElementById('use'),rows=[];"
        "function check(value,label){if(!value)throw Error(label+' '+JSON.stringify(rows))}function has(type,id){return rows.some(r=>r.type===type&&r.id===id)}"
        "for(const type of ['pointerdown','pointerup','pointermove','pointercancel','gotpointercapture','lostpointercapture','click','keydown','focus'])"
        "document.addEventListener(type,e=>rows.push({type,id:e.target.id,pt:e.pointerType,pid:e.pointerId,primary:e.isPrimary,trusted:e.isTrusted,x:e.clientX,y:e.clientY,ox:e.offsetX,oy:e.offsetY,key:e.key,path:e.composedPath().map(n=>n.id||n.nodeName||'window')}),true);");
}
static void destroy(State *s,size_t baseline)
{OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));s->view=NULL;s->document=NULL;s->script=NULL;CHECK(aster_memory_stats(s->owner).live_bytes==baseline);}
static AsterStatus post(State *s,AsterInput e)
{
    unsigned char record[512];size_t bytes,used;AsterInput replay;
    OK(aster_input_encode(&e,record,sizeof(record),&bytes));OK(aster_input_decode(record,bytes,&replay,&used));CHECK(bytes==used);
    AsterStatus status=aster_input_post(s->owner,&replay);return status==ASTER_OK?aster_pump(s->owner,256,NULL):status;
}
static void pointer(State *s,AsterInputType type,AsterPointerType device,uint64_t id,float x,float y)
{
    OK(post(s,(AsterInput){.type=type,.pointer_type=device,.pointer_id=id,.x=x,.y=y,
        .buttons=type==ASTER_POINTER_DOWN || type==ASTER_POINTER_MOVE?1:0,.button=type==ASTER_POINTER_MOVE?-1:0}));CHECK(!s->errors);
}
static void key(State *s,const char *name,uint32_t modifiers)
{AsterInput e={.type=ASTER_KEY_DOWN,.modifiers=modifiers};snprintf(e.key,sizeof(e.key),"%s",name);snprintf(e.code,sizeof(e.code),"%s",name);OK(post(s,e));CHECK(!s->errors);}
static void interaction(State *s,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend);
    eval(s,"check(document.elementFromPoint(20,20)===left,'cold hit without raster');check(document.elementFromPoint(110,40)===right,'circle hit');"
        "left.onpointerdown=e=>left.setPointerCapture(e.pointerId);");
    pointer(s,ASTER_POINTER_DOWN,ASTER_POINTER_MOUSE,1,20,20);
    eval(s,"check(document.activeElement===left&&left.matches(':hover')&&left.matches(':active'),'SVG focus/state');check(rows.every(r=>r.trusted),'trusted input');");
    pointer(s,ASTER_POINTER_MOVE,ASTER_POINTER_MOUSE,1,110,40);
    eval(s,"check(has('gotpointercapture','left')&&has('pointermove','left'),'SVG capture');check(document.elementFromPoint(110,40)===right,'hit independent of capture');rows=[];");
    pointer(s,ASTER_POINTER_UP,ASTER_POINTER_MOUSE,1,110,40);
    eval(s,"check(has('pointerup','left')&&has('click','left')&&has('lostpointercapture','left'),'capture release');var click=rows.find(r=>r.type==='click');check(click.ox===110&&click.oy===40,'offset uses outer SVG');left.onpointerdown=null;rows=[];");
    pointer(s,ASTER_POINTER_DOWN,ASTER_POINTER_TOUCH,1001,20,20);pointer(s,ASTER_POINTER_DOWN,ASTER_POINTER_TOUCH,1002,110,40);
    eval(s,"var downs=rows.filter(r=>r.type==='pointerdown'&&r.pt==='touch');check(downs.length===2&&downs[0].primary&&!downs[1].primary&&downs[0].pid!==downs[1].pid,'two touches');check(left.hasPointerCapture(downs[0].pid)&&right.hasPointerCapture(downs[1].pid),'independent implicit capture');rows=[];");
    pointer(s,ASTER_POINTER_MOVE,ASTER_POINTER_TOUCH,1001,110,40);pointer(s,ASTER_POINTER_MOVE,ASTER_POINTER_TOUCH,1002,20,20);
    eval(s,"check(has('pointermove','left')&&has('pointermove','right'),'crossed touch targets stay captured');rows=[];");
    pointer(s,ASTER_POINTER_CANCEL,ASTER_POINTER_TOUCH,1001,110,40);pointer(s,ASTER_POINTER_UP,ASTER_POINTER_TOUCH,1002,20,20);
    eval(s,"check(has('pointercancel','left')&&has('lostpointercapture','left')&&has('pointerup','right'),'touch cancel/release');check(!has('click','left'),'cancel never clicks');rows=[];var sourceEvents=0;document.getElementById('prototype').onclick=()=>sourceEvents++;");
    pointer(s,ASTER_POINTER_DOWN,ASTER_POINTER_MOUSE,1,150,100);pointer(s,ASTER_POINTER_UP,ASTER_POINTER_MOUSE,1,150,100);
    eval(s,"check(has('click','use')&&sourceEvents===0,'use host target');check(!rows.find(r=>r.type==='click').path.includes('prototype'),'use path hides definition');"
        "instance.blur();rows=[];");
    key(s,"Tab",0);eval(s,"check(document.activeElement===right,'positive tabindex precedes DOM order');");
    key(s,"Tab",0);eval(s,"check(document.activeElement.id==='before','HTML before SVG');");
    key(s,"Tab",0);eval(s,"check(document.activeElement===left,'SVG in DOM order');");
    key(s,"Tab",0);eval(s,"check(document.activeElement===instance,'use focus in DOM order');");
    key(s,"Tab",0);eval(s,"check(document.activeElement.id==='after','HTML after SVG');");
    key(s,"Tab",ASTER_MOD_SHIFT);eval(s,"check(document.activeElement===instance,'reverse Tab');rows=[];");
    key(s,"Enter",0);eval(s,"check(has('keydown','use'),'keyboard reaches SVG');left.focus({preventScroll:true});check(document.activeElement===left,'programmatic focus');"
        "left.onpointerdown=e=>{left.setPointerCapture(e.pointerId);left.remove()};rows=[];");
    pointer(s,ASTER_POINTER_DOWN,ASTER_POINTER_MOUSE,1,20,20);pointer(s,ASTER_POINTER_UP,ASTER_POINTER_MOUSE,1,110,40);
    eval(s,"check(!has('click','left'),'removed descendant cannot click');check(document.elementFromPoint(20,20).id==='svg','removed path no longer hit');");
    destroy(s,baseline);puts("PASS SVG AIN1 mouse/multitouch, capture, cancellation, use retargeting, hover/active, focus/Tab/keyboard and callback removal");
}
static void hit_lifecycle(State *s,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend);AsterNode *target=NULL;
    OK(aster_view_hit_test(s->view,20,20,&target));CHECK(target);size_t calls=s->memory.calls,live=aster_memory_stats(s->owner).live_bytes;
    for(unsigned i=0;i<100;++i){OK(aster_view_hit_test(s->view,20,20,&target));CHECK(target);}
    CHECK(calls==s->memory.calls && live==aster_memory_stats(s->owner).live_bytes);
    OK(aster_view_hit_test(s->view,240,20,&target));CHECK(!target);
    OK(aster_view_hit_test(s->view,20,180,&target));CHECK(!target);
    uint32_t *pixels=calloc(240*180,4);CHECK(pixels);size_t settled=0;
    for(unsigned i=0;i<100;++i){
        eval(s,"left.setAttribute('transform','translate(70 0)');check(document.elementFromPoint(20,20).id==='svg','old geometry removed');left.removeAttribute('transform');check(document.elementFromPoint(20,20)===left,'updated geometry restored');");
        OK(aster_view_render(s->view,(AsterDrawTarget){pixels,240,180,240}));aster_script_collect(s->script);
        if(i==2)settled=aster_memory_stats(s->owner).live_bytes;else if(i>2)CHECK(settled==aster_memory_stats(s->owner).live_bytes);
    }
    free(pixels);destroy(s,baseline);puts("PASS100 cached input queries allocate zero;100 DOM hit/paint invalidation cycles have stable settled memory");
}
static void coordinates(State *s,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend);
    eval(s,"document.body.innerHTML='<div id=box style=\"margin:20px;transform:translate(7px,9px)\"><svg id=svg width=180 height=120 viewBox=\"0 0 90 60\"><g transform=\"translate(5 3)\"><rect id=r x=10 y=10 width=40 height=30 tabindex=0 /></g></svg></div>';rows=[];");
    pointer(s,ASTER_POINTER_DOWN,ASTER_POINTER_MOUSE,1,70,65);pointer(s,ASTER_POINTER_UP,ASTER_POINTER_MOUSE,1,70,65);
    /* Same authored coordinates and trusted input as the Blink CDP witness;
     * viewBox and child transforms affect the target, not offsetX/Y's origin. */
    eval(s,"var clicks=rows.filter(r=>r.type==='click');check(clicks.length===1&&clicks[0].id==='r','transformed target');"
        "check(clicks[0].ox===43&&clicks[0].oy===36,'transformed offset origin');"
        "check(clicks[0].path.join('/')==='r/g/svg/box/BODY/HTML/#document/window','transformed event path');"
        "document.getElementById('box').setAttribute('inert','');rows=[];");
    pointer(s,ASTER_POINTER_DOWN,ASTER_POINTER_MOUSE,1,70,65);pointer(s,ASTER_POINTER_UP,ASTER_POINTER_MOUSE,1,70,65);
    eval(s,"check(!has('pointerdown','r')&&!has('click','r'),'HTML inert ancestor suppresses SVG input');"
        "document.getElementById('box').removeAttribute('inert');document.getElementById('r').setAttribute('inert','');rows=[];");
    pointer(s,ASTER_POINTER_DOWN,ASTER_POINTER_MOUSE,1,70,65);pointer(s,ASTER_POINTER_UP,ASTER_POINTER_MOUSE,1,70,65);
    eval(s,"check(has('click','r'),'SVG inert attribute is not an HTML inert subtree');");
    destroy(s,baseline);puts("PASS transformed SVG input coordinates/path match trusted Blink witness; HTML inert and SVG inert differ by namespace");
}
static bool close_hit(void *opaque,AsterNode *node)
{State *s=opaque;CHECK(!strcmp(html_string(&node->name),"rect"));CHECK(aster_view_destroy(s->view)==ASTER_BUSY);aster_close(s->owner);return true;}
static void hit_failures(State *s,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;
    for(size_t offset=0;offset<=positions;++offset){
        create(s,backend);
        eval(s,"document.body.innerHTML='<svg width=120 height=100><defs><clipPath id=clip><circle cx=30 cy=30 r=20 /></clipPath><g id=source><rect width=60 height=60 /></g></defs><g clip-path=\"url(#clip)\"><use id=target href=#source /></g></svg>';");
        OK(aster_view_update(s->view));size_t start=s->memory.calls;s->memory.fail_at=offset?start+offset:0;
        AsterNode *node=NULL;AsterStatus status=aster_view_hit_test(s->view,30,30,&node);s->memory.fail_at=0;
        if(!offset)positions=s->memory.calls-start;
        CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        OK(aster_view_hit_test(s->view,30,30,&node));CHECK(node);
        AsterStringView id=aster_node_attribute(node,"id",NULL);CHECK(id.length==6 && !memcmp(id.data,"target",6));
        OK(aster_view_hit_test(s->view,5,5,&node));CHECK(node && !strcmp(html_string(&node->name),"svg"));
        destroy(s,baseline);
    }
    CHECK(positions>0);printf("PASS SVG cold hit and clip/use drawing transaction failure recovery at%zu allocation positions\n",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    interaction(&s,backend);coordinates(&s,backend);hit_lifecycle(&s,backend);hit_failures(&s,backend);create(&s,backend);
    CHECK(aster_view_hit_nodes(s.view,20,20,close_hit,&s)==ASTER_CLOSED);
    OK(aster_destroy(s.owner));CHECK(!s.memory.blocks && !s.memory.bytes);
    s=(State){0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));create(&s,backend);
    eval(&s,"left.onpointerdown=()=>console.log('SVG_CLOSE');");
    CHECK(post(&s,(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.x=20,.y=20,.buttons=1})==ASTER_CLOSED);
    OK(aster_destroy(s.owner));CHECK(!s.memory.blocks && !s.memory.bytes);puts("PASS close inside SVG pointer callback releases all resources");return 0;
}
