/* Aster | Damage and retained CPU composition | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "aster/script.h"
#include "../src/dom/image_resource.h"
#include "test_memory.h"

enum { WIDTH=320, HEIGHT=240, FRAMES=7, PIXELS=WIDTH*HEIGHT };
static uint64_t clock_time;
static uint64_t clock_ns(void *opaque){(void)opaque;return clock_time;}
typedef struct {
    const char *name,*css,*inner,*sibling,*change;
    bool pointer,two,large;
} Scene;
static const Scene scenes[]={
    {.name="hover",.css="#item:hover{transform:translateX(8px)}",.pointer=true},
    {.name="focus",.css="#item:focus{transform:translateX(8px)}",.change="item.focus()"},
    {.name="class transform",.css="#item.go{transform:translateX(8px)}",.change="item.className='go'"},
    {.name="inline transform",.change="item.style.transform='translateX(8px)'"},
    {.name="opacity",.change="item.style.opacity='.5'"},
    {.name="keyframes",.css="@keyframes move{from{transform:translateX(0px)}to{transform:translateX(8px)}}#item.go{animation:move 180ms linear forwards}",.change="item.className='go'"},
    {.name="pseudo",.css="#item::before{content:'x';display:block;width:6px;background:blue}#item:hover::before{transform:translateX(8px)}",.pointer=true},
#if SVG_ENABLE
    {.name="SVG fill",.inner="<svg width=20 height=20><rect id=icon width=18 height=18 fill=red /></svg>",.change="document.getElementById('icon').setAttribute('fill','blue')"},
    {.name="SVG referenced across viewports",.inner="<svg width=24 height=24><rect id=shape width=20 height=20 fill=red /></svg>",
     .sibling="<svg style='position:absolute;left:253px;top:166px' width=24 height=24><use href='#shape' /></svg>",
     .change="document.getElementById('shape').setAttribute('fill','blue')",.two=true},
#endif
    {.name="shadow",.css="#item{box-shadow:3px 6px 3px black}",.change="item.style.boxShadow='-18px -9px 4px blue'"},
    {.name="text shadow",.inner="Ink",.css="#item{text-shadow:2px 2px 2px #600}",.change="item.style.textShadow='-12px 4px 3px blue'"},
    {.name="distant filter",.sibling="<div style='position:absolute;left:235px;top:170px;width:26px;height:26px;background:red;filter:blur(3px)'></div>",.change="item.style.backgroundColor='green'"},
    {.name="overlapping filter",.css="#item{filter:drop-shadow(12px 4px 3px red)}",.change="item.style.backgroundColor='green'"},
    {.name="overlapping backdrop",.sibling="<div style='position:absolute;left:108px;top:68px;width:60px;height:42px;backdrop-filter:blur(3px)'></div>",.change="item.style.backgroundColor='green'"},
    {.name="independent boxes",.sibling="<div id=other style='position:absolute;left:257px;top:188px;width:20px;height:20px;background:red'></div>",.change="item.style.backgroundColor='green';document.getElementById('other').style.backgroundColor='blue'",.two=true},
    {.name="isolated group",.css="#item{transition:opacity 250ms linear}#item.go{opacity:.15}#item i{display:block;width:20px;height:14px;background:rgba(0,0,255,.7)}",.inner="<i></i><i style='margin-top:-4px;background:red'></i>",.change="item.className='go'"},
    {.name="two groups",.css="#item,#other{transition:opacity 250ms linear}#item.go,#other.go{opacity:.2}i{display:block;width:12px;height:12px;background:red}",
     .inner="<i></i>",.sibling="<div id=other style='position:absolute;left:202px;top:145px;width:52px;height:28px;background:blue'><i></i></div>",
     .change="item.className='go';document.getElementById('other').className='go'"},
    {.name="integer slide",.css="#item{transition:transform 250ms linear;background-image:linear-gradient(red,blue)}#item.go{transform:translateX(20px)}i{display:block;width:16px;height:16px;background:red}",
     .inner="<i></i>",.change="item.className='go'"},
    {.name="synchronous style read",.css="#item.go{transform:translateX(8px)}",
     .change="item.className='go';if(getComputedStyle(item).transform==='none')throw Error('stale transform')"},
    {.name="oversize isolated group",.css="#item{left:297px;width:600px;height:18px;transition:opacity 250ms linear}#item.go{opacity:.15}i{display:block;width:500px;height:14px;background:rgba(0,0,255,.7)}",
     .inner="<i></i>",.change="item.className='go'"},
    {.name="crossing strips",.css="#item{left:10px;width:260px;top:102px;height:8px}#other{position:absolute;left:140px;top:12px;width:8px;height:206px;background:red}",
     .sibling="<div id=other></div>",.change="item.style.backgroundColor='green';document.getElementById('other').style.backgroundColor='blue'"},
    {.name="native brush",.css="#item{background-image:linear-gradient(40deg,red,blue)}#item.go{opacity:.4}",.change="item.className='go'"},
    {.name="native bands",.css="#item{background-image:linear-gradient(40deg,red 30%,blue 30%)}#item.go{opacity:.4}",.change="item.className='go'"},
    {.name="raster tiles",.css="#item{background-image:linear-gradient(40deg,rgba(255,0,0,.5) 30%,blue 30%)}#item.go{opacity:.4}",.change="item.className='go'"},
    {.name="layout change",.css="#item.go{width:140px;height:18px}",.change="item.className='go'",.large=true}
};
static void script_log(void *context,bool error,const char *message,size_t length)
{
    (void)context;
    if(error)fprintf(stderr,"%.*s\n",(int)length,message);
}
static void eval(AsterScript *js,const char *code)
{
    AsterStatus s=aster_script_evaluate(js,code,strlen(code),"compositor-test.js",false);
    if(s!=ASTER_OK)fprintf(stderr,"script failed: %s\n",code);
    OK(s);
}
static void run(const Scene *scene,AsterBackend backend,const char *app,size_t budget,bool evict,uint32_t *reference)
{
    TestMemory m={0};Aster *owner=test_instance(&m);owner->config.platform.now_ns=clock_ns;clock_time=1;
    OK(aster_mount(owner,app));AsterDocument *doc;OK(aster_document_create(owner,&doc));
    AsterScript *js;AsterScriptConfig sc={.stack_limit=4*1024*1024};OK(aster_script_create(doc,&sc,&js));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.width=WIDTH;c.height=HEIGHT;c.backend=backend;c.fonts=&font;c.font_count=1;c.compositor_cache_bytes=budget;
    AsterView *v;OK(aster_view_create(doc,&c,&v));
    char html[2400];int length=snprintf(html,sizeof(html),"<!doctype html><style>body{margin:0;font:16px Test}#item{position:absolute;left:80px;top:60px;width:64px;height:40px;background:#aaa}%s</style><div id=item tabindex=0>%s</div>%s",
        scene->css?scene->css:"",scene->inner?scene->inner:"",scene->sibling?scene->sibling:"");
    CHECK(length>0 && (size_t)length<sizeof(html));AsterHTMLParser *parser;
    OK(aster_html_parser_create(doc,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,html,(size_t)length,true));OK(aster_html_parser_destroy(parser));
    eval(js,"var item=document.getElementById('item')");
    uint32_t *pixels=calloc(PIXELS,sizeof(*pixels));CHECK(pixels);
    for(unsigned i=0;i<FRAMES;++i){
        clock_time+=50000000;
        if(i==1 && scene->pointer){AsterInput e={.type=ASTER_POINTER_MOVE,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.x=95,.y=75};OK(aster_input_post(owner,&e));}
        if(i==1 && scene->change)eval(js,scene->change);
        if(i==4 && !strcmp(scene->name,"isolated group"))eval(js,"item.firstChild.style.backgroundColor='green'");
        if(i==3 && evict){
            if(aster_view_compositor_stats(v).live_bytes){
                AsterMemoryStats m=aster_memory_stats(owner);
                /* The allocation header forces reclamation at the instance cap. */
                void *work=aster_allocate(owner,m.limit_bytes-m.live_bytes-m.reserved_bytes);
                CHECK(work);aster_free(owner,work);
                CHECK(!aster_view_compositor_stats(v).live_bytes);
            }else view_compositor_trim(v);
        }
        OK(aster_pump(owner,512,NULL));AsterPixelRect dirty;
        OK(aster_view_render_changes(v,(AsterDrawTarget){pixels,WIDTH,HEIGHT,WIDTH},!budget||!i,&dirty));
        if(i<2 && !strcmp(scene->name,"SVG referenced across viewports")){
            uint32_t expected=i?0xff0000ff:0xffff0000;
            CHECK(pixels[68*WIDTH+88]==expected && pixels[174*WIDTH+261]==expected);
        }
        if(!budget)memcpy(reference+i*PIXELS,pixels,PIXELS*4);
        else{
            if(memcmp(reference+i*PIXELS,pixels,PIXELS*4))fprintf(stderr,"pixel mismatch %s frame %u budget %zu\n",scene->name,i,budget);
            CHECK(!memcmp(reference+i*PIXELS,pixels,PIXELS*4));
            if(i && !scene->large)CHECK(dirty.width<WIDTH && dirty.height<HEIGHT);
            if(i==1 && !strcmp(scene->name,"crossing strips")){
                const AsterPixelRect *areas;CHECK(aster_view_present_regions(v,&areas)==2);
                for(unsigned k=0;k<2;++k)CHECK(areas[k].width<=12 || areas[k].height<=12);
            }
            if(i==1 && scene->two){const AsterPixelRect *areas=NULL;CHECK(aster_view_present_regions(v,&areas)==2);
                CHECK(areas[0].width<=66 && areas[1].width<=66);}
        }
        aster_view_presented(v);CHECK(aster_view_present_regions(v,NULL)==0);
    }
    AsterCompositorStats stats=aster_view_compositor_stats(v);CHECK(stats.layer_bytes<=budget && stats.resource_bytes<=budget && stats.peak_bytes<=2*budget);
    if(budget>=65536 && !strcmp(scene->name,"isolated group")){CHECK(stats.group_captures && stats.group_reuses);}
    if(budget==8192 && !strcmp(scene->name,"oversize isolated group"))CHECK(stats.group_captures && stats.group_reuses);
    if(budget>=65536 && !strcmp(scene->name,"two groups"))CHECK(stats.group_captures>=2 && stats.group_reuses>=2);
    if(budget>=65536 && !strcmp(scene->name,"integer slide")){
        if(!stats.group_reuses)fprintf(stderr,"integer motion captures=%llu reuse=%llu\n",(unsigned long long)stats.group_captures,(unsigned long long)stats.group_reuses);
        CHECK(stats.group_reuses);
    }
    if(!strcmp(scene->name,"native brush") || !strcmp(scene->name,"native bands"))CHECK(stats.supplied_pixels==0 && stats.rasterized_pixels==0);
    if(budget>=65536 && !strcmp(scene->name,"raster tiles"))CHECK(stats.supplied_pixels>0);
    free(pixels);OK(aster_view_destroy(v));OK(aster_script_destroy(js));OK(aster_document_destroy(doc));OK(aster_destroy(owner));
    CHECK(!m.bytes && !m.blocks);
}
/* Compare an incrementally repaired moving surface against a freshly rasterized
 * surface at identical fractional transforms, including its final frame. */
static void moving_page(const char *app,AsterBackend backend,uint32_t *reference,bool fresh)
{
    TestMemory memory={0};Aster *owner=test_instance(&memory);
    owner->config.platform.now_ns=clock_ns;clock_time=1;OK(aster_mount(owner,app));
    AsterDocument *doc;AsterScript *js;AsterView *v;OK(aster_document_create(owner,&doc));
    AsterScriptConfig sc={.log=script_log,.stack_limit=4*1024*1024};OK(aster_script_create(doc,&sc,&js));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.width=WIDTH;c.height=HEIGHT;c.backend=backend;c.fonts=&font;c.font_count=1;c.compositor_cache_bytes=512*1024;
    OK(aster_view_create(doc,&c,&v));
    const char html[]="<!doctype html><style>body{margin:0}#stage{width:320px;height:190px;overflow:hidden;transform:scale(.8);transform-origin:0 0}"
        "#page{position:relative;width:320px;height:160px;background:#abc;overflow:hidden;transform:translateX(220px);transition:transform 500ms linear,opacity 500ms linear}"
        "#page.go{transform:translateX(0);opacity:.75}i,b,span{position:absolute}i{left:8px;top:8px;width:45px;height:31px;background:rgba(90,80,220,.6)}"
        "b{left:250px;top:90px;width:50px;height:20px;background:blue}span{left:14px;top:58px;font:16px Test}</style>"
        "<div id=stage><div id=page><i id=badge></i><span id=label>Long title</span><b id=late></b></div></div>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    uint32_t *pix=calloc(PIXELS,4);CHECK(pix);uint64_t repairs=0;
    for(unsigned i=0;i<FRAMES;i++){
        clock_time+=i+1==FRAMES?200000000:90000000;
        if(i==1)eval(js,"var page=document.getElementById('page');page.className='go'");
        if(i==2)eval(js,"document.getElementById('late').style.backgroundColor='lime'");
        if(i==3)eval(js,"document.getElementById('label').textContent='Hi'");
        if(i==4)eval(js,"document.getElementById('badge').remove()");
        OK(aster_pump(owner,512,NULL));if(fresh)view_layers_trim(&v->compositor);
        AsterPixelRect dirty;OK(aster_view_render_changes(v,(AsterDrawTarget){pix,WIDTH,HEIGHT,WIDTH},fresh||!i,&dirty));
        if(fresh)memcpy(reference+i*PIXELS,pix,PIXELS*4);
        else{
            if(memcmp(reference+i*PIXELS,pix,PIXELS*4))fprintf(stderr,"moving surface frame %u\n",i);
            CHECK(!memcmp(reference+i*PIXELS,pix,PIXELS*4));
            AsterCompositorStats st=aster_view_compositor_stats(v);
            if(i==4)CHECK(st.layer_repair_pixels>repairs && st.layer_repair_pixels-repairs<WIDTH*HEIGHT/4);
            if(i>=5)CHECK(st.layer_repair_pixels==repairs);
            repairs=st.layer_repair_pixels;
        }
        aster_view_presented(v);
    }
    if(!fresh)CHECK(aster_view_compositor_stats(v).layer_reuses>0);
    free(pix);OK(aster_view_destroy(v));OK(aster_script_destroy(js));OK(aster_document_destroy(doc));OK(aster_destroy(owner));
    CHECK(!memory.bytes && !memory.blocks);
}
static void image_loaded(DomImageLoad *load,AsterStatus status,void *context)
{
    (void)load;OK(status);++*(unsigned *)context;
}
static void cache_budget(const char *app,AsterBackend backend)
{
    TestMemory memory={0};Aster *owner=test_instance(&memory);OK(aster_mount(owner,app));
    AsterDocument *doc;AsterView *v;OK(aster_document_create(owner,&doc));
    AsterViewConfig config;aster_view_config_init(&config);config.backend=backend;
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};config.fonts=&font;config.font_count=1;
    CHECK(aster_view_config_cache_tier(&config,"129")==ASTER_INVALID);
    OK(aster_view_config_cache_tier(&config,"unlimited"));
    OK(aster_view_create(doc,&config,&v));
    CHECK(v->compositor.limit==aster_memory_stats(owner).limit_bytes);
    OK(aster_view_destroy(v));OK(aster_view_config_cache_tier(&config,"auto"));
    config.width=1280;config.height=720;OK(aster_view_create(doc,&config,&v));
    CHECK(v->compositor.limit==4194304 && v->compositor.resource_limit==v->compositor.limit);
    OK(aster_view_resize(v,240,280));CHECK(v->compositor.limit==262144);
    const char png[]="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=";
    DomImageOptions options={.url={png,sizeof(png)-1}};
    DomImageLoad *load;unsigned calls=0;
    OK(dom_image_load_create(doc,&options,image_loaded,&calls,&load));
    OK(aster_pump(owner,64,NULL));CHECK(calls==1);
    DomImageAsset *asset=dom_image_load_asset(load);CHECK(asset);
    dom_image_load_release(load);CHECK(doc->idle_image_bytes>0 && doc->idle_image_bytes==aster_view_compositor_stats(v).resource_bytes);
    OK(dom_image_load_create(doc,&options,image_loaded,&calls,&load));
    CHECK(!doc->idle_image_bytes && dom_image_load_asset(load)==asset && calls==1);
    OK(aster_pump(owner,64,NULL));CHECK(calls==2);dom_image_load_release(load);
    view_compositor_trim(v);CHECK(!doc->idle_image_bytes && !doc->images);
    OK(aster_view_destroy(v));OK(aster_document_destroy(doc));OK(aster_destroy(owner));CHECK(!memory.bytes && !memory.blocks);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);AsterBackend backend=!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO;
    uint32_t *reference=calloc(PIXELS*FRAMES,4);CHECK(reference);
    for(size_t n=0;n<sizeof(scenes)/sizeof(*scenes);++n){
        run(scenes+n,backend,argv[1],0,false,reference);
        run(scenes+n,backend,argv[1],128*1024,false,reference);
        run(scenes+n,backend,argv[1],128*1024,true,reference);
        run(scenes+n,backend,argv[1],8192,true,reference);
        run(scenes+n,backend,argv[1],512,true,reference);
    }
    cache_budget(argv[1],backend);
    moving_page(argv[1],backend,reference,true);
    moving_page(argv[1],backend,reference,false);
    free(reference);puts("PASS retained/uncached pixels, eviction, layout and regional damage");return 0;
}
