/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "gfx_internal.h"
#include "aster/script.h"
#include "test_memory.h"
typedef struct {TestMemory memory;uint64_t now;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;size_t errors;} State;
static uint64_t now(void *opaque){return ((State *)opaque)->now;}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error){++s->errors;fprintf(stderr,"%.*s\n",(int)length,message);}}
static void eval(State *s,const char *text)
{OK(aster_script_evaluate(s->script,text,strlen(text),"color-test.js",false));CHECK(!s->errors);}
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView v=aster_node_attribute(n,"id",NULL);if(v.length==strlen(id)&&!memcmp(v.data,id,v.length))return n;
    for(AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)){AsterNode *r=find(c,id);if(r)return r;}return NULL;
}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,400,320,400}));}
static void fresh(State *s,uint32_t *pixels,uint32_t *reference)
{
    render(s,pixels);s->view->paint_dirty=true;render(s,reference);
    size_t different=0;for(size_t i=0;i<400*320;++i)different+=pixels[i]!=reference[i];
    if(different)fprintf(stderr,"retained/fresh differing pixels: %zu at %llu\n",different,(unsigned long long)s->now);
    CHECK(!different);
}
static void create(State *s,AsterBackend backend)
{
    s->now=1;OK(aster_document_create(s->owner,&s->document));AsterScriptConfig js={.context=s,.log=log_message,.stack_limit=4*1024*1024};
    OK(aster_script_create(s->document,&js,&s->script));
    const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"},{.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"},{.path="NotoSansCJKsc-Regular.otf",.family="CJK"}};
    AsterViewConfig c;aster_view_config_init(&c);c.width=400;c.height=320;c.backend=backend;c.fonts=fonts;c.font_count=3;
    OK(aster_view_create(s->document,&c,&s->view));
    const char html[]="<!doctype html><style>body{margin:0;font:14px Test,Arabic,CJK;background:white}.ink{color:red;transition:color 1s linear}"
        "#p{position:absolute;left:8px;top:8px;width:180px;height:65px;color:transparent;background-color:transparent;transition:color 1s linear,background-color 1s linear}"
        "#p span{position:relative;left:3px;background-color:currentColor}input,textarea,select{position:absolute;font:14px Test,Arabic,CJK}"
        "#edit{left:220px;top:8px;width:140px;height:62px}#check{left:220px;top:85px}#radio{left:250px;top:85px}"
        "#range{left:220px;top:118px;width:150px;height:20px}#select{left:220px;top:154px;width:155px;height:30px}"
        "#list{left:220px;top:195px;width:155px;height:85px}#placeholder{left:8px;top:95px;width:180px;height:28px}"
        "#button{position:absolute;left:8px;top:143px;width:180px;height:34px}"
        "#border{position:absolute;left:8px;top:200px;width:160px;height:70px;border:6px solid red;border-radius:12px;transition:border-color 1s linear}"
        "</style><div id=p class=ink>office e&#x301; العربية 你好 <span>Aster</span></div>"
        "<textarea id=edit class=ink>office e&#x301;\nالعربية 你好</textarea><input id=check class=ink type=checkbox checked><input id=radio class=ink type=radio checked>"
        "<input id=range class=ink type=range value=65><select id=select class=ink><option>office مرحبا</option><option>你好</option></select>"
        "<select id=list class=ink size=3><option>Alpha</option><option>العربية</option><option>你好</option></select>"
        "<input id=placeholder class=ink placeholder=Placeholder><button id=button class=ink>office e&#x301; 你好</button><div id=border></div>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(s->document,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    OK(aster_view_focus(s->view,find(aster_document_node(s->document),"edit"),false));
}
static void behavior(State *s,uint32_t *pixels,uint32_t *reference)
{
    render(s,pixels);eval(s,"for(const e of document.querySelectorAll('.ink'))e.style.color='rgba(0,0,255,.5)';"
        "document.getElementById('p').style.backgroundColor='rgba(0,255,0,.4)';"
        "var b=document.getElementById('border');b.style.borderTopColor='green';b.style.borderRightColor='blue';b.style.borderBottomColor='yellow';b.style.borderLeftColor='transparent';");
    render(s,pixels);OK(aster_pump(s->owner,512,NULL));s->now=100000001;render(s,pixels);
    AsterDrawNode *draws=s->view->graphics->nodes;AsterPath *paths=s->view->graphics->paths;AsterImage *images=s->view->graphics->images;
    ViewNode *nodes=s->view->nodes;size_t calls=s->memory.calls;
    for(unsigned i=101;i<=399;++i){s->now=1+(uint64_t)i*1000000;OK(aster_view_update(s->view));
        CHECK(!s->view->paint_dirty&&s->view->nodes==nodes&&s->view->graphics->nodes==draws&&s->view->graphics->paths==paths&&s->view->graphics->images==images);}
    CHECK(s->memory.calls==calls);
    /* A cache miss can fail halfway through repainting an existing image.
     * The view must reject that frame and rebuild cleanly on the next attempt. */
    s->now=500000001;aster_text_trim_cache(s->view->text);s->memory.fail_at=s->memory.calls+1;
    CHECK(aster_view_update(s->view)==ASTER_NOMEM);s->memory.fail_at=0;CHECK(s->view->dirty);
    fresh(s,pixels,reference);s->now=750000001;fresh(s,pixels,reference);s->now=1000000001;fresh(s,pixels,reference);OK(aster_pump(s->owner,512,NULL));
    /* A separately painted select popup owns retained layouts; its unselected
     * labels follow color, while selected/disabled system colors stay fixed. */
    AsterRect rect;OK(aster_view_node_rect(s->view,find(aster_document_node(s->document),"select"),&rect));
    for(unsigned i=0;i<2;++i){AsterInput e={.type=i?ASTER_POINTER_UP:ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.x=(float)(rect.x+rect.width/2),.y=(float)(rect.y+rect.height/2),.buttons=i?0:1};OK(aster_input_post(s->owner,&e));OK(aster_pump(s->owner,512,NULL));}
    CHECK(s->view->picker);eval(s,"document.getElementById('select').style.color='green';");render(s,pixels);
    s->now+=500000000;fresh(s,pixels,reference);
    /* Changing which root/body background propagates to the canvas is a
     * structural paint change, unlike ordinary color samples. */
    eval(s,"document.documentElement.style.transition='background-color 1s linear';document.body.style.backgroundColor='red';");render(s,pixels);
    eval(s,"document.documentElement.style.backgroundColor='rgba(0,255,0,.5)';");render(s,pixels);
    s->now+=500000000;fresh(s,pixels,reference);s->now+=500000000;fresh(s,pixels,reference);
    eval(s,"document.documentElement.style.backgroundColor='transparent';");render(s,pixels);
    s->now+=500000000;fresh(s,pixels,reference);s->now+=500000000;fresh(s,pixels,reference);
    CHECK(!s->errors);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);s.owner->config.platform.now_ns=now;
    OK(aster_mount(s.owner,argv[1]));size_t baseline=aster_memory_stats(s.owner).live_bytes;
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));uint32_t *pixels=calloc(400*320,4),*reference=calloc(400*320,4);CHECK(pixels&&reference);
    for(unsigned cycle=0;cycle<20;++cycle){create(&s,backend);behavior(&s,pixels,reference);OK(aster_view_destroy(s.view));OK(aster_script_destroy(s.script));OK(aster_document_destroy(s.document));CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    free(pixels);free(reference);OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);
    puts("PASS: retained color paths/images,299 allocation-free updates,full-resubmit pixels,transparent/currentColor,controls/popup/canvas,view OOM recovery,20 clean lifecycles");return 0;
}
