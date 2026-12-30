/* Aster | Visual viewport events, geometry and physical pixels | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/script.h"
#include "aster/view.h"
#include "test_memory.h"

static void log_error(void *context,bool error,const char *text,size_t length)
{
    if(!error && length==6 && !memcmp(text,"revert",6)){
        AsterView *view=*(AsterView **)context;
        OK(aster_view_resize(view,100,80));
    }
    if(error)fprintf(stderr,"%.*s\n",(int)length,text);
}
static void evaluate(AsterScript *script,const char *source)
{ OK(aster_script_evaluate(script,source,strlen(source),"viewport-test.js",false)); }

static void pump(Aster *owner)
{
    /* Allow a rendering opportunity split across one-callback budgets. */
    for(unsigned i=0;i<12;++i)OK(aster_pump(owner,1,NULL));
}

int main(int argc,char **argv)
{
    CHECK(argc==3);
    TestMemory memory={0};
    Aster *owner=test_instance(&memory);
    OK(aster_mount(owner,argv[1]));
    AsterDocument *document;
    AsterScript *script;
    OK(aster_document_create(owner,&document));
    AsterView *view=NULL;
    AsterScriptConfig javascript={.context=&view,.log=log_error};
#ifdef ASTER_TEST_SANITIZED
    /* ASan-instrumented QuickJS frames exceed the release stack during bootstrap. */
    javascript.stack_limit=4*1024*1024;
#endif
    OK(aster_script_create(document,&javascript,&script));
    AsterViewConfig config;
    aster_view_config_init(&config);
    config.width=128;config.height=96;config.device_pixel_ratio=2;
    config.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    static const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    config.fonts=&font;config.font_count=1;
    OK(aster_view_create(document,&config,&view));
    const char html[]="<!doctype html><style>body{margin:0;background:white;height:600px}"
        "#bar{position:fixed;left:0;top:84px;width:100%;height:12px;background:red}</style><div id=bar></div>";
    AsterHTMLParser *parser;
    OK(aster_html_parser_create(document,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));
    OK(aster_html_parser_destroy(parser));
    evaluate(script,"var vv=visualViewport,bar=document.getElementById('bar'),steps=[];"
        "function check(x,msg){if(!x)throw Error(msg+' '+JSON.stringify(steps));}"
        "function typeError(call){try{call()}catch(e){return e instanceof TypeError}return false}"
        "check(vv===window.visualViewport && vv instanceof VisualViewport && vv instanceof EventTarget,'identity');"
        "check(Object.prototype.toString.call(vv)==='[object VisualViewport]' && typeError(()=>new VisualViewport()),'class');"
        "check(typeError(()=>Object.getOwnPropertyDescriptor(VisualViewport.prototype,'width').get.call({})),'width brand');"
        "check(typeError(()=>Object.getOwnPropertyDescriptor(VisualViewport.prototype,'onresize').get.call(window)),'handler brand');"
        "check(vv.scale===1 && devicePixelRatio===2 && vv.width===128 && vv.height===96,'initial CSS dimensions');"
        "window.onresize=()=>steps.push('window-attribute');"
        "window.addEventListener('resize',()=>steps.push('window-listener'));"
        "vv.onresize=e=>{check(e.target===vv && e.currentTarget===vv && e.isTrusted && !e.bubbles && !e.cancelable,'event');"
        "check(e.composedPath().length===1,'path');steps.push('visual-attribute');"
        "bar.style.top=(vv.height-12)+'px';bar.style.background='green';};"
        "vv.addEventListener('resize',()=>steps.push('visual-listener'));"
        "vv.onscroll=vv.onscrollend=()=>steps.push('unexpected visual scroll');"
        "var saved=Object.getOwnPropertyDescriptor(window,'visualViewport');"
        "window.visualViewport=42;check(window.visualViewport===42 && saved.get.call(window)===vv,'replaceable');");
    OK(aster_view_set_display(view,100,70,2));
    OK(aster_view_set_display(view,100,80,2));
    evaluate(script,"check(vv.width===100 && vv.height===80 && !steps.length,'synchronous metrics');");
    pump(owner);
    evaluate(script,"check(steps.join(',')==='window-attribute,window-listener,visual-attribute,visual-listener','coalesced order');"
        "check(bar.getBoundingClientRect().top===68 && document.elementFromPoint(90,74)===bar,'toolbar hit');steps=[];"
        "window.addEventListener('scroll',()=>steps.push('window scroll'));window.scrollTo(0,120.5);"
        "check(vv.pageTop===scrollY && Math.abs(vv.pageTop-120.5)<0.01 && vv.offsetTop===0,'relative and page offsets');");
    pump(owner);
    evaluate(script,"check(steps.join(',')==='window scroll','viewport did not pan');steps=[];");
    uint32_t *pixels=calloc(200*160,sizeof(*pixels));
    CHECK(pixels);
    OK(aster_view_render(view,(AsterDrawTarget){pixels,200,160,200}));
    for(unsigned y=0;y<160;++y)CHECK(pixels[y*200+180]==(y>=136?0xff008000:0xffffffff));
    free(pixels);
    OK(aster_view_set_display(view,100,80,1));
    pump(owner);
    evaluate(script,"check(!steps.length && vv.scale===1 && devicePixelRatio===1 && vv.width===100,'density only');");
    OK(aster_view_set_display(view,120,90,1));OK(aster_view_set_display(view,100,80,1));
    pump(owner);
    evaluate(script,"check(!steps.length,'no net resize');");
    evaluate(script,"window.addEventListener('resize',()=>console.log('revert'),{once:true});");
    OK(aster_view_resize(view,105,85));
    pump(owner);
    evaluate(script,"check(steps.join(',')==='window-attribute,window-listener,window-attribute,window-listener',"
                    "'host reverted dimensions before visual resize');");
    OK(aster_view_destroy(view));OK(aster_script_destroy(script));OK(aster_document_destroy(document));
    OK(aster_destroy(owner));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS: viewport coordinates, resize order, trusted events, 2x pixels and teardown");
    return 0;
}
