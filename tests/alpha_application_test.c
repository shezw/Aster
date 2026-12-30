/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "internal.h"
#include "sheet.h"
#include "view_internal.h"
#include "../src/text/layout_cache.h"
typedef struct {TestMemory memory;uint64_t now;size_t errors;} State;
static uint64_t now(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error)++s->errors;printf("%s%.*s\n",error?"ERROR: ":"",(int)length,message);}
static void eval(AsterScript *s,const char *source)
{OK(aster_script_evaluate(s,source,strlen(source),"alpha-application-test.js",false));}
static void measure(Aster *a,const char *phase)
{AsterMemoryStats s=aster_memory_stats(a);printf("memory phase=%s live=%zu peak=%zu blocks=%zu calls=%llu\n",phase,s.live_bytes,s.peak_bytes,s.live_blocks,(unsigned long long)s.allocation_calls);}
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView value=aster_node_attribute(n,"id",NULL);if(value.length==strlen(id)&&!memcmp(value.data,id,value.length))return n;
    for(AsterNode *child=aster_node_first_child(n);child;child=aster_node_next_sibling(child)){AsterNode *r=find(child,id);if(r)return r;}return NULL;
}
static void click(Aster *a,AsterView *view,AsterDocument *d,const char *id)
{
    AsterNode *node=find(aster_document_node(d),id);CHECK(node);AsterRect r;OK(aster_view_node_rect(view,node,&r));CHECK(r.width>0&&r.height>0&&r.y>=0&&r.y+r.height<=480);
    for(unsigned i=0;i<2;++i){AsterInput e={.type=i?ASTER_POINTER_UP:ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.x=(float)(r.x+r.width/2),.y=(float)(r.y+r.height/2),.buttons=i?0:1};OK(aster_input_post(a,&e));OK(aster_pump(a,256,NULL));}
}
static void replay_event(Aster *a,AsterInput input)
{
    unsigned char data[1024];size_t size,used;AsterInput replay;
    OK(aster_input_encode(&input,data,sizeof(data),&size));OK(aster_input_decode(data,size,&replay,&used));CHECK(used==size);
    OK(aster_input_post(a,&replay));OK(aster_pump(a,256,NULL));
}
static void press(Aster *a,const char *key,const char *code,uint32_t modifiers)
{
    AsterInput input={.type=ASTER_KEY_DOWN,.modifiers=modifiers};snprintf(input.key,sizeof(input.key),"%s",key);snprintf(input.code,sizeof(input.code),"%s",code);
    replay_event(a,input);input.type=ASTER_KEY_UP;replay_event(a,input);
}
static void text_event(Aster *a,AsterInputType type,const char *text)
{replay_event(a,(AsterInput){.type=type,.text=text,.text_length=strlen(text)});}
static void input_checks(Aster *a,AsterView *v,AsterDocument *d,AsterScript *js,AsterDrawTarget target)
{
    eval(js,"globalThis.applicationInput=[];globalThis.applicationListener=e=>applicationInput.push({type:e.type,id:e.target.id,trusted:e.isTrusted,primary:e.isPrimary,pointerId:e.pointerId});for(const t of ['input','change','compositionstart','compositionupdate','compositionend','pointerdown','pointerup'])document.addEventListener(t,applicationListener);");
    click(a,v,d,"station-name");press(a,"a","KeyA",ASTER_MOD_CONTROL);text_event(a,ASTER_TEXT_INPUT,"北区 é");
    text_event(a,ASTER_COMPOSITION_START,"");text_event(a,ASTER_COMPOSITION_UPDATE,"ni");OK(aster_view_render(v,target));
    text_event(a,ASTER_COMPOSITION_END,"你好");
    eval(js,"if(AsterDemo.snapshot().name!=='北区 é你好')throw Error('application IME '+AsterDemo.snapshot().name);if(!applicationInput.some(e=>e.type==='compositionupdate')||!applicationInput.some(e=>e.type==='compositionend'))throw Error('composition events');");
    press(a,"Tab","Tab",0);eval(js,"if(document.activeElement.id!=='alerts')throw Error('application Tab order '+document.activeElement.id);");
    click(a,v,d,"notes");press(a,"a","KeyA",ASTER_MOD_CONTROL);text_event(a,ASTER_TEXT_INPUT,"First\n第二行");
    eval(js,"if(AsterDemo.snapshot().notes!=='First\\n第二行')throw Error('application textarea');");
    click(a,v,d,"level");press(a,"End","End",0);eval(js,"if(AsterDemo.snapshot().level!=='100')throw Error('application range End');");
    press(a,"Home","Home",0);press(a,"ArrowRight","ArrowRight",0);eval(js,"if(AsterDemo.snapshot().level!=='5')throw Error('application range step');");
    click(a,v,d,"locale");OK(aster_view_render(v,target));press(a,"End","End",0);press(a,"Enter","Enter",0);
    eval(js,"if(AsterDemo.snapshot().locale!=='ar')throw Error('application select commit');");
    AsterRect r[2];const char *ids[]={"alerts","quiet"};
    for(unsigned i=0;i<2;++i)OK(aster_view_node_rect(v,find(aster_document_node(d),ids[i]),&r[i]));
    eval(js,"applicationInput=[];");
    for(unsigned phase=0;phase<2;++phase)for(unsigned i=0;i<2;++i)
        replay_event(a,(AsterInput){.type=phase?ASTER_POINTER_UP:ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=31+i,
            .x=(float)(r[i].x+r[i].width/2),.y=(float)(r[i].y+r[i].height/2),.buttons=phase?0:1});
    eval(js,"if(AsterDemo.snapshot().alerts||!AsterDemo.snapshot().quiet)throw Error('application simultaneous touches');(()=>{let down=applicationInput.filter(e=>e.type==='pointerdown');if(down.length!==2||!down[0].primary||down[1].primary||down[0].pointerId===down[1].pointerId||applicationInput.some(e=>!e.trusted))throw Error('touch identity/trust');})();");
    replay_event(a,(AsterInput){.type=ASTER_WHEEL,.x=250,.y=300,.delta_y=600});
    eval(js,"if(document.getElementById('sample-list').scrollTop<500)throw Error('application wheel');document.getElementById('sample-list').scrollTop=0;");
    OK(aster_view_render(v,target));click(a,v,d,"reset");
    eval(js,"if(AsterDemo.snapshot().name!=='Studio north'||AsterDemo.snapshot().notes!=='Ready · 就绪 · جاهز · é'||AsterDemo.snapshot().level!=='60'||AsterDemo.snapshot().locale!=='en')throw Error('application input reset');for(const t of ['input','change','compositionstart','compositionupdate','compositionend','pointerdown','pointerup'])document.removeEventListener(t,applicationListener);delete globalThis.applicationInput;delete globalThis.applicationListener;");
    puts("PASS: application keyboard, text, IME replay, range, select, two simultaneous touches, wheel and reset");
}
static AsterView *create_view(AsterDocument *doc,AsterBackend backend)
{
    const AsterViewFont fonts[] = {
        {.path="NotoSans-Regular.ttf", .family="Test"},
        {.path="NotoNaskhArabic-Regular.ttf", .family="Arabic"},
        {.path="NotoSansCJKsc-Regular.otf", .family="CJK"}
    };
    AsterViewConfig config;
    aster_view_config_init(&config);
    config.backend=backend;
    config.fonts=fonts;
    config.font_count=sizeof(fonts)/sizeof(fonts[0]);
    AsterView *view=NULL;
    OK(aster_view_create(doc,&config,&view));
    return view;
}

static AsterStatus failed_read(void *context,void *file,uint64_t offset,void *buffer,size_t capacity,size_t *read)
{
    (void)context; (void)file; (void)offset; (void)buffer; (void)capacity;
    *read=0;
    return ASTER_IO;
}

static void load_errors(Aster *a,State *state,AsterBackend backend,const AsterScriptConfig *config)
{
    const AsterPlatform platform=a->config.platform;
    const AsterMemoryStats baseline=aster_memory_stats(a);
    for (unsigned attempt=0;attempt<2;++attempt) {
        AsterDocument *doc;
        AsterScript *script;
        OK(aster_document_create(a,&doc));
        OK(aster_script_create(doc,config,&script));
        AsterView *view=create_view(doc,backend);
        if (attempt==0) state->memory.fail_at=state->memory.calls+32;
        else a->config.platform.file_read_at=failed_read;
        AsterStatus status=aster_document_load(doc,NULL,NULL);
        state->memory.fail_at=0;
        a->config.platform.file_read_at=platform.file_read_at;
        printf("injected=%s status=%s\n",attempt ? "read" : "allocation",aster_status_string(status));
        CHECK(status==(attempt ? ASTER_IO : ASTER_NOMEM));
        OK(aster_script_destroy(script));
        OK(aster_view_destroy(view));
        OK(aster_document_destroy(doc));
        OK(aster_pump(a,256,NULL));
        AsterMemoryStats after=aster_memory_stats(a);
        CHECK(after.live_bytes==baseline.live_bytes && after.live_blocks==baseline.live_blocks);
    }
}

static void lifecycle_test(Aster *a,State *state,AsterBackend backend,const AsterScriptConfig *config)
{
    const AsterMemoryStats mounted=aster_memory_stats(a);
    uint32_t *pixels=calloc(800*480,sizeof(*pixels));
    CHECK(pixels);
    AsterDrawTarget target={pixels,800,480,800};
    load_errors(a,state,backend,config);
    for (unsigned load=1;load<=100;++load) {
        AsterDocument *doc;
        AsterScript *script;
        OK(aster_document_create(a,&doc));
        OK(aster_script_create(doc,config,&script));
        AsterView *view=create_view(doc,backend);
        OK(aster_document_load(doc,NULL,NULL));
        OK(aster_pump(a,256,NULL));
        OK(aster_view_render(view,target));
        eval(script,"{const s=AsterDemo.snapshot(); if(s.nodes<500 || s.rows!==50 || s.revision!==0 || s.images.length!==4 || !s.images.every(i=>i[0] && i[1]===256 && i[2]===256)) throw Error('dashboard load');}");
        if (load==1) {
            AsterPlatform host=aster_posix_platform();
            TextLayoutCacheStats before=text_layout_cache_stats(view->text);
            uint64_t elapsed_ns=0, max_ns=0;
            size_t warm_blocks=0;
            for (unsigned update=1;update<=1000;++update) {
                uint64_t start=host.now_ns(host.context);
                state->now+=UINT64_C(16000000);
                eval(script,"AsterDemo.update()");
                OK(aster_pump(a,256,NULL));
                OK(aster_view_render(view,target));
                uint64_t elapsed=host.now_ns(host.context)-start;
                elapsed_ns+=elapsed;
                if (elapsed>max_ns) max_ns=elapsed;
                if (update%100==0) {
                    /* Take the sample before any additional JS diagnostics. */
                    AsterMemoryStats m=aster_memory_stats(a);
                    printf("update=%u live=%zu peak=%zu blocks=%zu\n",update,m.live_bytes,m.peak_bytes,m.live_blocks);
                    if (update==100) warm_blocks=m.live_blocks;
                    if (update==1000) CHECK(m.live_blocks==warm_blocks);
                    fflush(stdout);
                }
            }
            TextLayoutCacheStats after=text_layout_cache_stats(view->text);
            printf("text_cache_bytes=%zu limit=%zu hits=%llu misses=%llu\n",after.bytes,after.limit,
                (unsigned long long)(after.hits-before.hits),(unsigned long long)(after.misses-before.misses));
            printf("updates=1000 mean_ms=%.3f max_ms=%.3f\n",elapsed_ns/1e9,max_ns/1e6);
            eval(script,"{const s=AsterDemo.snapshot();if(s.revision!==1000||s.first!=='22.0'||s.last!=='23.2'||document.getElementById('footer-status').textContent!=='50 sensors · Sample 1000')throw Error('dashboard updates');}");
        }
        OK(aster_script_destroy(script));
        OK(aster_view_destroy(view));
        OK(aster_document_destroy(doc));
        AsterMemoryStats after=aster_memory_stats(a);
        if (load==1 || load%10==0 || after.live_bytes!=mounted.live_bytes)
            printf("unload=%u live=%zu mounted=%zu peak=%zu blocks=%zu\n",load,after.live_bytes,mounted.live_bytes,after.peak_bytes,after.live_blocks);
        CHECK(after.live_bytes==mounted.live_bytes && after.live_blocks==mounted.live_blocks);
        CHECK(!state->errors);
    }
    free(pixels);
}

int main(int argc,char **argv)
{
    CHECK(argc==5);unsigned budget=(unsigned)strtoul(argv[4],NULL,10);CHECK(budget==8||budget==16);
    State state={.now=1};Aster *a=test_instance(&state.memory);
    a->config.memory_limit=a->memory.limit_bytes=(size_t)budget*1024*1024;a->config.platform.now_ns=now;
    OK(aster_mount(a,argv[1]));
    unsigned char *css=NULL;size_t css_length=0;OK(aster_resource_read_all(a,"app.css",1024*1024,&css,&css_length));CssSheet *sheet=NULL;OK(css_sheet_parse(a,(const char *)css,css_length,&sheet));size_t rules=0;
    for(size_t i=0;i<sheet->rule_count;++i)if(sheet->rules[i].kind==CSS_STYLE_RULE)++rules;CHECK(rules>=100);printf("baseline style_rules=%zu\n",rules);css_sheet_destroy(sheet);aster_free(a,css);
    CHECK(!strcmp(argv[2],"roman") || !strcmp(argv[2],"cairo") || !strcmp(argv[2],"thorvg"));
    AsterBackend backend=!strcmp(argv[2],"roman") ? ASTER_ROMAN : (!strcmp(argv[2],"cairo") ? ASTER_CAIRO : ASTER_THORVG);
    AsterScriptConfig jc={.context=&state,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    jc.stack_limit=4*1024*1024;
#endif
    if (!strcmp(argv[3],"--stress")) {
        lifecycle_test(a,&state,backend,&jc);
        OK(aster_destroy(a));
        CHECK(!state.memory.bytes && !state.memory.blocks);
        return 0;
    }
    AsterDocument *d;
    AsterScript *js;
    OK(aster_document_create(a,&d));
    OK(aster_script_create(d,&jc,&js));
    AsterView *view=create_view(d,backend);measure(a,"created");
    OK(aster_document_load(d,NULL,NULL));measure(a,"loaded");
    AsterStatus status=aster_pump(a,256,NULL);measure(a,"pumped");
    uint32_t *pixels=calloc(800*480,4);CHECK(pixels);AsterDrawTarget target={pixels,800,480,800};
    if(status==ASTER_OK)status=aster_view_update(view);measure(a,"layout");
    if(status==ASTER_OK)status=aster_view_render(view,target);measure(a,"paint");
    if(status==ASTER_OK){
        eval(js,"if(AsterDemo.snapshot().nodes<500||AsterDemo.snapshot().rows!==50)throw Error('application baseline');for(const i of AsterDemo.snapshot().images)if(!i[0]||i[1]!==256||i[2]!==256)throw Error('PNG baseline');");
        input_checks(a,view,d,js,target);
        click(a,view,d,"step");eval(js,"if(AsterDemo.snapshot().revision!==1)throw Error('update button');");
        click(a,view,d,"theme");state.now+=300000000;OK(aster_pump(a,256,NULL));OK(aster_view_render(view,target));
        eval(js,"if(AsterDemo.snapshot().theme!=='dark')throw Error('theme button');");
        click(a,view,d,"alerts");click(a,view,d,"boost");click(a,view,d,"save");
        eval(js,"const s=AsterDemo.snapshot();if(s.alerts||s.mode!=='boost'||s.saves!==1)throw Error('form actions');");
        for(unsigned i=0;i<10;++i){uint64_t laid_out=view->revision;eval(js,"AsterDemo.update()");
            CHECK(view->revision==laid_out && d->revision!=laid_out);
            if(!i){eval(js,"if(document.getElementById('step').getBoundingClientRect().width!==58)throw Error('sync geometry');");CHECK(view->revision==d->revision);}
            OK(aster_pump(a,256,NULL));OK(aster_view_render(view,target));CHECK(view->revision==d->revision);}
        puts("PASS: ten full-data mutation batches deferred layout; synchronous JS geometry flush is current");
        measure(a,"updated");
        eval(js,"document.getElementById('sample-list').scrollTop=1500;if(document.getElementById('sample-list').scrollTop<1000)throw Error('scroll extent');");OK(aster_view_render(view,target));
        click(a,view,d,"reset");eval(js,"if(!AsterDemo.snapshot().alerts||AsterDemo.snapshot().mode!=='eco')throw Error('reset controls');");
        click(a,view,d,"theme");state.now+=300000000;OK(aster_pump(a,256,NULL));
        eval(js,"document.getElementById('sample-list').scrollTop=0;console.log('ASTER_DASHBOARD_FINAL='+JSON.stringify(AsterDemo.snapshot()));");
        OK(aster_view_render(view,target));FILE *file=fopen(argv[3],"wb");CHECK(file);CHECK(fwrite(pixels,4,800*480,file)==800*480);CHECK(!fclose(file));
    }
    measure(a,"final");aster_close(a);size_t closed=aster_memory_stats(a).live_bytes;CHECK(closed==sizeof(*a));OK(aster_destroy(a));free(pixels);CHECK(!state.memory.blocks&&!state.memory.bytes);
    printf("status=%s exceptions=%zu closed_live=%zu external_target=1536000 budget_mib=%u\n",aster_status_string(status),state.errors,closed,budget);return status==ASTER_OK&&!state.errors?0:1;
}
