/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main canvas_context_shared_main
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
        eval(script,"var c=document.getElementById('c'),g=null;var other=document.createElement('canvas');other.width=other.height=64;var t=other.getContext('2d');");
        AsterNode *node=doc->nodes;while(node&&!dom_is(node,"canvas"))node=node->all_next;
        /* There are two canvas nodes; select the actual source by its id. */
        while(node){if(dom_is(node,"canvas")&&aster_node_attribute(node,"id",NULL).length)break;node=node->all_next;}CHECK(node);
        AsterBitmap *old=NULL;
        if(phase)eval(script,"g=c.getContext('2d',{alpha:false,willReadFrequently:true});");
        if(phase>=2){eval(script,"g.fillStyle='red';g.fillRect(0,0,64,64);g.getImageData(0,0,1,1);");OK(canvas_paint_snapshot(node->canvas,&old));}
        const char *trigger=phase==0?"g=c.getContext('2d',{alpha:false,willReadFrequently:true});if(g.getContextAttributes().alpha)throw Error('opaque creation');":
            phase==1?"t.drawImage(c,0,0);t.fillStyle=t.createPattern(c,'repeat');t.fillRect(0,0,64,64);if(t.getImageData(0,0,1,1).data[3]!==255)throw Error('opaque snapshot');":
            phase==2?"g.save();g.beginPath();g.arc(32,32,24,0,2*Math.PI);g.clip();g.clearRect(0,0,64,64);g.restore();var q=g.getImageData(32,32,1,1).data;if(q[0]!==0||q[3]!==255)throw Error('opaque clear');":
            "var pixels=new ImageData(1,1);pixels.data[0]=251;g.putImageData(pixels,0,0);var q=g.getImageData(0,0,1,1).data;if(q[0]!==251||q[3]!==255)throw Error('opaque put');";
        size_t begin=memory.calls;memory.fail_at=offset?begin+offset:0;
        AsterStatus status=aster_script_evaluate(script,trigger,strlen(trigger),"context-fault.js",false);
        bool injected=offset&&memory.calls>=memory.fail_at;memory.fail_at=0;
        if(!offset){positions=memory.calls-begin+2;CHECK(positions>2&&positions<10000);}
        CHECK(status==ASTER_OK||(injected&&status==ASTER_NOMEM));
        if(!phase && status==ASTER_OK){uint32_t initial[96*96];OK(aster_view_render(view,(AsterDrawTarget){initial,96,96,96}));CHECK(initial[10*96+10]==UINT32_C(0xff000000));}
        if(old)for(unsigned i=0;i<64*64;++i)CHECK(aster_bitmap_pixels(old)[i]==UINT32_C(0xffff0000));
        eval(script,"g=c.getContext('2d',{alpha:false,willReadFrequently:true});c.width=64;if(g.getContextAttributes().alpha)throw Error('options lost');g.fillStyle='rgba(0,0,255,.5)';g.fillRect(0,0,64,64);var q=g.getImageData(0,0,1,1).data;if(q[0]!==0||Math.abs(q[2]-128)>1||q[3]!==255)throw Error('opaque recovery');");
        uint32_t pixels[96*96];OK(aster_view_render(view,(AsterDrawTarget){pixels,96,96,96}));
        aster_bitmap_release(old);OK(aster_script_destroy(script));OK(aster_document_destroy(doc));CHECK(aster_memory_stats(a).live_bytes==base);
        OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
        if(offset&&!injected){CHECK(offset==positions-1);break;}
    }
    printf("backend=%d opaque_phase=%u injected_positions=%zu reported_exceptions=%zu\n",backend,phase,positions-2,errors);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);for(unsigned phase=0;phase<4;++phase)sweep(argv[1],(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG)),phase);
    puts("PASS opaque context options, source snapshot, clipped clear, pixel replacement and failure recovery");return 0;
}
