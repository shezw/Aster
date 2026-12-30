/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "aster/script.h"
#include "test_memory.h"
#include <math.h>
typedef struct {TestMemory memory;uint64_t now;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;size_t errors;} State;
static uint64_t clock_ns(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error){++s->errors;fprintf(stderr,"%.*s\n",(int)length,message);}
    if(length==7 && !memcmp(message,"destroy",7))CHECK(aster_view_destroy(s->view)==ASTER_BUSY);
    if(length==5 && !memcmp(message,"close",5))aster_close(s->owner);
}
static void evaluate(State *s,const char *text)
{OK(aster_script_evaluate(s->script,text,strlen(text),"transition-test.js",false));CHECK(!s->errors);}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,320,240,320}));}
static void pump(State *s)
{OK(aster_pump(s->owner,512,NULL));CHECK(!s->errors);}
static void create(State *s,AsterBackend backend)
{
    s->now=1;OK(aster_document_create(s->owner,&s->document));AsterScriptConfig js={.context=s,.log=log_message,.stack_limit=4*1024*1024};
    OK(aster_script_create(s->document,&js,&s->script));
    const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.width=320;c.height=240;c.backend=backend;c.fonts=&font;c.font_count=1;OK(aster_view_create(s->document,&c,&s->view));
    const char html[]="<!doctype html><style>body{margin:0;font:16px Test}"
        "#box{position:absolute;left:20px;top:20px;width:100px;height:40px;background-color:red;transform-origin:0 0;transition:opacity 1s linear,transform 1s linear}"
        "#child{width:20px;height:20px;opacity:inherit;background-color:blue}"
        "#color{position:absolute;left:20px;top:100px;width:100px;height:40px;color:red;background-color:red;border:4px solid red;transition:all 1s linear}"
        "#cc{width:20px;height:20px;background-color:currentColor}"
        "#border{position:absolute;left:180px;top:100px;width:60px;height:40px;border:8px solid red;border-radius:12px;transition:all 1s linear}"
        "</style><div id=box><div id=child></div></div><div id=color><div id=cc></div>ABC</div><div id=border></div>";
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    evaluate(s,"var box=document.getElementById('box'),child=document.getElementById('child'),col=document.getElementById('color'),cc=document.getElementById('cc'),bd=document.getElementById('border'),events=[];"
        "function check(x,m){if(!x)throw Error(m)}function near(a,b,m){check(Math.abs(a-b)<.001,m+': '+a+' != '+b)}"
        "for(const t of ['transitionrun','transitionstart','transitionend','transitioncancel'])document.addEventListener(t,e=>{check(e instanceof TransitionEvent,'event interface');check(!(e instanceof UIEvent),'base Event');check(e.isTrusted&&e.bubbles&&!e.cancelable&&!e.composed,'event flags');events.push([e.type,e.target.id,e.propertyName,e.elapsedTime]);});"
        "var runs=0;box.ontransitionrun=()=>++runs;"
        "var te=new TransitionEvent('x',{propertyName:'opacity',elapsedTime:1.25,pseudoElement:'::before'});check(te.propertyName==='opacity'&&te.elapsedTime===1.25&&te.pseudoElement==='::before','constructor');");
}
static void behavior(State *s,uint32_t *pixels)
{
    render(s,pixels);pump(s);evaluate(s,"check(events.length===0,'no first-style transition');box.style.opacity='.2';box.style.transform='translateX(100%)';");
    render(s,pixels);pump(s);evaluate(s,"check(runs===2,'run handler');check(events.map(e=>e[2]+':'+e[0]).join(',')==='opacity:transitionrun,opacity:transitionstart,transform:transitionrun,transform:transitionstart','ordered initial events');");
    const ViewNode *nodes=s->view->nodes;size_t count=s->view->count,calls=s->memory.calls;
    for(unsigned i=1;i<1000;++i){s->now=1+(uint64_t)i*500000;OK(aster_view_update(s->view));CHECK(s->view->nodes==nodes && s->view->count==count);}
    CHECK(s->memory.calls==calls);
    s->now=500000001;render(s,pixels);
    evaluate(s,"near(+getComputedStyle(box).opacity,.6,'sampled opacity');near(+getComputedStyle(child).opacity,.6,'inherited animated opacity');near(box.getBoundingClientRect().x,70,'sampled geometry');check(document.elementFromPoint(150,40)===box,'sampled hit');near(parseFloat(getComputedStyle(box).transform.split(',')[4]),50,'computed transform');");
    /* Retarget at the same timestamp: function capture and reversal are used
     * by the actual style cache, not a separately constructed native state. */
    evaluate(s,"box.style.opacity='1';box.style.transform='none';");render(s,pixels);pump(s);
    s->now=750000001;render(s,pixels);evaluate(s,"near(+getComputedStyle(box).opacity,.8,'reverse duration');near(box.getBoundingClientRect().x,45,'reverse geometry');");
    s->now=1000000001;render(s,pixels);pump(s);
    evaluate(s,"near(+getComputedStyle(box).opacity,1,'completed opacity');check(getComputedStyle(box).transform==='none','completed none');check(events.filter(e=>e[0]==='transitioncancel').length===2,'retarget cancellation');check(events.filter(e=>e[0]==='transitionend').length===2,'completion once');events=[];");
    evaluate(s,"col.style.color='blue';col.style.backgroundColor='rgba(0,0,255,.5)';bd.style.borderTopColor='blue';bd.style.borderRightColor='green';bd.style.borderBottomColor='yellow';bd.style.borderLeftColor='black';");render(s,pixels);pump(s);
    s->now=1500000001;render(s,pixels);
    evaluate(s,"check(getComputedStyle(col).color==='rgb(128, 0, 128)','color midpoint');check(getComputedStyle(cc).backgroundColor==='rgb(128, 0, 128)','currentColor propagation');check(getComputedStyle(col).backgroundColor==='rgba(170, 0, 85, 0.75)','premultiplied color');");
    uint32_t rgba=pixels[110*320+110];CHECK(abs((int)((rgba>>16)&255)-191)<=2 && abs((int)((rgba>>8)&255)-64)<=2 && abs((int)(rgba&255)-128)<=2);
    s->now=2000000001;render(s,pixels);pump(s);
    CHECK(pixels[102*320+210]==0xff0000ff);CHECK(pixels[125*320+250]==0xff008000);CHECK(pixels[153*320+210]==0xffffff00);CHECK(pixels[125*320+182]==0xff000000);
    evaluate(s,"events=[];box.style.transition='opacity 1s linear';box.style.opacity='0';");render(s,pixels);pump(s);
    s->now=2250000001;evaluate(s,"var cancelled=[];box.addEventListener('transitioncancel',e=>cancelled.push(e.elapsedTime));box.remove();");render(s,pixels);pump(s);
    evaluate(s,"check(cancelled.length===1,'detached cancel');near(cancelled[0],.25,'cancel elapsed');");
}
static void inheritance(State *s,uint32_t *pixels)
{
    evaluate(s,"document.body.innerHTML='<div id=p><div id=c><div id=g></div></div></div>';"
        "var p=document.getElementById('p'),c=document.getElementById('c'),g=document.getElementById('g');"
        "p.style.cssText='color:red;border:2px solid currentColor;transition:color 1s linear';"
        "c.style.cssText='color:blue;border:2px solid;border-color:inherit';"
        "g.style.cssText='color:yellow;border:2px solid;border-color:inherit';");
    render(s,pixels);evaluate(s,"check(getComputedStyle(c).borderTopColor==='rgb(0, 0, 255)','static inherited currentColor');p.style.color='green';");
    render(s,pixels);s->now+=500000000;render(s,pixels);
    evaluate(s,"check(getComputedStyle(p).borderTopColor==='rgb(128, 64, 0)','parent animated currentColor');"
        "check(getComputedStyle(c).borderTopColor==='rgb(0, 0, 255)','inherited keyword during parent color transition');"
        "check(getComputedStyle(g).borderTopColor==='rgb(255, 255, 0)','transitive currentColor keyword');"
        "p.style.transition='none';p.style.color='blue';p.style.borderColor='red';");
    render(s,pixels);evaluate(s,"p.style.transition='border-color 1s linear';p.style.borderColor='currentColor';");render(s,pixels);
    s->now+=500000000;render(s,pixels);
    evaluate(s,"check(getComputedStyle(c).borderTopColor==='rgb(128, 0, 128)','numeric animated parent overrides keyword');"
        "check(getComputedStyle(g).borderTopColor==='rgb(128, 0, 128)','numeric value through grandchild');p.setAttribute('data-test','unrelated');");
    render(s,pixels);evaluate(s,"check(getComputedStyle(g).borderTopColor==='rgb(128, 0, 128)','inherited effect survives style rebuild');");
    s->now+=500000000;render(s,pixels);pump(s);
    evaluate(s,"check(getComputedStyle(c).borderTopColor==='rgb(0, 0, 255)','completed currentColor on child');"
        "check(getComputedStyle(g).borderTopColor==='rgb(255, 255, 0)','completed currentColor on grandchild');");
}
static void delays(State *s,uint32_t *pixels)
{
    evaluate(s,"box.style.transition='opacity 1s linear 200ms';");render(s,pixels);evaluate(s,"box.style.opacity='0';");render(s,pixels);pump(s);
    evaluate(s,"check(events.length===1&&events[0][0]==='transitionrun','positive delay run');events=[];");
    s->now+=100000000;render(s,pixels);pump(s);evaluate(s,"check(!events.length,'delay no start');near(+getComputedStyle(box).opacity,1,'delay value');");
    s->now+=100000000;render(s,pixels);pump(s);evaluate(s,"check(events.length===1&&events[0][0]==='transitionstart','delay start');near(events[0][3],0,'start elapsed');events=[];");
    s->now+=1500000000;render(s,pixels);pump(s);evaluate(s,"check(events.length===1&&events[0][0]==='transitionend','jump end once');near(events[0][3],1,'end elapsed');events=[];box.style.transition='opacity 1s linear -250ms';box.style.opacity='1';");
    render(s,pixels);pump(s);evaluate(s,"check(events.length===2,'negative delay events');near(events[0][3],.25,'run negative elapsed');near(events[1][3],.25,'start negative elapsed');near(+getComputedStyle(box).opacity,.25,'negative delay sample');events=[];");
    s->now+=750000000;render(s,pixels);pump(s);evaluate(s,"check(events.length===1&&events[0][0]==='transitionend','negative delay finish');events=[];");
}
typedef struct {unsigned count;uint64_t timer;} Flood;
static void timer_flood(Aster *a,void *opaque)
{Flood *f=opaque;++f->count;OK(aster_timer_start(a,0,0,timer_flood,f,&f->timer));}
static void quotas(State *s,uint32_t *pixels)
{
    render(s,pixels);evaluate(s,"var jobs=[];box.addEventListener('transitionrun',()=>Promise.resolve().then(()=>jobs.push('job')));box.style.opacity='0';box.style.transform='translateX(20px)';");
    render(s,pixels);Flood f={0};OK(aster_timer_start(s->owner,0,0,timer_flood,&f,&f.timer));
    uint64_t delay=1;
    for(unsigned i=0;i<12;++i){OK(aster_pump(s->owner,1,&delay));CHECK(!delay && !s->errors);}
    CHECK(f.count>0 && f.count<12);CHECK(aster_timer_cancel(s->owner,f.timer));
    evaluate(s,"check(events.length===4,'bounded pump delivers motion amid timer flood');check(jobs.length===2,'event microtasks');");
}
static void queue_failures(State *s,uint32_t *pixels)
{
    render(s,pixels);evaluate(s,"box.style.opacity='0';box.style.transform='translateX(20px)';");render(s,pixels);pump(s);
    s->now+=1000000000;
    /* Completing two properties allocates one event record each. Failure at
     * either position must discard the partial queue and recover on rebuild. */
    for(size_t position=1;position<=2;++position){
        s->memory.fail_at=s->memory.calls+position;CHECK(aster_view_update(s->view)==ASTER_NOMEM);s->memory.fail_at=0;
        render(s,pixels);pump(s);
        evaluate(s,"near(+getComputedStyle(box).opacity,0,'recovered base after OOM');events=[];box.style.opacity='1';box.style.transform='translateX(0px)';");
        render(s,pixels);pump(s);s->now+=1000000000;
        if(position==1){render(s,pixels);pump(s);evaluate(s,"box.style.opacity='0';box.style.transform='translateX(20px)';");render(s,pixels);pump(s);s->now+=1000000000;}
    }
}
static void realm(State *s,uint32_t *pixels)
{
    render(s,pixels);evaluate(s,"box.ontransitionrun=()=>console.log('destroy');box.style.opacity='0';");render(s,pixels);pump(s);
    s->now+=250000000;evaluate(s,"box.style.opacity='1';");render(s,pixels);
    /* Destroying the JS realm discards queued events before a new realm can
     * attach listeners. The independent view/effects keep their lifecycle. */
    OK(aster_script_destroy(s->script));AsterScriptConfig js={.context=s,.log=log_message,.stack_limit=4*1024*1024};
    OK(aster_script_create(s->document,&js,&s->script));
    evaluate(s,"var seen=0;for(const type of ['transitionrun','transitionstart','transitionend','transitioncancel'])document.addEventListener(type,()=>++seen);");
    pump(s);evaluate(s,"if(seen)throw Error('stale transition events crossed realm');");
}
static void button_damage(State *s,uint32_t *pixels,bool overflow)
{
    evaluate(s,"document.body.innerHTML='<style>#key{position:absolute;left:80px;top:60px;width:64px;height:40px;"
        "border:0;padding:0;background:#aaa;display:flex;transition:transform 100ms linear}"
        "#key:active{transform:translateX(8px)}</style>"
        "<button id=key><svg width=16 height=16><rect x=-30 width=44 height=12 fill=red /></svg></button>'");
    if(overflow)evaluate(s,"document.querySelector('#key svg').style.overflow='visible'");
    AsterDrawTarget target={pixels,320,240,320};
    uint32_t *reference=calloc(320*240,sizeof(*reference));CHECK(reference);
    const int events[]={-1,ASTER_POINTER_DOWN,-1,-1,ASTER_POINTER_UP,-1,-1};
    for(unsigned i=0;i<sizeof(events)/sizeof(*events);++i){
        s->now+=50000000;
        if(events[i]>=0){
            AsterInput e={.type=(AsterInputType)events[i],.pointer_type=ASTER_POINTER_MOUSE,
                .pointer_id=1,.x=100,.y=75,.button=0,.buttons=events[i]==ASTER_POINTER_DOWN};
            OK(aster_input_post(s->owner,&e));
        }
        pump(s);AsterPixelRect damage;
        OK(aster_view_render_changes(s->view,target,i==0,&damage));aster_view_presented(s->view);
        if(i && !overflow && damage.width)CHECK(damage.x>=78 && damage.y>=58 &&
            damage.x+damage.width<=154 && damage.y+damage.height<=102);
        if(i==2 || i==5)CHECK(damage.width && damage.height);
        render(s,reference);CHECK(!memcmp(pixels,reference,320*240*sizeof(*pixels)));
    }
    evaluate(s,"check(document.getElementById('key').getBoundingClientRect().left===80,'released transform')");
    free(reference);
}
static void visible_nonwhite_x(const uint32_t *pixels,unsigned *min_x,unsigned *max_x)
{
    unsigned lo=320,hi=0;
    for(unsigned y=0;y<240;++y)for(unsigned x=0;x<320;++x){
        if(pixels[y*320+x]!=0xffffffffu){if(x<lo)lo=x;if(x>hi)hi=x;}
    }
    *min_x=lo;*max_x=hi;
}
static void button_inset_transition_parity(State *s,uint32_t *pixels)
{
    typedef struct {uint64_t dt_ns;int ev;AsterPointerType pt;float x,y;bool active;} Step;
    static const Step fast_seq[]={
        {50000000,-1,ASTER_POINTER_MOUSE,0,0,false},
        {50000000,ASTER_POINTER_DOWN,ASTER_POINTER_MOUSE,100,75,true},
        {30000000,-1,ASTER_POINTER_MOUSE,0,0,true},
        {0,ASTER_POINTER_UP,ASTER_POINTER_MOUSE,100,75,false},
        {15000000,-1,ASTER_POINTER_MOUSE,0,0,false},
        {10000000,ASTER_POINTER_DOWN,ASTER_POINTER_MOUSE,100,75,true},
        {40000000,-1,ASTER_POINTER_MOUSE,0,0,true},
        {0,ASTER_POINTER_CANCEL,ASTER_POINTER_MOUSE,100,75,false},
        {30000000,-1,ASTER_POINTER_MOUSE,0,0,false},
        {120000000,-1,ASTER_POINTER_MOUSE,0,0,false},
    };
    const char *const cases[]={
        /* UA Porcelain button with transform transition + active inset shadow. */
        "document.documentElement.setAttribute('data-aster-theme','celadon');"
        "document.body.innerHTML='<style>#key{position:absolute;left:80px;top:60px;width:64px;height:40px;"
            "border:0;padding:0;background:#aaa;transition:transform 100ms linear}"
            "#key:active{transform:translateX(8px)}</style><button id=key></button>'",
        /* z-index:2 button with blurred inset shadow (tests prealloc_transform & stacking context). */
        "document.body.innerHTML='<style>#key{position:absolute;z-index:2;left:80px;top:60px;width:64px;height:40px;"
            "border:0;padding:0;border-radius:8px;background:#ccc;box-shadow:inset 0 2px 0 rgba(255,255,255,.9);"
            "transition:transform 100ms linear}"
            "#key:active{transform:translateX(12px);box-shadow:inset 0 4px 8px rgba(0,0,0,.6)}</style><button id=key></button>'",
        /* CSS translate property + clipped rounded parent container. */
        "document.body.innerHTML='<style>#wrap{position:absolute;left:70px;top:50px;width:72px;height:52px;"
            "overflow:hidden;border-radius:10px;background:#eee}"
            "#key{position:absolute;left:10px;top:10px;width:64px;height:40px;border:0;padding:0;border-radius:6px;"
            "background:#88a;box-shadow:inset 0 1px 0 rgba(255,255,255,.9);transition:translate 100ms linear}"
            "#key:active{translate:14px 4px;box-shadow:inset 0 3px 6px rgba(0,0,0,.5)}</style>"
            "<div id=wrap><button id=key></button></div>'",
        /* Explicit --aster-layer:force button: same-timestamp reversal/cancel must invalidate inset shadow. */
        "document.body.innerHTML='<style>#key{position:absolute;left:80px;top:60px;width:64px;height:40px;"
            "border:0;padding:0;border-radius:8px;background:#ccc;--aster-layer:force;"
            "box-shadow:inset 0 2px 0 rgba(255,255,255,.9);transition:transform 100ms linear}"
            "#key:active{transform:translateX(10px);box-shadow:inset 0 4px 8px rgba(0,0,0,.6)}</style><button id=key></button>'",
        /* Cubic-bezier overshoot in negative X/Y with clip-path. */
        "document.body.innerHTML='<style>#key{position:absolute;left:80px;top:60px;width:64px;height:40px;"
            "border:0;padding:0;border-radius:8px;background:#aaa;clip-path:inset(1px round 6px);"
            "box-shadow:inset 0 1px 0 rgba(255,255,255,.9);transition:transform 100ms cubic-bezier(.34,1.56,.64,1)}"
            "#key:active{transform:translate(-10px,-4px);box-shadow:inset 0 3px 6px rgba(0,0,0,.55)}</style><button id=key></button>'",
    };
    AsterDrawTarget target={pixels,320,240,320};
    uint32_t *reference=calloc(320*240,sizeof(*reference));CHECK(reference);
    for(unsigned c=0;c<sizeof(cases)/sizeof(*cases);++c){
        evaluate(s,cases[c]);
        for(unsigned i=0;i<sizeof(fast_seq)/sizeof(*fast_seq);++i){
            s->now+=fast_seq[i].dt_ns;
            if(fast_seq[i].ev>=0){
                AsterInput e={.type=(AsterInputType)fast_seq[i].ev,.pointer_type=fast_seq[i].pt,
                    .pointer_id=1,.x=fast_seq[i].x,.y=fast_seq[i].y,.button=0,
                    .buttons=fast_seq[i].ev==ASTER_POINTER_DOWN};
                OK(aster_input_post(s->owner,&e));
            }
            pump(s);AsterPixelRect damage={0};
            OK(aster_view_render_changes(s->view,target,i==0,&damage));aster_view_presented(s->view);
            /* Partial damage must remain bounded to the local button/wrapper region. */
            if(i && damage.width)CHECK(damage.width<=120 && damage.height<=80);
            render(s,reference);
            CHECK(!memcmp(pixels,reference,320*240*sizeof(*pixels)));
            if(c==0 || c==1 || c==3){
                uint32_t btn_idx=0;
                for(uint32_t k=1;k<s->view->count;++k)
                    if(s->view->nodes[k].node && dom_is(s->view->nodes[k].node,"button")){btn_idx=k;break;}
                CHECK(btn_idx!=0);
                AsterRect booked=view_client_bounds(s->view,btn_idx);
                unsigned vx0=0,vx1=0;visible_nonwhite_x(pixels,&vx0,&vx1);
                unsigned ex0=(unsigned)floor(booked.x),ex1=(unsigned)ceil(booked.x+booked.width)-1u;
                CHECK(vx0+1u>=ex0 && vx0<=ex0+1u);
                CHECK(vx1+1u>=ex1 && vx1<=ex1+1u);
                /* Verify hit-test agrees with booked position and inset shadow reflects active state. */
                char js[512];
                snprintf(js,sizeof(js),
                    "var b=document.getElementById('key'),r=b.getBoundingClientRect();"
                    "check(Math.abs(r.left-%.4f)<.05,'booked left');"
                    "check(document.elementFromPoint(r.left+4,r.top+20)===b,'hit inside booked');"
                    "check(document.elementFromPoint(r.left-3,r.top+20)!==b,'miss outside booked');",
                    booked.x);
                evaluate(s,js);
                if(c==1 || c==3){
                    /* Top inner pixel (x=booked.x+32, y=61): dark when active, bright highlight when inactive. */
                    uint32_t sample=pixels[61*320+(unsigned)lround(booked.x)+32];
                    unsigned lum=(sample>>16)&255u;
                    if(fast_seq[i].active)CHECK(lum<175u);
                    else CHECK(lum>210u);
                }
            }
        }
        evaluate(s,"near(document.getElementById('key').getBoundingClientRect().left,80,'settled left');");
    }
    /* Touch press + touch-pan cancel inside a scrollable container. */
    evaluate(s,"document.body.innerHTML='<style>#sc{position:absolute;left:20px;top:20px;width:200px;height:160px;overflow-y:auto;background:#eee}"
        "#in{height:400px;position:relative}"
        "#key{position:absolute;left:40px;top:40px;width:64px;height:40px;border:0;padding:0;border-radius:8px;background:#ccc;"
        "box-shadow:inset 0 1px 0 rgba(255,255,255,.9);transition:transform 100ms linear}"
        "#key:active{transform:translateX(10px);box-shadow:inset 0 3px 6px rgba(0,0,0,.55)}</style>"
        "<div id=sc><div id=in><button id=key></button></div></div>'");
    static const Step touch_seq[]={
        {50000000,-1,ASTER_POINTER_TOUCH,0,0,false},
        {50000000,ASTER_POINTER_DOWN,ASTER_POINTER_TOUCH,80,75,true},
        {40000000,-1,ASTER_POINTER_TOUCH,0,0,true},
        {20000000,ASTER_POINTER_MOVE,ASTER_POINTER_TOUCH,80,50,false},
        {30000000,-1,ASTER_POINTER_TOUCH,0,0,false},
        {30000000,ASTER_POINTER_UP,ASTER_POINTER_TOUCH,80,40,false},
        {120000000,-1,ASTER_POINTER_TOUCH,0,0,false},
    };
    for(unsigned i=0;i<sizeof(touch_seq)/sizeof(*touch_seq);++i){
        s->now+=touch_seq[i].dt_ns;
        if(touch_seq[i].ev>=0){
            AsterInput e={.type=(AsterInputType)touch_seq[i].ev,.pointer_type=ASTER_POINTER_TOUCH,
                .pointer_id=1,.x=touch_seq[i].x,.y=touch_seq[i].y,.button=0,
                .buttons=(touch_seq[i].ev==ASTER_POINTER_DOWN || touch_seq[i].ev==ASTER_POINTER_MOVE)};
            OK(aster_input_post(s->owner,&e));
        }
        pump(s);AsterPixelRect damage={0};
        OK(aster_view_render_changes(s->view,target,i==0,&damage));aster_view_presented(s->view);
        render(s,reference);
        CHECK(!memcmp(pixels,reference,320*240*sizeof(*pixels)));
    }
    evaluate(s,"near(document.getElementById('key').getBoundingClientRect().left,60,'touch-pan cancelled button returned');");
    free(reference);
}
static void fixed_descendant(State *s,uint32_t *pixels)
{
    evaluate(s,"document.body.innerHTML='<div id=outer style=\"position:absolute;left:70px;top:40px;width:90px;height:50px\">"
        "<div id=fixed style=\"position:fixed;left:4px;top:2px;width:12px;height:12px;background:red\"></div></div>'");
    const char *const changes[]={"","translateX(10px)","none"};
    const unsigned left[]={4,84,4},top[]={2,42,2};
    AsterDrawTarget target={pixels,320,240,320};
    for(unsigned i=0;i<3;++i){
        char js[128];snprintf(js,sizeof(js),"document.getElementById('outer').style.transform='%s'",changes[i]);
        evaluate(s,js);pump(s);AsterPixelRect damage;
        OK(aster_view_render_changes(s->view,target,i==0,&damage));aster_view_presented(s->view);
        CHECK(pixels[(top[i]+1)*320+left[i]+1]==0xffff0000);
        if(i)CHECK(pixels[(top[i-1]+1)*320+left[i-1]+1]!=0xffff0000);
    }
}
static void dispose(State *s)
{OK(aster_view_destroy(s->view));OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));s->view=NULL;s->script=NULL;s->document=NULL;}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);
    s.owner->config.platform.context=&s;s.owner->config.platform.now_ns=clock_ns;
    OK(aster_mount(s.owner,argv[1]));AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    uint32_t *pixels=calloc(320*240,4);CHECK(pixels);size_t baseline=aster_memory_stats(s.owner).live_bytes;
    for(unsigned cycle=0;cycle<100;++cycle){create(&s,backend);behavior(&s,pixels);dispose(&s);
        CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    create(&s,backend);inheritance(&s,pixels);dispose(&s);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    create(&s,backend);delays(&s,pixels);dispose(&s);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    create(&s,backend);quotas(&s,pixels);dispose(&s);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    create(&s,backend);queue_failures(&s,pixels);dispose(&s);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    create(&s,backend);realm(&s,pixels);dispose(&s);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    create(&s,backend);button_damage(&s,pixels,false);button_damage(&s,pixels,true);button_inset_transition_parity(&s,pixels);fixed_descendant(&s,pixels);
    dispose(&s);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    create(&s,backend);render(&s,pixels);evaluate(&s,"box.ontransitionrun=()=>console.log('close');box.style.opacity='0';");render(&s,pixels);
    CHECK(aster_pump(s.owner,64,NULL)==ASTER_CLOSED);CHECK(!s.errors);
    free(pixels);OK(aster_destroy(s.owner));CHECK(!s.memory.bytes && !s.memory.blocks);
    puts("PASS: actual document transitions, computed/geometry/hit/pixels, retained ticks, inheritance/currentColor, reversal, colors, event order, detach, delays, OOM, quota, realm/close and 100 clean lifecycles");return 0;
}
