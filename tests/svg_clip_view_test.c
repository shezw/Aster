/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "aster/script.h"
#include "test_memory.h"
typedef struct {TestMemory memory;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;} State;
static const char source[]="<!doctype html><style>html,body{margin:0;background-color:white}svg{display:block}</style>"
    "<svg id=root width=160 height=100><defs>"
    "<clipPath id=inside><rect id=inner width=160 height=100 /></clipPath>"
    "<clipPath id=clip clip-path='url(#inside)'>"
    "<rect id=left x=10 y=10 width=30 height=30 />"
    "<path id=right d='M60 10H90V40H60Z' clip-rule=evenodd /></clipPath>"
    "</defs><rect id=shape width=160 height=100 fill=red clip-path='url(#clip)' /></svg>";
static void log_message(void *p,bool error,const char *m,size_t n){(void)p;if(error)fprintf(stderr,"%.*s\n",(int)n,m);}
static void evaluate(State *s,const char *text){OK(aster_script_evaluate(s->script,text,strlen(text),"clip-test.js",false));}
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
static void pixel(uint32_t *p,unsigned x,unsigned y,bool red){CHECK(p[y*160+x]==(red?0xffff0000u:0xffffffffu));}
static void destroy(State *s,size_t baseline)
{
    if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));
    s->view=NULL;s->script=NULL;s->document=NULL;CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend,true);render(s,pixels);
    pixel(pixels,20,20,true);pixel(pixels,70,20,true);pixel(pixels,45,20,false);
    evaluate(s,"function check(v,m){if(!v)throw Error(m)}var clip=document.getElementById('clip'),shape=document.getElementById('shape'),left=document.getElementById('left'),inner=document.getElementById('inner');"
        "check(CSS.supports('clip-path','url(#clip)'),'support');"
        "var before=document.getElementById('root').getBoundingClientRect();"
        "check(before.width===160&&before.height===100,'unclipped geometry');");
    size_t stable=0;
    for(unsigned i=0;i<100;++i){
        evaluate(s,"left.setAttribute('x','20');");render(s,pixels);pixel(pixels,15,20,false);pixel(pixels,45,20,true);
        evaluate(s,"left.setAttribute('x','10');");render(s,pixels);pixel(pixels,15,20,true);pixel(pixels,45,20,false);
        if(i==2)stable=aster_memory_stats(s->owner).live_bytes;else if(i>2)CHECK(aster_memory_stats(s->owner).live_bytes==stable);
    }
    evaluate(s,"inner.setAttribute('width','50');");render(s,pixels);pixel(pixels,20,20,true);pixel(pixels,70,20,false);
    evaluate(s,"clip.setAttribute('id','renamed');");render(s,pixels);pixel(pixels,150,90,true);
    evaluate(s,"clip.setAttribute('id','clip');clip.style.transform='translate(10px,5px)';");render(s,pixels);pixel(pixels,15,20,false);pixel(pixels,45,20,true);
    evaluate(s,"clip.style.transform='none';clip.setAttribute('display','none');");render(s,pixels);pixel(pixels,20,20,true);pixel(pixels,70,20,false);
    evaluate(s,"inner.remove();");render(s,pixels);for(unsigned i=0;i<160*100;++i)CHECK(pixels[i]==0xffffffff);
    evaluate(s,"clip.removeAttribute('clip-path');");render(s,pixels);pixel(pixels,20,20,true);pixel(pixels,70,20,true);
    evaluate(s,"left.remove();");render(s,pixels);pixel(pixels,20,20,false);pixel(pixels,70,20,true);
    evaluate(s,"clip.appendChild(left);clip.setAttribute('clip-path','url(#clip)');");render(s,pixels);pixel(pixels,20,20,true);pixel(pixels,70,20,true);
    evaluate(s,"clip.remove();");render(s,pixels);pixel(pixels,150,90,true);
    evaluate(s,"var after=document.getElementById('root').getBoundingClientRect();check(after.width===before.width&&after.height===before.height,'clip must not change geometry');");
    printf("PASS clip JS mutation/references live=%zu peak=%zu\n",aster_memory_stats(s->owner).live_bytes,aster_memory_stats(s->owner).peak_bytes);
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
        if(!offset){pixel(pixels,20,20,true);memcpy(expected,pixels,160*100*4);}else CHECK(!memcmp(expected,pixels,160*100*4));
        destroy(s,baseline);
    }
    free(expected);printf("PASS clip %s allocation retries=%zu\n",layout?"layout":"paint",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    AsterBackend backend=!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO;uint32_t *pixels=malloc(160*100*4);CHECK(pixels);
    behavior(&s,backend,pixels);failures(&s,backend,pixels,true);failures(&s,backend,pixels,false);free(pixels);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes && !s.memory.blocks);puts("PASS SVG clip lifecycle");return 0;
}
