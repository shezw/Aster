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
static const char source[]="<!doctype html><style>html,body{margin:0;background-color:white}svg{display:block}</style>"
    "<svg id=root width=160 height=100><defs>"
    "<clipPath id=inside><rect id=inner width=160 height=100 /></clipPath>"
    "<clipPath id=clip clip-path='url(#inside)'>"
    "<rect id=left x=10 y=10 width=30 height=30 />"
    "<path id=right d='M60 10H90V40H60Z' clip-rule=evenodd /></clipPath>"
    "</defs><rect id=shape width=160 height=100 fill=red clip-path='url(#clip)' /></svg>";
static void log_message(void *p,bool error,const char *m,size_t n){(void)p;if(error)fprintf(stderr,"%.*s\n",(int)n,m);}
static void evaluate(State *s,const char *text){OK(aster_script_evaluate(s->script,text,strlen(text),"clip-test.js",false));}
static void create_html(State *s,AsterBackend backend,bool js,const char *html,uint32_t w,uint32_t h)
{
    OK(aster_document_create(s->owner,&s->document));
    if(js){AsterScriptConfig config={.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s->document,&config,&s->script));}
    AsterHTMLParser *parser;OK(aster_html_parser_create(s->document,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,strlen(html),true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
    config.width=w;config.height=h;config.backend=backend;config.fonts=&font;config.font_count=1;
    OK(aster_view_create(s->document,&config,&s->view));
}
static void create(State *s,AsterBackend backend,bool js){create_html(s,backend,js,source,160,100);}
static void render(State *s,uint32_t *pixels){OK(aster_view_render(s->view,(AsterDrawTarget){pixels,160,100,160}));}
static void pixel(uint32_t *p,unsigned x,unsigned y,bool red)
{
    uint32_t want=red?0xffff0000u:0xffffffffu,got=p[y*160+x];
    if(got!=want)fprintf(stderr,"pixel(%u,%u) got=%08x want=%08x\n",x,y,got,want);
    CHECK(got==want);
}
static void destroy(State *s,size_t baseline)
{
    if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));
    s->view=NULL;s->script=NULL;s->document=NULL;CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend,true);render(s,pixels);
    pixel(pixels,20,20,true);pixel(pixels,70,20,true);pixel(pixels,45,20,false);
    evaluate(s,"function check(v,m){if(!v)throw Error(m)}var clip=document.getElementById('clip'),shape=document.getElementById('shape'),left=document.getElementById('left'),inner=document.getElementById('inner');"
        "check(CSS.supports('clip-path','url(#clip)'),'support');"
        "var before=document.getElementById('root').getBoundingClientRect();"
        "check(before.width===160&&before.height===100,'unclipped geometry');");
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned i=0;i<100;++i){
        evaluate(s,"left.setAttribute('x','20');");render(s,pixels);pixel(pixels,15,20,false);pixel(pixels,45,20,true);
        evaluate(s,"left.setAttribute('x','10');");render(s,pixels);pixel(pixels,15,20,true);pixel(pixels,45,20,false);
        /* Settle QuickJS GC and STC shape_trans cache (same contract as
         * svg_scene_test/svg_input_test) so strict byte equality catches any
         * upward growth without false positives from startup STC evictions. */
        aster_script_collect(s->script);
        GfxCounts cur_gfx=gfx_counts(s->view->graphics);
        if(i==2){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur_gfx;}
        else if(i>2){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur_gfx,stable_gfx));}
    }
    evaluate(s,"inner.setAttribute('width','50');");render(s,pixels);pixel(pixels,20,20,true);pixel(pixels,70,20,false);
    evaluate(s,"clip.setAttribute('id','renamed');");render(s,pixels);pixel(pixels,150,90,true);
    evaluate(s,"clip.setAttribute('id','clip');clip.style.transform='translate(10px,5px)';");render(s,pixels);pixel(pixels,15,20,false);pixel(pixels,45,20,true);
    evaluate(s,"clip.style.transform='none';clip.setAttribute('display','none');");render(s,pixels);pixel(pixels,20,20,true);pixel(pixels,70,20,false);
    evaluate(s,"inner.remove();");render(s,pixels);for(unsigned i=0;i<160*100;++i)CHECK(pixels[i]==0xffffffff);
    evaluate(s,"clip.removeAttribute('clip-path');");render(s,pixels);pixel(pixels,20,20,true);pixel(pixels,70,20,true);
    evaluate(s,"left.remove();");render(s,pixels);pixel(pixels,20,20,false);pixel(pixels,70,20,true);
    evaluate(s,"clip.appendChild(left);clip.setAttribute('clip-path','url(#clip)');");render(s,pixels);pixel(pixels,20,20,true);pixel(pixels,70,20,true);
    evaluate(s,"clip.remove();");render(s,pixels);pixel(pixels,150,90,true);
    evaluate(s,"var after=document.getElementById('root').getBoundingClientRect();check(after.width===before.width&&after.height===before.height,'clip must not change geometry');");
    printf("PASS clip JS mutation/references live=%zu peak=%zu\n",aster_memory_stats(s->owner).live_bytes,aster_memory_stats(s->owner).peak_bytes);
    destroy(s,baseline);
    for(unsigned i=0;i<100;++i){create(s,backend,false);render(s,pixels);destroy(s,baseline);}
}
static void inplace_animated(State *s,AsterBackend backend,uint32_t *pixels)
{
    /* Exercise view_svg_repaint_in_place -> aster_draw_clear_children with
     * nested clipPath + evenodd shapes: clip_region DAGs and leaf AsterPaths
     * must be reclaimed on every frame with zero growth. */
    static const char anim_src[]="<!doctype html><style>html,body{margin:0;background:white}"
        "@keyframes pulse{0%{color:#ff0000}50%{color:#0000ff}100%{color:#ff0000}}"
        "svg{display:block;animation:pulse 1s linear infinite}</style>"
        "<svg width=160 height=100><defs>"
        "<clipPath id=inside><rect width=160 height=100 /></clipPath>"
        "<clipPath id=clip clip-path='url(#inside)'>"
        "<rect x=10 y=10 width=30 height=30 />"
        "<path d='M60 10H130V80H60Z M80 30H110V60H80Z' clip-rule=evenodd /></clipPath>"
        "</defs><rect width=160 height=100 fill='currentColor' clip-path='url(#clip)' /></svg>";
    size_t baseline=aster_memory_stats(s->owner).live_bytes;s->now=1;
    create_html(s,backend,true,anim_src,160,100);
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned f=0;f<100;++f){
        s->now+=50000000ULL;render(s,pixels);OK(aster_pump(s->owner,64,NULL));
        CHECK(pixels[45*160+95]==0xffffffffu); /* evenodd hole stays unclipped white */
        CHECK(pixels[20*160+20]!=0xffffffffu); /* clipped rect stays painted */
        CHECK(pixels[20*160+95]!=0xffffffffu); /* outer ring stays painted */
        GfxCounts cur=gfx_counts(s->view->graphics);
        if(f==2){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur;CHECK(cur.clips==6 && cur.paths==8);}
        else if(f>2){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur,stable_gfx));}
    }
    printf("PASS clip in-place animated repaint 100f live=%zu clips=%zu paths=%zu\n",stable,stable_gfx.clips,stable_gfx.paths);
    destroy(s,baseline);
}
static void cycle_and_unsupported(State *s,AsterBackend backend,uint32_t *pixels)
{
    /* Discarded clip trees from cyclic clipPaths or indirect <use> children
     * must not orphan AsterClip/AsterPath objects on repeated repaints. */
    static const char edge_src[]="<!doctype html><style>html,body{margin:0;background:white}"
        "@keyframes pulse{0%{color:#ff0000}50%{color:#008000}100%{color:#ff0000}}"
        "svg{display:block;animation:pulse 1s linear infinite}</style>"
        "<svg width=160 height=100><defs>"
        "<g id=grp><rect width=20 height=20 /></g>"
        "<clipPath id=bad><rect x=10 y=10 width=30 height=30 /><use href='#grp' /></clipPath>"
        "<clipPath id=cyc1 clip-path='url(#cyc2)'><rect x=90 y=15 width=50 height=50 /></clipPath>"
        "<clipPath id=cyc2 clip-path='url(#cyc1)'><circle cx=115 cy=40 r=20 /></clipPath>"
        "</defs>"
        "<rect x=0 y=0 width=70 height=100 fill='currentColor' clip-path='url(#bad)' />"
        "<rect x=80 y=0 width=80 height=100 fill='currentColor' clip-path='url(#cyc1)' /></svg>";
    size_t baseline=aster_memory_stats(s->owner).live_bytes;s->now=1;
    create_html(s,backend,true,edge_src,160,100);
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned f=0;f<50;++f){
        s->now+=50000000ULL;render(s,pixels);OK(aster_pump(s->owner,64,NULL));
        CHECK(pixels[5*160+5]!=0xffffffffu);    /* invalid indirect-use clipPath ignored -> unclipped */
        CHECK(pixels[30*160+115]!=0xffffffffu); /* cyc1 own silhouette preserved */
        CHECK(pixels[5*160+115]==0xffffffffu);  /* outside cyc1 clipped */
        GfxCounts cur=gfx_counts(s->view->graphics);
        if(f==2){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur;CHECK(cur.clips==2 && cur.paths==7);}
        else if(f>2){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur,stable_gfx));}
    }
    printf("PASS clip cycle/unsupported 50f zero orphans live=%zu clips=%zu paths=%zu\n",stable,stable_gfx.clips,stable_gfx.paths);
    destroy(s,baseline);
}
static void cross_svg_damage(State *s,AsterBackend backend,uint32_t *pixels)
{
    /* Removing id from a shared <clipPath> in SVG #1 must damage and repaint
     * referencing SVG #2 under incremental aster_view_render_changes. */
    static const char cross_src[]="<!doctype html><style>html,body{margin:0;background:white}svg{display:block}</style>"
        "<svg width=160 height=20><defs><clipPath id=shared><rect id=box x=16 y=12 width=44 height=44 /></clipPath></defs></svg>"
        "<svg width=160 height=80><rect width=160 height=80 fill=red clip-path='url(#shared)' /></svg>";
    size_t baseline=aster_memory_stats(s->owner).live_bytes;
    create_html(s,backend,true,cross_src,160,100);
    AsterDrawTarget tgt={pixels,160,100,160};AsterPixelRect dmg={0};
    OK(aster_view_render_changes(s->view,tgt,true,&dmg));aster_view_presented(s->view);
    pixel(pixels,30,40,true);pixel(pixels,100,40,false);
    evaluate(s,"var c=document.getElementById('shared');c.removeAttribute('id');");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100);pixel(pixels,100,40,true);
    evaluate(s,"c.setAttribute('id','shared');");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    pixel(pixels,30,40,true);pixel(pixels,100,40,false);
    evaluate(s,"document.getElementById('box').setAttribute('x','80');");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    pixel(pixels,30,40,false);pixel(pixels,100,40,true);
    evaluate(s,"c.remove();");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    pixel(pixels,30,40,true);pixel(pixels,100,40,true);
    puts("PASS cross-SVG clipPath removeAttribute('id')/restore/mutate/remove incremental damage");
    destroy(s,baseline);
}
static void switch_and_remove(State *s,AsterBackend backend,uint32_t *pixels)
{
    static const char page[]="<!doctype html><style>html,body{margin:0;background:white}"
        "@keyframes tint{0%{color:#ff0000}50%{color:#0000ff}100%{color:#ff0000}}"
        "#stage{width:160px;height:100px}svg.anim{display:block;animation:tint 1s linear infinite}</style>"
        "<div id=stage></div>";
    size_t baseline=aster_memory_stats(s->owner).live_bytes;s->now=1;
    create_html(s,backend,true,page,160,100);render(s,pixels);
    evaluate(s,"var stage=document.getElementById('stage');"
        "var icons=["
        "'<svg class=anim width=160 height=100><defs><clipPath id=a><rect x=10 y=10 width=40 height=40 /></clipPath></defs><rect width=160 height=100 fill=currentColor clip-path=\"url(#a)\" /></svg>',"
        "'<svg class=anim width=160 height=100><defs><clipPath id=b clipPathUnits=objectBoundingBox><rect x=0.5 y=0.2 width=0.4 height=0.6 /></clipPath></defs><rect width=160 height=100 fill=currentColor clip-path=\"url(#b)\" /></svg>',"
        "'<svg class=anim width=160 height=100><defs><clipPath id=o><rect width=160 height=100 /></clipPath><clipPath id=c clip-path=\"url(#o)\"><path d=\"M20 20H140V80H20Z M50 35H110V65H50Z\" clip-rule=evenodd /></clipPath></defs><rect width=160 height=100 fill=currentColor clip-path=\"url(#c)\" /></svg>'"
        "];");
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned cyc=0;cyc<30;++cyc){
        char js[64];snprintf(js,sizeof(js),"stage.innerHTML=icons[%u];",cyc%3);evaluate(s,js);
        for(unsigned f=0;f<4;++f){s->now+=100000000ULL;render(s,pixels);OK(aster_pump(s->owner,64,NULL));}
        if(cyc%3==0){CHECK(pixels[25*160+25]!=0xffffffffu && pixels[25*160+110]==0xffffffffu);}
        else if(cyc%3==1){CHECK(pixels[50*160+25]==0xffffffffu && pixels[50*160+110]!=0xffffffffu);}
        else{CHECK(pixels[25*160+80]!=0xffffffffu && pixels[50*160+80]==0xffffffffu);}
        aster_script_collect(s->script);
        if(cyc%3==2){
            GfxCounts cur=gfx_counts(s->view->graphics);
            if(cyc==5){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur;CHECK(cur.clips==5);}
            else if(cyc>5){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur,stable_gfx));}
        }
    }
    evaluate(s,"stage.innerHTML='';");s->now+=100000000ULL;render(s,pixels);OK(aster_pump(s->owner,64,NULL));aster_script_collect(s->script);
    for(unsigned i=0;i<160*100;++i)CHECK(pixels[i]==0xffffffffu);
    GfxCounts after_rm=gfx_counts(s->view->graphics);
    CHECK(after_rm.clips==0);
    CHECK(!s->view->svg_scene || s->view->svg_scene->count==0);
    printf("PASS clip switch/animate/remove 30 cycles stable=%zu post_remove_clips=%zu\n",stable,after_rm.clips);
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
        if(!offset){pixel(pixels,20,20,true);memcpy(expected,pixels,160*100*4);}else CHECK(!memcmp(expected,pixels,160*100*4));
        destroy(s,baseline);
    }
    free(expected);printf("PASS clip %s allocation retries=%zu\n",layout?"layout":"paint",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    s.now=1;s.owner->config.platform.now_ns=clock_ns;s.owner->config.platform.context=&s;
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));uint32_t *pixels=malloc(160*100*4);CHECK(pixels);
    behavior(&s,backend,pixels);inplace_animated(&s,backend,pixels);cycle_and_unsupported(&s,backend,pixels);
    cross_svg_damage(&s,backend,pixels);switch_and_remove(&s,backend,pixels);
    failures(&s,backend,pixels,true);failures(&s,backend,pixels,false);free(pixels);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes && !s.memory.blocks);puts("PASS SVG clip lifecycle");return 0;
}
