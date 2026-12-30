/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "internal.h"
typedef struct {TestMemory memory;uint64_t now;size_t errors;} State;
static uint64_t now(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error){++s->errors;fprintf(stderr,"%.*s\n",(int)length,message);}}
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView value=aster_node_attribute(n,"id",NULL);if(value.length==strlen(id)&&!memcmp(value.data,id,value.length))return n;
    for(AsterNode *child=aster_node_first_child(n);child;child=aster_node_next_sibling(child)){AsterNode *r=find(child,id);if(r)return r;}return NULL;
}
static void eval(AsterScript *s,const char *source)
{OK(aster_script_evaluate(s,source,strlen(source),"keyframes-demo-test.js",false));}
int main(int argc,char **argv)
{
    CHECK(argc==4);State s={.now=1};Aster *a=test_instance(&s.memory);a->config.platform.now_ns=now;
    OK(aster_mount(a,argv[1]));AsterDocument *d;OK(aster_document_create(a,&d));AsterScript *js;
    AsterScriptConfig jc={.context=&s,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(d,&jc,&js));
    const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"},{.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"},{.path="NotoSansCJKsc-Regular.otf",.family="CJK"}};
    AsterViewConfig vc;aster_view_config_init(&vc);vc.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));vc.fonts=fonts;vc.font_count=3;
    AsterView *view;OK(aster_view_create(d,&vc,&view));OK(aster_document_load(d,NULL,NULL));
    uint32_t *pixels=calloc(800*480,4);CHECK(pixels);AsterDrawTarget target={pixels,800,480,800};OK(aster_view_render(view,target));
    /* Real input dispatch into the local app; geometry chooses the button,
     * the runtime clock advances its own setTimeout and CSS frame queues. */

    AsterNode *button=find(aster_document_node(d),"auto");CHECK(button);
    AsterRect rect;OK(aster_view_node_rect(view,button,&rect));
    for(unsigned i=0;i<2;++i){AsterInput input={.type=i?ASTER_POINTER_UP:ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.x=(float)(rect.x+rect.width/2),.y=(float)(rect.y+rect.height/2),.buttons=i?0:1};
        OK(aster_input_post(a,&input));OK(aster_pump(a,256,NULL));}
    for(unsigned frame=1;frame<=110;++frame){s.now=1+(uint64_t)frame*20000000;OK(aster_pump(a,256,NULL));OK(aster_view_render(view,target));}
    eval(js,"if(!paused||!fast||automatic||eventCount<2)throw Error('keyframes demo state');"
        "if(restartCount!==1||restartFrame!==0||lastRestartTime<0)throw Error('frame restart');"
        "if(getComputedStyle(card).animationPlayState!=='paused'||getComputedStyle(card).animationDuration!=='2s')throw Error('keyframes demo controls');"
        "if(document.getElementById('meter').getBoundingClientRect().width!==180||getComputedStyle(document.getElementById('meter')).backgroundColor!=='rgb(20, 140, 113)')throw Error('inherited custom animation');"
        "globalThis.held=getComputedStyle(card).transform;globalThis.heldOpacity=getComputedStyle(card).opacity;");
    s.now+=1000000000;OK(aster_pump(a,256,NULL));OK(aster_view_render(view,target));
    eval(js,"if(getComputedStyle(card).transform!==held||getComputedStyle(card).opacity!==heldOpacity)throw Error('paused frame changed');");
    CHECK(!s.errors);FILE *f=fopen(argv[3],"wb");CHECK(f);CHECK(fwrite(pixels,4,800*480,f)==800*480);CHECK(!fclose(f));free(pixels);
    AsterMemoryStats stats=aster_memory_stats(a);printf("keyframes demo heap_peak=%zu heap_live=%zu allocation_calls=%llu external_target=%u\n",stats.peak_bytes,stats.live_bytes,(unsigned long long)stats.allocation_calls,800*480*4);
    aster_close(a);OK(aster_destroy(a));CHECK(!s.memory.bytes && !s.memory.blocks);return 0;
}
