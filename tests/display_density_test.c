/* Aster | Display density regression | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/script.h"
#include "aster/view.h"
#include "test_memory.h"
#include "text_internal.h"
#include <math.h>

static void js(AsterScript *script,const char *code)
{ OK(aster_script_evaluate(script,code,strlen(code),"density.js",false)); }

static bool has_glyph_size(const AsterText *text,int size)
{
    for(const AsterGlyphCache *glyph=text->cache_first;glyph;glyph=glyph->next)
        if(glyph->size==size)return true;
    return false;
}
static const char page[]="<!doctype html><style>"
    "body{margin:0;font:12px Test}#box{position:absolute;left:10.5px;top:7.25px;width:25%;height:13px;background:red}"
    "#band{position:absolute;top:24px;width:100%;height:10px;background:linear-gradient(40deg,red,blue)}"
    "#tiles{position:absolute;top:57px;width:100%;height:6px;background:linear-gradient(40deg,red 30%,blue 30%)}"
    /* Multiple CSS tiles exercise device-scale cache sampling alongside the
     * single native gradient and the opaque vector band. */
    "#repeat{position:absolute;top:51px;width:100%;height:4px;background-image:linear-gradient(90deg,white,black);background-size:12px 4px;background-repeat:repeat-x}"
    "#label{position:absolute;top:36px;text-shadow:1px 1px 1px #999}@media(min-resolution:192dpi){#box{background:blue}}"
    "</style><div id=box></div><div id=band></div><div id=tiles></div><div id=repeat></div><div id=label>Type</div><canvas id=cv width=3 height=2></canvas>";

static const double scales[]={1,1.25,1.5,1.75,2,2.5,3,4,1.3,1};
enum { SCALE_COUNT=sizeof(scales)/sizeof(*scales) };

static void exercise(const char *app,AsterBackend backend,uint32_t **witness,bool cache)
{
    (void)test_instance;
    TestMemory mem={0};
    AsterConfig platform;aster_config_init(&platform);platform.platform=aster_posix_platform();
    platform.platform.context=&mem;platform.platform.allocate=test_allocate;platform.platform.deallocate=test_free;
    AsterScreenInfo panel={1440,900,1440,860,30};
    if(cache)platform.platform.screen=&panel;
    Aster *a=NULL;platform.platform.device_pixel_ratio=-1;
    CHECK(aster_create(&platform,&a)==ASTER_INVALID && !a);
    platform.platform.device_pixel_ratio=1.25;OK(aster_create(&platform,&a));
    OK(aster_mount(a,app));
    AsterDocument *doc;OK(aster_document_create(a,&doc));
    AsterScript *script;AsterScriptConfig sc={.stack_limit=4*1024*1024};
    OK(aster_script_create(doc,&sc,&script));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    AsterViewConfig cfg;aster_view_config_init(&cfg);
    cfg.backend=backend;
    if(!cache)cfg.compositor_cache_bytes=0;
    cfg.width=97;cfg.height=65;cfg.fonts=&font;cfg.font_count=1;
    AsterView *v;OK(aster_view_create(doc,&cfg,&v));
    js(script,"var display=window.screen, descriptor=Object.getOwnPropertyDescriptor(window,'screen');"
              "if(display!==screen || !(display instanceof Screen) || Object.prototype.toString.call(display)!=='[object Screen]')throw Error('screen identity');"
              "try{new Screen();throw Error('constructed Screen')}catch(e){if(!(e instanceof TypeError))throw e;}"
              "for(const key of ['width','height','availWidth','availHeight','colorDepth','pixelDepth']){"
              "const d=Object.getOwnPropertyDescriptor(Screen.prototype,key);"
              "if(!d?.enumerable || !d.configurable || d.set || Object.hasOwn(display,key))throw Error(key);"
              "try{d.get.call({});throw Error('accepted foreign receiver')}catch(e){if(!(e instanceof TypeError))throw e;}}"
              "screen=123;if(screen!==123 || descriptor.get.call(window)!==display)throw Error('replaceable');"
              "Object.defineProperty(window,'screen',descriptor);"
              "function checkScreen(w,h,aw,ah,depth){if(screen.width!==w || screen.height!==h || "
              "screen.availWidth!==aw || screen.availHeight!==ah || screen.colorDepth!==depth || screen.pixelDepth!==depth)"
              "throw Error('unexpected screen metrics');}");
    js(script,cache?"checkScreen(1440,900,1440,860,30)":"checkScreen(97,65,97,65,24)");
    OK(aster_view_set_display(v,123,76,2));
    js(script,cache?"checkScreen(1440,900,1440,860,30)":"checkScreen(123,76,123,76,24)");
    panel=(AsterScreenInfo){1024,600,1024,576,16};
    OK(aster_view_set_display(v,97,65,1.25));
    js(script,cache?"checkScreen(1024,600,1024,576,16)":"checkScreen(97,65,97,65,24)");
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,page,sizeof(page)-1,true));OK(aster_html_parser_destroy(parser));
    js(script,"var box=document.querySelector('#box'), cv=document.querySelector('#cv'), mq=matchMedia('(resolution >= 2dppx)');"
              "var changes=0;mq.addEventListener('change',()=>changes++);if(devicePixelRatio!==1.25)throw Error('initial density');");
    js(script,"var cssReports=0, deviceReports=0, lastDevice;"
              "new ResizeObserver(()=>cssReports++).observe(box);"
              "new ResizeObserver(es=>{deviceReports++;lastDevice=es[0].devicePixelContentBoxSize[0].inlineSize;})"
              ".observe(box,{box:'device-pixel-content-box'});");
    unsigned changes=0;bool last=false;
    for(size_t i=0;i<sizeof(scales)/sizeof(*scales);i++){
        double scale=scales[i];
        OK(aster_view_set_display(v,97,65,scale));
        CHECK(aster_view_set_display(v,97,65,NAN)==ASTER_INVALID);
        CHECK(aster_view_set_display(v,97,65,0)==ASTER_INVALID);
        uint32_t w=(uint32_t)round(97*scale),h=(uint32_t)round(65*scale);
        size_t size=(size_t)w*h*sizeof(uint32_t);
        uint32_t *pixels=calloc(1,size),*reference=calloc(1,size);CHECK(pixels && reference);
        if(last!=(scale>=2))++changes;
        last=scale>=2;
        OK(aster_pump(a,256,NULL));
        char checks[700];
        snprintf(checks,sizeof(checks),"box.style.backgroundColor='';"
            "if(cssReports!==1 || deviceReports!==%zu || lastDevice!==Math.round(24.25*devicePixelRatio) || changes!==%u || devicePixelRatio!==%.12g || innerWidth!==97 || innerHeight!==65 || "
            "mq.matches!==(devicePixelRatio>=2) || !matchMedia('(0.5x < resolution <= 384dpi)').matches || "
            "Math.abs(box.getBoundingClientRect().width-24.25)>.02 || document.elementFromPoint(14,12)!==box || "
            "cv.width!==3 || cv.height!==2)throw Error('density geometry or media');",i+1,changes,scale);
        js(script,checks);
        AsterDrawTarget target={pixels,w,h,w};AsterPixelRect damage;
        uint64_t supplied=aster_view_compositor_stats(v).supplied_pixels;
        OK(aster_view_render_changes(v,target,false,&damage));CHECK(damage.width==w && damage.height==h);
        CHECK(has_glyph_size(a->text,(int)round(12*64*scale)));
        size_t center=(size_t)round(12*scale)*w+(uint32_t)round(14*scale);
        CHECK(pixels[center]==(scale>=2?0xff0000ff:0xffff0000));
        aster_view_presented(v);
        js(script,"box.style.backgroundColor='lime'");
        OK(aster_view_render_changes(v,target,false,&damage));
        CHECK(damage.width && damage.width<w && damage.height<h && pixels[center]==0xff00ff00);
        OK(aster_view_render(v,(AsterDrawTarget){reference,w,h,w}));
        CHECK(!memcmp(pixels,reference,size));
        if(cache){
            CHECK(aster_view_compositor_stats(v).supplied_pixels>supplied);
            CHECK(!memcmp(pixels,witness[i],size));
            free(witness[i]);
        }else{
            witness[i]=malloc(size);CHECK(witness[i]);memcpy(witness[i],pixels,size);
        }
        aster_view_presented(v);free(reference);free(pixels);
    }
    OK(aster_view_destroy(v));OK(aster_script_destroy(script));OK(aster_document_destroy(doc));OK(aster_destroy(a));
    CHECK(!mem.blocks && !mem.bytes);
}
static void render_once(const char *app,AsterBackend backend,uint32_t lw,uint32_t lh,double scale,
                        size_t budget,const char *html,uint32_t **out_pixels,AsterCompositorStats *out_stats)
{
    TestMemory mem={0};
    AsterConfig platform;aster_config_init(&platform);platform.platform=aster_posix_platform();
    platform.platform.context=&mem;platform.platform.allocate=test_allocate;platform.platform.deallocate=test_free;
    platform.platform.device_pixel_ratio=scale;
    Aster *a=NULL;OK(aster_create(&platform,&a));OK(aster_mount(a,app));
    AsterDocument *doc;OK(aster_document_create(a,&doc));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    AsterViewConfig cfg;aster_view_config_init(&cfg);
    cfg.backend=backend;cfg.width=lw;cfg.height=lh;cfg.device_pixel_ratio=scale;
    cfg.compositor_cache_bytes=budget;cfg.fonts=&font;cfg.font_count=1;
    AsterView *v;OK(aster_view_create(doc,&cfg,&v));
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,strlen(html),true));OK(aster_html_parser_destroy(parser));
    OK(aster_pump(a,256,NULL));
    uint32_t pw=(uint32_t)round(lw*scale),ph=(uint32_t)round(lh*scale);
    uint32_t *pix=calloc((size_t)pw*ph,sizeof(uint32_t));CHECK(pix);
    AsterPixelRect dmg;
    OK(aster_view_render_changes(v,(AsterDrawTarget){pix,pw,ph,pw},false,&dmg));
    if(out_stats)*out_stats=aster_view_compositor_stats(v);
    *out_pixels=pix;
    OK(aster_view_destroy(v));OK(aster_document_destroy(doc));OK(aster_destroy(a));
    CHECK(!mem.blocks && !mem.bytes);
}

static void density_cache_and_gradient_parity(const char *app,AsterBackend backend)
{
    /* 1. Repeating tiled gradients at fractional DPR match continuous raster
     *    output with zero tile-boundary seams or edge snapping. */
    static const char *const tile_bgs[]={
        "background-image:linear-gradient(90deg,white,black);background-size:12px 8px;background-repeat:repeat-x",
        "background-image:linear-gradient(90deg,rgba(255,0,0,.5),rgba(0,0,255,.5));background-size:12px 8px;background-repeat:repeat-x",
        "background-image:radial-gradient(circle,red,blue);background-size:12px 12px;background-repeat:repeat-x",
        "background-image:linear-gradient(45deg,red,blue);background-size:12px 12px;background-repeat:repeat-x",
    };
    static const double frac_dprs[]={1.25,1.3,1.5,1.75};
    for(size_t bi=0;bi<sizeof(tile_bgs)/sizeof(*tile_bgs);++bi){
        char h_short[512],h_long[512];
        snprintf(h_short,sizeof(h_short),
            "<!doctype html><style>body{margin:0;background:#0f0}#d{position:absolute;left:0;top:10px;width:97px;height:12px;%s}</style><div id=d></div>",
            tile_bgs[bi]);
        snprintf(h_long,sizeof(h_long),
            "<!doctype html><style>body{margin:0;background:#0f0}#d{position:absolute;left:0;top:10px;width:180px;height:12px;%s}</style><div id=d></div>",
            tile_bgs[bi]);
        for(size_t si=0;si<sizeof(frac_dprs)/sizeof(*frac_dprs);++si){
            double sc=frac_dprs[si];
            uint32_t *ps=NULL,*pl=NULL;
            AsterCompositorStats ss={0};
            render_once(app,backend,110,32,sc,ASTER_VIEW_CACHE_AUTO,h_short,&ps,&ss);
            render_once(app,backend,190,32,sc,ASTER_VIEW_CACHE_AUTO,h_long,&pl,NULL);
            CHECK(ss.supplied_pixels>0);
            uint32_t ws=(uint32_t)round(110*sc),wl=(uint32_t)round(190*sc),h=(uint32_t)round(32*sc);
            uint32_t cw=(uint32_t)floor(95*sc);
            for(uint32_t y=0;y<h;++y)
                CHECK(!memcmp(ps+(size_t)y*ws,pl+(size_t)y*wl,cw*sizeof(uint32_t)));
            free(ps);free(pl);
        }
    }

    /* 2. Genuine 1px border-spill on a box-sized gradient keeps the native fast
     *    path at integer DPR while remaining seam-free at fractional DPR. */
    static const char border_spill[]="<!doctype html><style>body{margin:0;background:#0f0}"
        "#b{position:absolute;left:10px;top:10px;width:48px;height:24px;border:1px solid rgba(0,0,0,.01);"
        "box-sizing:border-box;background-image:linear-gradient(180deg,white,black);background-repeat:repeat}</style><div id=b></div>";
    {
        uint32_t *p1=NULL,*p2=NULL,*p13=NULL,*p13_ref=NULL;
        AsterCompositorStats s1={0},s2={0},s13={0};
        render_once(app,backend,80,48,1.0,ASTER_VIEW_CACHE_AUTO,border_spill,&p1,&s1);
        render_once(app,backend,80,48,2.0,ASTER_VIEW_CACHE_AUTO,border_spill,&p2,&s2);
        render_once(app,backend,80,48,1.3,ASTER_VIEW_CACHE_AUTO,border_spill,&p13,&s13);
        render_once(app,backend,80,48,1.3,0,border_spill,&p13_ref,NULL);
        CHECK(s1.supplied_pixels==0 && s2.supplied_pixels==0);
        CHECK(s13.supplied_pixels>0);
        uint32_t w13=(uint32_t)round(80*1.3),h13=(uint32_t)round(48*1.3);
        CHECK(!memcmp(p13,p13_ref,(size_t)w13*h13*sizeof(uint32_t)));
        free(p1);free(p2);free(p13);free(p13_ref);
    }

    /* 3. CSS transform:scale / rotate gradients stay sharp and match budget=0. */
    static const char *const scaled_pages[]={
        "<!doctype html><style>body{margin:0}#s{transform:scale(2);transform-origin:0 0;width:80px;height:80px;background:linear-gradient(40deg,red,blue)}</style><div id=s></div>",
        "<!doctype html><style>body{margin:0}#s{transform:scale(2);transform-origin:0 0;width:80px;height:80px;background:radial-gradient(circle,red,yellow,blue)}</style><div id=s></div>",
        "<!doctype html><style>body{margin:0}#s{margin:24px;transform:rotate(18deg);width:72px;height:72px;background:linear-gradient(40deg,red,blue)}</style><div id=s></div>",
    };
    for(size_t i=0;i<sizeof(scaled_pages)/sizeof(*scaled_pages);++i){
        uint32_t *pc=NULL,*p0=NULL;
        render_once(app,backend,170,170,1.5,ASTER_VIEW_CACHE_AUTO,scaled_pages[i],&pc,NULL);
        render_once(app,backend,170,170,1.5,0,scaled_pages[i],&p0,NULL);
        uint32_t pw=(uint32_t)round(170*1.5),ph=(uint32_t)round(170*1.5);
        CHECK(!memcmp(pc,p0,(size_t)pw*ph*sizeof(uint32_t)));
        free(pc);free(p0);
    }

    /* 4. Fractional DPR ViewRasterTile cache hits cleanly on partial repaint
     *    (zero re-rasterization and zero evictions under sufficient budget). */
    static const char hit_page[]="<!doctype html><style>body{margin:0}"
        "#bg{position:absolute;left:0;top:0;width:160px;height:40px;"
        "background-image:linear-gradient(90deg,rgba(255,0,0,.5),blue);background-size:12px 10px;background-repeat:repeat}"
        "#dot{position:absolute;left:37px;top:13px;width:14px;height:14px;background:green}"
        "</style><div id=bg></div><div id=dot></div>";
    static const double hit_dprs[]={1.0,1.25,1.3,1.5,1.75,2.0};
    for(size_t i=0;i<sizeof(hit_dprs)/sizeof(*hit_dprs);++i){
        double sc=hit_dprs[i];
        TestMemory mem={0};
        AsterConfig platform;aster_config_init(&platform);platform.platform=aster_posix_platform();
        platform.platform.context=&mem;platform.platform.allocate=test_allocate;platform.platform.deallocate=test_free;
        platform.platform.device_pixel_ratio=sc;
        Aster *a=NULL;OK(aster_create(&platform,&a));OK(aster_mount(a,app));
        AsterDocument *doc;OK(aster_document_create(a,&doc));
        AsterScript *script;AsterScriptConfig scc={.stack_limit=4*1024*1024};OK(aster_script_create(doc,&scc,&script));
        AsterViewConfig cfg;aster_view_config_init(&cfg);
        cfg.backend=backend;cfg.width=160;cfg.height=40;cfg.device_pixel_ratio=sc;
        cfg.compositor_cache_bytes=256*1024;
        AsterView *v;OK(aster_view_create(doc,&cfg,&v));
        AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
        OK(aster_html_parser_feed(parser,hit_page,sizeof(hit_page)-1,true));OK(aster_html_parser_destroy(parser));
        OK(aster_pump(a,256,NULL));
        uint32_t pw=(uint32_t)round(160*sc),ph=(uint32_t)round(40*sc);
        size_t bytes=(size_t)pw*ph*sizeof(uint32_t);
        uint32_t *pix=calloc(1,bytes),*ref=calloc(1,bytes);CHECK(pix && ref);
        AsterPixelRect dmg;
        OK(aster_view_render_changes(v,(AsterDrawTarget){pix,pw,ph,pw},false,&dmg));
        AsterCompositorStats s1=aster_view_compositor_stats(v);
        CHECK(s1.supplied_pixels>0 && s1.evictions==0);
        aster_view_presented(v);
        js(script,"document.getElementById('dot').style.backgroundColor='yellow'");
        OK(aster_pump(a,256,NULL));
        OK(aster_view_render_changes(v,(AsterDrawTarget){pix,pw,ph,pw},false,&dmg));
        AsterCompositorStats s2=aster_view_compositor_stats(v);
        CHECK(s2.supplied_pixels>s1.supplied_pixels);
        CHECK(s2.rasterized_pixels==s1.rasterized_pixels);
        CHECK(s2.evictions==0);
        OK(aster_view_render(v,(AsterDrawTarget){ref,pw,ph,pw}));
        CHECK(!memcmp(pix,ref,bytes));
        aster_view_presented(v);
        free(pix);free(ref);
        OK(aster_view_destroy(v));OK(aster_script_destroy(script));OK(aster_document_destroy(doc));OK(aster_destroy(a));
        CHECK(!mem.blocks && !mem.bytes);
    }

    /* 5. Density round-trip with scrolling, gradients, repeat, shadows, and
     *    native controls: immediate cache invalidation and zero stale pixels. */
    static const char rt_page[]="<!doctype html><style>body{margin:0;font:12px Test}"
        "#sc{position:absolute;left:0;top:0;width:160px;height:100px;overflow:auto;background:#eef}"
        "#tile{height:18px;background-image:linear-gradient(90deg,white,black);background-size:12px 8px;background-repeat:repeat}"
        "#ctrl{padding:4px;display:flex;gap:4px;align-items:center}"
        "button{border-radius:6px;box-shadow:0 2px 4px rgba(0,0,0,.3);text-shadow:1px 1px 1px #aaa}"
        "#tall{height:180px;background:repeating-linear-gradient(45deg,#ddd,#ddd 6px,#bbb 6px,#bbb 12px)}"
        "</style><div id=sc><div id=tile></div><div id=ctrl><button>Go</button><input type=text value='Hi' size=4><input type=checkbox checked></div><div id=tall></div></div>";
    static const double rt_seq[]={1.0,1.3,2.0,1.5,2.5,1.0};
    static const int rt_scroll[]={0,11,23,7,17,0};
    {
        TestMemory mem={0};
        AsterConfig platform;aster_config_init(&platform);platform.platform=aster_posix_platform();
        platform.platform.context=&mem;platform.platform.allocate=test_allocate;platform.platform.deallocate=test_free;
        platform.platform.device_pixel_ratio=1.0;
        Aster *a=NULL;OK(aster_create(&platform,&a));OK(aster_mount(a,app));
        AsterDocument *doc;OK(aster_document_create(a,&doc));
        AsterScript *script;AsterScriptConfig scc={.stack_limit=4*1024*1024};OK(aster_script_create(doc,&scc,&script));
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
        AsterViewConfig cfg;aster_view_config_init(&cfg);
        cfg.backend=backend;cfg.width=160;cfg.height=100;cfg.device_pixel_ratio=1.0;
        cfg.compositor_cache_bytes=256*1024;cfg.fonts=&font;cfg.font_count=1;
        AsterView *v;OK(aster_view_create(doc,&cfg,&v));
        AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
        OK(aster_html_parser_feed(parser,rt_page,sizeof(rt_page)-1,true));OK(aster_html_parser_destroy(parser));
        uint32_t *first_1x=NULL;
        for(size_t i=0;i<sizeof(rt_seq)/sizeof(*rt_seq);++i){
            double sc=rt_seq[i];
            OK(aster_view_set_display(v,160,100,sc));
            if(i>0)CHECK(aster_view_compositor_stats(v).live_bytes==0);
            char code[64];snprintf(code,sizeof(code),"document.getElementById('sc').scrollTop=%d",rt_scroll[i]);
            js(script,code);
            OK(aster_pump(a,256,NULL));
            uint32_t pw=(uint32_t)round(160*sc),ph=(uint32_t)round(100*sc);
            size_t bytes=(size_t)pw*ph*sizeof(uint32_t);
            uint32_t *pix=calloc(1,bytes),*ref=calloc(1,bytes);CHECK(pix && ref);
            AsterPixelRect dmg;
            OK(aster_view_render_changes(v,(AsterDrawTarget){pix,pw,ph,pw},false,&dmg));
            OK(aster_view_render(v,(AsterDrawTarget){ref,pw,ph,pw}));
            CHECK(!memcmp(pix,ref,bytes));
            if(i==0){first_1x=malloc(bytes);CHECK(first_1x);memcpy(first_1x,pix,bytes);}
            else if(i+1==sizeof(rt_seq)/sizeof(*rt_seq))CHECK(!memcmp(pix,first_1x,bytes));
            aster_view_presented(v);
            free(pix);free(ref);
        }
        free(first_1x);
        OK(aster_view_destroy(v));OK(aster_script_destroy(script));OK(aster_document_destroy(doc));OK(aster_destroy(a));
        CHECK(!mem.blocks && !mem.bytes);
    }
}

int main(int argc,char **argv)
{
    CHECK(argc==3);
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    uint32_t *witness[SCALE_COUNT]={0};
    exercise(argv[1],backend,witness,false);exercise(argv[1],backend,witness,true);
    density_cache_and_gradient_parity(argv[1],backend);
    return 0;
}
