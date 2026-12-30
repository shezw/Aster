/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "aster/script.h"
#include "test_memory.h"
#include <math.h>
typedef struct {TestMemory memory;uint64_t now;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;size_t errors;} State;
static uint64_t clock_ns(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error){++s->errors;fprintf(stderr,"%.*s\n",(int)length,message);}}
static void evaluate(State *s,const char *text)
{OK(aster_script_evaluate(s->script,text,strlen(text),"animation-test.js",false));CHECK(!s->errors);}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,320,240,320}));}
static void pump(State *s){OK(aster_pump(s->owner,512,NULL));CHECK(!s->errors);}
static void create(State *s,AsterBackend backend)
{
    s->now=1;OK(aster_document_create(s->owner,&s->document));AsterScriptConfig js={.context=s,.log=log_message,.stack_limit=4*1024*1024};
    OK(aster_script_create(s->document,&js,&s->script));
    const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.width=320;c.height=240;c.backend=backend;c.fonts=&font;c.font_count=1;OK(aster_view_create(s->document,&c,&s->view));
    const char html[]="<!doctype html><style id=sheet>body{margin:0;font:16px Test}"
        "@keyframes move{from{opacity:.2;transform:translateX(0)}to{opacity:1;transform:translateX(100%)}}"
        "@keyframes ink{from{color:red}to{color:blue}}@keyframes upper{50%{transform:translateX(200%)}}"
        "@keyframes spin{from{transform:rotate(0deg)}to{transform:rotate(720deg)}}@keyframes turn{to{transform:rotate(1080deg)}}"
        "@keyframes vars{from{--a:.4;opacity:var(--a)}to{opacity:var(--amount)}}"
        "#box{position:absolute;left:20px;top:20px;width:100px;height:40px;background-color:red;transform-origin:0 0;animation:move 2s linear both}"
        "#child{width:20px;height:20px;opacity:inherit;background-color:blue}"
        "#col{position:absolute;left:20px;top:100px;width:100px;height:40px;color:red;background-color:currentColor;animation:ink 2s linear both}"
        "</style><div id=box><div id=child></div></div><div id=col>ABC</div>";
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    evaluate(s,"var box=document.getElementById('box'),child=document.getElementById('child'),col=document.getElementById('col'),events=[];"
        "function check(x,m){if(!x)throw Error(m)}function near(a,b,m){check(Math.abs(a-b)<.001,m+': '+a+' != '+b)}"
        "for(const t of ['animationstart','animationiteration','animationend','animationcancel'])document.addEventListener(t,e=>{check(e instanceof AnimationEvent,'event interface');check(!(e instanceof UIEvent),'base Event');check(e.isTrusted&&e.bubbles&&!e.cancelable&&!e.composed,'flags');events.push([e.type,e.target.id,e.animationName,e.elapsedTime]);});"
        "var starts=0;box.onanimationstart=()=>++starts;"
        "var ae=new AnimationEvent('x',{animationName:'move',elapsedTime:1.25,pseudoElement:'::before'});check(ae.animationName==='move'&&ae.elapsedTime===1.25&&ae.pseudoElement==='::before','constructor');");
}
static void reset(State *s,uint32_t *pixels,const char *value)
{evaluate(s,"box.style.animation='none';");render(s,pixels);pump(s);evaluate(s,"events=[];");evaluate(s,value);render(s,pixels);pump(s);}
static void behavior(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);evaluate(s,"check(starts===1,'initial animation starts');near(+getComputedStyle(box).opacity,.2,'first value');");
    const ViewNode *nodes=s->view->nodes;size_t calls=s->memory.calls;
    for(unsigned i=1;i<500;++i){s->now=1+(uint64_t)i*1000000;OK(aster_view_update(s->view));CHECK(s->view->nodes==nodes);}
    CHECK(s->memory.calls==calls);s->now=500000001;render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.4,'half second opacity');near(+getComputedStyle(child).opacity,.4,'inherit');near(box.getBoundingClientRect().x,45,'transform geometry');check(document.elementFromPoint(140,40)===box,'animated hit');check(getComputedStyle(col).color==='rgb(191, 0, 64)','animated color');");
    uint32_t rgba=pixels[120*320+110];CHECK(abs((int)((rgba>>16)&255)-191)<=1&&abs((int)(rgba&255)-64)<=1);
    evaluate(s,"box.style.animationPlayState='paused';");render(s,pixels);s->now+=1000000000;render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.4,'pause value');near(box.getBoundingClientRect().x,45,'pause geometry');box.style.animationPlayState='running';");render(s,pixels);
    s->now+=500000000;render(s,pixels);pump(s);evaluate(s,"near(+getComputedStyle(box).opacity,.6,'resume');check(starts===1,'no restart on pause');box.style.animationDuration='4s';");render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.4,'duration update keeps local time');box.setAttribute('data-unrelated','yes');");render(s,pixels);
    s->now+=1000000000;render(s,pixels);evaluate(s,"near(+getComputedStyle(box).opacity,.6,'unrelated mutation keeps clock');box.style.setProperty('opacity','.9','important');");render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.9,'important above animation');box.style.removeProperty('opacity');");render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.6,'restore animation after important');");
    s->now+=2000000000;render(s,pixels);pump(s);evaluate(s,"near(+getComputedStyle(box).opacity,1,'forwards fill');check(events.filter(e=>e[0]==='animationend'&&e[1]==='box').length===1,'end once');");
    reset(s,pixels,"box.style.animation='move 1s linear 200ms both';");evaluate(s,"check(!events.length,'positive delay');near(+getComputedStyle(box).opacity,.2,'backwards fill');");
    s->now+=200000000;render(s,pixels);pump(s);evaluate(s,"check(events.length===1&&events[0][0]==='animationstart','delay start');near(events[0][3],0,'start elapsed');events=[];");
    s->now+=1500000000;render(s,pixels);pump(s);evaluate(s,"check(events.length===1&&events[0][0]==='animationend','jump end');near(events[0][3],1,'end elapsed');");
    reset(s,pixels,"box.style.animation='move 1s linear -250ms both';");evaluate(s,"near(+getComputedStyle(box).opacity,.4,'negative delay');near(events[0][3],.25,'negative start elapsed');");
    reset(s,pixels,"box.style.animation='move 1s linear 2.5 alternate both';");s->now+=1250000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.8,'alternate');check(events.some(e=>e[0]==='animationiteration'&&e[3]===1),'iteration boundary');");
    s->now+=1250000000;render(s,pixels);pump(s);evaluate(s,"near(+getComputedStyle(box).opacity,.6,'fractional fill');check(events.some(e=>e[0]==='animationend'&&e[3]===2.5),'fractional end');");
    reset(s,pixels,"box.style.animation='vars 1s linear both';box.style.setProperty('--amount','.6');");s->now+=500000000;render(s,pixels);evaluate(s,"near(+getComputedStyle(box).opacity,.8,'live keyframe variable');box.style.setProperty('--amount','.8');");render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.9,'base variable changes without restart');");
}
static void interaction(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);
    reset(s,pixels,"box.style.opacity='.8';box.style.animation='none';box.style.transition='none';");
    evaluate(s,"box.style.animation='move 2s linear -500ms both paused';box.style.transition='opacity 2s linear -500ms';");render(s,pixels);pump(s);
    evaluate(s,"var mixed=[];for(const t of ['transitionrun','transitionstart','transitionend','transitioncancel'])box.addEventListener(t,e=>mixed.push([e.type,e.elapsedTime]));near(+getComputedStyle(box).opacity,.4,'old animation');box.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.8,'cancel animation does not start a transition');check(!mixed.length,'no false transition events');box.style.transition='none';box.style.opacity='.2';");render(s,pixels);pump(s);
    evaluate(s,"box.style.transition='opacity 2s linear -500ms';box.style.opacity='.8';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.35,'underlying transition begins');mixed=[];box.style.animation='move 2s linear -500ms both paused';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.4,'animation masks ongoing transition');");
    s->now+=1500000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.4,'animation still masks completed transition');check(mixed.length===1&&mixed[0][0]==='transitionend','masked transition still ends');near(mixed[0][1],2,'masked transition elapsed');box.style.transition='none';box.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.8,'completion restores current underlying style');");
}
static void interaction_edges(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);
    evaluate(s,"var mix=document.createElement('div'),mixed=[];document.body.appendChild(mix);"
        "for(const t of ['transitionrun','transitionstart','transitionend','transitioncancel'])mix.addEventListener(t,e=>{if(e.target===mix)mixed.push([e.type,e.propertyName,e.elapsedTime]);});"
        "function baseline(value){mix.style.cssText=value;getComputedStyle(mix).opacity;}"
        "baseline('opacity:.2');mix.style.transition='opacity 2s linear -500ms';getComputedStyle(mix).opacity;"
        "mix.style.opacity='.8';mix.style.animation='move 2s linear -500ms both paused';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(mix).opacity,.4,'new animation masks new transition');check(mixed.length===2&&mixed[0][0]==='transitionrun'&&mixed[1][0]==='transitionstart','old controls still permit base-change transition');mixed=[];");
    s->now+=1500000000;render(s,pixels);pump(s);
    evaluate(s,"check(mixed.length===1&&mixed[0][0]==='transitionend','new masked transition completes');"
        "baseline('opacity:.8;animation:move 2s linear -500ms both paused');mixed=[];"
        "mix.style.transition='opacity 2s linear -500ms';getComputedStyle(mix).opacity;mix.style.setProperty('opacity','.9','important');");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(mix).opacity,.9,'important retains visual priority over masked transition');check(mixed.length===2,'important change starts hidden transition');"
        "baseline('opacity:.8');document.getElementById('sheet').textContent+='@keyframes neutral{to{opacity:.2}}';"
        "mix.style.animation='neutral 2s linear -500ms both paused';getComputedStyle(mix).opacity;"
        "mix.style.transition='opacity 2s linear -500ms';getComputedStyle(mix).opacity;mix.style.opacity='.4';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(mix).opacity,.35,'neutral endpoint uses actual CSS base');mix.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(mix).opacity,.575,'unmasked transition resumes from its original start');");
    s->now+=1500000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(mix).opacity,.4,'counterfactual endpoint is not final CSS base');"
        "baseline('opacity:.8');var sub=document.createElement('div');sub.style.cssText='opacity:inherit;transition:opacity 2s linear -500ms';mix.appendChild(sub);getComputedStyle(sub).opacity;"
        "mix.style.animation='move 2s linear -500ms both paused';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(sub).opacity,.4,'inherit actual animation with no false child transition');mix.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(sub).opacity,.8,'parent after-change controls prevent cancellation transition on child');sub.remove();"
        "baseline('opacity:.8;animation:move 2s linear -500ms both paused');mixed=[];"
        "mix.style.transition='opacity 2s linear -500ms';getComputedStyle(mix).opacity;"
        "document.getElementById('sheet').textContent+='@keyframes move{from{opacity:0}to{opacity:.8}}';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(mix).opacity,.2,'new definition keeps old clock');check(mixed.length===2&&mixed[0][0]==='transitionrun','new definition contributes to after-change endpoint');"
        "document.getElementById('sheet').textContent+='@keyframes em{from{transform:translateX(1em)}to{transform:translateX(3em)}}';"
        "baseline('font-size:10px;animation:em 2s linear -500ms both paused');mix.style.transition='transform 2s linear -500ms';getComputedStyle(mix).transform;");render(s,pixels);pump(s);
    evaluate(s,"mixed=[];mix.style.fontSize='20px';");render(s,pixels);pump(s);
    evaluate(s,"check(getComputedStyle(mix).transform==='matrix(1, 0, 0, 1, 30, 0)','new computation context');check(mixed.length===2&&mixed[0][1]==='transform','new font context contributes to after-change endpoint: '+JSON.stringify(mixed));");
}
static void interaction_boundaries(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);
    evaluate(s,"var edge=document.createElement('div'),mixed=[];document.body.appendChild(edge);edge.style.opacity='.8';getComputedStyle(edge).opacity;"
        "for(const t of ['transitionrun','transitionstart','transitionend','transitioncancel'])edge.addEventListener(t,e=>mixed.push([e.type,e.elapsedTime]));"
        "edge.style.transition='opacity 1s linear';edge.style.animation='move 1s linear 500ms';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(edge).opacity,.8,'no fill before delay');check(!mixed.length,'introducing delayed animation alone has no transition');");
    s->now+=500000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(edge).opacity,.2,'animation becomes effective at delay');check(!mixed.length,'delay boundary creates no transition');");
    s->now+=1000000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(edge).opacity,.8,'natural no-fill end restores base');check(!mixed.length,'natural end creates no transition');"
        "edge.style.animation='none';edge.style.transition='none';edge.style.opacity='.2';getComputedStyle(edge).opacity;"
        "edge.style.transition='opacity 2s linear';edge.style.opacity='.8';getComputedStyle(edge).opacity;edge.style.animation='move 2s linear -500ms both paused';");render(s,pixels);pump(s);
    s->now+=500000000;render(s,pixels);pump(s);
    evaluate(s,"mixed=[];edge.style.transition='none';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(edge).opacity,.4,'cancel masked transition preserves animation');check(mixed.length===1&&mixed[0][0]==='transitioncancel','masked transition can be cancelled');near(mixed[0][1],.5,'masked cancel elapsed');"
        "edge.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(edge).opacity,.8,'cancel both restores base');");
}
static void interaction_custom_timeline(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);
    evaluate(s,"document.getElementById('sheet').textContent+='@keyframes stepped{from{--amount:.2}to{--amount:.8}}';"
        "var mix=document.createElement('div'),sub=document.createElement('div'),mixed=[];mix.appendChild(sub);document.body.appendChild(mix);"
        "mix.style.cssText='--amount:.2;opacity:var(--amount);transition:opacity 1s linear';sub.style.cssText='opacity:var(--amount);transition:opacity 1s linear';getComputedStyle(sub).opacity;"
        "for(const t of ['transitionrun','transitionstart','transitionend','transitioncancel'])mix.addEventListener(t,e=>mixed.push(e.type));"
        "mix.style.animation='stepped 2s linear both';");render(s,pixels);pump(s);
    s->now+=1500000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(mix).opacity,.8,'natural custom sample is not a new transition');near(+getComputedStyle(sub).opacity,.8,'inherited custom sample is not a child transition');check(!mixed.length,'custom sampling emits no false transition events');"
        "mix.style.animation='none';getComputedStyle(sub).opacity;mix.style.animation='stepped 2s linear -500ms both paused';getComputedStyle(sub).opacity;mix.style.animationDelay='-1500ms';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(mix).opacity,.8,'custom delay change retains old controls for transition decision');check(!mixed.length,'no delay-induced transition');"
        "var ongoing=document.createElement('div'),ongoingEvents=[];ongoing.style.cssText='opacity:.2;transition:opacity 4s linear';document.body.appendChild(ongoing);getComputedStyle(ongoing).opacity;"
        "for(const t of ['transitionrun','transitionstart','transitionend','transitioncancel'])ongoing.addEventListener(t,e=>ongoingEvents.push(e.type));"
        "ongoing.style.opacity='.8';getComputedStyle(ongoing).opacity;ongoing.style.animation='stepped 2s linear both';");render(s,pixels);pump(s);
    s->now+=1500000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(ongoing).opacity,.425,'custom sampling preserves running transition clock');check(ongoingEvents.join(',')==='transitionrun,transitionstart','custom sampling does not retarget transition');");
    s->now+=2500000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(ongoing).opacity,.8,'preserved transition completes');check(ongoingEvents.join(',')==='transitionrun,transitionstart,transitionend','preserved transition end once');");
}
static void detachment(State *s,uint32_t *pixels,const char *operation)
{
    evaluate(s,"child.style.animation='move 2s linear both';");render(s,pixels);pump(s);
    s->now+=500000000;render(s,pixels);pump(s);
    evaluate(s,"box.style.animationPlayState='paused';child.style.animationPlayState='paused';near(+getComputedStyle(box).opacity,.4,'before detach');events=[];");
    evaluate(s,operation);
    evaluate(s,"check(!events.length,'removal cancellation is asynchronous');near(+getComputedStyle(box).opacity,.2,'reinsert restarts clock before next frame');near(+getComputedStyle(child).opacity,.2,'removed subtree restarts clock');");
    s->now+=250000000;render(s,pixels);pump(s);
    evaluate(s,"var cancels=events.filter(e=>e[0]==='animationcancel');check(cancels.length===2,'subtree cancels exactly once');for(const e of cancels)near(e[3],.5,'cancel elapsed is removal time');"
        "check(events.filter(e=>e[0]==='animationstart').length===2,'subtree starts once');near(+getComputedStyle(box).opacity,.2,'restarted paused clock');");
}
static void detach_transition(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);reset(s,pixels,"box.style.animation='none';box.style.opacity='.2';box.style.transition='none';");
    evaluate(s,"var transitionEvents=[];for(const t of ['transitionrun','transitionstart','transitionend','transitioncancel'])box.addEventListener(t,e=>transitionEvents.push([e.type,e.elapsedTime]));box.style.transition='opacity 2s linear';box.style.opacity='1';");render(s,pixels);pump(s);
    s->now+=500000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.4,'transition before removal');transitionEvents=[];box.remove();document.body.appendChild(box);check(!transitionEvents.length,'transition cancellation is asynchronous');near(+getComputedStyle(box).opacity,1,'reinsertion has no before-change style');");
    s->now+=750000000;render(s,pixels);pump(s);
    evaluate(s,"check(transitionEvents.length===1&&transitionEvents[0][0]==='transitioncancel','one cancel without new transition');near(transitionEvents[0][1],.5,'transition cancellation uses removal time');");
}
static void detach_failure(State *s,uint32_t *pixels,size_t position)
{
    evaluate(s,"child.style.animation='move 2s linear both';");render(s,pixels);pump(s);s->now+=500000000;render(s,pixels);pump(s);evaluate(s,"events=[];");
    AsterNode *box=NULL;for(AsterNode *n=s->document->nodes;n;n=n->all_next){AsterStringView id=aster_node_attribute(n,"id",NULL);if(id.length==3&&!memcmp(id.data,"box",3)){box=n;break;}}CHECK(box);
    s->memory.fail_at=s->memory.calls+position;OK(aster_node_remove(box));s->memory.fail_at=0;
    CHECK(!box->parent);CHECK(aster_view_update(s->view)==ASTER_NOMEM);
    render(s,pixels);pump(s);
    evaluate(s,"check(!events.some(e=>e[0]==='animationcancel'),'partial cancellation queue discarded after explicit failure');document.body.appendChild(box);");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.2,'reinsert after queue failure');near(+getComputedStyle(child).opacity,.2,'subtree recovers after queue failure');");
}
static void layers(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);reset(s,pixels,"box.style.animation='move 2s linear both,upper 2s linear both';");
    s->now+=500000000;render(s,pixels);evaluate(s,"near(box.getBoundingClientRect().x,132.5,'live lower transform as missing endpoint');");
    reset(s,pixels,"box.style.animation='spin 2s linear both,turn 2s linear both';");s->now+=500000000;render(s,pixels);
    evaluate(s,"near(parseFloat(getComputedStyle(box).transform.slice(7)),Math.SQRT1_2,'preserve underlying rotation turns');");
    reset(s,pixels,"box.style.animation='move 2s linear both';");s->now+=500000000;render(s,pixels);pump(s);
    evaluate(s,"events=[];box.style.animationName='move,move';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.4,'last duplicate reuses old clock');check(events.filter(e=>e[0]==='animationstart').length===1,'one new duplicate');box.style.animationName='move';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,.4,'last-to-first removal matching');check(events.some(e=>e[0]==='animationcancel'),'removed duplicate cancels');");
    evaluate(s,"events=[];var cancelled=[];box.addEventListener('animationcancel',e=>cancelled.push(e.elapsedTime));box.remove();");render(s,pixels);pump(s);
    evaluate(s,"check(cancelled.length===1,'detached animation cancel');near(cancelled[0],.5,'detached elapsed');");
}
static void updates(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);reset(s,pixels,"box.style.animation='move 2s linear both';");
    s->now+=500000000;render(s,pixels);pump(s);
    evaluate(s,"document.getElementById('sheet').textContent+='@keyframes move{from{opacity:0}to{opacity:.8}}';");render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.2,'definition replacement retains time');box.style.animationDelay='1s';events=[];");render(s,pixels);pump(s);
    evaluate(s,"check(events.length===1&&events[0][0]==='animationend'&&events[0][3]===0,'active to before');near(+getComputedStyle(box).opacity,0,'new backward fill');box.style.animationDelay='0s';");render(s,pixels);pump(s);
    evaluate(s,"check(events[1][0]==='animationstart','before to active');box.style.display='none';events=[];");render(s,pixels);pump(s);
    evaluate(s,"check(events.length===1&&events[0][0]==='animationcancel','display none cancels');box.style.display='block';");render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,0,'display restoration restarts');");
    reset(s,pixels,"box.style.animation='move 0s linear both';");evaluate(s,"check(events.length===2&&events[0][0]==='animationstart'&&events[1][0]==='animationend','zero duration ordered start/end');near(+getComputedStyle(box).opacity,.8,'zero duration final');");
    reset(s,pixels,"box.style.animation='move 1s linear';");s->now+=1500000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,1,'no fill restores base');");
}
static void event_failures(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);s->now+=2000000000;
    for(size_t failure=1;failure<=2;++failure){
        s->memory.fail_at=s->memory.calls+failure;CHECK(aster_view_update(s->view)==ASTER_NOMEM);s->memory.fail_at=0;
        render(s,pixels);pump(s);evaluate(s,"near(+getComputedStyle(box).opacity,.2,'clean recovery restarts style animation');");
        s->now+=2000000000;
    }
}
typedef struct {unsigned count;uint64_t timer;} Flood;
static void timer_flood(Aster *a,void *opaque)
{Flood *f=opaque;++f->count;OK(aster_timer_start(a,0,0,timer_flood,f,&f->timer));}
static void quotas(State *s,uint32_t *pixels)
{
    evaluate(s,"var jobs=[];box.addEventListener('animationstart',()=>Promise.resolve().then(()=>jobs.push('job')));");render(s,pixels);
    Flood f={0};OK(aster_timer_start(s->owner,0,0,timer_flood,&f,&f.timer));uint64_t delay=1;
    for(unsigned i=0;i<8;++i){OK(aster_pump(s->owner,1,&delay));CHECK(!delay&&!s->errors);}
    CHECK(f.count>0&&f.count<8);CHECK(aster_timer_cancel(s->owner,f.timer));
    evaluate(s,"check(events.length===2,'animation events survive timer flood');check(jobs.length===1,'event microtask checkpoint');");
}
static void realm(State *s,uint32_t *pixels)
{
    render(s,pixels);OK(aster_script_destroy(s->script));AsterScriptConfig js={.context=s,.log=log_message,.stack_limit=4*1024*1024};
    OK(aster_script_create(s->document,&js,&s->script));
    evaluate(s,"var seen=0;document.addEventListener('animationstart',()=>++seen);");pump(s);
    evaluate(s,"if(seen)throw Error('stale animation events crossed realm');");
}
static void ordering(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);
    evaluate(s,"box.style.animation='none';col.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"var trace=[];function ordered(expected){check(trace.join('|')===expected,'event order: '+trace.join('|'));trace=[];}"
        "for(const type of ['animationstart','animationend','animationcancel','transitionrun','transitionstart','transitionend','transitioncancel'])"
        "document.addEventListener(type,e=>trace.push(e.target.id+':'+(e.animationName||e.propertyName)+':'+e.type));"
        "box.style.transition='opacity 1s linear,transform 200ms linear';box.style.opacity='.1';box.style.transform='translateX(30px)';col.style.animation='ink 500ms linear';");
    render(s,pixels);pump(s);
    evaluate(s,"ordered('box:opacity:transitionrun|box:opacity:transitionstart|box:transform:transitionrun|box:transform:transitionstart|col:ink:animationstart');");
    s->now+=1200000000;render(s,pixels);pump(s);
    evaluate(s,"ordered('box:transform:transitionend|col:ink:animationend|box:opacity:transitionend');"
        "box.style.transition='none';box.style.animation='none';col.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"trace=[];box.style.animation='ink 0s,move 0s,ink 0s';col.style.animation='move 0s';");render(s,pixels);pump(s);
    evaluate(s,"ordered('box:ink:animationstart|box:ink:animationend|box:move:animationstart|box:move:animationend|box:ink:animationstart|box:ink:animationend|col:move:animationstart|col:move:animationend');"
        "box.style.animation='none';col.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"document.body.insertBefore(col,box);trace=[];box.style.animation='move 0s';col.style.animation='ink 0s';");render(s,pixels);
    evaluate(s,"col.addEventListener('animationstart',()=>{box.style.animationName='ink';getComputedStyle(box).opacity;},{once:true});");pump(s);
    evaluate(s,"ordered('col:ink:animationstart|col:ink:animationend|box:move:animationstart|box:move:animationend');");pump(s);
    evaluate(s,"ordered('box:ink:animationstart|box:ink:animationend');box.style.animation='none';col.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"document.body.insertBefore(box,col);");render(s,pixels);pump(s);
    /* Reordering the animation-name list must update events already queued for
     * those same animation objects, before freezing the dispatch batch. */
    evaluate(s,"trace=[];box.style.animation='move 0s,ink 0s';");render(s,pixels);
    evaluate(s,"box.style.animationName='ink,move';");render(s,pixels);pump(s);
    evaluate(s,"ordered('box:ink:animationstart|box:ink:animationend|box:move:animationstart|box:move:animationend');box.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"trace=[];box.style.animation='move 1s linear';col.style.animation='ink 1s linear paused';");render(s,pixels);pump(s);
    evaluate(s,"ordered('col:ink:animationstart|box:move:animationstart');box.style.animation='none';col.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"ordered('box:move:animationcancel|col:ink:animationcancel');box.style.opacity='1';box.style.transform='none';");render(s,pixels);pump(s);
    /* End and new run share one scheduled time. The old generation's transform
     * sorts before the new generation's opacity, despite property name order. */
    evaluate(s,"trace=[];box.style.transition='opacity 100ms linear,transform 100ms linear';box.style.transform='translateX(10px)';");render(s,pixels);pump(s);
    evaluate(s,"trace=[];");s->now+=100000000;render(s,pixels);
    evaluate(s,"box.style.opacity='.5';");render(s,pixels);pump(s);
    evaluate(s,"ordered('box:transform:transitionend|box:opacity:transitionrun|box:opacity:transitionstart');box.style.transition='none';");render(s,pixels);pump(s);
    /* Different before delays crossed in one tick: chronological order takes
     * precedence over both tree order and the animation-name list. */
    evaluate(s,"trace=[];box.style.animation='move 100ms linear 400ms,ink 100ms linear 100ms';col.style.animation='ink 100ms linear 250ms';");render(s,pixels);pump(s);
    evaluate(s,"ordered('');");s->now+=1000000000;render(s,pixels);pump(s);
    evaluate(s,"ordered('box:ink:animationstart|box:ink:animationend|col:ink:animationstart|col:ink:animationend|box:move:animationstart|box:move:animationend');");
}
static void custom_values(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);
    evaluate(s,"box.style.animation='none';col.style.animation='none';document.getElementById('sheet').textContent+="
        "'@keyframes custom{from{--amount:.2;--size:80px;--shift:20px;--tone:lime;--bad:var(--missing);--dur:3s;--dir:rtl}to{--amount:.8;--size:140px;--shift:40px;--tone:blue;--bad:16px;--dur:4s;--dir:ltr}}'+"
        "'@keyframes usevars{from{opacity:var(--amount);transform:translateX(var(--shift));color:var(--tone)}to{opacity:var(--amount);transform:translateX(var(--shift));color:var(--tone)}}'+"
        "'@keyframes childvar{from{--amount:.1}to{--amount:.9}}'+"
        "'@keyframes varfont{from{--font:10px}to{--font:20px}}@keyframes emmove{from{transform:translateX(1em)}to{transform:translateX(2em)}}';"
        "box.style.cssText='--amount:.4;--size:60px;--alias:var(--size);--duration:var(--dur);width:var(--size);opacity:var(--amount);background-color:var(--tone,red);';"
        "child.style.cssText='width:var(--alias);height:var(--bad,12px);opacity:var(--amount);animation-duration:var(--duration,5s);direction:var(--dir,ltr)';");render(s,pixels);pump(s);
    evaluate(s,"box.style.animation='custom 1s linear both,usevars 1s linear both';");render(s,pixels);pump(s);
    evaluate(s,"near(box.getBoundingClientRect().width,80,'custom width');near(child.getBoundingClientRect().width,80,'inherited computed alias');near(child.getBoundingClientRect().height,12,'invalid variable fallback');"
        "near(+getComputedStyle(box).opacity,.2,'cross-effect opacity');near(+getComputedStyle(child).opacity,.2,'child var');"
        "check(getComputedStyle(box).getPropertyValue('--amount').trim()==='.2','custom CSSOM');check(getComputedStyle(box).backgroundColor==='rgb(0, 255, 0)','ordinary paint variable');"
        "check(getComputedStyle(child).animationDuration==='5s','taint through inherited alias');check(getComputedStyle(child).direction==='ltr','non-animatable taint fallback');");
    const ViewNode *nodes=s->view->nodes;size_t calls=s->memory.calls;uint64_t start=s->now;
    for(unsigned i=1;i<500;++i){s->now=start+i*1000000;OK(aster_view_update(s->view));CHECK(s->view->nodes==nodes);}
    CHECK(s->memory.calls==calls);
    s->now=start+500000000;render(s,pixels);pump(s);
    evaluate(s,"near(box.getBoundingClientRect().width,140,'discrete width update');near(child.getBoundingClientRect().width,140,'subtree variable update');near(child.getBoundingClientRect().height,16,'fallback replacement');"
        "near(+getComputedStyle(box).opacity,.8,'cross-effect updated opacity');near(+getComputedStyle(child).opacity,.8,'child updated var');near(box.getBoundingClientRect().x,60,'cross-effect transform');"
        "check(getComputedStyle(box).getPropertyValue('--alias').trim()==='140px','live alias CSSOM');check(getComputedStyle(box).backgroundColor==='rgb(0, 0, 255)','paint variable update');"
        "box.style.animationName='usevars,custom';");render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.8,'dependencies independent of effect list order');box.style.setProperty('--amount','.6','important');");render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.6,'important custom beats effects');near(+getComputedStyle(child).opacity,.6,'inherits important value');child.style.animation='childvar 1s linear both';");render(s,pixels);
    evaluate(s,"near(+getComputedStyle(child).opacity,.1,'parent importance does not inherit');box.style.animation='none';child.style.animation='none';");render(s,pixels);pump(s);
    evaluate(s,"near(box.getBoundingClientRect().width,60,'removal restores base variable');near(child.getBoundingClientRect().width,60,'removal restores subtree');"
        "box.style.removeProperty('--amount');box.style.animation='custom 1s linear 200ms none';");render(s,pixels);pump(s);
    evaluate(s,"near(box.getBoundingClientRect().width,60,'before phase no custom effect');");
    s->now+=200000000;render(s,pixels);pump(s);evaluate(s,"near(box.getBoundingClientRect().width,80,'effect starts after delay');");
    s->now+=1000000000;render(s,pixels);pump(s);evaluate(s,"near(box.getBoundingClientRect().width,60,'nonfill restores base');"
        "box.style.animation='none';box.style.fontSize='var(--font,16px)';");render(s,pixels);pump(s);
    evaluate(s,"box.style.animation='varfont 1s linear both,emmove 1s linear both';");render(s,pixels);
    evaluate(s,"near(parseFloat(getComputedStyle(box).fontSize),10,'custom font metric initial');near(box.getBoundingClientRect().x,30,'em keyframe starts at current font');");
    s->now+=500000000;render(s,pixels);evaluate(s,"near(parseFloat(getComputedStyle(box).fontSize),20,'custom font metric switch');near(box.getBoundingClientRect().x,50,'plain keyframe em endpoints recomputed');");
    reset(s,pixels,"box.style.animation='custom 1s linear infinite';");size_t stable[2]={0};
    for(unsigned i=0;i<210;++i){s->now+=500000000;render(s,pixels);pump(s);
        evaluate(s,"events.length=0;");aster_script_collect(s->script);
        if(i==8 || i==9)stable[i%2]=s->memory.bytes;
        else if(i>=10)CHECK(s->memory.bytes==stable[i%2]);
    }
    printf("Custom effects: 210 discrete switches, stable alternating resident bytes %zu/%zu\n",stable[0],stable[1]);
}
static void custom_edges(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);
    evaluate(s,"box.style.animation='none';col.style.animation='none';document.getElementById('sheet').textContent+="
        "'@keyframes va{from{--size:80px}to{--size:140px}}@keyframes vb{from{--size:100px}to{--size:110px}}'+"
        "'@keyframes vn{50%{--size:120px}}@keyframes vc{from{--size:var(--alias);--alias:var(--size)}to{--size:90px;--alias:var(--size)}}'+"
        "'@keyframes vi{from{--size:initial}to{--size:inherit}}';"
        "document.body.style.setProperty('--size','30px');box.style.cssText='--size:60px;--alias:var(--size);width:var(--size,50px)';child.style.width='var(--alias,35px)';");render(s,pixels);pump(s);
    reset(s,pixels,"box.style.animation='va 1s linear both,vb 1s linear both';");s->now+=750000000;render(s,pixels);
    evaluate(s,"near(box.getBoundingClientRect().width,110,'later custom effect wins');box.style.animationName='vb,va';");render(s,pixels);
    evaluate(s,"near(box.getBoundingClientRect().width,140,'custom effect priority follows reordered list');");
    reset(s,pixels,"box.style.animation='va 1s linear both,vn 1s linear both';");
    evaluate(s,"near(box.getBoundingClientRect().width,80,'missing endpoint uses lower custom effect');");
    s->now+=250000000;render(s,pixels);evaluate(s,"near(box.getBoundingClientRect().width,120,'discrete middle custom endpoint');");
    s->now+=500000000;render(s,pixels);evaluate(s,"near(box.getBoundingClientRect().width,140,'neutral endpoint returns to lower custom effect');");
    reset(s,pixels,"box.style.animation='vc 1s linear both';");
    evaluate(s,"near(box.getBoundingClientRect().width,50,'animated dependency cycle fallback');near(child.getBoundingClientRect().width,35,'cycle inherits invalid');check(getComputedStyle(box).getPropertyValue('--size')==='','cycle CSSOM invalid');");
    s->now+=500000000;render(s,pixels);evaluate(s,"near(box.getBoundingClientRect().width,90,'cycle resolves after switch');near(child.getBoundingClientRect().width,90,'cycle recovery propagates');");
    reset(s,pixels,"box.style.animation='vi 1s linear both';");
    evaluate(s,"near(box.getBoundingClientRect().width,50,'initial custom shadows parent');");
    s->now+=500000000;render(s,pixels);evaluate(s,"near(box.getBoundingClientRect().width,30,'inherit custom uses current parent');");
}
static void custom_visibility(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);
    evaluate(s,"box.style.animation='none';col.style.animation='none';document.getElementById('sheet').textContent+='@keyframes visibility{from{--show:block}to{--show:none}}';");render(s,pixels);pump(s);
    evaluate(s,"events=[];box.style.cssText='--show:block;display:var(--show);animation:visibility 1s linear infinite';child.style.cssText='opacity:.2;animation:move 1s linear infinite';");render(s,pixels);pump(s);
    s->now+=250000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(child).opacity,.4,'child starts while visible');events=[];");
    s->now+=250000000;render(s,pixels);pump(s);
    evaluate(s,"check(getComputedStyle(box).display==='none','variable hides parent');near(box.getBoundingClientRect().width,0,'hidden parent has no box');"
        "check(events.filter(e=>e[0]==='animationcancel'&&e[1]==='child').length===1,'hidden descendant cancels');"
        "near(events.find(e=>e[0]==='animationcancel'&&e[1]==='child')[3],.5,'hidden child cancel elapsed');"
        "check(!events.some(e=>e[0]==='animationcancel'&&e[1]==='box'),'own effect continues while hidden');events=[];");
    s->now+=250000000;render(s,pixels);pump(s);
    evaluate(s,"check(!events.length,'no repeated descendant events while hidden');");
    s->now+=250000000;render(s,pixels);pump(s);
    evaluate(s,"check(getComputedStyle(box).display==='block','parent timeline restores display');near(box.getBoundingClientRect().width,100,'box restored');"
        "near(+getComputedStyle(child).opacity,.2,'descendant restarts at initial progress');"
        "check(events.filter(e=>e[0]==='animationstart'&&e[1]==='child').length===1,'restored descendant starts once');"
        "check(events.some(e=>e[0]==='animationiteration'&&e[1]==='box'),'parent retained iteration clock');");
    s->now+=250000000;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(child).opacity,.4,'restored child advances on new clock');");
}
static void size_keyframes(State *s,uint32_t *pixels)
{
    evaluate(s,"document.body.innerHTML='<style>@keyframes grow{from{width:20px;height:10px}to{width:50%;height:90px}}"
        "#container{width:200px}#probe{animation:grow 2s linear both}#probe i{display:block;height:inherit}"
        "#locked{height:7px!important;animation:grow 2s linear both}</style>"
        "<section id=container><div id=probe><i></i></div><div id=locked></div></section>';"
        "var host=document.getElementById('container'),probe=document.getElementById('probe'),locked=document.getElementById('locked');");
    pump(s);render(s,pixels);s->now+=1000000000;pump(s);render(s,pixels);
    evaluate(s,"near(probe.getBoundingClientRect().width,60,'percentage midpoint');"
        "near(probe.getBoundingClientRect().height,50,'height midpoint');"
        "near(probe.firstChild.getBoundingClientRect().height,50,'inherited sample');"
        "near(locked.getBoundingClientRect().top,50,'flow sibling');"
        "check(document.elementFromPoint(3,53)===locked,'midpoint hit follows the sibling');"
        "near(locked.getBoundingClientRect().height,7,'important height');host.style.width='280px';"
        "near(probe.getBoundingClientRect().width,80,'new percentage basis in same sample');");
    s->now+=1000000000;pump(s);render(s,pixels);
    evaluate(s,"near(probe.getBoundingClientRect().width,140,'filled width');near(locked.getBoundingClientRect().top,90,'filled flow');");
    uint64_t revision=css_document_geometry_revision(s->view->styles);
    s->now+=100000000;pump(s);render(s,pixels);
    CHECK(css_document_geometry_revision(s->view->styles)==revision);
}
static void frames(State *s,uint32_t *pixels)
{
    evaluate(s,"var rafOrder=[];box.onanimationstart=()=>rafOrder.push('animation');requestAnimationFrame(t=>{rafOrder.push('raf');near(t,0,'view frame origin');near(+getComputedStyle(box).opacity,.2,'frame observes CSS animation');box.style.width='120px';Promise.resolve().then(()=>box.style.height='50px')});");
    pump(s);render(s,pixels);
    evaluate(s,"check(rafOrder.join(',')==='animation,raf','view event phase before RAF');near(box.getBoundingClientRect().width,120,'RAF width rendered');near(box.getBoundingClientRect().height,50,'RAF microtask height rendered');");
    s->now+=500000000;
    evaluate(s,"var sampled=[];requestAnimationFrame(t=>{sampled.push(t);near(+getComputedStyle(box).opacity,.4,'frame animation snapshot');near(box.getBoundingClientRect().x,50,'frame geometry snapshot')});requestAnimationFrame(t=>{sampled.push(t);near(+getComputedStyle(box).opacity,.4,'quota same CSS snapshot');near(box.getBoundingClientRect().x,50,'quota same geometry')});");
    OK(aster_pump(s->owner,1,NULL));s->now+=100000000;OK(aster_pump(s->owner,1,NULL));
    evaluate(s,"check(sampled.length===2&&sampled[0]===500&&sampled[1]===500,'view quota timestamp');");
}
static void dispose(State *s)
{OK(aster_view_destroy(s->view));OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));s->view=NULL;s->script=NULL;s->document=NULL;}
static void interaction_failures(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=s->memory.bytes,required=0;
    for(size_t at=0;at<=required;++at){
        create(s,backend);render(s,pixels);pump(s);
        evaluate(s,"box.style.animation='move 2s linear -500ms both paused';box.style.opacity='.8';box.style.transition='opacity 2s linear,transform 2s linear';");render(s,pixels);pump(s);
        evaluate(s,"box.style.setProperty('opacity','.9','important');box.style.animationName='move,upper';box.style.fontSize='20px';");
        size_t start=s->memory.calls;s->memory.fail_at=at?start+at:0;
        AsterStatus status=css_document_style_flush(s->document->style);s->memory.fail_at=0;
        if(!at){CHECK(status==ASTER_OK);required=s->memory.calls-start;CHECK(required>10);}
        else CHECK(status==ASTER_NOMEM);
        render(s,pixels);pump(s);
        evaluate(s,"near(+getComputedStyle(box).opacity,.9,'two-pass update recovers important value');check(getComputedStyle(box).animationName==='move, upper','two-pass update recovers effects');");
        dispose(s);CHECK(s->memory.bytes==baseline);
    }
    printf("Animation/transition reconciliation: all %zu allocation failures recover and release\n",required);
}
static void custom_failures(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=s->memory.bytes,required=0;
    for(size_t test=0;test<8;++test){
        create(s,backend);render(s,pixels);pump(s);
        evaluate(s,"box.style.animation='none';col.style.animation='none';document.getElementById('sheet').textContent+='@keyframes failvars{from{--width:80px}to{--width:140px}}';box.style.width='var(--width,60px)';");render(s,pixels);pump(s);
        evaluate(s,"box.style.animation='failvars 1s linear both';");render(s,pixels);pump(s);
        size_t at=test<4?test:test==4?required/4:test==5?required/2:test==6?required-1:required;
        size_t start=s->memory.calls;s->memory.fail_at=test?start+at:0;s->now+=500000000;
        AsterStatus status=aster_view_update(s->view);s->memory.fail_at=0;
        if(!test){CHECK(status==ASTER_OK);required=s->memory.calls-start;CHECK(required>8);}
        else{CHECK(status==ASTER_NOMEM);render(s,pixels);pump(s);s->now+=750000000;render(s,pixels);pump(s);}
        evaluate(s,"near(box.getBoundingClientRect().width,140,'custom cascade recovery');");
        dispose(s);CHECK(s->memory.bytes==baseline);
    }
    printf("Custom document update: %zu allocation positions, 7 injected points recover and fully release\n",required);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);s.owner->config.platform.now_ns=clock_ns;
    OK(aster_mount(s.owner,argv[1]));AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    uint32_t *pixels=calloc(320*240,4);CHECK(pixels);size_t baseline=s.memory.bytes;
    create(&s,backend);size_keyframes(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);behavior(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);interaction(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);interaction_edges(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);interaction_boundaries(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);interaction_custom_timeline(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    const char *removals[]={"box.remove();document.body.appendChild(box);", "document.body.appendChild(box);",
        "document.body.insertBefore(box,box);", "var vault=document.implementation.createHTMLDocument();vault.adoptNode(box);document.body.appendChild(box);",
        "var holder=document.createElement('div');document.body.appendChild(holder);holder.appendChild(box);"};
    for(size_t i=0;i<sizeof(removals)/sizeof(*removals);++i){create(&s,backend);detachment(&s,pixels,removals[i]);dispose(&s);CHECK(s.memory.bytes==baseline);}
    create(&s,backend);detach_transition(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    for(size_t position=1;position<=2;++position){create(&s,backend);detach_failure(&s,pixels,position);dispose(&s);CHECK(s.memory.bytes==baseline);}
    create(&s,backend);layers(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);updates(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);event_failures(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);quotas(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);realm(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);ordering(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);custom_values(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);custom_visibility(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    create(&s,backend);frames(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    interaction_failures(&s,backend,pixels);
    custom_failures(&s,backend,pixels);
    create(&s,backend);custom_edges(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);
    for(unsigned i=0;i<100;++i){create(&s,backend);render(&s,pixels);pump(&s);s.now+=500000000;render(&s,pixels);dispose(&s);CHECK(s.memory.bytes==baseline);}
    free(pixels);OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);
    puts("PASS: actual document keyframes, animation events, pause/resume, delays/fill/direction, list matching, live variables/underlying transforms, geometry/hit/pixels, retained ticks,100 clean lifecycles");return 0;
}
