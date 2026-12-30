/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main canvas_text_probe_shared_main
#include "canvas_web_test.c"
#undef main
#include "../canvas/text.h"
static double milliseconds(Aster *a)
{return a->config.platform.now_ns(a->config.platform.context)/1000000.;}
static void completed(AsterView *view,AsterNode *node,const CanvasTextRequest *request,CanvasTextMetrics *metrics)
{OK(view_canvas_text(view,node,request,metrics));if(!request->measure)OK(canvas_paint_flush(node->canvas));}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    AsterDocument *doc;OK(aster_document_create(a,&doc));Output output={0};
    AsterScriptConfig sc={.log=log_message,.context=&output,.stack_limit=4*1024*1024};AsterScript *script;
    OK(aster_script_create(doc,&sc,&script));AsterViewConfig vc;aster_view_config_init(&vc);
    vc.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));vc.width=320;vc.height=80;
    AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"},
        {.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"},{.path="NotoSansCJKsc-Regular.otf",.family="CJK"}};
    vc.fonts=fonts;vc.font_count=3;AsterView *view;OK(aster_view_create(doc,&vc,&view));
    const char html[]="<!doctype html><canvas id=c width=320 height=80></canvas>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    eval(script,"var g=document.getElementById('c').getContext('2d');g.font='24px Test,Arabic,CJK';");
    AsterNode *node=doc->nodes;while(node&&!dom_is(node,"canvas"))node=node->all_next;CHECK(node);
    const char *texts[]={"Aster Canvas 123","مرحبا بالعالم","文字绘制测试"};
    for(unsigned language=0;language<3;++language)for(unsigned mode=0;mode<3;++mode){
        CanvasTextRequest request={.text=texts[language],.length=strlen(texts[language]),
            .x=8,.y=48,.max_width=300,.measure=mode==0,.stroke=mode==2};CanvasTextMetrics metrics;
        double start=milliseconds(a);completed(view,node,&request,&metrics);double first=milliseconds(a)-start;
        for(unsigned i=0;i<4;++i)completed(view,node,&request,&metrics);
        size_t calls=memory.calls;start=milliseconds(a);
        for(unsigned i=0;i<500;++i)completed(view,node,&request,&metrics);
        double elapsed=milliseconds(a)-start;AsterMemoryStats stats=aster_memory_stats(a);
        printf("backend=%s language=%s operation=%s iterations=500 first_ms=%.6f mean_ms=%.6f allocations_per_call=%.2f live_bytes=%zu peak_bytes=%zu\n",
            argv[2],(const char*[]){"latin","arabic","cjk"}[language],(const char*[]){"measure","fill","stroke"}[mode],
            first,elapsed/500.,(memory.calls-calls)/500.,stats.live_bytes,stats.peak_bytes);
    }
    CHECK(!output.errors);OK(aster_script_destroy(script));OK(aster_document_destroy(doc));
    OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);return 0;
}
