/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include <math.h>
typedef struct {TestMemory memory;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;size_t errors;} State;
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error){++s->errors;fprintf(stderr,"%.*s\n",(int)length,message);}}
static void evaluate(State *s,const char *code)
{OK(aster_script_evaluate(s->script,code,strlen(code),"transform-test.js",false));CHECK(!s->errors);}
static AsterNode *find(AsterNode *n,const char *id)
{
    AsterStringView s=aster_node_attribute(n,"id",NULL);if(s.length==strlen(id)&&!memcmp(s.data,id,s.length))return n;
    for(AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)){AsterNode *r=find(c,id);if(r)return r;}return NULL;
}
static void create(State *s,AsterBackend backend)
{
    OK(aster_document_create(s->owner,&s->document));AsterScriptConfig js={.context=s,.log=log_message,.stack_limit=4*1024*1024};
    OK(aster_script_create(s->document,&js,&s->script));
    const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.width=320;c.height=240;c.backend=backend;c.fonts=&font;c.font_count=1;OK(aster_view_create(s->document,&c,&s->view));
    const char html[]="<!doctype html><style>body{margin:0}input,textarea,select{position:absolute;top:20px;display:block;"
        "margin:0;border:0;padding:0;transform:rotate(90deg);transform-origin:0 0;font-family:Test;font-size:16px;line-height:20px}"
        "#r{left:80px;width:160px;height:20px}#t{left:260px;width:160px;height:40px}#s{left:180px;width:80px;height:72px}"
        "#scroll{position:absolute;left:20px;top:200px;width:100px;height:30px;overflow:hidden;transform:scale(1.5,1);transform-origin:0 0}"
        "#a{width:200px;height:60px;background-color:red;transform:translate(calc(10% + 5px),min(10%,5px));transform-origin:calc(50% - 1px) 20%}"
        "</style><input id=r type=range min=0 max=100 step=10 value=50><textarea id=t>ABCDEF</textarea>"
        "<select id=s size=3><option>A</option><option>B</option><option>C</option></select><div id=scroll><div id=a></div></div>";
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    evaluate(s,"var r=document.getElementById('r'),t=document.getElementById('t'),s=document.getElementById('s'),offsets=[];function check(x,m){if(!x)throw Error(m)}r.addEventListener('pointerup',e=>offsets.push([e.offsetX,e.offsetY]));");
}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,320,240,320}));}
static void pointer(State *s,AsterInputType type,float x,float y)
{
    AsterInput e={.type=type,.pointer_type=ASTER_POINTER_MOUSE,.pointer_id=1,.x=x,.y=y,.buttons=type<=ASTER_POINTER_MOVE?1:0};
    OK(aster_input_post(s->owner,&e));OK(aster_pump(s->owner,512,NULL));CHECK(!s->errors);
}
static void click(State *s,float x,float y)
{pointer(s,ASTER_POINTER_DOWN,x,y);pointer(s,ASTER_POINTER_UP,x,y);}
static void behavior(State *s,uint32_t *pixels)
{
    render(s,pixels);pointer(s,ASTER_POINTER_DOWN,70,100);pointer(s,ASTER_POINTER_MOVE,70,172);pointer(s,ASTER_POINTER_UP,70,172);
    evaluate(s,"check(r.value==='100','rotated range drag');check(Math.abs(offsets[0][0]-152)<.01&&Math.abs(offsets[0][1]-10)<.01,'inverse pointer offsets');");
    click(s,245,21);evaluate(s,"check(t.selectionStart===0&&t.selectionEnd===0,'rotated text start');");
    click(s,245,160);evaluate(s,"check(t.selectionStart===6&&t.selectionEnd===6,'rotated text end');");
    pointer(s,ASTER_POINTER_DOWN,245,21);pointer(s,ASTER_POINTER_MOVE,245,160);pointer(s,ASTER_POINTER_UP,245,160);
    evaluate(s,"check(t.selectionStart===0&&t.selectionEnd===6,'rotated selection drag');");
    AsterRect caret;OK(aster_view_caret_rect(s->view,&caret));CHECK(caret.width>10&&caret.height<=1.01&&caret.x>=220&&caret.x<260);
    click(s,144,50);evaluate(s,"check(s.selectedIndex===1,'rotated list option');");render(s,pixels);
    AsterNode *root=aster_document_node(s->document),*scroll=find(root,"scroll"),*a=find(root,"a"),*hit;
    OK(aster_view_scroll_to(s->view,scroll,20,10));render(s,pixels);CHECK(pixels[210*320+60]==0xffff0000);
    size_t calls=aster_memory_stats(s->owner).allocation_calls;
    for(unsigned i=0;i<1000;++i)OK(aster_view_scroll_to(s->view,scroll,20+i%20,10));
    CHECK(aster_memory_stats(s->owner).allocation_calls==calls);
    OK(aster_view_hit_test(s->view,60,210,&hit));CHECK(hit==a);
    evaluate(s,"r.style.transform='scale(0)';check(document.elementFromPoint(70,100)!==r,'singular range not hittable');r.style.transform='rotate(90deg)';");render(s,pixels);
}
static void failures(State *s,uint32_t *pixels)
{
    /* Recompute styles and layout so each ordinal covers numeric expression
     * storage, transform lists and view matrices as well as downstream paint. */
    OK(aster_view_resize(s->view,321,240));size_t start=s->memory.calls;OK(aster_view_update(s->view));size_t count=s->memory.calls-start;
    CHECK(count>0&&count<10000);printf("transform layout allocations: %zu\n",count);
    for(size_t i=1;i<=count;++i){
        OK(aster_view_resize(s->view,320+(unsigned)((i+1)&1),240));s->memory.fail_at=s->memory.calls+i;
        AsterStatus status=aster_view_update(s->view);s->memory.fail_at=0;CHECK(status==ASTER_OK||status==ASTER_NOMEM);
        OK(aster_view_update(s->view));
    }
    OK(aster_view_resize(s->view,320,240));OK(aster_view_update(s->view));start=s->memory.calls;render(s,pixels);count=s->memory.calls-start;
    CHECK(count>0&&count<10000);printf("transform paint allocations: %zu\n",count);
    for(size_t i=1;i<=count;++i){
        AsterNode *n=find(aster_document_node(s->document),"a");OK(aster_node_set_attribute(n,"data-paint",i&1?"0":"1",1));OK(aster_view_update(s->view));
        s->memory.fail_at=s->memory.calls+i;AsterStatus status=aster_view_render(s->view,(AsterDrawTarget){pixels,320,240,320});s->memory.fail_at=0;
        CHECK(status==ASTER_OK||status==ASTER_NOMEM);render(s,pixels);
    }
}
int main(int argc,char **argv)
{
    CHECK(argc==3);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    uint32_t *pixels=calloc(320*240,4);CHECK(pixels);size_t baseline=aster_memory_stats(s.owner).live_bytes;
    for(unsigned i=0;i<100;++i){create(&s,backend);behavior(&s,pixels);if(!i)failures(&s,pixels);
        OK(aster_view_destroy(s.view));OK(aster_script_destroy(s.script));OK(aster_document_destroy(s.document));s.document=NULL;s.script=NULL;s.view=NULL;CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    free(pixels);OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);
    puts("PASS: transformed range, text selection, caret, select, input offsets, retained scrolling, singular mutation, allocation failures and 100 lifecycles");return 0;
}
