/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "../src/dom/navigation_source.h"

typedef struct {
    TestMemory memory;
    size_t calls, last_length;
    bool fail;
} RandomSource;

static AsterStatus fill(void *context, void *output, size_t length)
{
    RandomSource *source=context;
    ++source->calls;
    source->last_length=length;
    if(source->fail){((uint8_t *)output)[0]=0xff;return ASTER_IO;}
    memset(output, 0x3c, length);
    return ASTER_OK;
}

static AsterNode *find_tag(AsterNode *node, const char *tag)
{
    const char *name=aster_node_name(node);
    if(name && !strcmp(name,tag))return node;
    for(AsterNode *child=aster_node_first_child(node);child;child=aster_node_next_sibling(child)){
        AsterNode *found=find_tag(child,tag);
        if(found)return found;
    }
    return NULL;
}

static void evaluate(AsterScript *script, const char *source)
{
    OK(aster_script_evaluate(script,source,strlen(source),"crypto-scripting-test.js",false));
}

static void log_message(void *unused, bool error, const char *message, size_t length)
{
    (void)unused;
    if(error)fprintf(stderr,"%.*s\n",(int)length,message);
}

int main(int argc,char **argv)
{
    (void)test_instance;
    CHECK(argc==3);
    RandomSource source={0};
    AsterConfig config;
    aster_config_init(&config);
    config.platform=aster_posix_platform();
    config.platform.context=&source;
    config.platform.allocate=test_allocate;
    config.platform.deallocate=test_free;
    config.platform.random_bytes=fill;
    Aster *instance;
    OK(aster_create(&config,&instance));
    OK(aster_mount(instance,argv[1]));
    AsterDocument *doc;
    OK(aster_document_create(instance,&doc));
    AsterViewConfig settings;
    aster_view_config_init(&settings);
    settings.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    AsterViewFont font={.family="Test",.path="NotoSans-Regular.ttf"};
    settings.fonts=&font;
    settings.font_count=1;
    AsterView *view;
    OK(aster_view_create(doc,&settings,&view));
    OK(aster_view_resize(view,320,180));
    const char html[]="<!doctype html><style>body{margin:0}noscript{display:block!important;height:27px}"
        "@media(scripting){main{width:88px}}@media(scripting:none){main{width:123px}}</style>"
        "<body><noscript>enable JavaScript</noscript><main>editor</main></body>";
    AsterHTMLParser *parser;
    OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));
    OK(aster_html_parser_destroy(parser));
    AsterNode *main_node=find_tag(aster_document_node(doc),"main");
    AsterNode *notice=find_tag(aster_document_node(doc),"noscript");
    CHECK(main_node && notice);
    AsterRect rect;
    OK(aster_view_node_rect(view,main_node,&rect));
    CHECK(rect.y==27 && rect.width==123);
    AsterScriptConfig script_config={.log=log_message,.stack_limit=4*1024*1024};
    AsterScript *script;
    OK(aster_script_create(doc,&script_config,&script));
    OK(aster_view_node_rect(view,main_node,&rect));
    CHECK(rect.y==0 && rect.width==88);
    CHECK(aster_view_node_rect(view,notice,&rect)==ASTER_NOT_FOUND);
    evaluate(script,
        "function check(x){if(!x)throw Error('assertion failed')} "
        "function throws(f,name){try{f()}catch(e){check(e.name===name);return}throw Error('expected '+name)}"
        "check(matchMedia('(scripting)').matches && matchMedia('(scripting: enabled)').matches);"
        "check(!matchMedia('(scripting: none)').matches && !matchMedia('(scripting: initial-only)').matches);"
        "check(document.querySelector('noscript').textContent==='enable JavaScript' && document.querySelector('noscript').getClientRects().length===0);"
        "check(window.crypto===crypto && crypto instanceof Crypto);"
        "throws(()=>new Crypto(),'TypeError');throws(()=>Crypto.prototype.getRandomValues.call({},new Uint8Array(0)),'TypeError');"
        "throws(()=>crypto.getRandomValues(),'TypeError');throws(()=>crypto.getRandomValues(new ArrayBuffer(1)),'TypeError');"
        "throws(()=>crypto.getRandomValues({[Symbol.toStringTag]:'Uint8Array'}),'TypeError');"
        "throws(()=>crypto.getRandomValues(new Proxy(new Uint8Array(1),{})),'TypeError');"
        "throws(()=>crypto.getRandomValues(new Uint8Array(new ArrayBuffer(5,{maxByteLength:7}))),'TypeError');"
        "if(typeof SharedArrayBuffer!=='undefined')throws(()=>crypto.getRandomValues(new Uint8Array(new SharedArrayBuffer(2))),'TypeError');"
        "const backing=new Uint8Array(65540), sub=backing.subarray(2,65538);"
        "check(crypto.getRandomValues(sub)===sub && sub.every(v=>v===60));"
        "check(backing[1]===0 && backing[65538]===0);"
        "check(crypto.getRandomValues(sub.subarray(0,0)).length===0);"
        "throws(()=>crypto.getRandomValues(backing),'QuotaExceededError');"
        "const detached=new Uint8Array(8);detached.buffer.transfer();check(crypto.getRandomValues(detached)===detached);");
    CHECK(source.calls==1 && source.last_length==65536);
    source.fail=true;
    evaluate(script,"const failed=new Int32Array(1);throws(()=>crypto.getRandomValues(failed),'OperationError');check(failed[0]===0);"
        "throws(()=>new QuotaExceededError('',{quota:-1}),'RangeError');"
        "throws(()=>new QuotaExceededError('',{quota:8,requested:7}),'RangeError');"
        "check(new QuotaExceededError('',{quota:8,requested:9}).requested===9);");
    CHECK(source.calls==2 && source.last_length==4);
    OK(aster_script_destroy(script));
    OK(aster_view_node_rect(view,main_node,&rect));
    CHECK(rect.y==27 && rect.width==123);
    OK(aster_view_destroy(view));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(instance));
    CHECK(source.memory.blocks==0);

    source.fail=false;source.calls=0;
    OK(aster_create(&config,&instance));
    OK(aster_document_create(instance,&doc));
    OK(dom_navigation_blank(doc,&(AsterResourceLoadOptions){.base="https://app.example/"}));
    OK(aster_script_create(doc,&script_config,&script));
    evaluate(script,"if(!isSecureContext || crypto.randomUUID()!=='3c3c3c3c-3c3c-4c3c-bc3c-3c3c3c3c3c3c')throw Error('UUID bits')");
    CHECK(source.calls==1 && source.last_length==16);
    source.fail=true;
    evaluate(script,"let err;try{crypto.randomUUID()}catch(e){err=e.name}if(err!=='OperationError')throw Error('entropy failure')");
    CHECK(source.calls==2 && source.last_length==16);
    OK(aster_script_destroy(script));OK(aster_document_destroy(doc));OK(aster_destroy(instance));CHECK(!source.memory.blocks);

    config.platform.random_bytes=NULL;
    OK(aster_create(&config,&instance));
    OK(aster_document_create(instance,&doc));
    OK(aster_script_create(doc,&script_config,&script));
    evaluate(script,"if(isSecureContext || 'randomUUID' in Crypto.prototype)throw Error('opaque initial document');"
        "const empty=new Uint8Array(0);if(crypto.getRandomValues(empty)!==empty)throw Error('empty view');"
        "let problem;try{crypto.getRandomValues(new Uint8Array(1))}catch(e){problem=e.name}"
        "if(problem!=='OperationError')throw Error('missing secure provider');");
    OK(aster_script_destroy(script));
    OK(aster_document_destroy(doc));
    OK(aster_document_create(instance,&doc));
    OK(dom_navigation_blank(doc,&(AsterResourceLoadOptions){.base="file:///index.html"}));
    OK(aster_script_create(doc,&script_config,&script));
    evaluate(script,"let err;try{crypto.randomUUID()}catch(e){err=e.name}if(err!=='OperationError')throw Error('missing UUID provider')");
    OK(aster_script_destroy(script));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(instance));
    CHECK(source.memory.blocks==0);
    return 0;
}
