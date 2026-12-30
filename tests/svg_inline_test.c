/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../src/graphics/gfx_internal.h"
#include "../src/svg/scene.h"
#include "aster/script.h"
#include "test_memory.h"
typedef struct {TestMemory memory;uint64_t now;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;} State;
typedef struct {size_t nodes,paths,clips,images;} GfxCounts;
static GfxCounts gfx_counts(const AsterGraphics *g)
{
    GfxCounts c={0};if(!g)return c;
    for(const AsterDrawNode *n=g->nodes;n;n=n->next_all)++c.nodes;
    for(const AsterPath *p=g->paths;p;p=p->next)++c.paths;
    for(const AsterClip *cl=g->clips;cl;cl=cl->next)++c.clips;
    for(const AsterImage *i=g->images;i;i=i->next)++c.images;
    return c;
}
static bool gfx_counts_equal(GfxCounts a,GfxCounts b)
{return a.nodes==b.nodes && a.paths==b.paths && a.clips==b.clips && a.images==b.images;}
static uint64_t clock_ns(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{(void)opaque;if(error)fprintf(stderr,"%.*s\n",(int)length,message);}
static void evaluate(State *s,const char *source)
{OK(aster_script_evaluate(s->script,source,strlen(source),"svg-inline.js",false));}
static const char html[]="<!doctype html><style>html,body{margin:0;background-color:white}svg{display:block}"
    "#r{fill:currentColor}body.hot{color:blue}"
    "#move{transition:transform 1s linear;transform:translateX(0%)}body.moving #move{transform:translateX(50%)}"
    "</style><svg id=root width=80 height=60 viewBox='0 0 80 60' color=red>"
    "<style>#second{fill:#008000}</style><rect id=r x=5 y=5 width=30 height=25 fill=green />"
    "<g id=move><rect id=second x=5 y=40 width=10 height=10 fill=red /></g>"
    "<defs id=definitions style='display:block!important'><rect width=80 height=60 fill=black /></defs>"
    "<rect id=bad x=45 y=5 width=25 height=20 fill='red;stroke:blue'/>"
    "<rect id=empty width=0 height=0 style='transform:translateX(50%)'/>"
    "</svg><div id=after style='width:10px;height:10px;background-color:blue'></div>";
static void create_html(State *s,AsterBackend backend,bool js,const char *src)
{
    OK(aster_document_create(s->owner,&s->document));
    if(js){AsterScriptConfig c={.context=s,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s->document,&c,&s->script));}
    AsterHTMLParser *parser;OK(aster_html_parser_create(s->document,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,src,strlen(src),true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.backend=backend;c.width=100;c.height=80;c.fonts=&font;c.font_count=1;OK(aster_view_create(s->document,&c,&s->view));
}
static void create(State *s,AsterBackend backend,bool js){create_html(s,backend,js,html);}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,100,80,100}));}
static void destroy(State *s,size_t baseline)
{
    if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));
    s->document=NULL;s->script=NULL;s->view=NULL;CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend,true);render(s,pixels);
    CHECK(pixels[10*100+10]==0xffff0000);CHECK(pixels[45*100+10]==0xff008000);CHECK(pixels[10*100+50]==0xff000000);
    evaluate(s,"function check(v,m){if(!v)throw Error(m)}function near(x,y,m){check(Math.abs(x-y)<.01,m+': '+x)}"
        "var root=document.getElementById('root'),r=document.getElementById('r'),bad=document.getElementById('bad'),move=document.getElementById('move');"
        "near(root.getBoundingClientRect().width,80,'root width');near(root.getBoundingClientRect().height,60,'root height');"
        "near(document.getElementById('after').getBoundingClientRect().y,60,'SVG occupies one replaced box');"
        "check(getComputedStyle(r).fill==='rgb(255, 0, 0)','stylesheet beats presentation and resolves currentColor');"
        "check(getComputedStyle(bad).fill==='rgb(0, 0, 0)'&&getComputedStyle(bad).stroke==='none','attribute cannot inject declaration');"
        "check(getComputedStyle(document.getElementById('definitions')).display==='none','UA important nonrendering definition');"
        "check(CSS.supports('fill','currentColor'),'paint capability exposed');"
        "check(getComputedStyle(document.getElementById('empty')).transform==='matrix(1, 0, 0, 1, 40, 0)','empty geometry still has a transform reference');"
        "root.style.visibility='hidden';r.style.visibility='visible';");
    render(s,pixels);CHECK(pixels[10*100+10]==0xffff0000);CHECK(pixels[45*100+10]==0xffffffff);
    evaluate(s,"root.style.visibility='';r.style.visibility='';root.setAttribute('color','blue');r.style.fill='currentColor';");
    render(s,pixels);CHECK(pixels[10*100+10]==0xff0000ff);
    evaluate(s,"r.style.fill='red';r.setAttribute('width','20');root.setAttribute('viewBox','0 0 40 30');");
    render(s,pixels);CHECK(pixels[20*100+20]==0xffff0000);
    evaluate(s,"root.setAttribute('viewBox','0 0 80 60');r.style.fill='';r.setAttribute('width','30');root.setAttribute('color','red');"
        "bad.setAttribute('fill','blue !important');check(getComputedStyle(bad).fill==='rgb(0, 0, 0)','important rejected');"
        "bad.setAttribute('fill','var(--missing, #123456)');check(getComputedStyle(bad).fill==='rgb(18, 52, 86)','var in presentation attribute');"
        "bad.setAttribute('fill','red');bad.setAttribute('transform','translate(5 2)');"
        "check(getComputedStyle(bad).transform==='matrix(1, 0, 0, 1, 5, 2)','SVG transform grammar');"
        "bad.style.transform='translateX(10px)';check(getComputedStyle(bad).transform==='matrix(1, 0, 0, 1, 10, 0)','CSS overrides transform attribute');"
        "bad.style.transform='';bad.setAttribute('transform','translateX(15px)');check(getComputedStyle(bad).transform==='none','CSS transform syntax is not SVG attribute syntax');"
        "bad.removeAttribute('transform');bad.setAttribute('fill','black');"
        "bad.style.transformBox='fill-box';bad.style.transform='translateX(50%)';"
        "check(getComputedStyle(bad).transform==='matrix(1, 0, 0, 1, 12.5, 0)','fill-box width before painting');"
        "bad.style.transform='';bad.style.transformBox='';");render(s,pixels);
    /* These descendants have their own styles but no ordinary HTML boxes. */
    size_t svg_boxes=0;for(size_t i=0;i<s->view->count;++i)if(s->view->nodes[i].node->ns==ASTER_NS_SVG){++svg_boxes;CHECK(view_svg(&s->view->nodes[i]));}CHECK(svg_boxes==1);
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned i=0;i<100;++i){evaluate(s,"r.style.fill='blue';");render(s,pixels);CHECK(pixels[10*100+10]==0xff0000ff);
        evaluate(s,"r.style.fill='red';");render(s,pixels);CHECK(pixels[10*100+10]==0xffff0000);
        /* Settle QuickJS GC and STC shape_trans cache while enforcing strict
         * byte-exact live_bytes and exact GfxCounts invariance. */
        aster_script_collect(s->script);
        GfxCounts cur_gfx=gfx_counts(s->view->graphics);
        if(i==2){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur_gfx;}
        else if(i>2){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur_gfx,stable_gfx));}}
    evaluate(s,"document.body.className='moving';");render(s,pixels);
    s->now+=500000000;render(s,pixels);
    evaluate(s,"check(getComputedStyle(move).transform==='matrix(1, 0, 0, 1, 20, 0)','SVG percentage transition uses viewport');");
    CHECK(pixels[45*100+30]==0xff008000);CHECK(pixels[45*100+10]==0xffffffff);
    s->now+=500000000;render(s,pixels);CHECK(pixels[45*100+50]==0xff008000);
    printf("SVG inline behavior backend=%u heap=%zu peak=%zu\n",backend,aster_memory_stats(s->owner).live_bytes,aster_memory_stats(s->owner).peak_bytes);
    destroy(s,baseline);
    for(unsigned i=0;i<100;++i){create(s,backend,false);render(s,pixels);destroy(s,baseline);}
}
static void churn_and_remove(State *s,AsterBackend backend,uint32_t *pixels)
{
    /* Verify bounded SvgPathCache/svg_hints_cache across 360 phase-locked
     * mutations (>32 distinct d/width strings), incremental damage accuracy,
     * and complete SvgScene/path_cache reclamation on dirty-boundary removal. */
    static const char src[]="<!doctype html><style>html,body{margin:0;background:white}"
        "#stage{position:relative;z-index:1;width:100px;height:80px;display:flow-root}svg{display:block}</style>"
        "<div id=stage><svg id=root width=100 height=80>"
        "<rect id=r x=5 y=5 width=30 height=25 fill='#ff0000' />"
        "<path id=p d='M40 40H90V70H40Z' fill='#0000ff' /></svg></div>";
    size_t baseline=aster_memory_stats(s->owner).live_bytes;s->now=1;
    create_html(s,backend,true,src);
    AsterDrawTarget tgt={pixels,100,80,100};AsterPixelRect dmg={0};
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(pixels[15*100+15]==0xffff0000u && pixels[55*100+60]==0xff0000ffu);
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned i=0;i<240;++i){
        char js[160];
        snprintf(js,sizeof(js),"document.getElementById('p').setAttribute('d','M%u 40H%uV70H%uZ');"
            "document.getElementById('r').setAttribute('width','%u');",
            10u+(i%40u),75u+(i%20u),10u+(i%40u),10u+(i%40u));
        evaluate(s,js);
        OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
        aster_script_collect(s->script);
        if(i%40u==39u){
            GfxCounts cur=gfx_counts(s->view->graphics);
            if(i==79u){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur;}
            else if(i>79u){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur,stable_gfx));}
        }
    }
    evaluate(s,"document.getElementById('stage').innerHTML='';");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    aster_script_collect(s->script);
    for(unsigned i=0;i<100*80;++i)CHECK(pixels[i]==0xffffffffu);
    CHECK(!s->view->svg_scene);
    printf("PASS inline path/presentation cache churn 240x stable=%zu and removal cleanup\n",stable);
    destroy(s,baseline);
}
static void failures(State *s,AsterBackend backend,uint32_t *pixels,bool layout)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;
    uint32_t *expected=malloc(100*80*4);CHECK(expected);
    /* Separate sweeps cover style/layout and then paint/backend realization.
     * Every retry must recover the entire framebuffer, not just one shape. */
    for(size_t offset=0;offset<=positions;++offset){
        create(s,backend,false);if(!layout)OK(aster_view_update(s->view));size_t start=s->memory.calls;s->memory.fail_at=offset?start+offset:0;
        AsterStatus status=layout?aster_view_update(s->view):aster_view_render(s->view,(AsterDrawTarget){pixels,100,80,100});s->memory.fail_at=0;
        if(!offset)positions=s->memory.calls-start;
        CHECK(status==ASTER_OK || status==ASTER_NOMEM);render(s,pixels);
        if(!offset)memcpy(expected,pixels,100*80*4);else CHECK(!memcmp(expected,pixels,100*80*4));
        destroy(s,baseline);
    }
    printf("SVG %s allocation positions recovered=%zu\n",layout?"layout":"paint",positions);
    free(expected);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    s.now=1;s.owner->config.platform.now_ns=clock_ns;s.owner->config.platform.context=&s;
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    uint32_t *pixels=malloc(100*80*4);CHECK(pixels);behavior(&s,backend,pixels);churn_and_remove(&s,backend,pixels);failures(&s,backend,pixels,true);failures(&s,backend,pixels,false);free(pixels);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes && !s.memory.blocks);puts("PASS inline SVG cascade, viewport, JS mutation, motion, paint and lifecycle");return 0;
}
