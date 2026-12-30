/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main aster_canvas_web_original_main
#include "canvas_web_test.c"
#undef main
static void quiet_log(void *context,bool error,const char *message,size_t length)
{(void)message;(void)length;if(error)++*(size_t *)context;}
static void fault_phase(const char *app,AsterBackend backend,unsigned phase)
{
    size_t reached=0,errors=0;
    for(size_t offset=0,positions=1;offset<positions;++offset){
        TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,app));size_t baseline=aster_memory_stats(a).live_bytes;
        AsterDocument *doc;OK(aster_document_create(a,&doc));AsterScript *script;
        AsterScriptConfig sc={.log=quiet_log,.context=&errors,.stack_limit=4*1024*1024};OK(aster_script_create(doc,&sc,&script));
        AsterViewConfig vc;aster_view_config_init(&vc);vc.width=vc.height=96;vc.backend=backend;
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};vc.fonts=&font;vc.font_count=1;AsterView *view;OK(aster_view_create(doc,&vc,&view));
        const char html[]="<!doctype html><canvas id=c width=64 height=64></canvas>";
        AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
        eval(script,"var c=document.getElementById('c'),ctx=null;");AsterBitmap *old=NULL;AsterNode *node=doc->nodes;
        while(node && !dom_is(node,"canvas"))node=node->all_next;CHECK(node);
        if(phase){eval(script,"ctx=c.getContext('2d');ctx.fillStyle='red';ctx.fillRect(0,0,64,64);ctx.getImageData(0,0,1,1);");OK(canvas_paint_snapshot(node->canvas,&old));}
        if(phase==3)eval(script,"ctx.rect(8,8,48,48);ctx.clip();ctx.save();ctx.beginPath();ctx.arc(32,32,20,0,2*Math.PI);ctx.clip();");
        if(phase==11 || phase==17 || phase==18)eval(script,"var image=document.createElement('canvas');image.width=image.height=16;var ig=image.getContext('2d');ig.fillStyle='blue';ig.fillRect(0,0,16,16);");
        if(phase==13 || phase==14 || phase==19 || phase==20){eval(script,phase==13||phase==20?"var image=new Image();image.src='fixed.svg'":phase==19?"var image=new Image();image.src='blue.png'":"var image=new Image();image.src='quadrants.png'");OK(aster_pump(a,256,NULL));eval(script,"if(!image.complete)throw Error('image fixture loading');");}
        if(phase==16)eval(script,"var gradient=ctx.createRadialGradient(32,32,0,32,32,30);gradient.addColorStop(0,'blue');gradient.addColorStop(1,'blue');ctx.fillStyle=gradient;gradient.loop=ctx;");
        if(phase>=22){eval(script,"ctx.font='24px Test';ctx.direction='ltr';ctx.fillStyle='blue';ctx.strokeStyle='blue';ctx.lineWidth=2;");OK(aster_view_update(view));}
        if(phase==24)eval(script,"var gradient=ctx.createLinearGradient(0,0,64,0);gradient.addColorStop(0,'blue');gradient.addColorStop(1,'green');ctx.strokeStyle=gradient;");
        const char *trigger=phase==0?"ctx=c.getContext('2d')":phase==1?
            "ctx.fillStyle='blue';ctx.globalAlpha=.5;ctx.fillRect(0,0,64,64);ctx.getImageData(0,0,1,1)":
            phase==4?"ctx.beginPath();ctx.rect(0,0,64,64);ctx.fillStyle='blue';ctx.globalAlpha=.5;ctx.fill();ctx.getImageData(0,0,1,1)":
            phase==5?"ctx.beginPath();ctx.moveTo(0,10);ctx.lineTo(64,10);ctx.strokeStyle='blue';ctx.globalAlpha=.5;ctx.lineWidth=8;ctx.scale(1,2);ctx.stroke();ctx.getImageData(10,10,1,1)":
            phase==6?"ctx.rect(4,4,48,48);ctx.clip();ctx.fillStyle='blue';ctx.globalAlpha=.5;ctx.fillRect(0,0,64,64);ctx.getImageData(10,10,1,1)":
            phase==7?"ctx.arc(32,32,24,0,2*Math.PI);ctx.clip();ctx.clearRect(0,0,64,64);ctx.getImageData(32,32,1,1)":
            phase==8?"(()=>{const p=new Path2D('M4 4h48v48H4z'),q=new Path2D(p);q.addPath(q,{e:1});q.roundRect(4,4,48,48,4);ctx.fillStyle='blue';ctx.globalAlpha=.5;ctx.fill(q);ctx.getImageData(10,10,1,1)})()":
            phase==9?"(()=>{const p=new Path2D();p.roundRect(4,4,48,48,4);if(!ctx.isPointInPath(p,10,10))throw Error('hit query');})()":
            phase==10?"(()=>{const p=new Path2D('M4 4h48v48H4z');ctx.clip(p);p.rect(0,0,64,64);ctx.fillStyle='blue';ctx.globalAlpha=.5;ctx.fillRect(0,0,64,64);ctx.getImageData(10,10,1,1)})()":
            phase==11?"ctx.globalAlpha=.5;ctx.drawImage(image,2,2,12,12,0,0,32,32);ctx.getImageData(10,10,1,1)":
            phase==12?"ctx.fillStyle='blue';ctx.fillRect(0,0,32,32);ctx.globalAlpha=.5;ctx.drawImage(c,0,0,32,32,32,32,32,32);ctx.getImageData(40,40,1,1)":
            phase==13?"ctx.globalAlpha=.5;ctx.drawImage(image,4,0,4,4,0,0,32,32);ctx.getImageData(10,10,1,1)":
            phase==14?"ctx.globalAlpha=.5;ctx.drawImage(image,0,4,4,4,0,0,32,32);ctx.getImageData(10,10,1,1)":
            phase==15?"var gradient=ctx.createLinearGradient(0,0,64,0);gradient.addColorStop(0,'blue');gradient.addColorStop(1,'blue');ctx.fillStyle=gradient;ctx.globalAlpha=.5;ctx.fillRect(0,0,64,64);ctx.getImageData(10,10,1,1)":
            phase==16?"ctx.save();ctx.fillStyle='red';ctx.restore();if(ctx.fillStyle!==gradient)throw Error('gradient identity');gradient.addColorStop(.5,'blue');ctx.globalAlpha=.5;ctx.fillRect(0,0,64,64);ctx.getImageData(10,10,1,1)":
            phase==17?"var pattern=ctx.createPattern(image,'repeat');pattern.loop=ctx;ctx.fillStyle=pattern;ctx.save();ctx.fillStyle='red';ctx.restore();if(ctx.fillStyle!==pattern)throw Error('pattern identity');ig.clearRect(0,0,16,16);ctx.globalAlpha=.5;ctx.fillRect(0,0,64,64);ctx.getImageData(10,10,1,1)":
            phase==18?"var pattern=ctx.createPattern(image,'repeat');pattern.setTransform({a:1.2,d:1.1});ctx.fillStyle=pattern;ctx.beginPath();ctx.moveTo(0,0);ctx.lineTo(64,0);ctx.lineTo(0,64);ctx.closePath();ctx.globalAlpha=.5;ctx.fill();ctx.getImageData(10,10,1,1)":
            phase==19?"ctx.fillStyle=ctx.createPattern(image,'repeat');ctx.globalAlpha=.5;ctx.fillRect(0,0,64,64);ctx.getImageData(10,10,1,1)":
            phase==20?"var pattern=ctx.createPattern(image,'repeat');pattern.setTransform({e:-4});ctx.fillStyle=pattern;ctx.globalAlpha=.5;ctx.fillRect(0,0,64,64);ctx.getImageData(10,10,1,1)":
            phase==21?"ctx.font='20px Test';ctx.save();ctx.font='12px serif';ctx.restore();if(ctx.font!=='20px Test')throw Error('font state');":
            phase==22?"var metrics=ctx.measureText('A\\tgy');if(!(metrics.width>20 && metrics.actualBoundingBoxAscent>10))throw Error('metrics result');":
            phase==23?"ctx.fillText('Agy',4,40);ctx.getImageData(0,0,64,64);":
            phase==24?"ctx.strokeText('Agy',4,40,30);ctx.getImageData(0,0,64,64);":
            "ctx.setTransform(.7,.7,-.7,.7,32,32);ctx.clearRect(-24,-24,48,48);ctx.resetTransform();ctx.getImageData(0,0,1,1)";
        size_t before=memory.calls;memory.fail_at=offset?before+offset:0;
        AsterStatus status=phase==3?aster_node_set_attribute(node,"width","64",2):aster_script_evaluate(script,trigger,strlen(trigger),"canvas-fault.js",false);
        bool injected=offset && memory.calls>=memory.fail_at;memory.fail_at=0;
        /* Preflight measures the complete successful call. Scan every one of
         * its allocation positions and one beyond, rather than silently
         * stopping at an arbitrary limit that SVG creation can exceed. */
        if(!offset){positions=memory.calls-before+2;CHECK(positions>2 && positions<10000);
            printf("backend=%d phase=%u preflight_allocations=%zu\n",backend,phase,positions-2);}
        CHECK(status==ASTER_OK || (injected && status==ASTER_NOMEM));
        if(status==ASTER_OK){
            if(phase>=23)eval(script,"if(!ctx.getImageData(0,0,64,64).data.some((v,i)=>i%4===2&&v>0))throw Error('text was not drawn');");
            else if(phase>=21)eval(script,"if(ctx.font==='10px sans-serif')throw Error('font not retained');");
            else if(phase==0)eval(script,"if(!(ctx instanceof CanvasRenderingContext2D)||ctx.canvas!==c)throw Error('successful creation result');");
            else if(phase==1 || (phase>=4 && phase<=6) || phase==8 || phase==10 || phase==11 || phase>=13)eval(script,"var q=ctx.getImageData(10,10,1,1).data;if(Math.abs(q[0]-127)>1||Math.abs(q[2]-128)>1||q[3]!==255)throw Error('successful draw result');");
            else if(phase==12)eval(script,"var q=ctx.getImageData(40,40,1,1).data;if(Math.abs(q[0]-127)>1||Math.abs(q[2]-128)>1||q[3]!==255)throw Error('successful self copy result');");
            else if(phase==9)eval(script,"var q=ctx.getImageData(10,10,1,1).data;if(q[0]!==255||q[1]!==0||q[2]!==0||q[3]!==255)throw Error('query mutated pixels');");
            else if(phase==2 || phase==7)eval(script,"if(ctx.getImageData(32,32,1,1).data[3]!==0)throw Error('successful clear result');");
            else eval(script,"if(ctx.fillStyle!=='#000000'||ctx.getImageData(0,0,1,1).data[3]!==0)throw Error('successful resize result');");
        }
        if(old)for(unsigned i=0;i<64*64;++i)CHECK(aster_bitmap_pixels(old)[i]==0xffff0000);
        if(phase==3 && status!=ASTER_OK){CHECK(!canvas_paint_info(node->canvas).lost);AsterBitmap *same=NULL;OK(canvas_paint_snapshot(node->canvas,&same));CHECK(same==old);aster_bitmap_release(same);}
        eval(script,"ctx=c.getContext('2d');c.width=64;ctx.fillStyle='blue';ctx.globalAlpha=.5;ctx.fillRect(0,0,64,64);var pixel=ctx.getImageData(10,10,1,1).data;if(pixel[0]!==0||pixel[2]!==255||Math.abs(pixel[3]-128)>1)throw Error('recovery alpha');");
        uint32_t pixels[96*96];OK(aster_view_render(view,(AsterDrawTarget){pixels,96,96,96}));
        aster_bitmap_release(old);OK(aster_script_destroy(script));OK(aster_document_destroy(doc));CHECK(aster_memory_stats(a).live_bytes==baseline);
        OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
        if(offset && !injected){reached=offset-1;break;}
        /* A fresh instance can allocate more than the successful preflight.
         * Keep injecting every position until a clean, uninjected run proves
         * the end of the sweep. Retain the runaway guard. */
        if(offset && offset+1==positions){++positions;CHECK(positions<10000);}
    }
    CHECK(reached);printf("backend=%d phase=%u injected_positions=%zu reported_exceptions=%zu\n",backend,phase,reached,errors);
}
#ifndef ASTER_CANVAS_IMAGE_FAULT_TEST
int main(int argc,char **argv)
{
    CHECK(argc==3);AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    for(unsigned phase=0;phase<13;++phase)fault_phase(argv[1],backend,phase);
    puts("PASS JS/context creation, draw/flush/ImageData, clear, dimension reset, paths, clips and Path2D/query failure sweeps");return 0;
}
#endif
