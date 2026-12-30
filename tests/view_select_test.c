/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "select.h"
typedef struct {TestMemory memory;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;size_t errors;bool expected;} State;
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error){++s->errors;if(!s->expected)fprintf(stderr,"%.*s\n",(int)length,message);}if(length==5&&!memcmp(message,"close",5))aster_close(s->owner);}
static void evaluate(State *s,const char *code)
{OK(aster_script_evaluate(s->script,code,strlen(code),"select-test.js",false));CHECK(!s->errors);}
static void create(State *s,AsterBackend backend)
{
    OK(aster_document_create(s->owner,&s->document));AsterScriptConfig js={.context=s,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    js.stack_limit=4*1024*1024;
#endif
    OK(aster_script_create(s->document,&js,&s->script));
    const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"}};AsterViewConfig c;aster_view_config_init(&c);c.width=360;c.height=260;c.backend=backend;c.fonts=fonts;c.font_count=1;
    OK(aster_view_create(s->document,&c,&s->view));
    const char html[]="<!doctype html><style>body{margin:0}select{display:block;box-sizing:border-box;width:180px;height:30px;margin:0 0 10px;padding:2px;border:1px solid black;font-family:Test;font-size:16px;line-height:20px}#b,#c{width:160px;height:102px}</style><select id=a><option value=a>Alpha</option><option disabled value=b>Beta</option><optgroup label=Group><option value=c>Charlie</option><option value=d>Delta</option></optgroup></select><div style=\"display:flex;gap:20px\"><select id=b multiple size=4><option>A</option><option>B</option><option disabled>C</option><option>D</option><option>E</option><option>F</option></select><select id=c multiple size=4><option>One</option><option>Two</option><option>Three</option></select></div><select id=d disabled><option>Disabled</option><option>Other</option></select>";
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    evaluate(s,"var a=document.getElementById('a'),b=document.getElementById('b'),c=document.getElementById('c'),d=document.getElementById('d'),events=[];function check(x,m){if(!x)throw Error(m)};for(const type of ['input','change'])document.addEventListener(type,e=>events.push([e.type,e.target.id,e.target.value,e.isTrusted,e.bubbles,e.cancelable,e.composed,e instanceof InputEvent]));");
}
static void destroy(State *s)
{OK(aster_view_destroy(s->view));if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));s->view=NULL;s->script=NULL;s->document=NULL;}
static AsterStatus post(State *s,AsterInput input)
{AsterStatus status=aster_input_post(s->owner,&input);return status==ASTER_OK?aster_pump(s->owner,512,NULL):status;}
static void pointer(State *s,AsterInputType type,float x,float y,bool touch,uint64_t id,uint32_t modifiers)
{OK(post(s,(AsterInput){.type=type,.pointer_type=touch?ASTER_POINTER_TOUCH:ASTER_POINTER_MOUSE,.pointer_id=id,.x=x,.y=y,.modifiers=modifiers,.buttons=type<=ASTER_POINTER_MOVE?1:0}));CHECK(!s->errors);}
static void click(State *s,float x,float y,uint32_t modifiers)
{pointer(s,ASTER_POINTER_DOWN,x,y,false,1,modifiers);pointer(s,ASTER_POINTER_UP,x,y,false,1,modifiers);}
static void key(State *s,const char *name,uint32_t modifiers)
{AsterInput e={.type=ASTER_KEY_DOWN,.modifiers=modifiers};snprintf(e.key,sizeof(e.key),"%s",name);OK(post(s,e));CHECK(!s->errors);}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,360,260,360}));}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    create(s,backend);render(s,pixels);uint32_t before=pixels[36*360+100];
    click(s,80,15,0);render(s,pixels);CHECK(before!=pixels[36*360+100]);evaluate(s,"check(a.value==='a'&&events.length===0,'open is not a selection');");
    click(s,80,30+24*3+12,0);evaluate(s,"check(a.value==='c','popup above overlapping list');check(events.length===2,'one commit');check(events[0][0]==='input'&&events[1][0]==='change','event order');check(events.every(e=>e[3]&&e[4]&&!e[5]&&!e[7]),'trusted Event flags');check(events[0][6]&&!events[1][6],'composed flags');events=[];");
    key(s,"Home",0);key(s,"ArrowDown",0);evaluate(s,"check(a.value==='c','skip disabled option');a.value='a';");key(s,"ArrowDown",0);evaluate(s,"check(a.value==='c','script change refreshes keyboard position');");
    key(s," ",0);key(s,"End",0);key(s,"Escape",0);evaluate(s,"check(a.value==='c','cancel popup preserves value');");
    key(s," ",0);key(s,"End",0);key(s,"Enter",0);evaluate(s,"check(a.value==='d','keyboard popup commit');a.onkeydown=e=>e.preventDefault();events=[];");key(s,"Home",0);evaluate(s,"check(a.value==='d'&&events.length===0,'cancel key');a.onkeydown=null;a.onpointerdown=e=>e.preventDefault();");
    click(s,80,15,0);render(s,pixels);CHECK(pixels[36*360+100]==before);evaluate(s,"a.onpointerdown=null;a.onclick=e=>e.preventDefault();");click(s,80,15,0);render(s,pixels);CHECK(pixels[36*360+100]==before);evaluate(s,"a.onclick=null;");
    click(s,80,15,0);click(s,340,240,0);render(s,pixels);CHECK(pixels[36*360+100]==before);
    click(s,50,55,0);click(s,50,79,ASTER_MOD_CONTROL);evaluate(s,"check(b.selectedOptions.length===2,'ctrl additive list selection');");
    key(s,"ArrowDown",ASTER_MOD_SHIFT);evaluate(s,"check(b.selectedOptions.length===2&&b[1].selected&&b[3].selected,'shift selection skips disabled option');");
    key(s,"End",0);evaluate(s,"check(b.value==='F','list end');");render(s,pixels);
    key(s,"Home",0);evaluate(s,"check(b.value==='A','list home');b.selectedIndex=-1;c.selectedIndex=-1;events=[];");
    pointer(s,ASTER_POINTER_DOWN,50,55,true,11,0);pointer(s,ASTER_POINTER_DOWN,240,79,true,12,0);
    pointer(s,ASTER_POINTER_UP,50,55,true,11,0);pointer(s,ASTER_POINTER_UP,240,79,true,12,0);
    evaluate(s,"check(b.value==='A'&&c.value==='Two','independent list touches: '+b.value+'/'+c.value+' '+JSON.stringify(c.getBoundingClientRect())+' hit='+(document.elementFromPoint(240,79)||{}).id);check(events.filter(e=>e[0]==='change').length===2,'touch commits');events=[];");
    pointer(s,ASTER_POINTER_DOWN,50,79,true,13,0);pointer(s,ASTER_POINTER_UP,50,79,true,13,0);
    evaluate(s,"check(b.selectedOptions.length===2,'touch toggles multiple without keyboard modifiers');events=[];");
    click(s,80,167,0);evaluate(s,"check(d.value==='Disabled'&&events.length===0,'disabled select');a.focus();");
    OK(post(s,(AsterInput){.type=ASTER_TEXT_INPUT,.text="Ch",.text_length=2}));evaluate(s,"check(a.value==='c','typeahead');");
    key(s," ",0);evaluate(s,"a.remove();");render(s,pixels);key(s,"Escape",0);
    evaluate(s,"b.focus();b.oninput=()=>b.remove();events=[];");key(s,"End",0);evaluate(s,"check(!b.isConnected,'remove in input');check(events.filter(e=>e[0]==='change').length===0,'no detached change');");destroy(s);
}
static void failures(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;
    for(size_t fail=0;fail<=positions;++fail){
        create(s,backend);evaluate(s,"a.focus();");render(s,pixels);size_t start=s->memory.calls;s->memory.fail_at=fail?start+fail:0;s->expected=true;
        AsterInput e={.type=ASTER_KEY_DOWN};snprintf(e.key,sizeof(e.key),"End");AsterStatus status=post(s,e);CHECK(status==ASTER_OK||status==ASTER_NOMEM||status==ASTER_INVALID);
        if(!fail){positions=s->memory.calls-start;CHECK(positions>0&&positions<5000);}
        s->memory.fail_at=0;s->expected=false;s->errors=0;evaluate(s,"events=[];a.focus();a.value='a';");key(s,"End",0);evaluate(s,"check(a.value==='d','select recovers');");render(s,pixels);
        destroy(s);CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
    }
    printf("PASS: select input/event recovery at %zu allocation positions\n",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==3||argc==4);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));uint32_t *pixels=calloc(360*260,4);CHECK(pixels);
    size_t baseline=aster_memory_stats(s.owner).live_bytes;for(unsigned i=0;i<100;++i){behavior(&s,backend,pixels);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    failures(&s,backend,pixels);create(&s,backend);OK(aster_script_destroy(s.script));s.script=NULL;
    click(&s,80,15,0);click(&s,80,114,0);AsterNode *n=NULL;for(AsterNode *p=s.document->nodes;p;p=p->all_next){AsterStringView id=aster_node_attribute(p,"id",NULL);if(id.length==1&&id.data[0]=='a')n=p;}CHECK(n&&dom_select_index(n)==2);render(&s,pixels);
    if(argc==4){FILE *f=fopen(argv[3],"wb");CHECK(f);CHECK(fwrite(pixels,4,360*260,f)==360*260);CHECK(!fclose(f));}
    destroy(&s);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);create(&s,backend);evaluate(&s,"a.focus();a.oninput=()=>console.log('close');");
    AsterInput e={.type=ASTER_KEY_DOWN};snprintf(e.key,sizeof(e.key),"End");CHECK(post(&s,e)==ASTER_CLOSED);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);free(pixels);puts("PASS: select popup/list rendering, keyboard, mouse, touch, cancellation, 100 lifecycles, no-JS and close callback");return 0;
}
