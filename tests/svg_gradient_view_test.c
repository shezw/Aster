/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "aster/script.h"
#include "test_memory.h"
typedef struct {TestMemory memory;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;} State;
static const char source[]="<!doctype html><style>html,body{margin:0;background-color:white}</style>"
    "<svg width=160 height=100><defs><linearGradient id=base color=green>"
    "<stop id=first offset=0 stop-color=currentColor /><stop id=last offset=1 stop-color=currentColor /></linearGradient>"
    "<linearGradient id=paint href='#base' color=blue />"
    "<radialGradient id=radial fx='1.2' fy='.5'><stop offset=0 stop-color=red /><stop offset=1 stop-color=blue /></radialGradient>"
    "<radialGradient id=tangent gradientUnits=userSpaceOnUse cx=40 cy=70 r=20 fx=60 fy=70 spreadMethod=repeat>"
    "<stop offset=0 stop-color=red /><stop offset=1 stop-color=blue /></radialGradient>"
    "</defs><rect id=shape width=64 height=40 fill='url(#paint)' />"
    "<rect x=80 width=60 height=40 fill='url(#radial)' />"
    "<rect x=10 y=50 width=110 height=40 fill='url(#tangent)' stroke='url(#tangent)' stroke-width=4 /></svg>";
static void log_message(void *p,bool error,const char *m,size_t n){(void)p;if(error)fprintf(stderr,"%.*s\n",(int)n,m);}
static void evaluate(State *s,const char *text){OK(aster_script_evaluate(s->script,text,strlen(text),"gradient-test.js",false));}
static void create(State *s,AsterBackend backend,bool js)
{
    OK(aster_document_create(s->owner,&s->document));
    if(js){AsterScriptConfig config={.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(s->document,&config,&s->script));}
    AsterHTMLParser *parser;OK(aster_html_parser_create(s->document,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,source,strlen(source),true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
    config.width=160;config.height=100;config.backend=backend;config.fonts=&font;config.font_count=1;
    OK(aster_view_create(s->document,&config,&s->view));
}
static void render(State *s,uint32_t *pixels){OK(aster_view_render(s->view,(AsterDrawTarget){pixels,160,100,160}));}
static void destroy(State *s,size_t baseline)
{
    if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));
    s->view=NULL;s->script=NULL;s->document=NULL;CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend,true);render(s,pixels);CHECK(pixels[20*160+32]==0xff0000ff);
    CHECK(pixels[70*160+90]==0xff800080);CHECK(pixels[50*160+90]==0xff800080);
    evaluate(s,"function check(v,m){if(!v)throw Error(m)}var paint=document.getElementById('paint'),shape=document.getElementById('shape'),first=document.getElementById('first'),last=document.getElementById('last');"
        "check(getComputedStyle(first).stopColor==='rgb(0, 128, 0)','template source keeps its own style');"
        "check(paint.children.length===0,'template is not inserted into DOM');");
    size_t stable=0;
    for(unsigned i=0;i<100;++i){
        evaluate(s,"paint.setAttribute('color','red');");render(s,pixels);CHECK(pixels[20*160+32]==0xffff0000);
        evaluate(s,"paint.setAttribute('color','blue');");render(s,pixels);CHECK(pixels[20*160+32]==0xff0000ff);
        if(i==2)stable=aster_memory_stats(s->owner).live_bytes;else if(i>2)CHECK(aster_memory_stats(s->owner).live_bytes==stable);
    }
    evaluate(s,"shape.setAttribute('fill','url(#missing) green');");render(s,pixels);CHECK(pixels[20*160+32]==0xff008000);
    evaluate(s,"shape.setAttribute('fill','url(#paint)');paint.setAttribute('gradientTransform','scale(0)');");render(s,pixels);CHECK(pixels[20*160+32]==0xffffffff);
    evaluate(s,"paint.style.transform='none';");render(s,pixels);CHECK(pixels[20*160+32]==0xff0000ff);
    evaluate(s,"paint.style.transform='';paint.removeAttribute('gradientTransform');last.setAttribute('stop-color','red');");render(s,pixels);
    CHECK(((pixels[20*160+60]>>16)&255)>230 && (pixels[20*160+3]&255)>230);
    evaluate(s,"paint.setAttribute('gradientTransform','matrix(0,1,-1,0,1,0)');");render(s,pixels);
    CHECK((pixels[2*160+32]&255)>230 && ((pixels[37*160+32]>>16)&255)>230);
    printf("PASS gradient JS/source inheritance/mutation live=%zu peak=%zu\n",aster_memory_stats(s->owner).live_bytes,aster_memory_stats(s->owner).peak_bytes);
    destroy(s,baseline);
    for(unsigned i=0;i<100;++i){create(s,backend,false);render(s,pixels);destroy(s,baseline);}
}
static void failures(State *s,AsterBackend backend,uint32_t *pixels,bool layout)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;uint32_t *expected=malloc(160*100*4);CHECK(expected);
    for(size_t offset=0;offset<=positions;++offset){
        create(s,backend,false);if(!layout)OK(aster_view_update(s->view));
        size_t start=s->memory.calls;s->memory.fail_at=offset?start+offset:0;
        AsterStatus status=layout?aster_view_update(s->view):aster_view_render(s->view,(AsterDrawTarget){pixels,160,100,160});s->memory.fail_at=0;
        if(!offset)positions=s->memory.calls-start;CHECK(status==ASTER_OK || status==ASTER_NOMEM);render(s,pixels);
        if(!offset){CHECK(pixels[20*160+32]==0xff0000ff);memcpy(expected,pixels,160*100*4);}else CHECK(!memcmp(expected,pixels,160*100*4));
        destroy(s,baseline);
    }
    free(expected);printf("PASS gradient %s allocation retries=%zu\n",layout?"layout":"paint",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    AsterBackend backend=!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO;uint32_t *pixels=malloc(160*100*4);CHECK(pixels);
    behavior(&s,backend,pixels);failures(&s,backend,pixels,true);failures(&s,backend,pixels,false);free(pixels);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes && !s.memory.blocks);puts("PASS SVG gradient lifecycle");return 0;
}
