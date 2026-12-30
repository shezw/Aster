/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Diagnostic executable: real application/resources, standard input, wall-clock
 * durations. Not a machine-dependent timing assertion in the regression suite. */
#define _POSIX_C_SOURCE 200809L
#define main aster_application_acceptance_main
#include "alpha_application_test.c"
#undef main
#include "document_style_internal.h"
#include "../src/text/layout_cache.h"
#ifdef ASTER_PROBE_SDL
#include "sdl_host.h"
static AsterSDL window;
#endif
static bool windowed,verify,force_full;
static FILE *frames;
static const char *extra_element;
static uint32_t *reference;
static State *probe_state;
static uint64_t clock_ns(Aster *a)
{
    AsterPlatform platform=aster_posix_platform();
    (void)a;
    return platform.now_ns(platform.context);
}
static void input(Aster *a,const AsterInput *e)
{
#ifdef ASTER_PROBE_SDL
    if(windowed){
        if(e) {
            SDL_Event event={0};
            if(e->type==ASTER_POINTER_MOVE){
                event.type=SDL_MOUSEMOTION;
                event.motion.windowID=SDL_GetWindowID(window.window);
                event.motion.x=(int)e->x;event.motion.y=(int)e->y;
                event.motion.state=e->buttons?SDL_BUTTON_LMASK:0;
            }else{
                event.type=e->type==ASTER_POINTER_DOWN?SDL_MOUSEBUTTONDOWN:SDL_MOUSEBUTTONUP;
                event.button.windowID=SDL_GetWindowID(window.window);
                event.button.button=SDL_BUTTON_LEFT;
                event.button.x=(int)e->x;event.button.y=(int)e->y;
            }
            CHECK(SDL_PushEvent(&event)==1);
        }
        bool activity;
        OK(aster_sdl_poll(&window,&activity));
        return;
    }
#endif
    if(e)OK(aster_input_post(a,e));
}
static void step_action(Aster *a,AsterView *view,AsterDrawTarget target,const char *phase,unsigned i,const AsterInput *event,AsterScript *script,const char *code)
{
    if(verify || frames)probe_state->now+=16000000;
    uint64_t started=clock_ns(a),calls=aster_memory_stats(a).allocation_calls,generation=view->styles->generation;
    TextLayoutCacheStats before=text_layout_cache_stats(view->text);
    uint64_t visits=a->binding_visits,native_ns=0,trees=view->tree_builds,boxes=view->boxes_laid_out,paragraphs=view->local_paragraphs,scenes=view->scene_builds,built=view->built_nodes;
    struct AsterUpdateProbe timings={0};
    a->update_probe=&timings;a->binding_time_ns=&native_ns;
    if(code)eval(script,code);
    uint64_t evaluated=clock_ns(a);
    input(a,event);
    OK(aster_pump(a,256,NULL));
    uint64_t input_end=clock_ns(a);
    AsterPixelRect damage={0};
    bool lost=false;
#ifdef ASTER_PROBE_SDL
    if(windowed){lost=window.exposed;window.exposed=false;}
#endif
    if(force_full)OK(view->document->view_invalidate(view));
    OK(aster_view_render_changes(view,target,lost || force_full,&damage));
    uint64_t drawn=clock_ns(a);
#ifdef ASTER_PROBE_SDL
    if(windowed && damage.width)OK(aster_sdl_present_region(&window,damage));
#endif
    aster_view_presented(view);
    uint64_t end=clock_ns(a);
    a->update_probe=NULL;a->binding_time_ns=NULL;
    if(frames){
        fprintf(frames,"%s %u\n",phase,i);
        for(uint32_t row=0;row<target.height;++row)
            CHECK(fwrite(target.pixels+row*target.stride_pixels,4,target.width,frames)==target.width);
    }
    printf("TIMING phase=%s iteration=%u total_us=%.3f input_us=%.3f render_us=%.3f present_us=%.3f eval_us=%.3f pump_us=%.3f dispatch_us=%.3f node_set_us=%.3f binding_us=%.3f style_us=%.3f layout_us=%.3f style_nodes=%llu pixels=%u reason=%s binding_nodes=%llu allocations=%llu style_passes=%llu tree_builds=%llu layout_boxes=%llu scene_builds=%llu local_paragraphs=%llu built_nodes=%llu build_reason=%s reads=%llu dirty_reads=%llu read_reason=%s\n",
        phase,i,(end-started)/1000.0,(input_end-started)/1000.0,(drawn-input_end)/1000.0,(end-drawn)/1000.0,
        (evaluated-started)/1000.0,(input_end-evaluated)/1000.0,timings.input_ns/1000.0,native_ns/1000.0,timings.binding_ns/1000.0,timings.style_ns/1000.0,timings.layout_ns/1000.0,
        (unsigned long long)timings.style_nodes,damage.width*damage.height,view->render_reason,(unsigned long long)(a->binding_visits-visits),
        (unsigned long long)(aster_memory_stats(a).allocation_calls-calls),
        (unsigned long long)(view->styles->generation-generation),(unsigned long long)(view->tree_builds-trees),
        (unsigned long long)(view->boxes_laid_out-boxes),(unsigned long long)(view->scene_builds-scenes),(unsigned long long)(view->local_paragraphs-paragraphs),
        (unsigned long long)(view->built_nodes-built),view->tree_builds!=trees?view->build_reason:"none",
        (unsigned long long)timings.reads,(unsigned long long)timings.dirty_reads,timings.read_reason?timings.read_reason:"none");
    TextLayoutCacheStats after=text_layout_cache_stats(view->text);
    printf("CACHE bytes=%zu hits=%llu misses=%llu live=%zu peak=%zu\n",after.bytes,
        (unsigned long long)(after.hits-before.hits),(unsigned long long)(after.misses-before.misses),
        aster_memory_stats(a).live_bytes,aster_memory_stats(a).peak_bytes);
    if(verify){
        AsterDrawTarget expected={reference,target.width,target.height,target.width};
        OK(aster_view_render(view,expected));
        for(uint32_t y=0;y<target.height;++y)for(uint32_t x=0;x<target.width;++x){
            uint32_t actual=target.pixels[y*target.stride_pixels+x],want=reference[y*target.width+x];
            if(actual!=want){
                fprintf(stderr,"%s[%u] pixel %u,%u actual=%08x expected=%08x damage=%u,%u,%u,%u reason=%s\n",phase,i,x,y,actual,want,damage.x,damage.y,damage.width,damage.height,view->render_reason);
                exit(1);
            }
        }
    }
}
static void step(Aster *a,AsterView *view,AsterDrawTarget target,const char *phase,unsigned i,const AsterInput *event)
{step_action(a,view,target,phase,i,event,NULL,NULL);}
int main(int argc,char **argv)
{
    CHECK(argc>=4);unsigned repeats=argc>=5?(unsigned)strtoul(argv[4],NULL,10):8;
    CHECK(repeats && repeats<=10000);State state={0};Aster *a=test_instance(&state.memory);
    probe_state=&state;
    size_t cache_limit=SIZE_MAX;
    for(int i=5;i<argc;++i){
        if(!strcmp(argv[i],"--verify"))verify=true;
        else if(!strcmp(argv[i],"--window"))windowed=true;
        else if(!strcmp(argv[i],"--full"))force_full=true;
        else if(!strcmp(argv[i],"--frames-pipe") && i+1<argc){frames=fdopen(atoi(argv[++i]),"wb");CHECK(frames);}
        else if(!strcmp(argv[i],"--svg"))extra_element="document.createElementNS('http://www.w3.org/2000/svg','svg')";
        else if(!strcmp(argv[i],"--div"))extra_element="document.createElement('div')";
        else {char *end=NULL;cache_limit=(size_t)strtoul(argv[i],&end,10);CHECK(*argv[i] && !*end);}
    }
    if(verify || frames){a->config.platform.now_ns=now;state.now=1000000000;}
    unsigned budget=(unsigned)strtoul(argv[3],NULL,10);CHECK(budget==8 || budget==16);
    a->config.memory_limit=a->memory.limit_bytes=(size_t)budget*1024*1024;
    uint64_t start=clock_ns(a);OK(aster_mount(a,argv[1]));AsterDocument *document;OK(aster_document_create(a,&document));
    AsterScriptConfig js_config={.context=&state,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    js_config.stack_limit=4*1024*1024;
#endif
    AsterScript *js;OK(aster_script_create(document,&js_config,&js));
    const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"},{.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"},{.path="NotoSansCJKsc-Regular.otf",.family="CJK"}};
    AsterViewConfig vc;aster_view_config_init(&vc);vc.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));vc.fonts=fonts;vc.font_count=3;
    AsterView *view;OK(aster_view_create(document,&vc,&view));
    if(cache_limit!=SIZE_MAX)text_layout_cache_limit(view->text,cache_limit);
    OK(aster_document_load(document,NULL,NULL));
    if(extra_element){
        char setup[384];snprintf(setup,sizeof(setup),"(()=>{let n=%s;n.setAttribute('aria-hidden','true');n.setAttribute('style','position:absolute;left:799px;top:479px;width:1px;height:1px');document.body.appendChild(n)})()",extra_element);eval(js,setup);
    }
    OK(aster_pump(a,256,NULL));
    uint32_t *pixels=calloc(800*480,4);CHECK(pixels);AsterDrawTarget target={pixels,800,480,800};
#ifdef ASTER_PROBE_SDL
    if(windowed){
        OK(aster_sdl_create(&window,a,800,480));target=aster_sdl_target(&window);
        OK(aster_view_set_display(view,window.logical_width,window.logical_height,window.device_pixel_ratio));
    }
#else
    CHECK(!windowed);
#endif
    if(verify){reference=calloc((size_t)target.width*target.height,4);CHECK(reference);}
    AsterPixelRect initial;
    OK(aster_view_render_changes(view,target,true,&initial));
#ifdef ASTER_PROBE_SDL
    if(windowed)OK(aster_sdl_present_region(&window,initial));
#endif
    aster_view_presented(view);
#ifdef ASTER_PROBE_SDL
    if(windowed)printf("WINDOW driver=%s\n",SDL_GetCurrentVideoDriver());
#endif
    printf("LOAD milliseconds=%.3f view_nodes=%zu backend=%s budget=%u\n",(clock_ns(a)-start)/1000000.0,view->count,argv[2],budget);fflush(stdout);
    AsterNode *range=find(aster_document_node(document),"level"),*button=find(aster_document_node(document),"reset");CHECK(range && button);
    AsterRect r,b;OK(aster_view_node_rect(view,range,&r));OK(aster_view_node_rect(view,button,&b));
    CHECK(r.width>0 && r.height>0 && b.width>0 && b.height>0);
    for(unsigned i=0;i<repeats;++i)step(a,view,target,"idle",i,NULL);
    AsterInput e={.type=ASTER_POINTER_MOVE,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.x=(float)(r.x+r.width/2),.y=(float)(r.y+r.height/2)};
    for(unsigned i=0;i<repeats;++i)step(a,view,target,"same-target",i,&e);
    for(unsigned i=0;i<repeats;++i){const AsterRect *box=i%2?&r:&b;e.x=(float)(box->x+box->width/2);e.y=(float)(box->y+box->height/2);step(a,view,target,"hover-boundary",i,&e);}
    e=(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.buttons=1,.x=(float)(r.x+r.width*.1),.y=(float)(r.y+r.height/2)};
    step(a,view,target,"range-down",0,&e);e.type=ASTER_POINTER_MOVE;
    for(unsigned i=0;i<repeats;++i){e.x=(float)(r.x+r.width*(.1+.8*(i+1)/repeats));step(a,view,target,"range-drag",i,&e);}
    e.type=ASTER_POINTER_UP;e.buttons=0;step(a,view,target,"range-up",0,&e);
    e.x=(float)(b.x+b.width/2);e.y=(float)(b.y+b.height/2);
    for(unsigned i=0;i<repeats;++i){
        e.type=ASTER_POINTER_DOWN;e.buttons=1;step(a,view,target,"button-down",i,&e);
        e.type=ASTER_POINTER_UP;e.buttons=0;step(a,view,target,"button-up",i,&e);
    }
    if(find(aster_document_node(document),"run")){
        eval(js,"globalThis.probeValue=document.querySelector('.sample-value')");
        for(unsigned i=0;i<repeats;++i)step_action(a,view,target,"single-value",i,NULL,js,
            i%2?"probeValue.textContent='21.0'":"probeValue.textContent='22.0'");
        for(unsigned i=0;i<repeats;++i)step_action(a,view,target,"wrapping-value",i,NULL,js,
            i%2?"probeValue.textContent='21.0'":"probeValue.textContent='long value for a wrapped paragraph'");
        for(unsigned i=0;i<repeats;++i)step_action(a,view,target,"paused-table",i,NULL,js,"AsterDemo.update()");
        eval(js,"AsterDemo.running(true)");step(a,view,target,"live-start",0,NULL);
        CHECK(view->styles->motion_active);
        e=(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.buttons=1,.x=(float)(r.x+r.width*.1),.y=(float)(r.y+r.height/2)};
        step(a,view,target,"live-range-down",0,&e);e.type=ASTER_POINTER_MOVE;
        for(unsigned i=0;i<repeats;++i){e.x=(float)(r.x+r.width*(.1+.8*(i+1)/repeats));step(a,view,target,"live-range-drag",i,&e);}
        e.type=ASTER_POINTER_UP;e.buttons=0;step(a,view,target,"live-range-up",0,&e);
        for(unsigned i=0;i<repeats;++i)step_action(a,view,target,"data-update",i,NULL,js,"AsterDemo.update()");
        eval(js,"AsterDemo.running(false)");step(a,view,target,"live-stop",0,NULL);

    }
    #ifdef ASTER_PROBE_SDL
    if(windowed)aster_sdl_destroy(&window);
#endif
    if(frames)CHECK(fclose(frames)==0);
    free(reference);
    size_t errors=state.errors;aster_close(a);CHECK(aster_memory_stats(a).live_bytes==sizeof(*a));OK(aster_destroy(a));free(pixels);
    CHECK(!state.memory.bytes && !state.memory.blocks && !errors);puts("PASS probe functional cleanup");return 0;
}
