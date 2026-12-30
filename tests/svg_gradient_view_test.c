/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../src/graphics/gfx_internal.h"
#include "../src/svg/scene.h"
#include "aster/script.h"
#include "test_memory.h"
typedef struct {TestMemory memory;uint64_t now;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;} State;
typedef struct {size_t nodes,paths,clips,images;} GfxCounts;
static uint64_t clock_ns(void *p){return ((State *)p)->now;}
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
static const char source[]="<!doctype html><style>html,body{margin:0;background-color:white}</style>"
    "<svg width=160 height=100><defs><linearGradient id=base color=green>"
    "<stop id=first offset=0 stop-color=currentColor /><stop id=last offset=1 stop-color=currentColor /></linearGradient>"
    "<linearGradient id=paint href='#base' color=blue />"
    "<radialGradient id=radial fx='1.2' fy='.5'><stop offset=0 stop-color=red /><stop offset=1 stop-color=blue /></radialGradient>"
    "<radialGradient id=tangent gradientUnits=userSpaceOnUse cx=40 cy=70 r=20 fx=60 fy=70 spreadMethod=repeat>"
    "<stop offset=0 stop-color=red /><stop offset=1 stop-color=blue /></radialGradient>"
    "</defs><rect id=shape width=64 height=40 fill='url(#paint)' />"
    "<rect x=80 width=60 height=40 fill='url(#radial)' />"
    "<rect x=10 y=50 width=110 height=40 fill='url(#tangent)' stroke='url(#tangent)' stroke-width=4 /></svg>";
static void log_message(void *p,bool error,const char *m,size_t n){(void)p;if(error)fprintf(stderr,"%.*s\n",(int)n,m);}
static void evaluate(State *s,const char *text){OK(aster_script_evaluate(s->script,text,strlen(text),"gradient-test.js",false));}
static void create_html(State *s,AsterBackend backend,bool js,const char *html)
{
    OK(aster_document_create(s->owner,&s->document));
    if(js){AsterScriptConfig config={.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s->document,&config,&s->script));}
    AsterHTMLParser *parser;OK(aster_html_parser_create(s->document,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,strlen(html),true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
    config.width=160;config.height=100;config.backend=backend;config.fonts=&font;config.font_count=1;
    OK(aster_view_create(s->document,&config,&s->view));
}
static void create(State *s,AsterBackend backend,bool js){create_html(s,backend,js,source);}
static void render(State *s,uint32_t *pixels){OK(aster_view_render(s->view,(AsterDrawTarget){pixels,160,100,160}));}
static void destroy(State *s,size_t baseline)
{
    if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));
    s->view=NULL;s->script=NULL;s->document=NULL;CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend,true);render(s,pixels);CHECK(pixels[20*160+32]==0xff0000ff);
    CHECK(pixels[70*160+90]==0xff800080);CHECK(pixels[50*160+90]==0xff800080);
    evaluate(s,"function check(v,m){if(!v)throw Error(m)}var paint=document.getElementById('paint'),shape=document.getElementById('shape'),first=document.getElementById('first'),last=document.getElementById('last');"
        "check(getComputedStyle(first).stopColor==='rgb(0, 128, 0)','template source keeps its own style');"
        "check(paint.children.length===0,'template is not inserted into DOM');");
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned i=0;i<100;++i){
        evaluate(s,"paint.setAttribute('color','red');");render(s,pixels);CHECK(pixels[20*160+32]==0xffff0000);
        evaluate(s,"paint.setAttribute('color','blue');");render(s,pixels);CHECK(pixels[20*160+32]==0xff0000ff);
        /* Settle QuickJS GC and STC shape_trans cache (same contract as
         * svg_clip_view_test/svg_scene_test/svg_input_test) while keeping
         * strict byte-exact live_bytes and exact GfxCounts invariance. */
        aster_script_collect(s->script);
        GfxCounts cur_gfx=gfx_counts(s->view->graphics);
        if(i==2){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur_gfx;}
        else if(i>2){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur_gfx,stable_gfx));}
    }
    evaluate(s,"shape.setAttribute('fill','url(#missing) green');");render(s,pixels);CHECK(pixels[20*160+32]==0xff008000);
    evaluate(s,"shape.setAttribute('fill','url(#paint)');paint.setAttribute('gradientTransform','scale(0)');");render(s,pixels);CHECK(pixels[20*160+32]==0xffffffff);
    evaluate(s,"paint.style.transform='none';");render(s,pixels);CHECK(pixels[20*160+32]==0xff0000ff);
    evaluate(s,"paint.style.transform='';paint.removeAttribute('gradientTransform');last.setAttribute('stop-color','red');");render(s,pixels);
    CHECK(((pixels[20*160+60]>>16)&255)>230 && (pixels[20*160+3]&255)>230);
    evaluate(s,"paint.setAttribute('gradientTransform','matrix(0,1,-1,0,1,0)');");render(s,pixels);
    CHECK((pixels[2*160+32]&255)>230 && ((pixels[37*160+32]>>16)&255)>230);
    printf("PASS gradient JS/source inheritance/mutation live=%zu peak=%zu\n",aster_memory_stats(s->owner).live_bytes,aster_memory_stats(s->owner).peak_bytes);
    destroy(s,baseline);
    for(unsigned i=0;i<100;++i){create(s,backend,false);render(s,pixels);destroy(s,baseline);}
}
static void animated_and_cross_svg(State *s,AsterBackend backend,uint32_t *pixels)
{
    /* Animated <svg> color must inherit through display:none <defs> and direct
     * <linearGradient>/<radialGradient>/<stop> definitions into same-SVG and
     * cross-SVG consumers with exact in-place memory/resource stability. */
    static const char anim_src[]="<!doctype html><style>html,body{margin:0;background:white}"
        "@keyframes tint{0%{color:#ff0000}50%{color:#0000ff}100%{color:#ff0000}}"
        "svg{display:block}#s1{animation:tint 1s linear infinite}</style>"
        "<svg id=s1 width=160 height=50>"
        "<defs><linearGradient id=g1><stop offset=0 stop-color=currentColor /><stop offset=1 stop-color=currentColor /></linearGradient>"
        "<radialGradient id=tg gradientUnits=userSpaceOnUse cx=120 cy=25 r=15 fx=135 fy=25 spreadMethod=repeat>"
        "<stop offset=0 stop-color=currentColor /><stop offset=1 stop-color=currentColor /></radialGradient></defs>"
        "<linearGradient id=g2><stop offset=0 stop-color=currentColor /><stop offset=1 stop-color=currentColor /></linearGradient>"
        "<rect x=0 y=0 width=50 height=45 fill='url(#g1)' />"
        "<rect x=55 y=0 width=50 height=45 fill='url(#g2)' />"
        "<rect x=110 y=0 width=45 height=45 fill='url(#tg)' stroke='url(#tg)' stroke-width=2 /></svg>"
        "<svg id=s2 width=160 height=50><rect x=0 y=0 width=160 height=45 fill='url(#g1)' /></svg>";
    size_t baseline=aster_memory_stats(s->owner).live_bytes;s->now=1;
    create_html(s,backend,true,anim_src);
    AsterDrawTarget tgt={pixels,160,100,160};AsterPixelRect dmg={0};
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(pixels[20*160+25]==0xffff0000u && pixels[20*160+80]==0xffff0000u && pixels[70*160+80]==0xffff0000u);
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned f=1;f<=60;++f){
        s->now+=100000000ULL;OK(aster_pump(s->owner,64,NULL));
        OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
        if(f==5){
            CHECK(pixels[20*160+25]==0xff0000ffu && pixels[20*160+80]==0xff0000ffu && pixels[70*160+80]==0xff0000ffu);
            CHECK(dmg.y+dmg.height>=95);
        }
        aster_script_collect(s->script);
        GfxCounts cur=gfx_counts(s->view->graphics);
        if(f==2){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur;}
        else if(f>2){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur,stable_gfx));}
    }
    printf("PASS gradient animated color inheritance 60f live=%zu nodes=%zu paths=%zu\n",stable,stable_gfx.nodes,stable_gfx.paths);
    destroy(s,baseline);

    /* Cross-SVG gradient inside dirty-boundary and out-of-flow containers,
     * including display:none SVG sprite sheets and complete removal cleanup. */
    static const char cross_src[]="<!doctype html><style>html,body{margin:0;background:white}svg{display:block}"
        "#holder{position:relative;z-index:1;width:160px;height:20px;display:flow-root}</style>"
        "<div id=holder><svg id=s1 width=160 height=20><defs>"
        "<linearGradient id=paint><stop offset=0 stop-color='#ff0000' /><stop offset=1 stop-color='#ff0000' /></linearGradient>"
        "</defs></svg></div>"
        "<svg id=s2 width=160 height=80><rect x=0 y=0 width=160 height=80 fill='url(#paint) #808080' /></svg>";
    s->now=1;create_html(s,backend,true,cross_src);
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(pixels[50*160+80]==0xffff0000u);
    evaluate(s,"window._saved=document.getElementById('holder').innerHTML;document.getElementById('holder').innerHTML='';");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[50*160+80]==0xff808080u);
    evaluate(s,"document.getElementById('holder').innerHTML=window._saved;");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[50*160+80]==0xffff0000u);
    evaluate(s,"document.getElementById('holder').innerHTML='<svg style=\"display:none\"><defs><linearGradient id=paint><stop offset=0 stop-color=\"#ff00ff\"/><stop offset=1 stop-color=\"#ff00ff\"/></linearGradient></defs></svg>';");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[50*160+80]==0xffff00ffu);
    evaluate(s,"document.getElementById('holder').innerHTML='';");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[50*160+80]==0xff808080u);
    destroy(s,baseline);

    /* Dirty-boundary repeated gradient SVG switching & complete removal. */
    static const char switch_src[]="<!doctype html><style>html,body{margin:0;background:white}"
        "#stage{position:relative;z-index:1;width:160px;height:100px;display:flow-root}svg{display:block}</style>"
        "<div id=stage></div>";
    s->now=1;create_html(s,backend,true,switch_src);
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    evaluate(s,"var st=document.getElementById('stage'),v=["
        "'<svg width=160 height=100><defs><linearGradient id=a><stop offset=0 stop-color=\"#ff0000\"/><stop offset=1 stop-color=\"#ff0000\"/></linearGradient></defs><rect width=160 height=100 fill=\"url(#a)\"/></svg>',"
        "'<svg width=160 height=100><defs><radialGradient id=b gradientUnits=userSpaceOnUse cx=40 cy=50 r=20 fx=60 fy=50 spreadMethod=repeat><stop offset=0 stop-color=\"#0000ff\"/><stop offset=1 stop-color=\"#0000ff\"/></radialGradient></defs><rect width=160 height=100 fill=\"url(#b)\"/></svg>'"
        "];");
    stable=0;stable_gfx=(GfxCounts){0};
    for(unsigned cyc=0;cyc<30;++cyc){
        char js[64];snprintf(js,sizeof(js),"st.innerHTML=v[%u];",cyc&1u);evaluate(s,js);
        OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
        CHECK(pixels[50*160+80]==((cyc&1u)?0xff0000ffu:0xffff0000u));
        aster_script_collect(s->script);
        if(cyc&1u){
            GfxCounts cur=gfx_counts(s->view->graphics);
            if(cyc==5){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur;}
            else if(cyc>5){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur,stable_gfx));}
        }
    }
    evaluate(s,"st.innerHTML='';");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    aster_script_collect(s->script);
    for(unsigned i=0;i<160*100;++i)CHECK(pixels[i]==0xffffffffu);
    CHECK(!s->view->svg_scene);
    puts("PASS gradient cross-SVG dirty-boundary and complete removal reclamation");
    destroy(s,baseline);
}
static void failures(State *s,AsterBackend backend,uint32_t *pixels,bool layout)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;uint32_t *expected=malloc(160*100*4);CHECK(expected);
    for(size_t offset=0;offset<=positions;++offset){
        create(s,backend,false);if(!layout)OK(aster_view_update(s->view));
        size_t start=s->memory.calls;s->memory.fail_at=offset?start+offset:0;
        AsterStatus status=layout?aster_view_update(s->view):aster_view_render(s->view,(AsterDrawTarget){pixels,160,100,160});s->memory.fail_at=0;
        if(!offset)positions=s->memory.calls-start;CHECK(status==ASTER_OK || status==ASTER_NOMEM);render(s,pixels);
        if(!offset){CHECK(pixels[20*160+32]==0xff0000ff);memcpy(expected,pixels,160*100*4);}else CHECK(!memcmp(expected,pixels,160*100*4));
        destroy(s,baseline);
    }
    free(expected);printf("PASS gradient %s allocation retries=%zu\n",layout?"layout":"paint",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    s.now=1;s.owner->config.platform.now_ns=clock_ns;s.owner->config.platform.context=&s;
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));uint32_t *pixels=malloc(160*100*4);CHECK(pixels);
    behavior(&s,backend,pixels);animated_and_cross_svg(&s,backend,pixels);failures(&s,backend,pixels,true);failures(&s,backend,pixels,false);free(pixels);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes && !s.memory.blocks);puts("PASS SVG gradient lifecycle");return 0;
}
