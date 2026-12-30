/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "icon_fixture.h"
#include "view_internal.h"
#include "aster/script.h"
#include "test_memory.h"
#include <math.h>
typedef struct {TestMemory memory;uint64_t now;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;} State;
static uint64_t clock_ns(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{(void)opaque;if(error)fprintf(stderr,"%.*s\n",(int)length,message);}
static void evaluate(State *s,const char *source)
{OK(aster_script_evaluate(s->script,source,strlen(source),"generated-content.js",false));}
static const char html[]="<!doctype html><style>body{margin:0;font-family:Test;font-size:20px;line-height:20px}"
    "@font-face{font-family:Icons;src:url(AsterIcons.ttf)}@font-face{font-family:CFF;src:url(AsterIcons.otf)}"
    ".icon{display:inline-block;font-family:Icons;font-size:40px;line-height:40px;color:red}"
    ".icon::before{content:attr(data-icon);display:inline-block}#b::before{font-family:CFF}"
    "#a::after{content:'home';font-family:CFF;display:inline-block}"
    "#empty{display:inline-block}#empty::before{content:'';display:block;width:30px;height:25px;background-color:blue}"
    "#none::before{content:none;display:block;width:300px;height:25px}"
    "#flex{display:flex;width:120px;height:40px}#flex::before{content:'';width:30px;background-color:red}"
    "#flex::after{content:'';width:50px;background-color:blue}#child{width:40px;background-color:green}"
    "#position{position:relative;width:40px;height:40px}#position::before{content:'';position:absolute;left:60px;top:0;width:20px;height:20px;background-color:blue}"
    "#motion{height:20px}#motion::before{content:'';display:block;width:20px;height:20px;background-color:red;opacity:1;transition:opacity 1s linear}"
    "body.change #motion::before{opacity:0}input::before{content:'replaced';width:300px}"
    "@keyframes pulse{from{opacity:.2;transform:translateX(0%)}to{opacity:1;transform:translateX(100%)}}"
    "body.anim #motion::before{transition:none;animation:pulse 2s linear both}#motion.off::before{content:none}"
    "#nested::before{content:'home';display:flex;font-family:Icons;font-size:40px;line-height:40px}"
    "</style><span id=a class=icon data-icon='&#xE000;'></span><span id=b class=icon data-icon='&#xE001;'></span>"
    "<span id=empty></span><span id=none></span><div id=flex><div id=child></div></div>"
    "<div id=position></div><div id=motion></div><input id=replaced value=x><div id=nested></div>";
static void create(State *s,AsterBackend backend,bool js)
{
    s->now=1;OK(aster_document_create(s->owner,&s->document));
    if(js){AsterScriptConfig c={.context=s,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s->document,&c,&s->script));}
    AsterHTMLParser *parser;OK(aster_html_parser_create(s->document,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.backend=backend;c.width=320;c.height=240;c.fonts=&font;c.font_count=1;OK(aster_view_create(s->document,&c,&s->view));
    if(js)evaluate(s,"function check(x,m){if(!x)throw Error(m)}function near(x,y,m){check(Math.abs(x-y)<.01,m+': '+x+' expected '+y)}"
        "var a=document.getElementById('a'),b=document.getElementById('b'),pos=document.getElementById('position'),m=document.getElementById('motion'),events=[];"
        "for(const type of ['transitionrun','transitionstart','transitionend','transitioncancel'])document.addEventListener(type,e=>events.push([e.type,e.target.id,e.pseudoElement]));");
}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,320,240,320}));}
static void destroy(State *s,size_t baseline)
{if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));s->document=NULL;s->script=NULL;s->view=NULL;CHECK(aster_memory_stats(s->owner).live_bytes==baseline);}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend,true);render(s,pixels);
    size_t red=0;for(unsigned y=0;y<40;++y)for(unsigned x=0;x<80;++x)if(((pixels[y*320+x]>>16)&255)>128 && (pixels[y*320+x]&255)<100)++red;
    CHECK(red>200);
    char setup[64];snprintf(setup,sizeof(setup),"var homeWidth=%d",ICON_HOME_WIDTH_40);evaluate(s,setup);
    evaluate(s,"near(a.getBoundingClientRect().width,40+homeWidth,'two icon fonts');near(b.getBoundingClientRect().width,40,'OTF pseudo icon');"
        "near(document.getElementById('empty').getBoundingClientRect().width,30,'empty content box');"
        "near(document.getElementById('none').getBoundingClientRect().width,0,'none box absent');"
        "near(document.getElementById('child').getBoundingClientRect().x,30,'flex pseudo before child');"
        "check(a.childNodes.length===0&&a.textContent==='','generated text stays out of DOM');"
        "near(parseFloat(getComputedStyle(a,'::before').width),40,'pseudo used width');"
        "near(parseFloat(getComputedStyle(a,'::after').width),homeWidth,'independent after width');"
        "var r=pos.getBoundingClientRect();check(document.elementFromPoint(r.x+65,r.y+5)===pos,'out-of-origin pseudo hit');"
        "check(document.elementsFromPoint(r.x+65,r.y+5).filter(x=>x===pos).length===1,'one DOM hit');"
        "near(parseFloat(getComputedStyle(m,'::before').width),20,'pseudo width not origin width');"
        "var fresh=document.createElement('div');fresh.style.color='blue';document.body.appendChild(fresh);"
        "check(getComputedStyle(fresh,'::before').color==='rgb(0, 0, 255)','unmatched queried pseudo default');fresh.remove();"
        "a.setAttribute('data-icon','');near(a.getBoundingClientRect().width,homeWidth,'empty attr removes only first glyph');a.setAttribute('data-icon','\\ue002');"
        "near(a.getBoundingClientRect().width,40+homeWidth,'attr update restores icon');");
    for(size_t i=1;i<s->view->count;++i){ViewNode *n=&s->view->nodes[i];if(n->pseudo)CHECK(!dom_is(n->node,"input"));}
    OK(aster_pump(s->owner,512,NULL));evaluate(s,"events=[];document.body.className='change';");render(s,pixels);OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"check(events.length===2&&events.every(e=>e[1]==='motion'&&e[2]==='::before'),'pseudo transition identity');");
    s->now=500000001;render(s,pixels);evaluate(s,"near(+getComputedStyle(m,'::before').opacity,.5,'pseudo transition midpoint');");
    s->now=1000000001;render(s,pixels);OK(aster_pump(s->owner,512,NULL));evaluate(s,"near(+getComputedStyle(m,'::before').opacity,0,'pseudo transition end');check(events.some(e=>e[0]==='transitionend'&&e[2]==='::before'),'pseudo end event');");
    evaluate(s,"document.body.className='';m.addEventListener('transitioncancel',e=>events.push([e.type,e.target.id,e.pseudoElement]));");render(s,pixels);OK(aster_pump(s->owner,512,NULL));evaluate(s,"m.remove();");OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"check(events.some(e=>e[0]==='transitioncancel'&&e[2]==='::before'),'pseudo removal cancels');document.body.appendChild(m);");render(s,pixels);
    evaluate(s,"events=[];for(const t of ['animationstart','animationend','animationcancel'])m.addEventListener(t,e=>events.push([e.type,e.target.id,e.pseudoElement]));document.body.className='anim';");
    render(s,pixels);OK(aster_pump(s->owner,512,NULL));evaluate(s,"check(events.some(e=>e[0]==='animationstart'&&e[2]==='::before'),'pseudo keyframe start');");
    s->now+=1000000000;render(s,pixels);
    evaluate(s,"near(+getComputedStyle(m,'::before').opacity,.6,'pseudo animation midpoint');check(getComputedStyle(m,'::before').transform==='matrix(1, 0, 0, 1, 10, 0)','pseudo percentage reference');");
    s->now+=1000000000;render(s,pixels);OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"check(events.some(e=>e[0]==='animationend'&&e[2]==='::before'),'pseudo keyframe end');document.body.className='';");render(s,pixels);
    evaluate(s,"document.body.className='anim';");render(s,pixels);OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"m.className='off';");render(s,pixels);OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"check(events.some(e=>e[0]==='animationcancel'&&e[2]==='::before'),'content none cancels pseudo animation');document.body.className='';m.className='';");render(s,pixels);
    for(unsigned i=0;i<100;++i){evaluate(s,"a.setAttribute('data-icon','home');b.style.color='blue';");render(s,pixels);
        evaluate(s,"a.setAttribute('data-icon','\\ue002');b.style.color='red';");render(s,pixels);}
    printf("Generated icons backend=%u heap=%zu peak=%zu\n",backend,aster_memory_stats(s->owner).live_bytes,aster_memory_stats(s->owner).peak_bytes);destroy(s,baseline);
}
static void failures(State *s,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;
    for(size_t offset=0;offset<=positions;++offset){
        create(s,backend,false);size_t start=s->memory.calls;s->memory.fail_at=offset?start+offset:0;
        AsterStatus status=aster_view_update(s->view);s->memory.fail_at=0;
        if(!offset)positions=s->memory.calls-start;
        CHECK(status==ASTER_OK || status==ASTER_NOMEM);OK(aster_view_update(s->view));destroy(s,baseline);
    }
    printf("Generated content allocation positions recovered=%zu\n",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    s.owner->config.platform.now_ns=clock_ns;s.owner->config.platform.context=&s;
    /* TestMemory is the first member; allocator and fake clock share context. */
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    uint32_t *pixels=malloc(320*240*4);CHECK(pixels);behavior(&s,backend,pixels);free(pixels);failures(&s,backend);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes && !s.memory.blocks);puts("PASS generated content: fonts, geometry, CSSOM, DOM identity, motion and lifecycle");return 0;
}
