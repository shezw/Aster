/* Aster | Clipboard default actions with an isolated host writer | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/input.h"
#include "aster/script.h"
#include "aster/view.h"
#include "test_memory.h"

typedef struct {
    TestMemory memory;
    Aster *owner;
    AsterScript *script;
    char written[128];
    size_t writes,errors;
    uint64_t now;
    bool deny;
} State;

static uint64_t clock_ns(void *context){return ((State *)context)->now;}
static void report(void *context,bool error,const char *message,size_t length)
{
    if(error){++((State *)context)->errors;fprintf(stderr,"%.*s\n",(int)length,message);}
}
static AsterStatus write_text(void *context,const char *text,size_t length)
{
    State *s=context;
    if(s->deny)return ASTER_DENIED;
    CHECK(length<sizeof(s->written) && text[length]==0);
    memcpy(s->written,text,length+1);++s->writes;return ASTER_OK;
}
static void evaluate(State *s,const char *source)
{
    OK(aster_script_evaluate(s->script,source,strlen(source),"editor-commands.js",false));CHECK(!s->errors);
}
static void key(State *s,char c,unsigned modifiers)
{
    AsterInput event={.type=ASTER_KEY_DOWN,.modifiers=modifiers};
    event.key[0]=c;snprintf(event.code,sizeof(event.code),"Key%c",c-'a'+'A');
    OK(aster_input_post(s->owner,&event));OK(aster_pump(s->owner,256,NULL));CHECK(!s->errors);
}
static void run(const char *app,AsterBackend backend,bool writer)
{
    State s={0};
    AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();
    config.platform.context=&s;config.platform.allocate=test_allocate;config.platform.deallocate=test_free;
    config.platform.now_ns=clock_ns;config.platform.platform_name="Linux";config.platform.clipboard_write_text=writer?write_text:NULL;
    OK(aster_create(&config,&s.owner));OK(aster_mount(s.owner,app));
    AsterDocument *d;OK(aster_document_create(s.owner,&d));
    AsterScriptConfig js={.context=&s,.log=report};
#ifdef ASTER_TEST_SANITIZED
    js.stack_limit=4*1024*1024;
#endif
    OK(aster_script_create(d,&js,&s.script));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    AsterViewConfig vc;aster_view_config_init(&vc);vc.width=320;vc.height=160;vc.fonts=&font;vc.font_count=1;vc.backend=backend;
    AsterView *v;OK(aster_view_create(d,&vc,&v));
    const char html[]="<!doctype html><meta charset=utf-8><p>one</p><textarea>A😀中B</textarea><input type=password value=secret>";
    AsterHTMLParser *p;OK(aster_html_parser_create(d,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    evaluate(&s,"globalThis.check=(v,k)=>{if(!v)throw Error(k)};var f=document.querySelector('textarea'),pw=document.querySelector('input');"
        "var exec=(n)=>document.execCommand(n),support=(n)=>document.queryCommandSupported(n);var saved,seen=[];"
        "check(Object.getOwnPropertyDescriptor(Document.prototype,'queryCommandSupported').enumerable,'IDL descriptor');"
        "check(!support('paste') && !support('copy\\0suffix'),'unsupported commands');"
        "check(!document.implementation.createHTMLDocument().queryCommandSupported('selectAll'),'inert document');"
        "check(!exec('copy') && !exec('cut'),'no activation');"
        "var dt=new DataTransfer;dt.setData('TeXt','first');dt.setData('URL','#note\\nhttps://example.org');"
        "dt.setData('text/plain','last');var kinds=dt.types;check(Object.isFrozen(kinds)&&kinds===dt.types&&kinds.join()==='text/uri-list,text/plain','frozen stable formats');"
        "check(dt.getData('text')==='last' && dt.getData('url')==='https://example.org/','text and URL aliases');"
        "dt.clearData('TeXT');check(dt.types.join()==='text/uri-list' && kinds.length===2,'independent types snapshot');"
        "var fake=new ClipboardEvent('cut',{clipboardData:dt,bubbles:true,cancelable:true});"
        "check(!fake.isTrusted && fake.clipboardData===dt && new ClipboardEvent('copy').clipboardData===null,'constructed event');"
        "f.dispatchEvent(fake);check(f.value==='A😀中B','synthetic cut');"
        "f.focus();check(exec('SELECTALL') && f.selectionStart===0 && f.selectionEnd===5,'select all control');"
        "f.setSelectionRange(1,4);");
    if(writer){
        evaluate(&s,"check(support('CuT') && support('COPY'),'installed writer');"
            "document.addEventListener('copy',e=>{seen.push(e.type);check(e.isTrusted&&e.cancelable&&e.composed&&e.bubbles,'native flags');saved=e.clipboardData});"
            "f.addEventListener('cut',e=>seen.push(e.type));f.addEventListener('beforeinput',e=>seen.push(e.type+':'+e.inputType));"
            "f.addEventListener('input',e=>seen.push(e.type+':'+e.inputType));");
        key(&s,'c',ASTER_MOD_CONTROL);CHECK(s.writes==1 && !strcmp(s.written,"😀中"));
        evaluate(&s,"check(saved.getData('text')==='' && saved.types.length===0,'detached event data');"
            "saved.setData('text','late');check(saved.types.length===0,'late writes ignored');");
        key(&s,'x',ASTER_MOD_CONTROL);CHECK(s.writes==2 && !strcmp(s.written,"😀中"));
        evaluate(&s,"check(f.value==='AB' && f.selectionStart===1 && f.selectionEnd===1,'cut text');"
            "check(seen.join()==='copy,cut,beforeinput:deleteByCut,input:deleteByCut','event order');"
            "f.select();f.addEventListener('cut',e=>{check(!exec('copy'),'nested command');"
            "e.clipboardData.setData('text','自定义');e.preventDefault()},{once:true});");
        key(&s,'x',ASTER_MOD_CONTROL);CHECK(s.writes==3 && !strcmp(s.written,"自定义"));
        evaluate(&s,"check(f.value==='AB','custom cut preserved text');"
            "f.addEventListener('beforeinput',e=>e.preventDefault(),{once:true});");
        key(&s,'x',ASTER_MOD_CONTROL);CHECK(s.writes==4 && !strcmp(s.written,"AB"));
        evaluate(&s,"check(f.value==='AB','cancelled deletion');f.readOnly=true;");
        key(&s,'x',ASTER_MOD_CONTROL);CHECK(s.writes==4);
        evaluate(&s,"f.removeAttribute('readonly');pw.focus();pw.select();");
        key(&s,'c',ASTER_MOD_CONTROL);key(&s,'x',ASTER_MOD_CONTROL);CHECK(s.writes==4);
        evaluate(&s,"check(pw.value==='secret','password retained');f.focus();f.select();");
        s.deny=true;key(&s,'x',ASTER_MOD_CONTROL);s.deny=false;
        evaluate(&s,"check(f.value==='AB','writer denied before deletion');"
            "f.addEventListener('keydown',e=>{if(e.key==='c'){check(exec('copy'),'trusted keydown command');e.preventDefault()}},{once:true});");
        key(&s,'c',ASTER_MOD_CONTROL);CHECK(s.writes==5 && !strcmp(s.written,"AB"));
        evaluate(&s,"f.addEventListener('keydown',e=>{if(e.key==='j'){check(exec('copy'),'activated script');e.preventDefault()}},{once:true});");
        key(&s,'j',0);CHECK(s.writes==6);
        s.now+=UINT64_C(6000000000);
        evaluate(&s,"check(!exec('copy'),'expired activation');f.blur();var r=document.createRange();"
            "r.selectNodeContents(document.querySelector('p'));getSelection().removeAllRanges();getSelection().addRange(r);");
        key(&s,'c',ASTER_MOD_CONTROL);CHECK(s.writes==7 && !strcmp(s.written,"one"));
        evaluate(&s,"f.focus();f.value='😀';f.setSelectionRange(0,1);");
        key(&s,'c',ASTER_MOD_CONTROL);CHECK(s.writes==8 && !strcmp(s.written,"�"));
        evaluate(&s,"f.oncopy=e=>{e.clipboardData.setData('text','property handler');return false};");
        key(&s,'c',ASTER_MOD_CONTROL);CHECK(s.writes==9 && !strcmp(s.written,"property handler"));
    }else{
        evaluate(&s,"check(!support('copy') && !support('cut'),'provider absent');");
        key(&s,'x',ASTER_MOD_CONTROL);evaluate(&s,"check(f.value==='A😀中B','no clipboard no cut');");CHECK(!s.writes);
    }
    OK(aster_view_destroy(v));OK(aster_script_destroy(s.script));OK(aster_document_destroy(d));aster_close(s.owner);OK(aster_destroy(s.owner));CHECK(!s.memory.bytes && !s.memory.blocks);
}
int main(int argc,char **argv)
{
    (void)test_instance; /* This fixture installs its own platform writer and clock. */
    CHECK(argc==3);AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    run(argv[1],backend,true);run(argv[1],backend,false);
    puts("PASS clipboard commands, trusted and synthetic dispatch, cancellation, ownership and optional host");return 0;
}
