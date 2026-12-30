/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "aster/input.h"
#include "test_memory.h"
#include "internal.h"
typedef struct { TestMemory memory;uint64_t now;Aster *owner;AsterView *view;size_t errors;bool expected_error; } State;
static uint64_t now(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{
    State *s=opaque;
    if(error){++s->errors;if(!s->expected_error)fprintf(stderr,"%.*s\n",(int)length,message);}
    if(length==4&&!memcmp(message,"busy",4))CHECK(aster_view_destroy(s->view)==ASTER_BUSY);
    if(length==5&&!memcmp(message,"close",5))aster_close(s->owner);
}
static void eval(AsterScript *s,const char *source){OK(aster_script_evaluate(s,source,strlen(source),"input-test.js",false));}
static void create(State *s,AsterBackend backend,AsterDocument **document,AsterScript **script)
{
    OK(aster_document_create(s->owner,document));AsterScriptConfig js={.context=s,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    js.stack_limit=4*1024*1024;
#endif
    OK(aster_script_create(*document,&js,script));
    static const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig vc;aster_view_config_init(&vc);
    vc.width=320;vc.height=240;vc.backend=backend;vc.fonts=&font;vc.font_count=1;OK(aster_view_create(*document,&vc,&s->view));
    const char html[]="<!doctype html><style>body{margin:0}#bar{display:flex}button{box-sizing:border-box;width:80px;height:40px;border:0;padding:0;margin:0;font:16px/20px Test}#s{width:240px;height:80px;overflow:auto}#s>div{height:400px}</style>"
        "<body><div id=bar><button id=a>A</button><button id=b>B</button><button id=c disabled>C</button></div><div id=s><div id=child>Scrollable</div></div>";
    AsterHTMLParser *p;OK(aster_html_parser_create(*document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    eval(*script,"var a=document.getElementById('a'),b=document.getElementById('b'),s=document.getElementById('s'),rows=[];"
        "function check(v,label){if(!v)throw Error(label+' '+JSON.stringify(rows));}"
        "function types(){return rows.map(r=>r.type+':'+r.id);}function has(t,id){return rows.some(r=>r.type===t&&r.id===id);}"
        "for(const type of ['pointerdown','pointerup','pointermove','pointercancel','pointerover','pointerout','gotpointercapture','lostpointercapture','mousedown','mouseup','mousemove','click','keydown','keyup','focus','blur','wheel','compositionstart','compositionupdate','compositionend'])"
        "document.addEventListener(type,e=>rows.push({type:e.type,time:e.timeStamp,id:e.target.id,trusted:e.isTrusted,buttons:e.buttons,button:e.button,pid:e.pointerId,primary:e.isPrimary,pt:e.pointerType,detail:e.detail,x:e.clientX,y:e.clientY,ox:e.offsetX,key:e.key,code:e.code,composing:e.isComposing,data:e.data,cls:e.constructor.name}),true);");
    OK(aster_view_update(s->view));
}
static void destroy(State *s,AsterDocument *d,AsterScript *js)
{OK(aster_view_destroy(s->view));s->view=NULL;OK(aster_script_destroy(js));OK(aster_document_destroy(d));}
static AsterStatus post(State *s,AsterInput input)
{
    input.timestamp_ns=(s->now+=1000000);unsigned char record[512];size_t bytes,used;AsterInput replay;
    OK(aster_input_encode(&input,record,sizeof(record),&bytes));OK(aster_input_decode(record,bytes,&replay,&used));CHECK(used==bytes);
    AsterStatus status=aster_input_post(s->owner,&replay);return status==ASTER_OK?aster_pump(s->owner,256,NULL):status;
}
static void mouse(State *s,AsterInputType type,float x,float y,uint32_t buttons,int button)
{OK(post(s,(AsterInput){.type=type,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=91,.x=x,.y=y,.buttons=buttons,.button=button,.pressure=buttons?.5f:0}));CHECK(!s->errors);}
static void touch(State *s,AsterInputType type,uint64_t id,float x,float y)
{OK(post(s,(AsterInput){.type=type,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=id,.x=x,.y=y,.buttons=type==ASTER_POINTER_DOWN||type==ASTER_POINTER_MOVE?1:0,.button=type==ASTER_POINTER_MOVE?-1:0,.pressure=type<=ASTER_POINTER_MOVE?.5f:0}));CHECK(!s->errors);}
static void key(State *s,AsterInputType type,const char *key_name,const char *code,uint32_t modifiers)
{AsterInput e={.type=type,.modifiers=modifiers};snprintf(e.key,sizeof(e.key),"%s",key_name);snprintf(e.code,sizeof(e.code),"%s",code);OK(post(s,e));CHECK(!s->errors);}
static void lifecycle(State *s,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(s,backend,&d,&js);
    mouse(s,ASTER_POINTER_MOVE,20,15,0,-1);eval(js,"check(a.matches(':hover'),'hover');rows=[];");
    eval(js,"var savedDown; a.addEventListener('pointerdown',e=>{savedDown=e},{once:true});");
    mouse(s,ASTER_POINTER_DOWN,20,15,1,0);
    eval(js,"check(document.activeElement===a&&a.matches(':active')&&!a.matches(':focus-visible'),'mouse focus');check(has('pointerdown','a')&&has('mousedown','a')&&has('focus','a'),'down sequence');");
    mouse(s,ASTER_POINTER_UP,20,15,0,0);
    eval(js,"check(!a.matches(':active'),'released');var click=rows.find(r=>r.type==='click');check(click.cls==='PointerEvent'&&click.pid===1&&click.pt==='mouse'&&click.x===20&&click.ox===20&&click.detail===1,'click fields');check(rows.every(r=>r.trusted),'trusted');check(rows[0].time>0&&rows[rows.length-1].time>=rows[0].time,'input timestamp');rows=[];");
    eval(js,"check(savedDown instanceof PointerEvent && savedDown.target===a && savedDown.currentTarget===null && "
        "savedDown.clientX===20 && savedDown.pointerType==='mouse' && savedDown.buttons===1,'retained native event');"
        "const again=new EventTarget();again.dispatchEvent(savedDown);"
        "check(!savedDown.isTrusted&&savedDown.target===again&&savedDown.buttons===1,'redispatch native payload');savedDown=null;");
    eval(js,"var codes=[];for(const type of ['keydown','keyup'])"
        "a.addEventListener(type,e=>codes.push([e.keyCode,e.which,e.ctrlKey]),{once:true});");
    key(s,ASTER_KEY_DOWN,"a","KeyA",ASTER_MOD_CONTROL);
    key(s,ASTER_KEY_UP,"a","KeyA",ASTER_MOD_CONTROL);
    eval(js,"check(JSON.stringify(codes)==='[[65,65,true],[65,65,true]]','native shortcut identifiers');"
        "check(new KeyboardEvent('keydown',{key:'a'}).which===0 && "
        "new KeyboardEvent('keydown',{keyCode:17}).keyCode===17,'constructed keyboard event');rows=[];");
    key(s,ASTER_KEY_DOWN,"Tab","Tab",0);eval(js,"check(document.activeElement===b&&b.matches(':focus-visible'),'Tab focus');rows=[];");
    key(s,ASTER_KEY_DOWN,"Enter","Enter",0);eval(js,"var click=rows.find(r=>r.type==='click');check(click&&click.pid===-1&&click.pt===''&&click.detail===0,'Enter activation');rows=[];");
    key(s,ASTER_KEY_DOWN," ","Space",0);eval(js,"check(b.matches(':active')&&!has('click','b'),'Space down');");
    key(s,ASTER_KEY_UP," ","Space",0);eval(js,"check(!b.matches(':active')&&has('click','b'),'Space up');");
    key(s,ASTER_KEY_DOWN,"Tab","Tab",ASTER_MOD_SHIFT);eval(js,"check(document.activeElement===a,'reverse Tab');b.onmousedown=e=>e.preventDefault();rows=[];");
    mouse(s,ASTER_POINTER_DOWN,100,15,1,0);mouse(s,ASTER_POINTER_UP,100,15,0,0);
    eval(js,"check(document.activeElement===a&&has('click','b'),'mousedown cancellation');b.onmousedown=null;b.onpointerdown=e=>e.preventDefault();rows=[];");
    mouse(s,ASTER_POINTER_DOWN,100,15,1,0);mouse(s,ASTER_POINTER_UP,100,15,0,0);
    eval(js,"check(!has('mousedown','b')&&!has('mouseup','b')&&has('click','b'),'pointerdown cancellation');b.onpointerdown=null;rows=[];a.onpointerdown=e=>{a.setPointerCapture(e.pointerId);check(a.hasPointerCapture(e.pointerId),'pending capture');console.log('busy');};");
    mouse(s,ASTER_POINTER_DOWN,20,15,1,0);mouse(s,ASTER_POINTER_MOVE,100,15,1,-1);
    eval(js,"check(has('gotpointercapture','a')&&has('pointermove','a'),'captured movement');check(document.elementFromPoint(100,15)===b,'capture does not change hit testing');rows=[];");
    mouse(s,ASTER_POINTER_UP,100,15,0,0);
    eval(js,"check(has('pointerup','a')&&has('lostpointercapture','a')&&has('click','a')&&has('pointerover','b'),'capture release');a.onpointerdown=null;rows=[];");
    touch(s,ASTER_POINTER_DOWN,1001,20,15);touch(s,ASTER_POINTER_DOWN,1002,100,15);
    eval(js,"var ds=rows.filter(r=>r.type==='pointerdown'&&r.pt==='touch');check(ds.length===2&&ds[0].primary&&!ds[1].primary&&ds[0].pid!==ds[1].pid,'two independent touches');var first=ds[0].pid,second=ds[1].pid;check(a.hasPointerCapture(first)&&b.hasPointerCapture(second),'implicit capture');rows=[];");
    touch(s,ASTER_POINTER_MOVE,1001,100,15);touch(s,ASTER_POINTER_MOVE,1002,20,15);
    eval(js,"check(has('pointermove','a')&&has('pointermove','b'),'touch capture targets');rows=[];");
    touch(s,ASTER_POINTER_CANCEL,1001,100,15);touch(s,ASTER_POINTER_UP,1002,20,15);
    eval(js,"check(has('pointercancel','a')&&has('lostpointercapture','a')&&has('pointerup','b')&&has('lostpointercapture','b'),'touch release');check(!has('click','a'),'cancel does not click');rows=[];");
    mouse(s,ASTER_POINTER_DOWN,20,15,1,0);mouse(s,ASTER_POINTER_DOWN,20,15,3,2);mouse(s,ASTER_POINTER_UP,20,15,1,2);mouse(s,ASTER_POINTER_UP,20,15,0,0);
    eval(js,"check(rows.filter(r=>r.type==='pointerdown').length===1&&rows.filter(r=>r.type==='pointerup').length===1,'chord boundaries');check(rows.filter(r=>r.type==='pointermove').length===2,'chord movement');rows=[];");
    OK(post(s,(AsterInput){.type=ASTER_WHEEL,.x=20,.y=60,.delta_y=30}));eval(js,"check(s.scrollTop===30&&has('wheel','child'),'wheel scroll');s.onwheel=e=>e.preventDefault();");
    OK(post(s,(AsterInput){.type=ASTER_WHEEL,.x=20,.y=60,.delta_y=30}));eval(js,"check(s.scrollTop===30,'cancel wheel');s.onwheel=null;s.style.overflow='hidden';");
    OK(post(s,(AsterInput){.type=ASTER_WHEEL,.x=20,.y=60,.delta_y=30}));eval(js,"check(s.scrollTop===30,'hidden is not user scrollable');a.focus({preventScroll:true});rows=[];");
    OK(post(s,(AsterInput){.type=ASTER_COMPOSITION_START}));OK(post(s,(AsterInput){.type=ASTER_COMPOSITION_UPDATE,.text="组合",.text_length=6}));OK(post(s,(AsterInput){.type=ASTER_COMPOSITION_END,.text="组",.text_length=3}));
    eval(js,"check(rows.filter(r=>r.cls==='CompositionEvent').map(r=>r.data).join('|')==='|组合|组','composition payload');rows=[];a.onpointerdown=e=>{a.setPointerCapture(e.pointerId);};");
    mouse(s,ASTER_POINTER_DOWN,20,15,1,0);mouse(s,ASTER_POINTER_MOVE,20,15,1,-1);eval(js,"a.remove();rows=[];");
    mouse(s,ASTER_POINTER_UP,100,15,0,0);eval(js,"check(rows.some(r=>r.type==='lostpointercapture'&&r.id===undefined),'removed capture falls back to document');check(!has('click','a'),'removed target cannot activate');");
    destroy(s,d,js);
}
static void touch_scroll(State *state,AsterBackend backend)
{
    AsterDocument *document;AsterScript *js;
    create(state,backend,&document,&js);
    eval(js,"var child=s.firstChild, ends=0, clicks=0;"
        "child.innerHTML='<button id=tap>Inspect</button>';var tap=child.firstChild;"
        "s.onscrollend=()=>ends++;tap.onclick=()=>clicks++;"
        "check(getComputedStyle(s).touchAction==='auto','default touch action');");
    touch(state,ASTER_POINTER_DOWN,11,20,54);
    touch(state,ASTER_POINTER_MOVE,11,22,52);
    touch(state,ASTER_POINTER_UP,11,22,52);
    eval(js,"check(clicks===1 && s.scrollTop===0 && !ends,'tap with small movement');rows=[];"
        "tap.onpointerdown=e=>e.preventDefault();");
    touch(state,ASTER_POINTER_DOWN,12,20,55);
    touch(state,ASTER_POINTER_MOVE,12,20,53);
    touch(state,ASTER_POINTER_MOVE,12,20,23);
    eval(js,"var cancel=rows.find(r=>r.type==='pointercancel');"
        "check(cancel && cancel.x===20 && cancel.y===53 && cancel.trusted && cancel.buttons===0,'cancel position');"
        "check(s.scrollTop===32 && !ends && !tap.hasPointerCapture(cancel.pid),'panning after cancel');"
        "var letIndex=type=>rows.findIndex(r=>r.type===type);"
        "check(letIndex('pointercancel')<letIndex('pointerout') && letIndex('pointerout')<letIndex('lostpointercapture'),'cancel then leave and release');");
    touch(state,ASTER_POINTER_MOVE,12,20,15);
    touch(state,ASTER_POINTER_UP,12,20,13);
    eval(js,"check(s.scrollTop===42 && ends===1 && clicks===1 && !has('pointerup','tap'),'end once, no click');"
        "tap.onpointerdown=null;s.scrollTop=0;child.style.touchAction='none';");
    touch(state,ASTER_POINTER_DOWN,13,20,55);
    eval(js,"child.style.touchAction='auto';rows=[];");
    touch(state,ASTER_POINTER_MOVE,13,20,25);
    touch(state,ASTER_POINTER_UP,13,20,25);
    eval(js,"check(!s.scrollTop && !has('pointercancel','tap') && has('pointerup','tap'),'none snapshot');"
        "child.style.touchAction='pan-x';child.style.width='600px';");
    touch(state,ASTER_POINTER_DOWN,14,100,80);
    touch(state,ASTER_POINTER_MOVE,14,100,54);
    touch(state,ASTER_POINTER_MOVE,14,62,54);
    touch(state,ASTER_POINTER_UP,14,62,54);
    eval(js,"check(!s.scrollTop && !s.scrollLeft,'forbidden starting direction stays with application');"
        "s.style.touchAction='pan-x';");
    touch(state,ASTER_POINTER_DOWN,15,100,80);
    touch(state,ASTER_POINTER_MOVE,15,70,72);
    touch(state,ASTER_POINTER_UP,15,68,72);
    eval(js,"check(s.scrollLeft===32 && !s.scrollTop,'pan-x axis and release sample');"
        "s.scrollLeft=0;s.style.touchAction='pan-y';child.style.touchAction='auto';"
        "document.body.style.height='900px';s.scrollTop=320;window.scrollTo(0,0);");
    touch(state,ASTER_POINTER_DOWN,16,110,92);
    touch(state,ASTER_POINTER_MOVE,16,110,64);
    eval(js,"check(s.scrollTop===320 && window.scrollY===28,'pan starts on outer viewport at inner limit');");
    OK(post(state,(AsterInput){.type=ASTER_FOCUS_OUT}));
    eval(js,"window.scrollTo(0,0);s.scrollTop=0;rows=[];");
    OK(post(state,(AsterInput){.type=ASTER_FOCUS_IN}));
    touch(state,ASTER_POINTER_DOWN,16,110,92);
    touch(state,ASTER_POINTER_UP,16,110,70);
    eval(js,"check(s.scrollTop===22 && has('pointercancel','child') && !has('click','child'),'sparse stream and reused contact');"
        "s.scrollTop=0;s.style.touchAction='auto';child.style.touchAction='pan-y';"
        "child.onpointercancel=()=>s.remove();rows=[];");
    touch(state,ASTER_POINTER_DOWN,17,110,92);
    touch(state,ASTER_POINTER_MOVE,17,110,60);
    touch(state,ASTER_POINTER_UP,17,110,52);
    eval(js,"check(!s.parentNode && !has('click','child'),'detach during cancellation');");
    destroy(state,document,js);

    create(state,backend,&document,&js);
    eval(js,"s.style.cssText='position:absolute;left:0;top:0;width:120px;height:100px;overflow:auto';"
        "var right=document.createElement('div');document.body.appendChild(right);"
        "right.style.cssText=s.style.cssText;right.style.left='150px';"
        "right.innerHTML='<div style=\"height:400px\">Right</div>';"
        "var leftEnds=0,rightEnds=0;s.onscrollend=()=>leftEnds++;right.onscrollend=()=>rightEnds++;");
    touch(state,ASTER_POINTER_DOWN,21,40,75);
    touch(state,ASTER_POINTER_DOWN,22,190,80);
    touch(state,ASTER_POINTER_MOVE,21,40,45);
    touch(state,ASTER_POINTER_MOVE,22,190,60);
    touch(state,ASTER_POINTER_DOWN,23,45,85);
    touch(state,ASTER_POINTER_MOVE,23,45,25);
    touch(state,ASTER_POINTER_UP,23,45,25);
    eval(js,"check(s.scrollTop===30 && right.scrollTop===20 && !leftEnds && !rightEnds,'one owner per scroller');"
        "check(rows.filter(r=>r.type==='pointercancel').length===3 && !rows.some(r=>r.type==='click'),'independent cancellations');"
        "s.scrollTop=100;");
    OK(aster_pump(state->owner,256,NULL));
    eval(js,"check(!leftEnds && s.scrollTop===100,'script during pan');");
    touch(state,ASTER_POINTER_UP,22,190,58);
    touch(state,ASTER_POINTER_MOVE,21,40,40);
    eval(js,"check(s.scrollTop===105 && right.scrollTop===22 && rightEnds===1 && !leftEnds,'independent release');"
        "s.scrollTo({top:180,behavior:'smooth'});");
    touch(state,ASTER_POINTER_UP,21,40,40);
    eval(js,"check(!leftEnds,'release while smooth motion pending');");
    state->now+=300000000;
    OK(aster_pump(state->owner,256,NULL));
    eval(js,"check(leftEnds===1 && s.scrollTop===180,'smooth scroll and pan share scrollend');"
        "s.scrollTop=0;right.remove();"
        "s.style.cssText+=';left:160px;transform-origin:0 0;transform:rotate(90deg) scale(2)';"
        "s.firstChild.style.touchAction='pan-y';"
        "check(document.elementFromPoint(100,40)===s.firstChild,'transformed hit');");
    touch(state,ASTER_POINTER_DOWN,24,100,40);
    eval(js,"s.firstChild.style.touchAction='pan-x';");
    touch(state,ASTER_POINTER_MOVE,24,140,40);
    touch(state,ASTER_POINTER_UP,24,140,40);
    eval(js,"check(Math.abs(s.scrollTop-20)<0.01,'rotated and scaled local pan-y snapshot');");
#if SVG_ENABLE
    eval(js,"s.style.transform='none';s.style.left='0';s.scrollTop=0;s.firstChild.style.touchAction='auto';"
        "s.firstChild.innerHTML='<svg width=\"110\" height=\"90\"><rect id=\"svgHit\" width=\"110\" height=\"90\" style=\"touch-action:none\"/></svg>';"
        "check(document.elementFromPoint(50,70).id==='svgHit','SVG shape hit');rows=[];");
    touch(state,ASTER_POINTER_DOWN,25,50,70);
    touch(state,ASTER_POINTER_MOVE,25,50,40);
    touch(state,ASTER_POINTER_UP,25,50,40);
    eval(js,"check(!s.scrollTop && has('pointerup','svgHit') && !has('pointercancel','svgHit'),'SVG pan opt out');"
        "document.getElementById('svgHit').style.touchAction='pan-y';rows=[];");
    touch(state,ASTER_POINTER_DOWN,26,50,70);
    touch(state,ASTER_POINTER_UP,26,50,40);
    eval(js,"check(s.scrollTop===30 && has('pointercancel','svgHit'),'SVG directional pan');");
#endif
    destroy(state,document,js);

    create(state,backend,&document,&js);
    eval(js,"var ends=0;s.onscrollend=()=>ends++;");
    touch(state,ASTER_POINTER_DOWN,31,100,95);
    touch(state,ASTER_POINTER_MOVE,31,100,75);
    eval(js,"check(s.scrollTop===20 && !ends,'first committed move');");
    /* The first backing allocation is the AIN1 packet. The next one is
     * needed to stage the next scroll event before committing its offset. */
    state->memory.fail_at=state->memory.calls+2;
    AsterStatus failed=post(state,(AsterInput){.type=ASTER_POINTER_MOVE,.pointer_type=ASTER_POINTER_TOUCH,
        .pointer_id=31,.x=100,.y=65,.button=-1,.buttons=1,.pressure=.5f});
    state->memory.fail_at=0;
    CHECK(failed==ASTER_NOMEM);
    eval(js,"check(s.scrollTop===20 && !ends,'failed movement preserves offset');");
    touch(state,ASTER_POINTER_MOVE,31,100,65);
    eval(js,"check(s.scrollTop===30 && !ends,'retry movement exactly once');");
    OK(aster_script_destroy(js));
    touch(state,ASTER_POINTER_UP,31,100,65);
    OK(aster_view_destroy(state->view));state->view=NULL;
    OK(aster_document_destroy(document));
}

static void scrollbar(State *state,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(state,backend,&d,&js);
    eval(js,"var ends=0;s.onscrollend=()=>ends++;s.firstChild.style.backgroundColor='white';"
        "check(document.elementFromPoint(235,50)===s,'thumb is above list content');");
    eval(js,"var beforeWidth=s.clientWidth;s.style.setProperty('--edges','both-edges stable');"
        "s.style.scrollbarGutter='var(--edges)';"
        "check(getComputedStyle(s).scrollbarGutter==='stable both-edges' && s.clientWidth===beforeWidth,'overlay gutter');"
        "s.firstChild.style.scrollbarGutter='inherit';"
        "check(getComputedStyle(s.firstChild).scrollbarGutter==='stable both-edges','explicit gutter inheritance');"
        "s.style.scrollbarGutter='both-edges';"
        "check(s.style.scrollbarGutter==='var(--edges)','invalid gutter preserves prior declaration');"
        "s.firstChild.style.removeProperty('scrollbar-gutter');"
        "check(getComputedStyle(s.firstChild).scrollbarGutter==='auto','gutter does not inherit by default');"
        "s.style.removeProperty('scrollbar-gutter');");
    uint32_t *pixels=calloc(320*240,sizeof(*pixels));CHECK(pixels);
    AsterDrawTarget surface={pixels,320,240,320};
    OK(aster_view_render(state->view,surface));
    uint32_t start=pixels[50*320+235],track=pixels[90*320+235];
    CHECK(start!=track && start!=0xffffffff);
    mouse(state,ASTER_POINTER_DOWN,235,50,1,0);
    mouse(state,ASTER_POINTER_MOVE,310,200,1,-1);
    eval(js,"check(s.scrollTop===320 && !ends && !has('pointerdown','s'),'drag outside with capture');");
    mouse(state,ASTER_POINTER_UP,310,210,0,0);
    eval(js,"check(ends===1 && !has('click','s'),'release ends drag without activation');");
    OK(aster_view_render(state->view,surface));
    CHECK(pixels[50*320+235]==track && pixels[110*320+235]==start);
    mouse(state,ASTER_POINTER_DOWN,235,70,1,0);
    mouse(state,ASTER_POINTER_UP,235,70,0,0);
    eval(js,"check(s.scrollTop===250 && ends===2,'track click pages toward pointer');"
        "s.scrollTop=0;s.style.direction='rtl';s.firstChild.style.width='600px';");
    mouse(state,ASTER_POINTER_DOWN,5,49,1,0);
    mouse(state,ASTER_POINTER_MOVE,5,200,1,-1);
    OK(post(state,(AsterInput){.type=ASTER_FOCUS_OUT}));
    eval(js,"check(s.scrollTop===320,'RTL vertical track on left');");
    OK(post(state,(AsterInput){.type=ASTER_FOCUS_IN}));
    mouse(state,ASTER_POINTER_DOWN,220,115,1,0);
    mouse(state,ASTER_POINTER_MOVE,0,115,1,-1);
    mouse(state,ASTER_POINTER_UP,0,115,0,0);
    eval(js,"check(s.scrollLeft===-360,'negative RTL horizontal offset');"
        "s.style.direction='ltr';s.style.overflow='hidden';s.scrollTop=0;s.scrollLeft=0;"
        "check(document.elementFromPoint(235,50)!==s,'hidden overflow has no track');"
        "document.body.style.height='800px';");
    mouse(state,ASTER_POINTER_DOWN,315,15,1,0);
    mouse(state,ASTER_POINTER_MOVE,315,239,1,-1);
    mouse(state,ASTER_POINTER_UP,315,239,0,0);
    eval(js,"check(window.scrollY===560,'viewport scrollbar remains fixed');window.scrollTo(0,0);"
        "s.style.overflow='auto';s.style.scrollbarWidth='none';s.firstChild.style.width='100%';"
        "check(getComputedStyle(s).scrollbarWidth==='none' && document.elementFromPoint(235,50)!==s,'hide bars and keep scrollable content');"
        "s.scrollTop=80;check(s.scrollTop===80,'hidden track preserves CSSOM');"
        "s.scrollTop=0;s.style.scrollbarWidth='thin';"
        "check(document.elementFromPoint(233,50)!==s && document.elementFromPoint(236,50)===s,'thin hit geometry');"
        "document.documentElement.style.scrollbarWidth='none';"
        "var cover=document.createElement('button');cover.id='cover';cover.style.cssText='position:absolute;left:226px;top:44px;width:18px;height:22px;z-index:1';"
        "document.body.appendChild(cover);check(document.elementFromPoint(236,55)===cover,'overlapping button above track');rows=[];");
    mouse(state,ASTER_POINTER_DOWN,236,55,1,0);
    mouse(state,ASTER_POINTER_UP,236,55,0,0);
    eval(js,"check(has('click','cover') && !s.scrollTop,'topmost button remains active');cover.remove();"
        "s.style.transformOrigin='0 0';s.style.transform='scale(0.5)';"
        "check(document.elementFromPoint(118,45)===s,'scaled thumb hit');");
    mouse(state,ASTER_POINTER_DOWN,118,45,1,0);
    mouse(state,ASTER_POINTER_MOVE,118,95,1,-1);
    eval(js,"check(s.scrollTop===320,'transformed track drags in local coordinates');s.remove();rows=[];");
    mouse(state,ASTER_POINTER_UP,118,95,0,0);
    eval(js,"check(!rows.some(r=>r.type==='click'),'removed track releases without clicking');");
    free(pixels);destroy(state,d,js);
}

static void boundary_scroll(State *state,AsterBackend backend)
{
    AsterDocument *document;AsterScript *js;
    create(state,backend,&document,&js);
    eval(js,"document.body.style.cssText='width:720px;height:900px';s.tabIndex=0;"
        "s.style.cssText='overscroll-behavior:contain';s.scrollTop=10000;"
        "s.focus({preventScroll:true});check(s.scrollTop===320,'start at edge');");
    AsterInput wheel={.type=ASTER_WHEEL,.pointer_type=ASTER_POINTER_MOUSE,.x=62,.y=70,.delta_y=33};
    OK(post(state,wheel));key(state,ASTER_KEY_DOWN,"ArrowDown","ArrowDown",0);
    touch(state,ASTER_POINTER_DOWN,41,62,99);touch(state,ASTER_POINTER_MOVE,41,62,65);touch(state,ASTER_POINTER_UP,41,62,65);
    eval(js,"check(s.scrollTop===320 && scrollY===0,'wheel key touch stay inside at edge');"
        "s.style.overscrollBehavior='contain auto'");
    key(state,ASTER_KEY_DOWN,"ArrowDown","ArrowDown",0);
    eval(js,"check(scrollY===40,'physical y auto chains');scrollTo(0,0);"
        "s.style.setProperty('--bound','none');s.style.overscrollBehaviorBlock='var(--bound)';"
        "check(getComputedStyle(s).overscrollBehaviorY==='none','logical candidate with var');"
        "s.style.overscrollBehaviorY='auto';check(getComputedStyle(s).overscrollBehaviorBlock==='auto','later physical wins');"
        "s.style.overscrollBehaviorBlock='contain';check(getComputedStyle(s).overscrollBehaviorY==='contain','later logical wins');"
        "s.style.overscrollBehaviorX='auto'");
    wheel.delta_x=30;OK(post(state,wheel));
    eval(js,"check(scrollX===30 && scrollY===0,'diagonal blocked on only one axis');"
        "scrollTo(0,0);s.style.cssText='height:80px;overflow:hidden;overscroll-behavior:none';"
        "s.firstChild.style.height='10px'");
    wheel.delta_x=0;OK(post(state,wheel));
    eval(js,"check(!scrollY,'hidden scrollport with zero range');"
        "s.style.cssText='overflow-x:scroll;overflow-y:clip;overscroll-behavior-y:contain'");OK(post(state,wheel));
    eval(js,"check(scrollY===33,'single-axis cross-axis chains');scrollTo(0,0);"
        "s.style.cssText='overflow:visible;overscroll-behavior:none'");OK(post(state,wheel));
    eval(js,"check(scrollY===33,'non-scrollport cannot block');scrollTo(0,0);"
        "s.style.cssText='overflow:auto;overscroll-behavior:none';s.firstChild.style.height='400px';"
        "s.scrollTop=100;check(s.scrollTop===100,'script scroll is independent');"
        "s.style.overscrollBehavior='auto';s.scrollTop=10000");
    touch(state,ASTER_POINTER_DOWN,42,62,99);touch(state,ASTER_POINTER_MOVE,42,62,65);touch(state,ASTER_POINTER_UP,42,62,65);
    eval(js,"check(scrollY>0,'touch chains with auto')");
    eval(js,"scrollTo(0,0);s.style.cssText='overscroll-behavior-x:none;overscroll-behavior-block:auto;overscroll-behavior-y:contain';"
        "let serialized=s.style.cssText;s.style.cssText=serialized;"
        "check(getComputedStyle(s).overscrollBehavior==='none contain','logical order roundtrip '+serialized);"
        "s.style.cssText='overflow:auto;overscroll-behavior:none';"
        "s.firstChild.style.cssText='position:fixed;top:40px;left:0;width:140px;height:70px;z-index:2'");
    wheel.delta_y=30;OK(post(state,wheel));
    eval(js,"check(scrollY===30,'viewport-fixed target bypasses DOM ancestor scroller')");
    destroy(state,document,js);
}

static void keyboard_scroll(State *s,AsterBackend backend)
{
    AsterDocument *document;AsterScript *js;
    create(s,backend,&document,&js);
    eval(js,"s.tabIndex=0;s.focus({preventScroll:true});s.firstChild.style.width='600px';"
        "document.body.style.height='900px';check(s===document.activeElement,'keyboard scroll focus');");
    key(s,ASTER_KEY_DOWN,"ArrowDown","ArrowDown",0);
    eval(js,"check(s.scrollTop===40 && window.scrollY===0,'nearest scroller');"
        "s.onkeydown=e=>e.preventDefault();");
    key(s,ASTER_KEY_DOWN,"PageDown","PageDown",0);
    eval(js,"check(s.scrollTop===40,'cancel keyboard scroll');s.onkeydown=null;");
    key(s,ASTER_KEY_DOWN,"PageDown","PageDown",0);
    eval(js,"check(s.scrollTop===110,'page step');");
    key(s,ASTER_KEY_DOWN," ","Space",ASTER_MOD_SHIFT);
    eval(js,"check(s.scrollTop===40,'shift space');");
    key(s,ASTER_KEY_DOWN,"ArrowRight","ArrowRight",0);
    eval(js,"check(s.scrollLeft===40 && s.scrollTop===40,'horizontal step');");
    key(s,ASTER_KEY_DOWN,"End","End",0);
    key(s,ASTER_KEY_DOWN,"ArrowDown","ArrowDown",0);
    eval(js,"check(s.scrollTop===320 && window.scrollY===40,'chain at end');");
    key(s,ASTER_KEY_DOWN,"Home","Home",0);
    eval(js,"check(s.scrollTop===0 && window.scrollY===40,'home inside');"
        "s.style.overflow='hidden';");
    key(s,ASTER_KEY_DOWN,"ArrowDown","ArrowDown",0);
    eval(js,"check(s.scrollTop===0 && window.scrollY===80,'hidden skips to viewport');"
        "s.style.overflow='auto';var edit=document.createElement('input');s.firstChild.prepend(edit);"
        "edit.focus({preventScroll:true});");
    key(s,ASTER_KEY_DOWN,"ArrowDown","ArrowDown",0);
    eval(js,"check(s.scrollTop===0 && window.scrollY===80,'editor retains arrow');");
    destroy(s,document,js);
}

static void failures(State *s,AsterBackend backend)
{
    size_t positions=0,baseline=aster_memory_stats(s->owner).live_bytes;
    for(size_t fail=0;fail<=positions;++fail){
        AsterDocument *d;AsterScript *js;create(s,backend,&d,&js);mouse(s,ASTER_POINTER_MOVE,20,15,0,-1);
        size_t start=s->memory.calls;s->memory.fail_at=fail?start+fail:0;s->expected_error=true;
        AsterStatus status=post(s,(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=91,.x=20,.y=15,.buttons=1});
        CHECK(status==ASTER_OK||status==ASTER_NOMEM||status==ASTER_INVALID);
        if(!fail){positions=s->memory.calls-start;CHECK(positions&&positions<20000);}
        s->memory.fail_at=0;s->expected_error=false;s->errors=0;
        mouse(s,ASTER_POINTER_CANCEL,20,15,0,0);mouse(s,ASTER_POINTER_DOWN,100,15,1,0);mouse(s,ASTER_POINTER_UP,100,15,0,0);
        eval(js,"check(document.activeElement===b&&has('click','b'),'input recovery');");destroy(s,d,js);CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
    }
    printf("PASS: input operation failure sweep at %zu backing allocation positions\n",positions);
}
static void stationary_mouse(State *s,AsterBackend backend)
{
    AsterDocument *d;AsterScript *js;create(s,backend,&d,&js);
    eval(js,"s.innerHTML='<div id=upper></div><div id=lower></div>';"
        "const upper=document.getElementById('upper'),lower=document.getElementById('lower');"
        "upper.style.height='80px';lower.style.height='160px';"
        "let crossings=[],moves=0;"
        "s.addEventListener('pointerover',e=>crossings.push([e.target.id,e.relatedTarget?.id,e.isTrusted,e.clientY]));"
        "s.addEventListener('pointermove',()=>moves++);");
    mouse(s,ASTER_POINTER_MOVE,20,60,0,-1);
    eval(js,"check(upper.matches(':hover') && moves===1,'initial hover');crossings=[];s.scrollTop=80;");
    s->now+=25000000;OK(aster_pump(s->owner,64,NULL));
    eval(js,"check(lower.matches(':hover') && !upper.matches(':hover') && moves===1,'scrolled under stationary mouse');"
        "check(JSON.stringify(crossings)===JSON.stringify([['lower','upper',true,60]]),'stationary pointer events');"
        "s.scrollTop=0;");
    s->now+=25000000;OK(aster_pump(s->owner,64,NULL));
    eval(js,"check(upper.matches(':hover'),'reverse scroll');upper.style.display='none';");
    s->now+=25000000;OK(aster_pump(s->owner,64,NULL));
    eval(js,"check(lower.matches(':hover') && moves===1,'reflow under mouse');");
    OK(post(s,(AsterInput){.type=ASTER_POINTER_LEAVE_VIEW,.pointer_id=1,.x=20,.y=60,.button=-1}));
    eval(js,"upper.style.display='block';");
    s->now+=25000000;OK(aster_pump(s->owner,64,NULL));
    eval(js,"check(!upper.matches(':hover') && !lower.matches(':hover'),'mouse outside viewport');");
    OK(post(s,(AsterInput){.type=ASTER_POINTER_ENTER_VIEW,.pointer_id=1,.x=20,.y=60,.button=-1}));
    eval(js,"check(upper.matches(':hover') && moves===1,'enter without physical move');");
    destroy(s,d,js);
}
static void page_selection_policy(const char *app,AsterBackend backend,bool disabled)
{
    State state={0};
    AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();
    CHECK(!config.disable_page_text_selection);
    config.disable_page_text_selection=disabled;
    config.platform.context=&state;config.platform.allocate=test_allocate;config.platform.deallocate=test_free;
    config.platform.now_ns=now;
    OK(aster_create(&config,&state.owner));OK(aster_mount(state.owner,app));
    AsterDocument *d;AsterScript *js;create(&state,backend,&d,&js);
    eval(js,"document.body.innerHTML='<style>#para,input,textarea{position:absolute;left:8px;font:18px/24px Test}"
        "#para{top:8px;user-select:text}#para::selection{background:blue;color:white}input{top:64px}textarea{top:115px}</style>"
        "<span id=para>Sample paragraph text</span><input value=abcdefgh><textarea>abcdefgh</textarea>';"
        "var sel=getSelection(),para=document.querySelector('#para'), starts=0,changes=0,down=0,up=0;"
        "document.addEventListener('selectstart',()=>starts++);"
        "document.addEventListener('selectionchange',e=>{if(e.target===document)changes++});"
        "para.addEventListener('pointerdown',()=>down++);para.addEventListener('pointerup',()=>up++);");
    uint32_t *pixels=calloc(320*240,sizeof(*pixels)),*original=malloc(320*40*sizeof(*pixels));
    CHECK(pixels && original);
    AsterDrawTarget target={pixels,320,240,320};AsterPixelRect damage;
    OK(aster_view_render_changes(state.view,target,true,&damage));aster_view_presented(state.view);
    memcpy(original,pixels,320*40*sizeof(*pixels));

    mouse(&state,ASTER_POINTER_DOWN,11,19,1,0);mouse(&state,ASTER_POINTER_MOVE,115,19,1,-1);
    mouse(&state,ASTER_POINTER_UP,115,19,0,0);
    eval(js,"check(down===1 && up===1,'ordinary pointer events');");
    if(disabled)eval(js,"check(sel.rangeCount===0 && !starts && !changes,'native selection suppressed');");
    else eval(js,"check(sel.toString().length>1 && starts && changes,'native selection enabled');");
    OK(aster_view_render_changes(state.view,target,false,&damage));aster_view_presented(state.view);
    CHECK((memcmp(original,pixels,320*40*sizeof(*pixels))==0)==disabled);

    eval(js,"sel.removeAllRanges();var r=document.createRange();r.selectNodeContents(para);sel.addRange(r);"
        "check(sel.getRangeAt(0)===r && sel.toString()===para.textContent,'script range');");
    OK(aster_view_render_changes(state.view,target,false,&damage));aster_view_presented(state.view);
    CHECK((memcmp(original,pixels,320*40*sizeof(*pixels))==0)==disabled);
    if(disabled){
        CHECK(!damage.width);
        OK(aster_pump(state.owner,256,NULL));
        eval(js,"check(changes>0,'script selectionchange');var previousChanges=changes;");
        OK(post(&state,(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=91,
            .button=0,.buttons=1,.x=22,.y=19,.modifiers=ASTER_MOD_SHIFT}));
        mouse(&state,ASTER_POINTER_UP,22,19,0,0);
        eval(js,"check(sel.getRangeAt(0)===r && sel.toString()===para.textContent && "
            "changes===previousChanges && !starts,'shift-click preserves script range');");
    }
    for(unsigned i=0;i<2;i++){
        float y=i?127:76;
        mouse(&state,ASTER_POINTER_DOWN,15,y,1,0);mouse(&state,ASTER_POINTER_MOVE,64,y,1,-1);
        mouse(&state,ASTER_POINTER_UP,64,y,0,0);
        eval(js,"var field=document.activeElement;check(field.selectionEnd>field.selectionStart,'field drag');");
        eval(js,"field.setSelectionRange(0,0);");
        OK(aster_view_render_changes(state.view,target,false,&damage));aster_view_presented(state.view);
        size_t row=(size_t)y-6;
        memcpy(original,pixels+row*320,12*320*sizeof(*pixels));
        key(&state,ASTER_KEY_DOWN,"a","KeyA",ASTER_MOD_CONTROL);
        eval(js,"check(field.selectionStart===0 && field.selectionEnd===field.value.length,'field select all');");
        OK(aster_view_render_changes(state.view,target,false,&damage));aster_view_presented(state.view);
        size_t changed=0;
        for(size_t px=0;px<12*320;++px)if(original[px]!=pixels[row*320+px])++changed;
        CHECK(changed>40);
    }
    free(original);free(pixels);destroy(&state,d,js);OK(aster_destroy(state.owner));
    CHECK(!state.memory.blocks && !state.memory.bytes);
}

static void email_editor(State *s,AsterBackend backend)
{
    AsterDocument *document;AsterScript *js;
    create(s,backend,&document,&js);
    eval(js,"var mail=document.createElement('input');mail.type='email';document.body.appendChild(mail);"
            "var fieldEvents=[];for(const k of ['beforeinput','input','change'])mail.addEventListener(k,e=>fieldEvents.push(e.type));"
            "mail.focus();check(mail.getBoundingClientRect().height>0,'email layout');");
    OK(post(s,(AsterInput){.type=ASTER_TEXT_INPUT,.text="a@b.io",.text_length=6}));
    key(s,ASTER_KEY_DOWN,"ArrowLeft","ArrowLeft",0);
    key(s,ASTER_KEY_DOWN,"Backspace","Backspace",0);
    eval(js,"mail.blur();check(mail.value==='a@b.o','email caret and delete');"
            "check(fieldEvents.join(',')==='beforeinput,input,beforeinput,input,change','email events');"
            "check(mail.selectionStart===null && mail.selectionEnd===null && mail.selectionDirection===null,'email selection API');"
            "for(const edit of [()=>mail.setSelectionRange(0,1),()=>mail.setRangeText('x')]){"
            "let error;try{edit()}catch(e){error=e.name}check(error==='InvalidStateError','email range exception')}"
            "mail.focus();mail.select();");
    OK(post(s,(AsterInput){.type=ASTER_TEXT_INPUT,.text="x@y.io",.text_length=6}));
    eval(js,"check(mail.value==='x@y.io','email select and replace')");
    destroy(s,document,js);
}
static void focus_modality(State *s,AsterBackend backend)
{
    AsterDocument *document;
    AsterScript *js;
    create(s,backend,&document,&js);
    mouse(s,ASTER_POINTER_DOWN,20,15,1,0);
    mouse(s,ASTER_POINTER_UP,20,15,0,0);
    eval(js,"function assertRing(visible){check(document.activeElement===a && a.matches(':focus-visible')===visible,'button focus ring')}"
            "assertRing(false)");
    key(s,ASTER_KEY_DOWN,"Control","ControlLeft",ASTER_MOD_CONTROL);
    key(s,ASTER_KEY_UP,"Control","ControlLeft",0);
    key(s,ASTER_KEY_DOWN,"x","KeyX",ASTER_MOD_META);
    key(s,ASTER_KEY_UP,"x","KeyX",ASTER_MOD_META);
    key(s,ASTER_KEY_DOWN,"Alt","AltLeft",0);
    key(s,ASTER_KEY_UP,"Alt","AltLeft",0);
    eval(js,"assertRing(false)");
    key(s,ASTER_KEY_DOWN,"ArrowRight","ArrowRight",0);
    eval(js,"assertRing(true)");
    destroy(s,document,js);
}

int main(int argc,char **argv)
{
    if(argc==3 || (argc==4 && !strcmp(argv[3],"--selection-policy"))){
        AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
        page_selection_policy(argv[1],backend,false);page_selection_policy(argv[1],backend,true);
        if(argc==4)return 0;
    }
    CHECK(argc==3||(argc==4&&(!strcmp(argv[3],"--keyboard-scroll")||!strcmp(argv[3],"--touch-scroll")||!strcmp(argv[3],"--scrollbar"))));State s={0};s.owner=test_instance(&s.memory);s.owner->config.platform.now_ns=now;OK(aster_mount(s.owner,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));size_t baseline=aster_memory_stats(s.owner).live_bytes;
    if(argc==3 || !strcmp(argv[3],"--touch-scroll"))touch_scroll(&s,backend);
    if(argc==3 || !strcmp(argv[3],"--keyboard-scroll")){keyboard_scroll(&s,backend);boundary_scroll(&s,backend);}
    if(argc==3 || !strcmp(argv[3],"--scrollbar"))scrollbar(&s,backend);
    CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    if(argc==4){OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);return 0;}
    email_editor(&s,backend);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    focus_modality(&s,backend);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    stationary_mouse(&s,backend);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    for(unsigned i=0;i<100;++i){lifecycle(&s,backend);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    failures(&s,backend);AsterDocument *d;AsterScript *js;create(&s,backend,&d,&js);mouse(&s,ASTER_POINTER_DOWN,20,15,1,0);
    OK(aster_script_destroy(js));AsterScriptConfig config={.context=&s,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    config.stack_limit=4*1024*1024;
#endif
    OK(aster_script_create(d,&config,&js));mouse(&s,ASTER_POINTER_UP,20,15,0,0);
    eval(js,"document.querySelector('button').onpointerdown=()=>console.log('close');");
    CHECK(post(&s,(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.x=20,.y=15,.buttons=1})==ASTER_CLOSED);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);
    puts("PASS: AIN1 mouse/multitouch/keyboard replay, capture, cancellation, focus, wheel, composition, realm/close and100 clean lifecycles");return 0;
}
