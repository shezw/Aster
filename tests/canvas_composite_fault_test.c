/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main canvas_composite_shared_main
#include "canvas_web_test.c"
#undef main
static void quiet(void *p,bool error,const char *text,size_t length)
{(void)text;(void)length;if(error)++*(size_t *)p;}
static void sweep(const char *app,AsterBackend backend,unsigned phase)
{
    size_t positions=1,errors=0;
    for(size_t offset=0;offset<positions;++offset){
        TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,app));size_t base=aster_memory_stats(a).live_bytes;
        AsterDocument *doc;OK(aster_document_create(a,&doc));AsterScript *script;
        AsterScriptConfig sc={.log=quiet,.context=&errors,.stack_limit=4*1024*1024};OK(aster_script_create(doc,&sc,&script));
        AsterViewConfig vc;aster_view_config_init(&vc);vc.width=vc.height=96;vc.backend=backend;
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};vc.fonts=&font;vc.font_count=1;
        AsterView *view;OK(aster_view_create(doc,&vc,&view));
        const char html[]="<!doctype html><canvas id=c width=64 height=64></canvas>";
        AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
        OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
        eval(script,"var c=document.getElementById('c'),g=c.getContext('2d');g.fillStyle='red';g.fillRect(0,0,64,64);g.getImageData(0,0,1,1);var source=document.createElement('canvas');source.width=source.height=2;source.getContext('2d').fillRect(0,0,2,2);var pattern=g.createPattern(source,'repeat');");
        AsterNode *node=doc->nodes;while(node){if(dom_is(node,"canvas")&&aster_node_attribute(node,"id",NULL).length)break;node=node->all_next;}CHECK(node);
        AsterBitmap *old=NULL;OK(canvas_paint_snapshot(node->canvas,&old));
        const char *trigger=phase==0?"g.globalCompositeOperation='copy';g.fillStyle='blue';g.fillRect(16,16,32,32);g.getImageData(0,0,64,64);":
            phase==1?"g.save();g.beginPath();g.arc(32,32,24,0,2*Math.PI);g.clip();g.globalCompositeOperation='source-in';g.fillStyle='blue';g.fillRect(16,16,32,32);g.restore();g.getImageData(0,0,64,64);":
            phase==2?"g.globalCompositeOperation='copy';g.fillStyle=pattern;g.fillRect(16,16,32,32);g.getImageData(0,0,64,64);":
            phase==3?"g.globalCompositeOperation='copy';g.drawImage(c,16,16);g.getImageData(0,0,64,64);":
            phase==4?"g.beginPath();g.rect(8,8,16,16);g.clip();g.globalCompositeOperation='copy';g.globalAlpha=0;g.fillRect(0,0,1,1);g.getImageData(0,0,64,64);":
            "g.beginPath();g.moveTo(0,0);g.lineTo(64,0);g.lineTo(0,64);g.closePath();g.clip();g.globalCompositeOperation='copy';g.fillText('',0,0);g.getImageData(0,0,64,64);";
        size_t begin=memory.calls;memory.fail_at=offset?begin+offset:0;
        AsterStatus status=aster_script_evaluate(script,trigger,strlen(trigger),"composite-fault.js",false);
        bool injected=offset&&memory.calls>=memory.fail_at;memory.fail_at=0;
        if(!offset){positions=memory.calls-begin+2;CHECK(positions>2&&positions<10000);}
        CHECK(status==ASTER_OK||(injected&&status==ASTER_NOMEM));
        for(unsigned i=0;i<64*64;++i)CHECK(aster_bitmap_pixels(old)[i]==UINT32_C(0xffff0000));
        eval(script,"c.width=64;if(g.globalCompositeOperation!=='source-over')throw Error('mode reset');g.fillStyle='blue';g.fillRect(0,0,64,64);g.globalCompositeOperation='destination-out';g.fillRect(16,16,32,32);var q=g.getImageData(0,0,1,1).data;if(q[2]!==255||q[3]!==255||g.getImageData(32,32,1,1).data[3]!==0)throw Error('composite recovery');");
        uint32_t pixels[96*96];OK(aster_view_render(view,(AsterDrawTarget){pixels,96,96,96}));
        aster_bitmap_release(old);OK(aster_script_destroy(script));OK(aster_document_destroy(doc));CHECK(aster_memory_stats(a).live_bytes==base);
        OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
        if(offset&&!injected){CHECK(offset==positions-1);break;}
    }
    printf("backend=%d composite_phase=%u injected_positions=%zu reported_exceptions=%zu\n",backend,phase,positions-2,errors);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);for(unsigned phase=0;phase<6;++phase)sweep(argv[1],(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG)),phase);
    puts("PASS compositing source/mask/pattern/self-copy/transparent source, immutable snapshots and failure recovery");return 0;
}
