/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "view_internal.h"
#include "document_style_internal.h"
static void eval(AsterScript *s,const char *code)
{ OK(aster_script_evaluate(s,code,strlen(code),"update-pipeline.js",false)); }
static uint64_t tick=1000000;
static uint64_t now(void *context){(void)context;return tick;}
static void report(void *context,bool error,const char *message,size_t n)
{(void)context;if(error)fprintf(stderr,"%.*s\n",(int)n,message);}
static void compare(AsterView *v,AsterDrawTarget frame,AsterDrawTarget reference)
{
    OK(aster_view_render(v,frame));
    AsterNode *focus=NULL;OK(aster_view_hit_test(v,16,12,&focus));
    AsterRect before={0};if(focus)OK(aster_view_node_rect(v,focus,&before));
    AsterNode *scroll=focus;
    AsterScrollMetrics scroll_before={0},scroll_after={0};
    if(scroll)OK(aster_view_scroll_metrics(v,scroll,&scroll_before));
    AsterRect caret_before={0},caret_after={0};
    AsterStatus caret=aster_view_caret_rect(v,&caret_before);
    OK(v->document->view_invalidate(v));
    OK(aster_view_render(v,reference));
    if(scroll){OK(aster_view_scroll_metrics(v,scroll,&scroll_after));CHECK(!memcmp(&scroll_before,&scroll_after,sizeof(scroll_before)));}
    CHECK(aster_view_caret_rect(v,&caret_after)==caret && !memcmp(&caret_before,&caret_after,sizeof(caret_before)));
    AsterNode *full=NULL;OK(aster_view_hit_test(v,16,12,&full));CHECK(full==focus);
    if(full){AsterRect after;OK(aster_view_node_rect(v,full,&after));CHECK(!memcmp(&before,&after,sizeof(before)));}
    CHECK(!memcmp(frame.pixels,reference.pixels,(size_t)frame.width*frame.height*4));
}
static AsterPixelRect establish(AsterView *v,AsterDrawTarget frame)
{
    AsterPixelRect r;
    OK(aster_view_render_changes(v,frame,true,&r));
    CHECK(r.x==0 && r.y==0 && r.width==frame.width && r.height==frame.height);
    aster_view_presented(v);
    OK(aster_view_render_changes(v,frame,false,&r));CHECK(!r.width);
    return r;
}
static void incremental(AsterView *v,AsterScript *s,AsterDrawTarget frame,AsterDrawTarget ref,const char *code,bool partial)
{
    establish(v,frame);
    uint32_t *corner=frame.pixels+(frame.height-1)*frame.stride_pixels+frame.width-1,prior=*corner;
    if(partial)*corner=0x12345678;
    eval(s,code);
    AsterPixelRect r;
    OK(aster_view_render_changes(v,frame,false,&r));CHECK(r.width && r.height);
    if(partial){
        CHECK(r.width*r.height<frame.width*frame.height && *corner==0x12345678);
        *corner=prior;
    }
    AsterPixelRect pending;
    OK(aster_view_render_changes(v,frame,false,&pending));CHECK(!memcmp(&r,&pending,sizeof(r)));
    aster_view_presented(v);
    OK(v->document->view_invalidate(v));OK(aster_view_render(v,ref));
    CHECK(!memcmp(frame.pixels,ref.pixels,(size_t)frame.width*frame.height*4));
}
static void visibility_pane_toggle(Aster *a,AsterView *v,AsterScript *s,AsterDrawTarget frame,AsterDrawTarget ref)
{
    eval(s,"document.body.innerHTML='<style>"
        ".pane{position:absolute;left:0;top:24px;width:160px;height:60px;visibility:hidden;pointer-events:none;background:#eee}"
        ".pane.on{visibility:visible;pointer-events:auto}"
        ".flexlink{display:flex;align-items:center;color:#123456;font-size:14px}"
        ".badge::after{content:\"42\";color:#aa1122;margin-left:4px}"
        "#tab{position:absolute;left:4px;top:2px;width:60px;height:20px;background:#224466;color:#fff;border:0}"
        "</style><button id=tab>Go</button>"
        "<svg width=16 height=16 style=position:absolute;left:120px;top:2px><rect width=16 height=16 fill=green /></svg>"
        "<section id=pa class=\"pane on\" aria-hidden=false><a class=flexlink tabindex=0>Home</a></section>"
        "<section id=pb class=pane aria-hidden=true><a class=\"flexlink badge\" tabindex=-1>Library</a></section>';"
        "var tab=document.getElementById('tab'), pa=document.getElementById('pa'), pb=document.getElementById('pb');"
        "tab.addEventListener('click',()=>{"
        "pa.className='pane';pa.setAttribute('aria-hidden','true');pa.firstChild.setAttribute('tabindex','-1');"
        "pb.className='pane on';pb.setAttribute('aria-hidden','false');pb.firstChild.setAttribute('tabindex','0');});");
    establish(v,frame);
    uint64_t trees=v->tree_builds,boxes=v->boxes_laid_out;
    AsterInput down={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.buttons=1,.x=20,.y=10};
    AsterInput up={.type=ASTER_POINTER_UP,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.buttons=0,.x=20,.y=10};
    OK(aster_input_post(a,&down));OK(aster_pump(a,64,NULL));
    OK(aster_input_post(a,&up));OK(aster_pump(a,64,NULL));
    CHECK(v->tree_builds==trees && v->boxes_laid_out==boxes);
    AsterPixelRect damage;
    OK(aster_view_render_changes(v,frame,false,&damage));CHECK(damage.width && damage.height);
    aster_view_presented(v);
    compare(v,frame,ref);
}
static void button_feedback(Aster *a,AsterView *v,AsterScript *s,AsterDrawTarget frame,AsterDrawTarget ref)
{
    eval(s,"document.body.innerHTML='<button id=press><span>Play</span></button><div id=peer></div>';"
        "var press=document.getElementById('press'), peer=document.getElementById('peer');"
        "var feedback=document.head.appendChild(document.createElement('style'));"
        "feedback.textContent='#press{position:absolute;left:12px;top:10px;width:80px;height:40px;"
        "border:2px solid black;background-color:transparent}#press:active{background-color:red}';"
        "var observed=[];press.addEventListener('pointerdown',e=>observed.push([e.pageX,e.offsetX,getComputedStyle(press).backgroundColor]));");
    establish(v,frame);
    uint64_t styles=v->styles->generation,boxes=v->boxes_laid_out,scenes=v->scene_builds;
    AsterInput touch={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=7,.buttons=1,.x=20,.y=18};
    AsterPixelRect damage;
    OK(aster_input_post(a,&touch));OK(aster_pump(a,64,NULL));OK(aster_view_render_changes(v,frame,false,&damage));
    CHECK(damage.width && damage.height && damage.width<frame.width);
    CHECK(styles==v->styles->generation && boxes==v->boxes_laid_out && scenes==v->scene_builds);
    eval(s,"assert(observed[0][0]===20 && observed[0][1]===6 && observed[0][2]==='rgb(255, 0, 0)')");
    aster_view_presented(v);compare(v,frame,ref);
    touch.type=ASTER_POINTER_UP;touch.buttons=0;
    OK(aster_input_post(a,&touch));OK(aster_pump(a,64,NULL));
    eval(s,"assert(getComputedStyle(press).backgroundColor==='rgba(0, 0, 0, 0)')");
    compare(v,frame,ref);
    eval(s,"feedback.textContent+='#press{transition:background-color 100ms linear}#press span{background-color:inherit}';"
        "press.addEventListener('transitionend',()=>{globalThis.ended=(globalThis.ended||0)+1});");
    establish(v,frame);styles=v->styles->generation;scenes=v->scene_builds;
    touch.type=ASTER_POINTER_DOWN;touch.buttons=1;
    OK(aster_input_post(a,&touch));OK(aster_pump(a,64,NULL));
    tick+=50000000;OK(aster_pump(a,64,NULL));OK(aster_view_render_changes(v,frame,false,&damage));
    eval(s,"var mid=getComputedStyle(press).backgroundColor;assert(mid!=='rgb(255, 0, 0)' && mid!=='rgba(0, 0, 0, 0)');"
        "assert(getComputedStyle(press.firstChild).backgroundColor===mid)");
    CHECK(damage.width && styles==v->styles->generation && scenes==v->scene_builds);
    aster_view_presented(v);
    tick+=60000000;OK(aster_pump(a,64,NULL));
    eval(s,"assert(getComputedStyle(press).backgroundColor==='rgb(255, 0, 0)' && ended>=1)");
    compare(v,frame,ref);
    touch.type=ASTER_POINTER_UP;touch.buttons=0;
    OK(aster_input_post(a,&touch));OK(aster_pump(a,64,NULL));
    tick+=120000000;OK(aster_pump(a,64,NULL));
    compare(v,frame,ref);
    /* The same target now has nonlocal dependencies and moves before the
     * observed pointer event. Its listener must see the new geometry. */
    eval(s,"feedback.textContent+='#press:active{left:16px}#press:active + #peer{width:31px}'");
    establish(v,frame);uint64_t serial=v->styles->computed_serial;
    touch.type=ASTER_POINTER_DOWN;touch.buttons=1;
    OK(aster_input_post(a,&touch));OK(aster_pump(a,64,NULL));
    eval(s,"assert(observed[2][1]===2 && getComputedStyle(peer).width==='31px')");
    CHECK(v->styles->computed_serial>serial);compare(v,frame,ref);
    touch.type=ASTER_POINTER_UP;touch.buttons=0;
    OK(aster_input_post(a,&touch));OK(aster_pump(a,64,NULL));
}
static void transformed_button(Aster *a,AsterView *v,AsterScript *s,AsterDrawTarget frame,AsterDrawTarget ref)
{
    eval(s,"document.body.innerHTML='<button id=fx></button>';"
        "var fx=document.querySelector('#fx'), retainedEvent;"
        "feedback.textContent='#fx{position:absolute;left:10px;top:10px;width:80px;height:40px;"
        "margin:0;padding:0;border:0;transform:translateX(0)}#fx:active{transform:translateX(4px)}';"
        "fx.addEventListener('click',e=>{retainedEvent=e;fx.style.left='16px';"
        "assert(e.offsetX===8);fx.style.left='18px';assert(e.offsetX===8)});");
    establish(v,frame);
    uint64_t generation=v->styles->generation,scenes=v->scene_builds,boxes=v->boxes_laid_out;
    AsterInput mouse={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.buttons=1,.x=24,.y=18};
    AsterPixelRect damage;
    OK(aster_input_post(a,&mouse));OK(aster_pump(a,64,NULL));OK(aster_view_render_changes(v,frame,false,&damage));
    eval(s,"assert(fx.getBoundingClientRect().left===14)");
    CHECK(damage.width && damage.width<frame.width && v->styles->generation==generation && v->boxes_laid_out==boxes && v->scene_builds==scenes);
    aster_view_presented(v);compare(v,frame,ref);
    mouse.type=ASTER_POINTER_UP;mouse.buttons=0;
    OK(aster_input_post(a,&mouse));OK(aster_pump(a,64,NULL));
    eval(s,"assert(retainedEvent && retainedEvent.offsetX===retainedEvent.pageX && fx.getBoundingClientRect().left===18)");
    compare(v,frame,ref);
}
static void press_cancel_and_switch(Aster *a,AsterView *v,AsterScript *s,AsterDrawTarget frame,AsterDrawTarget ref)
{
    /* Celadon UA buttons, submit controls, touch controls with outset shadows,
     * cancel (direct + touch pan), multi-touch, rapid switching, dynamic class
     * fail-safe, and shadow-repaint OOM recovery. */
    eval(s,"document.documentElement.setAttribute('data-aster-theme','celadon');"
        "document.body.innerHTML='<style>"
        "#ua{position:absolute;left:8px;top:8px;width:64px;height:28px}"
        "#sub{position:absolute;left:80px;top:8px;width:64px;height:28px}"
        "#card{position:absolute;left:8px;top:48px;width:64px;height:28px;border:1px solid #334;background:transparent}"
        "#card:active{background:#0ea5e9;box-shadow:0 3px 6px rgba(14,165,233,0.45)}"
        "#bystander{position:absolute;left:168px;top:8px;width:64px;height:28px}"
        ".hot{background:#16a34a;box-shadow:0 2px 4px rgba(0,0,0,0.3)}.hot:active{background:#dc2626}"
        "</style><button id=ua>UA</button><input id=sub type=submit value=Go>"
        "<div id=card role=button>Tap</div><input id=bystander type=text value=OK>"
        "<div id=late style=\"position:absolute;left:168px;top:48px;width:40px;height:24px;background:transparent\"></div>';"
        "globalThis.pLog=[];"
        "for(const id of ['ua','sub','card']){const el=document.getElementById(id);"
        "el.addEventListener('pointerdown',()=>pLog.push(id+':d:'+getComputedStyle(el).backgroundColor));"
        "el.addEventListener('pointerup',()=>pLog.push(id+':u:'+getComputedStyle(el).backgroundColor));"
        "el.addEventListener('pointercancel',()=>pLog.push(id+':c:'+getComputedStyle(el).backgroundColor));"
        "el.addEventListener('click',()=>pLog.push(id+':k'));}");
    establish(v,frame);
    AsterPixelRect dmg;
    uint64_t g=v->styles->generation,b=v->boxes_laid_out,sc=v->scene_builds,tr=v->tree_builds;
    AsterInput ev={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=10,.buttons=1,.x=24,.y=20};
    OK(aster_input_post(a,&ev));OK(aster_pump(a,64,NULL));OK(aster_view_render_changes(v,frame,false,&dmg));
    CHECK(dmg.width && dmg.x+dmg.width<168 && v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_view_presented(v);compare(v,frame,ref);

    establish(v,frame);g=v->styles->generation;b=v->boxes_laid_out;sc=v->scene_builds;tr=v->tree_builds;
    ev.type=ASTER_POINTER_CANCEL;ev.buttons=0;
    OK(aster_input_post(a,&ev));OK(aster_pump(a,64,NULL));OK(aster_view_render_changes(v,frame,false,&dmg));
    CHECK(dmg.width && dmg.x+dmg.width<168 && v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_view_presented(v);compare(v,frame,ref);

    establish(v,frame);g=v->styles->generation;b=v->boxes_laid_out;sc=v->scene_builds;tr=v->tree_builds;
    ev=(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=11,.buttons=1,.x=100,.y=20};
    OK(aster_input_post(a,&ev));OK(aster_pump(a,64,NULL));OK(aster_view_render_changes(v,frame,false,&dmg));
    CHECK(dmg.width && dmg.x>=78 && dmg.x+dmg.width<168 && v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_view_presented(v);compare(v,frame,ref);

    establish(v,frame);g=v->styles->generation;b=v->boxes_laid_out;sc=v->scene_builds;tr=v->tree_builds;
    ev.type=ASTER_POINTER_UP;ev.buttons=0;
    OK(aster_input_post(a,&ev));OK(aster_pump(a,64,NULL));OK(aster_view_render_changes(v,frame,false,&dmg));
    CHECK(dmg.width && dmg.x>=78 && dmg.x+dmg.width<168 && v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_view_presented(v);compare(v,frame,ref);

    /* Touch control with transparent->solid bg + outset box-shadow */
    establish(v,frame);g=v->styles->generation;b=v->boxes_laid_out;sc=v->scene_builds;tr=v->tree_builds;
    ev=(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=12,.buttons=1,.x=24,.y=60};
    OK(aster_input_post(a,&ev));OK(aster_pump(a,64,NULL));OK(aster_view_render_changes(v,frame,false,&dmg));
    CHECK(dmg.width && dmg.x+dmg.width<168 && v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_view_presented(v);compare(v,frame,ref);

    establish(v,frame);g=v->styles->generation;b=v->boxes_laid_out;sc=v->scene_builds;tr=v->tree_builds;
    ev.type=ASTER_POINTER_UP;ev.buttons=0;
    OK(aster_input_post(a,&ev));OK(aster_pump(a,64,NULL));OK(aster_view_render_changes(v,frame,false,&dmg));
    CHECK(dmg.width && dmg.x+dmg.width<168 && v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_view_presented(v);compare(v,frame,ref);

    eval(s,"assert(pLog.indexOf('ua:k')===-1 && pLog.indexOf('sub:k')>=0 && pLog.indexOf('card:k')>=0);"
        "assert(pLog[0]==='ua:d:rgb(223, 228, 225)' && pLog[1]!=='ua:c:rgb(223, 228, 225)');"
        "assert(pLog.indexOf('card:d:rgb(14, 165, 233)')>=0 && pLog.indexOf('card:u:rgba(0, 0, 0, 0)')>=0);");

    /* Fail-safe: element newly gains class with both opaque bg & :active rule */
    establish(v,frame);
    eval(s,"document.getElementById('late').className='hot';");
    OK(aster_view_render_changes(v,frame,false,&dmg));CHECK(dmg.width);
    aster_view_presented(v);compare(v,frame,ref);

    /* Touch-pan cancel must clear :active BEFORE firing pointercancel */
    eval(s,"document.documentElement.removeAttribute('data-aster-theme');"
        "document.body.innerHTML='<style>"
        "#sc{position:absolute;left:4px;top:4px;width:140px;height:60px;overflow:auto}"
        "#pb{width:100px;height:32px;margin:8px;background:#ffffff;border:1px solid #333}#pb:active{background:#ef4444}"
        "#tl{height:220px}</style><div id=sc><button id=pb>Drag</button><div id=tl></div></div>';"
        "globalThis.panCancelBg='';globalThis.panClicks=0;var pb=document.getElementById('pb');"
        "pb.addEventListener('pointercancel',()=>{panCancelBg=getComputedStyle(pb).backgroundColor;});"
        "pb.addEventListener('click',()=>{panClicks++;});");
    establish(v,frame);
    ev=(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=20,.buttons=1,.x=40,.y=24};
    OK(aster_input_post(a,&ev));OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&dmg));aster_view_presented(v);
    ev.type=ASTER_POINTER_MOVE;ev.y=0;
    OK(aster_input_post(a,&ev));OK(aster_pump(a,64,NULL));
    ev.type=ASTER_POINTER_UP;ev.buttons=0;
    OK(aster_input_post(a,&ev));OK(aster_pump(a,64,NULL));
    eval(s,"assert(panCancelBg==='rgb(255, 255, 255)' && panClicks===0);");
    compare(v,frame,ref);

    /* Multi-touch concurrent press, selective cancel, rapid single-turn switch, 24 cycles */
    eval(s,"document.body.innerHTML='<style>.k{position:absolute;top:12px;width:56px;height:32px}"
        "#kA{left:8px}#kB{left:76px}#kC{left:144px}"
        "#kA:active{background:#dc2626;color:#fff}#kB:active{background:#2563eb;color:#fff}#kC:active{background:#16a34a;color:#fff}"
        "</style><button id=kA class=k>A</button><button id=kB class=k>B</button><button id=kC class=k>C</button>';");
    establish(v,frame);g=v->styles->generation;b=v->boxes_laid_out;sc=v->scene_builds;tr=v->tree_builds;
    AsterInput tA={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=30,.buttons=1,.x=24,.y=24};
    AsterInput tB={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=31,.buttons=1,.x=92,.y=24};
    OK(aster_input_post(a,&tA));OK(aster_input_post(a,&tB));OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&dmg));
    CHECK(dmg.width && dmg.x+dmg.width<144 && v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_view_presented(v);compare(v,frame,ref);

    establish(v,frame);g=v->styles->generation;b=v->boxes_laid_out;sc=v->scene_builds;tr=v->tree_builds;
    tA.type=ASTER_POINTER_CANCEL;tA.buttons=0;
    OK(aster_input_post(a,&tA));OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&dmg));
    CHECK(dmg.width && dmg.x+dmg.width<76 && v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_view_presented(v);compare(v,frame,ref);

    establish(v,frame);g=v->styles->generation;b=v->boxes_laid_out;sc=v->scene_builds;tr=v->tree_builds;
    tB.type=ASTER_POINTER_UP;tB.buttons=0;
    AsterInput tC={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=32,.buttons=1,.x=160,.y=24};
    OK(aster_input_post(a,&tB));OK(aster_input_post(a,&tC));OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&dmg));
    CHECK(dmg.width && dmg.x>=70 && v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_view_presented(v);compare(v,frame,ref);

    tC.type=ASTER_POINTER_UP;tC.buttons=0;
    OK(aster_input_post(a,&tC));OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&dmg));aster_view_presented(v);

    g=v->styles->generation;b=v->boxes_laid_out;sc=v->scene_builds;tr=v->tree_builds;
    for(unsigned c=0;c<24;++c){
        float xs[3]={24.f,92.f,160.f};
        AsterInput dn={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=200+c,.buttons=1,.x=xs[c%3],.y=24};
        OK(aster_input_post(a,&dn));OK(aster_pump(a,64,NULL));
        OK(aster_view_render_changes(v,frame,false,&dmg));CHECK(dmg.width);aster_view_presented(v);
        dn.type=(c%4==3)?ASTER_POINTER_CANCEL:ASTER_POINTER_UP;dn.buttons=0;
        OK(aster_input_post(a,&dn));OK(aster_pump(a,64,NULL));
        OK(aster_view_render_changes(v,frame,false,&dmg));CHECK(dmg.width);aster_view_presented(v);
    }
    CHECK(v->styles->generation==g && v->boxes_laid_out==b && v->scene_builds==sc && v->tree_builds==tr);
    aster_script_collect(s);

    /* OOM recovery during in-place shadow repaint */
    TestMemory *memory=a->config.platform.context;
    AsterInput oom_dn={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=300,.buttons=1,.x=24,.y=24};
    OK(aster_input_post(a,&oom_dn));OK(aster_pump(a,64,NULL));
    memory->fail_at=memory->calls+1;
    AsterStatus oom_st=aster_view_render_changes(v,frame,false,&dmg);
    memory->fail_at=0;
    CHECK(oom_st==ASTER_OK || oom_st==ASTER_NOMEM);
    OK(aster_view_render_changes(v,frame,false,&dmg));aster_view_presented(v);
    compare(v,frame,ref);
    oom_dn.type=ASTER_POINTER_UP;oom_dn.buttons=0;
    OK(aster_input_post(a,&oom_dn));OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&dmg));aster_view_presented(v);
    compare(v,frame,ref);
}
/* Compare the incremental target to a new scene at the same clock, without
 * viewport preflight or an independently moving raster space. */
static void reference_motion_frame(AsterView *v,AsterDrawTarget frame,AsterDrawTarget ref)
{
    OK(aster_graphics_target(v->graphics,ref));
    view_paint_clear(v);
    OK(view_paint(v,false));
    OK(aster_graphics_render(v->graphics,(AsterColor){255,255,255,255}));
    CHECK(!memcmp(frame.pixels,ref.pixels,(size_t)frame.width*frame.height*4));
    v->paint_dirty=true;
}

static void retained_motion(Aster *a,AsterView *v,AsterScript *s,AsterDrawTarget frame,AsterDrawTarget ref)
{
    eval(s,"document.body.innerHTML='<section id=port><div>Visible foreground text</div><div>Second line</div>"
           "<div style=height:100px>Clipped row</div><div>Last row</div></section><aside id=mark></aside><svg width=5 height=5><rect width=3 height=3 /></svg>';"
           "var motionSheet=document.head.appendChild(document.createElement('style'));"
           "motionSheet.textContent='#port{position:absolute;left:4px;top:8px;width:100px;height:34px;overflow:hidden;"
           "transform:translateX(0px);transition:transform 400ms linear;background:#aaf}#mark{position:absolute;left:30px;"
           "top:90px;width:50px;height:20px}#mark::after{content:\"\";position:absolute;left:55px;top:0;width:18px;"
           "height:12px;background:red;transform:translateX(0px);transition:transform 400ms linear}"
           "#mark.go::after{transform:translateX(40px)}';");
    establish(v,frame);
    eval(s,"document.getElementById('mark').className='go'");
    OK(aster_pump(a,64,NULL));
    AsterPixelRect r;
    OK(aster_view_render_changes(v,frame,false,&r));aster_view_presented(v);
    uint64_t builds=v->scene_builds;
    tick+=100000000;OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&r));aster_view_presented(v);
    CHECK(v->scene_builds==builds && r.width && r.x>=80 && r.width<40 && r.height<20);
    reference_motion_frame(v,frame,ref);
    tick+=400000000;OK(aster_pump(a,64,NULL));
    establish(v,frame);
    eval(s,"var port=document.getElementById('port');port.style.transform='translateX(-60px)'");
    OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&r));aster_view_presented(v);
    tick+=100000000;OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&r));aster_view_presented(v);
    builds=v->scene_builds;
    tick+=100000000;OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&r));aster_view_presented(v);
    CHECK(v->scene_builds==builds && r.width && r.width<120 && r.height<40);
    CHECK(v->has_raster_ports);
    /* The first scene allocation fails. A viewport-only retry must preserve
     * the frame even though the optional retained margin cannot be built. */
    TestMemory *memory=a->config.platform.context;
    v->paint_dirty=true;memory->fail_at=memory->calls+1;
    OK(view_prepare_paint(v));memory->fail_at=0;
    CHECK(!v->has_raster_ports && v->scene_builds==builds+2);
    OK(aster_view_render(v,ref));
    CHECK(!memcmp(frame.pixels,ref.pixels,(size_t)frame.width*frame.height*4));
    reference_motion_frame(v,frame,ref);

    /* A child moving independently inside a stationary clip must reveal ink
     * that was completely outside it when the scene was recorded. */
    eval(s,"port.style.transition='none';port.style.transform='none';"
           "port.innerHTML='<div id=slide style=\"height:20px;width:45px;background:red;transform:translateX(120px);"
           "transition:transform 400ms linear\">Ink</div>'");
    establish(v,frame);
    eval(s,"document.getElementById('slide').style.transform='translateX(0px)'");
    OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&r));aster_view_presented(v);
    builds=v->scene_builds;
    tick+=300000000;OK(aster_pump(a,64,NULL));
    OK(aster_view_render_changes(v,frame,false,&r));aster_view_presented(v);
    CHECK(v->scene_builds>builds && r.width && r.width<110);
    reference_motion_frame(v,frame,ref);
}
/* A sibling's unresolved percentage width retains its layout across updates
 * to a progress indicator. A formula change must still invalidate geometry. */
static void progress_geometry(AsterView *v,AsterScript *s,AsterDrawTarget frame,AsterDrawTarget ref)
{
    eval(s,"document.body.innerHTML='<div id=bar></div><ul><li></li><li></li><li></li></ul>';"
        "var progressBar=document.getElementById('bar'), progressSheet=document.createElement('style');"
        "document.head.appendChild(progressSheet);"
        "progressSheet.textContent='#bar{display:block;width:100px;height:10px;background:red;"
        "transform-origin:0 0;transform:scaleX(var(--fraction,1))}"
        "ul{width:100px}li::before{content:\" \";display:block;width:calc(50% + 10px)}';");
    OK(aster_view_render(v,frame));
    uint64_t trees=v->tree_builds,boxes=v->boxes_laid_out;
    size_t previous_red=0;
    for(unsigned i=1;i<=8;++i){
        char code[192];
        snprintf(code,sizeof(code),
            "progressBar.style.setProperty('--fraction','%.3f');assert(Math.abs(progressBar.getBoundingClientRect().width-%.2f)<.05)",
            i/8.0,100*i/8.0);
        eval(s,code);OK(aster_view_render(v,frame));
        size_t red=0;
        for(size_t p=0;p<(size_t)frame.width*frame.height;++p)
            if(frame.pixels[p]==UINT32_C(0xffff0000))++red;
        CHECK(red>previous_red);previous_red=red;
    }
    printf("Eight progress updates: %llu tree builds, %llu boxes laid out\n",
        (unsigned long long)(v->tree_builds-trees),(unsigned long long)(v->boxes_laid_out-boxes));
    CHECK(v->tree_builds==trees && v->boxes_laid_out==boxes);
    compare(v,frame,ref);
    eval(s,"var depends=document.createElement('style');document.head.appendChild(depends);"
        "var progressList=document.querySelector('ul');"
        "depends.textContent=':is([STYLE]) + ul{width:130px}';assert(progressList.offsetWidth===130);"
        "progressBar.removeAttribute('style');assert(progressList.offsetWidth===100);"
        "depends.textContent='ul:nth-child(2 of [style], ul){height:55px}';assert(progressList.offsetHeight!==55);"
        "progressBar.style.width='calc(50% + 10px)';assert(progressList.offsetHeight===55);"
        "progressBar.removeAttribute('style');assert(progressList.offsetHeight!==55);");
    compare(v,frame,ref);
}

static void detached_classes(AsterView *v,AsterScript *s,AsterDrawTarget frame)
{
    eval(s,"document.body.innerHTML='<style>.wide{width:91px}#anchor:has(.hot){width:67px!important}</style>"
           "<div id=anchor style=width:17px><span hidden></span></div>';"
           "var wrap=document.createElement('section'), off=document.createElement('div');wrap.appendChild(off);"
           "var edits=new MutationObserver(()=>{});edits.observe(off,{attributes:true});");
    establish(v,frame);
    uint64_t revision=v->document->revision,trees=v->tree_builds,boxes=v->boxes_laid_out;
    eval(s,"off.className='wide';wrap.className='prepared';"
           "if(edits.takeRecords().length!==1 || !off.matches('.wide') || wrap.querySelector('.wide')!==off)"
           "throw Error('detached class mutation');"
           "if(document.getElementById('anchor').offsetWidth!==17)throw Error('connected geometry');");
    CHECK(v->document->revision==revision && v->tree_builds==trees && v->boxes_laid_out==boxes);
    eval(s,"document.querySelector('#anchor span').className='hot';"
           "if(document.getElementById('anchor').offsetWidth!==67)throw Error('connected hidden descendant');"
           "document.body.appendChild(wrap);if(off.offsetWidth!==91)throw Error('insert geometry');"
           "off.className='';off.style.width='43px';if(off.offsetWidth!==43)throw Error('attached class');"
           "wrap.remove();edits.disconnect();");
}
static void reserve_nodes(Aster *a,TestMemory *memory)
{
    AsterView view={.owner=a};
    OK(view_reserve_nodes(&view,1024));
    ViewNode *old=view.nodes;
    CHECK(view.capacity==1024);
    memory->fail_at=memory->calls+1;
    CHECK(view_reserve_nodes(&view,1025)==ASTER_NOMEM);
    memory->fail_at=0;
    CHECK(view.capacity==1024 && view.nodes==old);
    OK(view_reserve_nodes(&view,1025));CHECK(view.capacity==1536);
    CHECK(view_reserve_nodes(&view,SIZE_MAX)==ASTER_LIMIT && view.capacity==1536);
    aster_free(a,view.nodes);
}
static void flex_text_rows(AsterView *v,AsterScript *s,AsterDrawTarget frame,AsterDrawTarget ref)
{
    eval(s,"document.body.innerHTML='<style>"
        ".deck{display:flex;flex-wrap:wrap;width:220px}"
        ".card{display:flex;flex-direction:column;width:100px;background:#353737}"
        ".card.active{background:#038}.card.changed{background:#a36;color:#fff}"
        ".label{display:flex;align-items:center;justify-content:space-between;height:24px}"
        "</style><div class=deck></div>';"
        "var counters=[],deck=document.querySelector('.deck');"
        "for(let i=0;i<10;i++){let c=document.createElement('div');c.className='card';"
        "c.innerHTML='<div class=label><div>Test</div><div>9</div></div>';"
        "deck.appendChild(c);counters.push(c.firstChild.lastChild)}");
    incremental(v,s,frame,ref,"deck.firstChild.className='card active'",true);
    incremental(v,s,frame,ref,"deck.firstChild.className='card changed'",true);
    const char *edits[]={
        "counters[0].textContent='10';counters[2].textContent='8';counters[1].textContent='99'",
        "counters[0].textContent='9';counters[1].textContent='100'",
        "counters[1].textContent='99';counters[2].textContent='WWW'",
        "counters[1].textContent='one two three four five six'",
        "counters[1].textContent='אב 9'",
        "counters.forEach(c=>c.textContent='1000')"
    };
    for(unsigned i=0;i<sizeof(edits)/sizeof(*edits);++i){
        establish(v,frame);
        struct AsterUpdateProbe probe={0};
        v->owner->update_probe=&probe;
        eval(s,edits[i]);
        AsterPixelRect damage;
        OK(aster_view_render_changes(v,frame,false,&damage));
        v->owner->update_probe=NULL;
        CHECK(damage.width && damage.height);
        if(i<3)CHECK(probe.local_flex_rows==2 && !probe.content_full_layouts);
        if(i==3 || i==5)CHECK(!probe.local_flex_rows);
        aster_view_presented(v);
        OK(aster_view_render(v,ref));
        CHECK(!memcmp(frame.pixels,ref.pixels,(size_t)frame.width*frame.height*4));
        compare(v,frame,ref);
    }
}
int main(int argc,char **argv)
{
    bool rows_only=argc==4 && !strcmp(argv[3],"flex-rows");
    CHECK(argc==3 || rows_only);
    TestMemory memory={0}; Aster *a=test_instance(&memory);
    reserve_nodes(a,&memory);
    a->config.platform.now_ns=now;
    OK(aster_mount(a,argv[1]));
    AsterDocument *d; OK(aster_document_create(a,&d));
    AsterScript *s; AsterScriptConfig js={.stack_limit=4*1024*1024,.log=report};
    OK(aster_script_create(d,&js,&s));
    AsterViewConfig config;aster_view_config_init(&config);
    config.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    config.fonts=&font;config.font_count=1;config.width=240;config.height=140;
    AsterView *v;OK(aster_view_create(d,&config,&v));
    const char html[]="<!doctype html><style>body{font:16px Test;margin:0}#row{display:flex;height:32px}"
        "#meter{width:42px}#flow{width:96px}#float{float:left;width:16px;height:28px}</style>"
        "<div id=row><div id=meter>21.0</div><div>unit</div></div>"
        "<div id=flow><div id=float></div><span>test</span></div><div id=others></div>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(d,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    size_t bytes=(size_t)config.width*config.height*4;
    AsterDrawTarget frame={calloc(1,bytes),config.width,config.height,config.width},ref=frame;
    ref.pixels=calloc(1,bytes);CHECK(ref.pixels && frame.pixels);
    if(rows_only){
        flex_text_rows(v,s,frame,ref);
        aster_close(a);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
        free(frame.pixels);free(ref.pixels);
        puts("PASS flex text rows and full-render reference");return 0;
    }
    eval(s,"const m=document.getElementById('meter'), other=document.getElementById('others');"
        "function assert(x){if(!x)throw Error('update semantics')}");
    const unsigned rows[]={10,25,50};
    uint64_t visits=0;
    for(size_t i=0;i<3;++i){
        char setup[192];snprintf(setup,sizeof(setup),
            "while(other.childNodes.length<%u)other.appendChild(document.createElement('div'));m.textContent='21.0'",rows[i]);
        eval(s,setup);OK(aster_pump(a,64,NULL));OK(aster_view_render(v,ref));
        uint64_t trees=v->tree_builds,boxes=v->boxes_laid_out,styles=v->styles->generation,local=v->local_paragraphs,edges=a->binding_visits;
        eval(s,"m.textContent='23.0';m.textContent='22.0'");OK(aster_pump(a,64,NULL));
        CHECK(v->tree_builds==trees && v->boxes_laid_out==boxes && v->styles->generation==styles);
        CHECK(v->local_paragraphs==local+1);
        if(!i)visits=a->binding_visits-edges;CHECK(visits && a->binding_visits-edges==visits);
        compare(v,frame,ref);
    }
    uint64_t styles_before=v->styles->generation,trees_before=v->tree_builds,paragraphs_before=v->local_paragraphs;
    eval(s,"m.textContent='24.0';assert(getComputedStyle(m).color.length>0)");
    CHECK(v->styles->generation==styles_before && v->tree_builds==trees_before && v->local_paragraphs==paragraphs_before);
    OK(aster_pump(a,64,NULL));CHECK(v->local_paragraphs==paragraphs_before+1);
    uint64_t local_before=v->local_paragraphs;
    eval(s,"var trace=[];setTimeout(()=>{m.textContent='31.0';trace.push(1);"
        "Promise.resolve().then(()=>{trace.push(2);m.textContent='32.0'})},0);"
        "requestAnimationFrame(()=>{trace.push(3);m.textContent='33.0'})");
    tick+=25000000;OK(aster_pump(a,64,NULL));
    eval(s,"assert(trace.join(',')==='1,2,3' && m.textContent==='33.0')");
    CHECK(v->local_paragraphs==local_before+1);
    establish(v,frame);
    eval(s,"requestAnimationFrame(()=>{m.textContent='44.0'});requestAnimationFrame(()=>{m.textContent='45.0'})");
    tick+=25000000;
    OK(aster_pump(a,1,NULL));CHECK(a->rendering);
    AsterPixelRect middle;OK(aster_view_render_changes(v,frame,false,&middle));CHECK(!middle.width);
    OK(aster_pump(a,64,NULL));CHECK(!a->rendering);
    OK(aster_view_render_changes(v,frame,false,&middle));CHECK(middle.width);aster_view_presented(v);
    eval(s,"assert(m.textContent==='45.0')");
    uint64_t before_reads=v->boxes_laid_out;
    eval(s,"m.style.width='70px';assert(m.offsetWidth===70)");
    CHECK(v->boxes_laid_out>before_reads);
    before_reads=v->boxes_laid_out;
    eval(s,"assert(m.offsetWidth===70 && m.getBoundingClientRect().width===70)");
    CHECK(v->boxes_laid_out==before_reads);
    eval(s,"m.style.width='42px';assert(m.offsetWidth===42)");
    CHECK(v->boxes_laid_out>before_reads);
#if SVG_ENABLE
    eval(s,"other.innerHTML='<svg width=1 height=1></svg>';"
        "document.head.appendChild(document.createElement('style')).textContent='#meter:hover{color:red}'");
    OK(aster_view_render(v,ref));
    uint64_t boxes_before_hover=v->boxes_laid_out,svg_before=v->svg_measurements;
    AsterInput hover={.type=ASTER_POINTER_MOVE,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.x=5,.y=5};
    OK(aster_input_post(a,&hover));OK(aster_pump(a,64,NULL));CHECK(v->boxes_laid_out==boxes_before_hover && svg_before==v->svg_measurements);
    eval(s,"assert(getComputedStyle(m).color==='rgb(255, 0, 0)')");
    compare(v,frame,ref);
    eval(s,"other.innerHTML='<svg width=20 height=20><rect width=10 height=12 /></svg><svg width=15 height=10><circle r=3 /></svg>'");
    OK(aster_view_render(v,frame));svg_before=v->svg_measurements;boxes_before_hover=v->boxes_laid_out;
    eval(s,"document.querySelector('svg rect').setAttribute('width','15')");
    OK(aster_view_render(v,frame));
    CHECK(v->boxes_laid_out==boxes_before_hover && v->svg_measurements==svg_before+1);
    compare(v,frame,ref);
    eval(s,"other.innerHTML='<svg width=20 height=20><defs><rect id=shared width=6 height=8 /></defs></svg><svg width=15 height=10><use href=#shared /></svg>'");
    OK(aster_view_render(v,frame));svg_before=v->svg_measurements;
    eval(s,"document.getElementById('shared').setAttribute('width','12')");
    OK(aster_view_render(v,frame));CHECK(v->svg_measurements==svg_before+2);
    compare(v,frame,ref);
#endif
    const char *changes[]={
        "m.firstChild.data='long text that wraps and changes height'",
        "document.querySelector('#flow span').textContent='text wraps around the floating box and onto another line'",
        "m.textContent='1';m.style.width='70px';document.getElementById('row').style.flexDirection='row-reverse'",
        "document.querySelector('#flow span').remove()",
        "other.innerHTML='<style>#meter{color:red}</style>'",
        "other.firstChild.textContent='#meter{color:blue}'"
    };
    for(size_t i=0;i<sizeof(changes)/sizeof(*changes);++i){eval(s,changes[i]);compare(v,frame,ref);}
    eval(s,"m.textContent='21.0';m.style.width='42px';"
        "other.innerHTML='<input id=slider type=range style=width:96px><div id=layer></div>';"
        "var slider=document.getElementById('slider'), layer=document.getElementById('layer');"
        "layer.style.cssText='position:absolute;left:12px;top:8px;background:red;width:35px;height:20px'");
    incremental(v,s,frame,ref,"m.textContent='22.0'",true);
    incremental(v,s,frame,ref,"slider.value=80",true);
    eval(s,"globalThis.moves=0;globalThis.timerSaw=-1;globalThis.frameSaw=-1;"
        "document.addEventListener('pointermove',()=>{moves++});"
        "setTimeout(()=>{timerSaw=moves},0);requestAnimationFrame(()=>{frameSaw=moves})");
    AsterNode *slider_node=NULL;
    for(size_t j=1;j<v->count;++j)if(dom_is(v->nodes[j].node,"input")){slider_node=v->nodes[j].node;break;}
    AsterRect track;CHECK(slider_node);OK(aster_view_node_rect(v,slider_node,&track));
    AsterInput drag={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.buttons=1,
        .x=(float)(track.x+3),.y=(float)(track.y+track.height/2)};
    OK(aster_input_post(a,&drag));drag.type=ASTER_POINTER_MOVE;
    for(unsigned j=0;j<12;++j){drag.x+=(float)(track.width/15);OK(aster_input_post(a,&drag));}
    drag.type=ASTER_POINTER_UP;drag.buttons=0;OK(aster_input_post(a,&drag));
    unsigned submitted=0;
    for(unsigned j=0;j<35;++j){
        tick+=17000000;OK(aster_pump(a,1,NULL));
        AsterPixelRect damage;OK(aster_view_render_changes(v,frame,false,&damage));
        if(damage.width){++submitted;aster_view_presented(v);}
    }
    CHECK(submitted>0);
    eval(s,"assert(moves===12 && timerSaw>=0 && timerSaw<12 && frameSaw>=0 && frameSaw<12)");
    eval(s,"layer.style.transform='translateX(2px)'");
    incremental(v,s,frame,ref,"layer.style.transform='translateX(12px)'",true);
    incremental(v,s,frame,ref,"layer.style.left='64px'",false);
    incremental(v,s,frame,ref,"layer.style.boxShadow='3px 4px 3px red'",false);
    incremental(v,s,frame,ref,"layer.style.filter='blur(2px)'",false);
#if BACKDROP_FILTER_ENABLE
    incremental(v,s,frame,ref,"layer.style.backdropFilter='blur(3px)'",false);
#endif
    incremental(v,s,frame,ref,"layer.remove()",false);
    eval(s,"other.innerHTML='<div id=pane style=\"height:25px;width:90px;overflow:scroll\"><div style=height:100px;background:red></div><div style=height:50px;background:blue></div></div>'");
    incremental(v,s,frame,ref,"document.getElementById('pane').scrollTop=40",true);
    eval(s,"other.innerHTML='<div id=island style=\"display:flow-root;width:80px;height:50px;overflow:auto\"><div style=\"float:left;width:20px;height:15px\"></div><div id=words>short</div><div>after</div></div><textarea id=editor>select me</textarea>'");
    eval(s,"var ed=document.getElementById('editor');ed.focus();ed.setSelectionRange(1,4,'backward');");
    OK(aster_view_render(v,ref));uint64_t contexts=v->context_reflows,boxes_start=v->boxes_laid_out;
    eval(s,"document.getElementById('words').textContent='wrapped text extending across lines beside the float'");
    compare(v,frame,ref);CHECK(v->context_reflows==contexts+1 && v->boxes_laid_out>boxes_start);
    eval(s,"document.getElementById('island').style.display='flex'");OK(aster_view_render(v,ref));
    contexts=v->context_reflows;
    eval(s,"document.getElementById('words').textContent='wideflexchild'");compare(v,frame,ref);
    CHECK(v->context_reflows==contexts+1);
    eval(s,"assert(ed.selectionStart===1 && ed.selectionEnd===4 && ed.selectionDirection==='backward')");
    establish(v,frame);
    AsterPixelRect bad;
    AsterDrawTarget invalid=frame;invalid.stride_pixels=1;
    CHECK(aster_view_render_changes(v,invalid,false,&bad)==ASTER_INVALID);
    OK(aster_view_render_changes(v,frame,false,&bad));CHECK(bad.width==frame.width);aster_view_presented(v);
    button_feedback(a,v,s,frame,ref);transformed_button(a,v,s,frame,ref);
    press_cancel_and_switch(a,v,s,frame,ref);
    retained_motion(a,v,s,frame,ref);
    visibility_pane_toggle(a,v,s,frame,ref);
    progress_geometry(v,s,frame,ref);
    detached_classes(v,s,frame);
    aster_close(a);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);free(frame.pixels);free(ref.pixels);
    puts("PASS incremental work and full-render reference");return 0;
}
