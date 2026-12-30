/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../src/graphics/gfx_internal.h"
#include "../src/svg/scene.h"
#include "aster/script.h"
#include "../src/svg/reference.h"
#include "../src/svg/render.h"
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
static void log_message(void *p,bool error,const char *m,size_t n){(void)p;if(error)fprintf(stderr,"%.*s\n",(int)n,m);}
static void evaluate(State *s,const char *source)
{OK(aster_script_evaluate(s->script,source,strlen(source),"svg-use.js",false));}
static void create(State *s,AsterBackend backend,bool js,const char *source)
{
    OK(aster_document_create(s->owner,&s->document));
    if(js){AsterScriptConfig c={.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s->document,&c,&s->script));}
    AsterHTMLParser *parser=NULL;OK(aster_html_parser_create(s->document,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,source,strlen(source),true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
    config.backend=backend;config.width=160;config.height=100;config.fonts=&font;config.font_count=1;
    OK(aster_view_create(s->document,&config,&s->view));
}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,160,100,160}));}
static void destroy(State *s,size_t baseline)
{
    if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));
    s->document=NULL;s->script=NULL;s->view=NULL;CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
}
static const char source[]="<!doctype html><style>html,body{margin:0;background-color:white}</style>"
    "<svg id=root width=160 height=100><style>.outside .leaf{fill:green}.leaf{fill:currentColor}"
    "#icon:only-child .leaf{stroke:blue;stroke-width:2}</style><defs>"
    "<g class=outside color=green><circle /><g id=icon><rect id=leaf class=leaf x=2 y=2 width=25 height=25 /></g><path /></g>"
    "<symbol id=tile width=10 height=10 viewBox='0 0 10 10' style='display:none!important'><rect width=10 height=10 fill=currentColor /></symbol>"
    "<g id=loop><rect width=8 height=8 fill=red /><use href='#loop' /></g>"
    "</defs><use id=one href='#icon' color=red /><use id=two href='#icon' x=40 color=blue />"
    "<use id=three href='#tile' x=80 y=5 width=30 height=20 color='#008000' />"
    "<use id=cycle href='#loop' x=120 y=5 />"
    "</svg>";
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend,true,source);render(s,pixels);
    CHECK(pixels[10*160+10]==0xffff0000);CHECK(pixels[10*160+50]==0xff0000ff);CHECK(pixels[10*160+2]==0xff0000ff);
    CHECK(pixels[10*160+90]==0xff008000);CHECK(pixels[10*160+82]==0xffffffff);CHECK(pixels[7*160+122]==0xffff0000);
    evaluate(s,"function check(v,m){if(!v)throw Error(m)}var leaf=document.getElementById('leaf'),one=document.getElementById('one'),two=document.getElementById('two'),three=document.getElementById('three');"
        "check(getComputedStyle(leaf).fill==='rgb(0, 128, 0)','source styles are unchanged');"
        "check(one.children.length===0&&two.children.length===0,'no cloned nodes exposed in light DOM');"
        "one.setAttribute('color','#008000');two.setAttribute('x','60');");
    render(s,pixels);CHECK(pixels[10*160+10]==0xff008000);CHECK(pixels[10*160+50]==0xffffffff);CHECK(pixels[10*160+70]==0xff0000ff);
    evaluate(s,"leaf.style.fill='#804020';");render(s,pixels);CHECK(pixels[10*160+10]==0xff804020);CHECK(pixels[10*160+70]==0xff804020);
    evaluate(s,"leaf.style.fill='';one.setAttribute('href','#missing');three.setAttribute('width','0');");render(s,pixels);
    CHECK(pixels[10*160+10]==0xffffffff);CHECK(pixels[10*160+90]==0xffffffff);
    evaluate(s,"one.setAttribute('href','#icon');three.setAttribute('width','30');two.setAttribute('x','40');");
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned i=0;i<100;++i){evaluate(s,"one.setAttribute('color','blue');");render(s,pixels);CHECK(pixels[10*160+10]==0xff0000ff);
        evaluate(s,"one.setAttribute('color','red');");render(s,pixels);CHECK(pixels[10*160+10]==0xffff0000);
        /* Settle QuickJS GC and STC shape_trans cache while enforcing strict
         * byte-exact live_bytes and exact GfxCounts invariance. */
        aster_script_collect(s->script);
        GfxCounts cur_gfx=gfx_counts(s->view->graphics);
        if(i==2){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur_gfx;}
        else if(i>2){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur_gfx,stable_gfx));}}
    /* CSSOM/motion references must describe original nodes, never be replaced
     * by whichever differently sized instance happened to render last. */
    evaluate(s,"one.style.transformBox='fill-box';one.style.transform='translateX(50%)';"
        "check(getComputedStyle(one).transform==='matrix(1, 0, 0, 1, 12.5, 0)','use fill-box geometry');");render(s,pixels);
    CHECK(pixels[10*160+25]==0xffff0000);CHECK(pixels[10*160+10]==0xffffffff);
    printf("PASS use instance painting/mutations backend=%u live=%zu peak=%zu\n",backend,aster_memory_stats(s->owner).live_bytes,aster_memory_stats(s->owner).peak_bytes);
    destroy(s,baseline);
    for(unsigned i=0;i<100;++i){create(s,backend,false,source);render(s,pixels);destroy(s,baseline);}
}
static void cross_svg_and_switch(State *s,AsterBackend backend,uint32_t *pixels)
{
    /* Cross-SVG <use> incremental invalidation across dirty-boundary and
     * out-of-flow containers, non-defs id removal, and wrapper removal. */
    static const char cross_src[]="<!doctype html><style>html,body{margin:0;background:white}svg{display:block}"
        "#holder{position:relative;z-index:1;width:160px;height:20px;display:flow-root}</style>"
        "<div id=holder><svg id=s1 width=160 height=20>"
        "<defs><g id=icon><rect id=leaf width=30 height=30 fill=currentColor /></g></defs>"
        "<g id=wrap><g id=liveg><rect id=liveleaf width=20 height=20 fill='#ff0000' /></g></g>"
        "</svg></div>"
        "<svg id=s2 width=160 height=80>"
        "<use id=u1 href='#icon' x=10 y=10 color='#0000ff' />"
        "<use id=u2 href='#liveg' x=80 y=10 />"
        "</svg>";
    size_t baseline=aster_memory_stats(s->owner).live_bytes;s->now=1;
    create(s,backend,true,cross_src);
    AsterDrawTarget tgt={pixels,160,100,160};AsterPixelRect dmg={0};
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(pixels[40*160+20]==0xff0000ffu && pixels[40*160+90]==0xffff0000u);
    evaluate(s,"document.getElementById('liveg').removeAttribute('id');");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[40*160+90]==0xffffffffu);
    evaluate(s,"document.getElementById('wrap').firstChild.setAttribute('id','liveg');");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[40*160+90]==0xffff0000u);
    evaluate(s,"var w=document.getElementById('wrap');w.removeAttribute('id');w.remove();");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[40*160+90]==0xffffffffu);
    evaluate(s,"window._saved=document.getElementById('holder').innerHTML;document.getElementById('holder').innerHTML='';");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[40*160+20]==0xffffffffu);
    evaluate(s,"document.getElementById('holder').innerHTML=window._saved;");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[40*160+20]==0xff0000ffu);
    destroy(s,baseline);

    /* Out-of-flow overlay removing and reinserting an SVG defining #icon. */
    static const char oof_src[]="<!doctype html><style>html,body{margin:0;background:white}svg{display:block}"
        "#ov{position:absolute;left:0;top:0;width:160px;height:20px;z-index:2}</style>"
        "<div id=ov><svg width=160 height=20><defs><g id=icon><rect width=40 height=40 fill='#0000ff' /></g></defs></svg></div>"
        "<svg width=160 height=80 style='margin-top:20px'><use href='#icon' x=10 y=10 /></svg>";
    s->now=1;create(s,backend,true,oof_src);
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(pixels[40*160+20]==0xff0000ffu);
    evaluate(s,"window._ov=document.getElementById('ov');window._ov.remove();");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[40*160+20]==0xffffffffu);
    evaluate(s,"document.body.appendChild(window._ov);");
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    CHECK(dmg.y+dmg.height>=100 && pixels[40*160+20]==0xff0000ffu);
    destroy(s,baseline);

    /* Repeated dirty-boundary animated <use> switching & complete removal. */
    static const char switch_src[]="<!doctype html><style>html,body{margin:0;background:white}"
        "@keyframes tint{0%{color:#ff0000}50%{color:#0000ff}100%{color:#ff0000}}"
        "#stage{position:relative;z-index:1;width:160px;height:100px;display:flow-root}svg.anim{display:block;animation:tint 1s linear infinite}</style>"
        "<div id=stage></div>";
    s->now=1;create(s,backend,true,switch_src);
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    evaluate(s,"var st=document.getElementById('stage'),v=["
        "'<svg class=anim width=160 height=100><defs><g id=a><rect x=10 y=10 width=40 height=40 fill=currentColor /></g></defs><use href=\"#a\" /><use href=\"#a\" x=60 /></svg>',"
        "'<svg class=anim width=160 height=100><defs><symbol id=b viewBox=\"0 0 10 10\"><path d=\"M0 0H10V10H0Z\" fill=currentColor /></symbol></defs><use href=\"#b\" x=20 y=20 width=60 height=60 /></svg>',"
        "'<svg class=anim width=160 height=100><defs><g id=lp><rect width=20 height=20 fill=currentColor /><use href=\"#lp\" /></g></defs><use href=\"#lp\" x=10 y=10 /></svg>'"
        "];");
    size_t stable=0;GfxCounts stable_gfx={0};
    for(unsigned cyc=0;cyc<30;++cyc){
        char js[64];snprintf(js,sizeof(js),"st.innerHTML=v[%u];",cyc%3u);evaluate(s,js);
        for(unsigned f=0;f<4;++f){
            s->now+=100000000ULL;OK(aster_pump(s->owner,64,NULL));
            OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
        }
        if(cyc%3u==0){CHECK(pixels[25*160+25]!=0xffffffffu && pixels[25*160+85]!=0xffffffffu);}
        else if(cyc%3u==1){CHECK(pixels[40*160+40]!=0xffffffffu && pixels[40*160+10]==0xffffffffu);}
        else{CHECK(pixels[20*160+20]!=0xffffffffu && pixels[20*160+80]==0xffffffffu);}
        aster_script_collect(s->script);
        if(cyc%3u==2){
            GfxCounts cur=gfx_counts(s->view->graphics);
            if(cyc==5){stable=aster_memory_stats(s->owner).live_bytes;stable_gfx=cur;}
            else if(cyc>5){CHECK(aster_memory_stats(s->owner).live_bytes==stable);CHECK(gfx_counts_equal(cur,stable_gfx));}
        }
    }
    evaluate(s,"st.innerHTML='';");s->now+=100000000ULL;OK(aster_pump(s->owner,64,NULL));
    OK(aster_view_render_changes(s->view,tgt,false,&dmg));aster_view_presented(s->view);
    aster_script_collect(s->script);
    for(unsigned i=0;i<160*100;++i)CHECK(pixels[i]==0xffffffffu);
    CHECK(!s->view->svg_scene);
    printf("PASS use cross-SVG dirty-boundary/OOF and 30-cycle switch/remove stable=%zu\n",stable);
    destroy(s,baseline);
}
static void find(SvgReferences *r,const char *url,const char *expected,AsterStatus status)
{
    AsterNode *out=NULL;AsterStatus actual=svg_reference_find(r,(AsterStringView){url,strlen(url)},&out);
    if(actual!=status)fprintf(stderr,"reference %s expected %s got %s\n",url,aster_status_string(status),aster_status_string(actual));
    CHECK(actual==status);if(expected)CHECK(out && !strcmp(aster_node_attribute(out,"id",NULL).data,expected));else CHECK(!out);
}
static void references(State *s,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;
    create(s,backend,false,"<!doctype html><div id=wrong></div><svg><defs><rect id=icon /><rect id='世界' /><rect id='�(�' />"
        "<rect id='a%zz' /><rect id=wrong /><rect id=duplicate fill=red /><rect id=duplicate fill=blue />"
        "</defs><use id=link xlink:href='#icon' /><use id=empty href='' xlink:href='#icon' /></svg>"
        "<template><svg><rect id=inert /></svg></template>");
    CHECK(html_buffer_append(s->owner,&s->document->source_path,"folder/app.html",15));
    SvgReferences refs={.document=s->document};
    const struct {const char *url,*id;AsterStatus status;} cases[]={
        {"#icon","icon",ASTER_OK},{" \n#ic\ton\r ","icon",ASTER_OK},{"#missing",NULL,ASTER_NOT_FOUND},
        {"",NULL,ASTER_NOT_FOUND},{"#",NULL,ASTER_NOT_FOUND},{"app.html#icon","icon",ASTER_OK},
        {"./app.html#icon","icon",ASTER_OK},{"file:///folder/app.html#icon","icon",ASTER_OK},
        {"other.html#icon",NULL,ASTER_UNSUPPORTED},{"https://example.invalid/#icon",NULL,ASTER_UNSUPPORTED},
        {"app.html?q=1#icon",NULL,ASTER_UNSUPPORTED},{"#%E4%B8%96%E7%95%8C","世界",ASTER_OK},
        {"#世界","世界",ASTER_OK},{"#%E2%28%A1","�(�",ASTER_OK},{"#a%zz","a%zz",ASTER_OK},
        {"#wrong",NULL,ASTER_UNSUPPORTED},{"#inert",NULL,ASTER_NOT_FOUND}
    };
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i)find(&refs,cases[i].url,cases[i].id,cases[i].status);
    AsterNode *out=NULL;OK(svg_reference_find(&refs,(AsterStringView){"#duplicate",10},&out));CHECK(!strcmp(aster_node_attribute(out,"fill",NULL).data,"red"));
    AsterNode *last=out->next;OK(aster_node_insert(out->parent,last,out));svg_references_destroy(&refs);refs.document=s->document;
    OK(svg_reference_find(&refs,(AsterStringView){"#duplicate",10},&out));CHECK(!strcmp(aster_node_attribute(out,"fill",NULL).data,"blue"));
    OK(svg_reference_find(&refs,(AsterStringView){"#link",5},&out));CHECK(svg_href(out).length==5);
    OK(svg_reference_find(&refs,(AsterStringView){"#empty",6},&out));CHECK(!svg_href(out).length);svg_references_destroy(&refs);
    size_t allocations=0;
    for(size_t offset=0;offset<=allocations;++offset){refs.document=s->document;size_t start=s->memory.calls;s->memory.fail_at=offset?start+offset:0;
        static const char url[]="./app.html#%69con";AsterStatus status=svg_reference_find(&refs,(AsterStringView){url,sizeof(url)-1},&out);s->memory.fail_at=0;
        if(!offset)allocations=s->memory.calls-start;CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        find(&refs,"./app.html#%69con","icon",ASTER_OK);svg_references_destroy(&refs);
    }
    printf("PASS local references, namespace/duplicate order, UTF-8, %zu allocation retries\n",allocations);destroy(s,baseline);
}
static AsterStatus limit_reference(void *context,AsterNode *node,double width,double height)
{(void)context;(void)node;(void)width;(void)height;return ASTER_OK;}
static void limits(State *s,AsterBackend backend,uint32_t *pixels)
{
    for(unsigned mode=0;mode<2;++mode){size_t baseline=aster_memory_stats(s->owner).live_bytes;HtmlBuffer html={0};
        const char *prefix="<!doctype html><style>html,body{margin:0;background-color:white}</style><svg width=160 height=100><defs>";
        CHECK(html_buffer_append(s->owner,&html,prefix,strlen(prefix)));unsigned count=mode?16:65;
        for(unsigned i=0;i<count;++i){char text[200];int n=snprintf(text,sizeof(text),"<g id='g%u'><use href='#g%u' />%s</g>",i,i+1,mode?"<use href='#g0' />":"");
            /* Exponential reuse without a cycle, so the visited-node bound
             * (not circular-reference rejection) must terminate traversal. */
            if(mode)n=snprintf(text,sizeof(text),"<g id='g%u'><use href='#g%u' /><use href='#g%u' /></g>",i,i+1,i+1);
            CHECK(n>0 && (size_t)n<sizeof(text));CHECK(html_buffer_append(s->owner,&html,text,(size_t)n));}
        char end[220];int n=snprintf(end,sizeof(end),"<rect id='g%u' width=10 height=10 /></defs><use id=start href='#g0' /></svg>",count);
        CHECK(html_buffer_append(s->owner,&html,end,(size_t)n));create(s,backend,false,html_string(&html));html_buffer_free(s->owner,&html);
        AsterStatus layout_status=aster_view_update(s->view);
        CHECK(layout_status==ASTER_LIMIT || layout_status==ASTER_NOMEM);
        SvgReferences refs={.document=s->document};AsterNode *start=NULL;OK(svg_reference_find(&refs,(AsterStringView){"#start",6},&start));svg_references_destroy(&refs);
        /* A retained expanded scene can exhaust the same 8 MiB budget before
         * the traversal counter. Preserve the counter/depth assertion using
         * the same production traversal without retained scene storage. */
        CHECK(svg_measure(s->view->styles,start->parent,160,100,160,100,limit_reference,NULL)==ASTER_LIMIT);
        printf("reference limit mode=%u retained_status=%d unretained_status=LIMIT\n",mode,layout_status);
        OK(aster_node_set_attribute(start,"href","#missing",8));render(s,pixels);CHECK(pixels[10*160+10]==0xffffffff);destroy(s,baseline);
    }
    puts("PASS bounded reference depth/expansion and recovery after rejected traversal");
}
static void failures(State *s,AsterBackend backend,uint32_t *pixels,bool layout)
{
    const char *small="<!doctype html><style>html,body{margin:0;background-color:white}</style><svg width=160 height=100>"
        "<defs><symbol id=tile viewBox='0 0 10 10'><rect width=10 height=10 fill=currentColor /></symbol>"
        "<g id=icon><use href='#tile' width=20 height=20 /></g></defs><use href='#icon' color=red x=5 y=5 /></svg>";
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;uint32_t *expected=malloc(160*100*4);CHECK(expected);
    for(size_t offset=0;offset<=positions;++offset){create(s,backend,false,small);if(!layout)OK(aster_view_update(s->view));
        size_t start=s->memory.calls;s->memory.fail_at=offset?start+offset:0;
        AsterStatus status=layout?aster_view_update(s->view):aster_view_render(s->view,(AsterDrawTarget){pixels,160,100,160});s->memory.fail_at=0;
        if(!offset)positions=s->memory.calls-start;CHECK(status==ASTER_OK || status==ASTER_NOMEM);render(s,pixels);
        if(!offset){CHECK(pixels[10*160+10]==0xffff0000);memcpy(expected,pixels,160*100*4);}else CHECK(!memcmp(expected,pixels,160*100*4));
        destroy(s,baseline);
    }
    free(expected);printf("PASS use %s allocation retries=%zu\n",layout?"layout":"paint",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    s.now=1;s.owner->config.platform.now_ns=clock_ns;s.owner->config.platform.context=&s;
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));uint32_t *pixels=malloc(160*100*4);CHECK(pixels);
    references(&s,backend);behavior(&s,backend,pixels);cross_svg_and_switch(&s,backend,pixels);limits(&s,backend,pixels);failures(&s,backend,pixels,true);failures(&s,backend,pixels,false);free(pixels);
    OK(aster_destroy(s.owner));CHECK(!s.memory.blocks && !s.memory.bytes);puts("PASS SVG use view lifecycle");return 0;
}
