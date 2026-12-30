/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main canvas_text_shared_harness_main
#include "canvas_web_test.c"
#undef main
#include "../canvas/font.h"
#include "../canvas/text.h"
#include <math.h>
static void dispose_value(void *context){++*(unsigned *)context;}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    size_t base=aster_memory_stats(a).live_bytes;AsterDocument *doc;OK(aster_document_create(a,&doc));
    Output output={0};AsterScriptConfig sc={.log=log_message,.context=&output,.stack_limit=4*1024*1024};AsterScript *script;OK(aster_script_create(doc,&sc,&script));
    AsterViewConfig vc;aster_view_config_init(&vc);vc.width=128;vc.height=96;vc.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};vc.fonts=&font;vc.font_count=1;AsterView *view;OK(aster_view_create(doc,&vc,&view));
    const char html[]="<!doctype html><canvas id=draw width=96 height=64></canvas>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    eval(script,"var c=document.getElementById('draw'),ctx=c.getContext('2d');");
    /* Fonts declared by the application must be demanded by Canvas alone,
     * including their STORE entries when this same test mounts an .astp. */
#if MCU_OPTIMIZE
    eval(script,"var expectedHomeWidth=48");
#else
    eval(script,"var expectedHomeWidth=40");
#endif
    eval(script,"var fonts=document.createElement('style');fonts.textContent=\"@font-face{font-family:AppTTF;src:url(AsterIcons.ttf)}@font-face{font-family:AppOTF;src:url(AsterIcons.otf)}\";document.head.appendChild(fonts);for(const family of ['AppTTF','AppOTF']){ctx.font='40px '+family;if(ctx.measureText('home').width!==expectedHomeWidth)throw Error('application font demand '+family);ctx.fillText('\\ue000',4,50);if(!ctx.getImageData(24,30,1,1).data[3])throw Error('application icon paint '+family);}");
    CHECK(aster_text_font_count(view->text)==3);
    AsterNode *node=doc->nodes;while(node && !dom_is(node,"canvas"))node=node->all_next;CHECK(node);
    unsigned destroyed=0;CanvasFont *owned;OK(canvas_font_create(a,"native",6,&destroyed,dispose_value,&owned));
    CanvasPaintState state=canvas_paint_state(node->canvas);state.font=owned;OK(canvas_paint_set_state(node->canvas,&state));canvas_font_release(owned);
    OK(canvas_paint_save(node->canvas));CHECK(!destroyed);OK(canvas_paint_reset(node->canvas,96,64));CHECK(destroyed==1 && !canvas_paint_state(node->canvas).font);
    TestMemory foreign_memory={0};Aster *foreign=test_instance(&foreign_memory);
    OK(canvas_font_create(foreign,"foreign",7,&destroyed,dispose_value,&owned));state.font=owned;
    CHECK(canvas_paint_set_state(node->canvas,&state)==ASTER_INVALID);canvas_font_release(owned);CHECK(destroyed==2);OK(aster_destroy(foreign));CHECK(!foreign_memory.bytes);
    eval(script,"ctx.font='24px Test';ctx.textAlign='center';ctx.textBaseline='top';ctx.direction='rtl';ctx.save();ctx.fillText('Agy',60,10);ctx.getImageData(0,0,1,1);");
    OK(aster_node_set_attribute(node,"width","96",2));
    eval(script,"if(ctx.font!=='10px sans-serif'||ctx.textAlign!=='start'||ctx.textBaseline!=='alphabetic'||ctx.direction!=='inherit')throw Error('native text reset');ctx.restore();if(ctx.font!=='10px sans-serif')throw Error('obsolete saved font');");
    /* Each cycle includes a metrics -> context -> canvas -> context cycle.
     * Font/layout family caches warm once; all following live counts are exact. */
    size_t stable=0,nodes=aster_document_node_count(doc);
    for(unsigned i=0;i<101;++i){
        eval(script,"(()=>{const n=document.createElement('canvas');n.width=96;n.height=64;const g=n.getContext('2d');g.font='24px Test';g.save();g.font='12px Test';g.restore();const m=g.measureText('Agy');m.loop=g;g.metrics=m;g.loop=n;n.loop=g;g.fillText('Agy',4,40);g.strokeText('Agy',4,40);g.getImageData(0,0,1,1);})()");
        aster_script_collect(script);if(!i)stable=aster_memory_stats(a).live_bytes;
        CHECK(aster_memory_stats(a).live_bytes==stable);CHECK(aster_document_node_count(doc)==nodes);
    }
    eval(script,"ctx.font='24px Test';ctx.direction='ltr';ctx.fillText('Agy',4,40);var width=ctx.measureText('Agy').width;");
    OK(aster_view_update(view));ViewNode *retained=view->nodes;uint64_t revision=doc->revision;
    CanvasTextRequest request={.text="Agy",.length=3,.max_width=INFINITY,.measure=true};CanvasTextMetrics metrics;
    for(unsigned i=0;i<100;++i)OK(view_canvas_text(view,node,&request,&metrics));
    CHECK(view->nodes==retained && doc->revision==revision && !view->dirty);
    for(unsigned i=0;i<10;++i){OK(aster_view_destroy(view));
        CHECK(!doc->view_canvas_text);
        eval(script,"if(ctx.font!=='24px Test')throw Error('font lost with view');");
        OK(aster_view_create(doc,&vc,&view));
        eval(script,"if(ctx.measureText('Agy').width!==width)throw Error('font changed with view');ctx.fillText('Agy',4,40);ctx.getImageData(0,0,1,1);");
    }
    CHECK(!output.errors);OK(aster_script_destroy(script));OK(aster_document_destroy(doc));CHECK(aster_memory_stats(a).live_bytes==base);
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS application TTF/OTF font demand, native font ownership/reset, foreign rejection, 100 font/metrics GC cycles, measure-only layout reuse, 10 view recreations and final zero allocations");return 0;
}
