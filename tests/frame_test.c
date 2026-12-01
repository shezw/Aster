/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "test_memory.h"
#include <math.h>
typedef struct {TestMemory memory;uint64_t now;Aster *owner;AsterDocument *document;AsterScript *script;size_t errors;bool close,expected_error;} State;
static uint64_t now(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *text,size_t length)
{
    State *s=opaque;if(error){++s->errors;if(!s->expected_error)fprintf(stderr,"%.*s\n",(int)length,text);}
    if(s->close){CHECK(aster_script_destroy(s->script)==ASTER_BUSY);aster_close(s->owner);CHECK(aster_destroy(s->owner)==ASTER_BUSY);}
}
static void evaluate(State *s,const char *source)
{OK(aster_script_evaluate(s->script,source,strlen(source),"frame-test.js",false));}
static void pump(State *s,size_t quota){OK(aster_pump(s->owner,quota,NULL));}
static void create(State *s)
{
    *s=(State){.now=1};s->owner=test_instance(&s->memory);s->owner->config.platform.now_ns=now;
    OK(aster_document_create(s->owner,&s->document));
    AsterScriptConfig config={.context=s,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s->document,&config,&s->script));
    evaluate(s,"function check(x,m){if(!x)throw Error(m)}function near(a,b,m){check(Math.abs(a-b)<.00001,m+': '+a+' != '+b)}var trace=[],times=[];");
}
static void destroy(State *s)
{OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));OK(aster_destroy(s->owner));CHECK(!s->memory.bytes&&!s->memory.blocks);}
static void basic(State *s)
{
    evaluate(s,"check(requestAnimationFrame.length===1&&cancelAnimationFrame.length===1,'arity');"
        "for(const fn of [()=>requestAnimationFrame(),()=>requestAnimationFrame('x'),()=>requestAnimationFrame(null),()=>cancelAnimationFrame(),()=>requestAnimationFrame.call({},()=>{}),()=>cancelAnimationFrame.call({},1),()=>cancelAnimationFrame(Symbol())]){let caught=false;try{fn()}catch(e){caught=e instanceof TypeError}check(caught,'conversion');}"
        "var cancelled=requestAnimationFrame(()=>trace.push('cancelled'));cancelAnimationFrame(cancelled);"
        "var later;requestAnimationFrame(function(t){'use strict';check(this===undefined&&arguments.length===1,'callback receiver');times.push(t);trace.push('first');cancelAnimationFrame(later);Promise.resolve().then(()=>{trace.push('micro');requestAnimationFrame(t=>{trace.push('next');times.push(t)});});});"
        "later=requestAnimationFrame(()=>trace.push('same-batch cancelled'));requestAnimationFrame(t=>{trace.push('last');times.push(t)});check(!trace.length,'asynchronous');");
    pump(s,64);evaluate(s,"check(trace.join(',')==='first,micro,last','snapshot and microtasks');near(times[0],0,'time origin');near(times[1],times[0],'shared timestamp');");
    uint64_t interval=aster_fps_interval_ns(ASTER_FPS_60);
    uint64_t delay;OK(aster_pump(s->owner,64,&delay));CHECK(delay==interval);
    s->now+=interval-1;pump(s,64);evaluate(s,"check(trace.length===3,'minimum interval');");
    ++s->now;pump(s,64);evaluate(s,"check(trace.join(',')==='first,micro,last,next','nested next frame');near(times[2],16.666666,'next frame timestamp');");
    OK(aster_pump(s->owner,64,&delay));CHECK(delay==UINT64_MAX);
    s->now+=interval;evaluate(s,"trace=[];requestAnimationFrame(()=>{trace.push('throw');throw Error('reported frame error')});requestAnimationFrame(()=>trace.push('survivor'));");
    s->expected_error=true;pump(s,64);s->expected_error=false;CHECK(s->errors==1);s->errors=0;
    evaluate(s,"check(trace.join(',')==='throw,survivor','exceptions do not discard later callbacks');");
}
static void quota_and_ids(State *s)
{
    uint64_t interval=aster_fps_interval_ns(ASTER_FPS_60);
    s->now+=interval;evaluate(s,"trace=[];times=[];requestAnimationFrame(t=>{trace.push('a');times.push(t);Promise.resolve().then(()=>trace.push('micro'))});requestAnimationFrame(t=>{trace.push('b');times.push(t)});setTimeout(()=>trace.push('timer'),0);");
    pump(s,1); /* Timer gets its turn; a rendering snapshot remains pending. */
    s->now+=5000000;pump(s,1);evaluate(s,"check(trace.join(',')==='timer,a,micro','quota callback and microtasks');");
    s->now+=5000000;pump(s,1);evaluate(s,"check(trace.join(',')==='timer,a,micro,b','snapshot continuation');near(times[0],times[1],'quota timestamp fixed');");
    s->script->next_frame=1;evaluate(s,"var firstId=requestAnimationFrame(()=>{});check(firstId===1,'first handle');");
    s->script->next_frame=UINT32_MAX;
    evaluate(s,"var maxId=requestAnimationFrame(()=>{}),afterWrap=requestAnimationFrame(()=>{});check(maxId===4294967295&&afterWrap===2,'wrap avoids live ids');cancelAnimationFrame(firstId);cancelAnimationFrame(maxId);cancelAnimationFrame(afterWrap+4294967296);");
    CHECK(!s->script->frames && !s->script->frame_batch);
    s->owner->config.frame_interval_ns=5000000;s->now+=interval;
    evaluate(s,"var count=0;function again(){++count;if(count<3)requestAnimationFrame(again)}requestAnimationFrame(again);");pump(s,64);
    s->now+=5000000;pump(s,64);s->now+=5000000;pump(s,64);evaluate(s,"check(count===3,'configured interval');");
}
static void headless_timeline(State *s)
{
    const char html[]="<!doctype html><style>@keyframes fade{from{opacity:.2}to{opacity:1}}#box{animation:fade 1s linear both}</style><div id=box></div>";
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    evaluate(s,"var box=document.getElementById('box');box.onanimationstart=()=>trace.push('animation');requestAnimationFrame(t=>{trace.push('raf');near(+getComputedStyle(box).opacity,.2,'initial headless animated style')});");pump(s,64);
    evaluate(s,"check(trace.join(',')==='animation,raf','animation event precedes frame');");
    s->now+=250000000;evaluate(s,"times=[];requestAnimationFrame(t=>{times.push(t);near(+getComputedStyle(box).opacity,.4,'headless timeline advances')});requestAnimationFrame(t=>{times.push(t);near(+getComputedStyle(box).opacity,.4,'same sampled CSS time')});");
    pump(s,1);s->now+=100000000;pump(s,1);evaluate(s,"near(times[0],250,'timestamp shares origin');near(times[1],250,'frozen CSS and callbacks across quota');");
    s->now+=650000000;pump(s,64);evaluate(s,"near(+getComputedStyle(box).opacity,1,'headless fill');");CHECK(!s->errors);
}
static void failures(State *s)
{
    evaluate(s,"function noop(){} function register(){return requestAnimationFrame(noop)}");
    JSValue global=JS_GetGlobalObject(s->script->context),fn=JS_GetPropertyStr(s->script->context,global,"register");
    size_t bytes=s->memory.bytes;s->memory.fail_at=s->memory.calls+1;
    JSValue result=JS_Call(s->script->context,fn,JS_UNDEFINED,0,NULL);s->memory.fail_at=0;
    CHECK(JS_IsException(result));JS_FreeValue(s->script->context,JS_GetException(s->script->context));CHECK(!s->script->frames);CHECK(s->memory.bytes==bytes);
    result=JS_Call(s->script->context,fn,JS_UNDEFINED,0,NULL);CHECK(!JS_IsException(result));
    printf("Queued frame callback: %zu tracked bytes, one allocation\n",s->memory.bytes-bytes);
    JS_FreeValue(s->script->context,result);pump(s,64);CHECK(s->memory.bytes==bytes);
    size_t calls=s->memory.calls;
    uint64_t interval=aster_fps_interval_ns(ASTER_FPS_60);
    for(unsigned i=0;i<1000;++i){s->now+=interval;result=JS_Call(s->script->context,fn,JS_UNDEFINED,0,NULL);CHECK(!JS_IsException(result));JS_FreeValue(s->script->context,result);pump(s,64);CHECK(s->memory.bytes==bytes);}
    CHECK(s->memory.calls==calls+1000);puts("1000 empty callback frames: one registration allocation each, no dispatch snapshot allocation, stable resident bytes");
    JS_FreeValue(s->script->context,fn);JS_FreeValue(s->script->context,global);s->now+=interval;
    evaluate(s,"var afterFailure=0;requestAnimationFrame(()=>requestAnimationFrame(noop));requestAnimationFrame(()=>++afterFailure);");
    s->expected_error=true;s->memory.fail_at=s->memory.calls+1;
    CHECK(aster_pump(s->owner,64,NULL)==ASTER_NOMEM);s->memory.fail_at=0;s->expected_error=false;
    evaluate(s,"var recoveryTimer=0;setTimeout(()=>++recoveryTimer,0);");
    pump(s,64);evaluate(s,"check(afterFailure===1,'pending callback survives allocation failure');check(recoveryTimer===1,'unused recovery quota services queued tasks');");
}
static void close_and_replace(void)
{
    State s;create(&s);evaluate(&s,"requestAnimationFrame(()=>{});requestAnimationFrame(()=>{});");
    OK(aster_script_destroy(s.script));AsterScriptConfig config={.context=&s,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s.document,&config,&s.script));
    evaluate(&s,"var fresh=0;requestAnimationFrame(()=>++fresh);");pump(&s,64);evaluate(&s,"if(fresh!==1)throw Error('new realm');");
    s.now+=aster_fps_interval_ns(ASTER_FPS_60);evaluate(&s,"requestAnimationFrame(()=>console.log('close'));requestAnimationFrame(()=>{throw Error('must not run')});");s.close=true;
    CHECK(aster_pump(s.owner,64,NULL)==ASTER_CLOSED);CHECK(!s.errors);OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);
}
static void headless_realm(State *s,bool frozen)
{
    const char html[]="<!doctype html><style>@keyframes fade{from{opacity:.2}to{opacity:1}}#box{animation:fade 0s linear both}</style><div id=box></div>";
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    evaluate(s,"getComputedStyle(document.getElementById('box')).opacity;requestAnimationFrame(()=>{throw Error('stale callback')});");
    if(frozen){pump(s,1);CHECK(s->owner->rendering);}
    OK(aster_script_destroy(s->script));
    AsterScriptConfig config={.context=s,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s->document,&config,&s->script));
    evaluate(s,"var stale=0,fresh=0;for(const t of ['animationstart','animationend'])document.addEventListener(t,()=>++stale);requestAnimationFrame(()=>++fresh);");
    pump(s,64);evaluate(s,"if(stale||fresh!==1)throw Error('old animation batch crossed headless realm');");
}
int main(void)
{
    State s;create(&s);basic(&s);quota_and_ids(&s);destroy(&s);
    create(&s);headless_timeline(&s);destroy(&s);
    for(unsigned frozen=0;frozen<2;++frozen){create(&s);headless_realm(&s,frozen!=0);destroy(&s);}
    create(&s);failures(&s);destroy(&s);close_and_replace();
    for(unsigned i=0;i<100;++i){create(&s);evaluate(&s,"requestAnimationFrame(()=>requestAnimationFrame(()=>{}));requestAnimationFrame(()=>{});");pump(&s,1);destroy(&s);}
    puts("PASS: rAF snapshot/cancel/receiver/microtasks/timestamps/quotas/interval/ID wrap/exceptions/OOM/realm/close; headless CSS timeline;100 clean lifecycles");return 0;
}
