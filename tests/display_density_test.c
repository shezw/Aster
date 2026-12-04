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
int main(int argc,char **argv)
{
    CHECK(argc==3);
    AsterBackend backend=!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG;
    uint32_t *witness[SCALE_COUNT]={0};
    exercise(argv[1],backend,witness,false);exercise(argv[1],backend,witness,true);
    return 0;
}
