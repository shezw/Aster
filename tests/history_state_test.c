/* Aster | Same-document state, graph identity, traversal and failed updates | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "test_memory.h"
#include "document_style.h"
#include "navigation_source.h"
#include "../src/resource/resource_internal.h"

static AsterScript *start(TestMemory *memory)
{
    Aster *a=test_instance(memory);AsterDocument *d;AsterScript *s;
    OK(aster_document_create(a,&d));OK(dom_address_install(d,"https://site.test/guide/start",NULL));
    AsterScriptConfig config={.stack_limit=1048576};OK(aster_script_create(d,&config,&s));return s;
}
static void finish(AsterScript *s,TestMemory *m)
{
    Aster *a=s->owner;aster_close(a);OK(aster_destroy(a));CHECK(!m->bytes && !m->blocks);
}
static JSValue eval(AsterScript *s,const char *source)
{return JS_Eval(s->context,source,strlen(source),"<history-test>",JS_EVAL_TYPE_GLOBAL);}
static void check_js(AsterScript *s,const char *source)
{
    JSValue value=eval(s,source);
    if(JS_IsException(value)){
        JSValue ex=JS_GetException(s->context);const char *str=JS_ToCString(s->context,ex);
        fprintf(stderr,"history test: %s\n",str?str:"exception");JS_FreeCString(s->context,str);JS_FreeValue(s->context,ex);
    }
    CHECK(!JS_IsException(value));JS_FreeValue(s->context,value);
}
static void pump(Aster *a)
{uint64_t delay;for(int i=0;i<4;++i)OK(aster_pump(a,32,&delay));}
static void referrer_source(void)
{
    TestMemory m={0};
    Aster *a=test_instance(&m);
    char *value=NULL;
    OK(resource_prepare_referrer(a,"file:///index.html",&value));CHECK(!value);
    OK(resource_prepare_referrer(a,"https://sample:pw@example.org:443/guide?q=1#end",&value));
    CHECK(!strcmp(value,"https://example.org/guide?q=1"));aster_free(a,value);
#if NET_ENABLE && HTTP_ENABLE
    OK(resource_prepare_referrer(a,"https://example.org/path",&value));
    resource_filter_referrer(a,&value,ASTER_REFERRER_DEFAULT,"http://other.test/read");CHECK(!value);
    OK(resource_prepare_referrer(a,"http://127.0.0.1/path",&value));
    resource_filter_referrer(a,&value,ASTER_REFERRER_DOWNGRADE,"http://other.test/");CHECK(!value);
    OK(resource_prepare_referrer(a,"https://example.org/path",&value));
    resource_filter_referrer(a,&value,ASTER_REFERRER_STRICT_ORIGIN,"http://localhost./");
    CHECK(!strcmp(value,"https://example.org/"));aster_free(a,value);
    OK(resource_prepare_referrer(a,"https://example.org/path",&value));
    resource_filter_referrer(a,&value,ASTER_REFERRER_UNSAFE_URL,"http://other.test/");
    CHECK(!strcmp(value,"https://example.org/path"));aster_free(a,value);
#endif
    char large[4200]="https://example.org/";
    size_t prefix=strlen(large);memset(large+prefix,'x',sizeof(large)-prefix-1);large[sizeof(large)-1]=0;
    OK(resource_prepare_referrer(a,large,&value));CHECK(!strcmp(value,"https://example.org/"));aster_free(a,value);
    size_t before=m.calls;
    OK(resource_prepare_referrer(a,"https://example.org/path",&value));
    size_t calls=m.calls-before;aster_free(a,value);
    for(size_t i=1;i<=calls;++i){
        m.fail_at=m.calls+i;
        CHECK(resource_prepare_referrer(a,"https://example.org/path",&value)==ASTER_NOMEM && !value);
        m.fail_at=0;
    }
    aster_close(a);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
}
static void secure_contexts(void)
{
    TestMemory memory={0};AsterScript *s=start(&memory);AsterDocument *d=s->document;
    const char *secure="if(!isSecureContext || !Object.hasOwn(Crypto.prototype,'randomUUID'))throw Error('trusted context')";
    const char *insecure="if(isSecureContext || 'randomUUID' in crypto || typeof crypto.getRandomValues!=='function')throw Error('ordinary context')";
    check_js(s,secure); /* Script attached after committing an HTTPS document. */
    static const struct {const char *url;bool secure;} cases[]={
        {"http://example.org/page",false},{"http://localhost.:8123/",true},{"http://localhost.example.org/",false},
        {"http://dev.localhost/",true},{"http://0x7f000001/",true},{"http://127.0.20.3/",true},{"http://[::1]:8000/",true},
        {"http://192.0.2.1/",false},{"index.html",true},{"about:blank",false},{"https://example.org/",true}
    };
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){
        OK(dom_address_install(d,cases[i].url,NULL));check_js(s,cases[i].secure?secure:insecure);
    }
    finish(s,&memory);
}
static void document_origin(void)
{
    TestMemory memory={0};
    AsterScript *s=start(&memory);
    AsterDocument *doc=s->document;
    check_js(s,"if(document.domain!=='site.test')throw Error('initial host');");
    size_t allocations=0;
    for(size_t fail=0;;++fail){
        OK(dom_address_install(doc,"https://site.test/guide/start",NULL));
        size_t before=memory.calls;
        if(fail)memory.fail_at=before+fail;
        AsterStatus st=dom_address_install(doc,"https://app.example.co.uk:8080/path",NULL);
        memory.fail_at=0;
        if(!fail){CHECK(st==ASTER_OK);allocations=memory.calls-before;}
        else{
            CHECK(st==ASTER_NOMEM && !strcmp(doc->origin_host,"site.test") &&
                  !strcmp(doc->address,"https://site.test/guide/start"));
            OK(dom_address_install(doc,"https://app.example.co.uk:8080/path",NULL));
        }
        if(fail==allocations)break;
    }
#if NET_ENABLE && HTTP_ENABLE
    check_js(s,"document.domain='Example.Co.Uk';"
        "if(document.domain!=='app.example.co.uk' || location.origin!=='https://app.example.co.uk:8080')throw Error('agent origin');"
        "try{document.domain='co.uk';throw Error('public suffix')}catch(e){if(e.name!=='SecurityError')throw e}");
#endif
    AsterDocument *child=NULL;
    OK(dom_derived_document(doc,&child));
    OK(dom_address_install(doc,"http://[0:0::1]:8080/path",NULL));
    CHECK(!strcmp(doc->origin_host,"[::1]") && !strcmp(child->origin_host,"app.example.co.uk"));
    check_js(s,"document.domain='[0::1]';if(document.domain!=='[::1]')throw Error('IPv6')");
    OK(dom_address_install(doc,"http://0x7f000001/path",NULL));
    check_js(s,"document.domain='127.1';if(document.domain!=='127.0.0.1')throw Error('IPv4')");
    OK(dom_address_install(doc,"https://xn--bcher-kva.example/path",NULL));
    check_js(s,"document.domain='b\\u00fccher.example';if(document.domain!=='xn--bcher-kva.example')throw Error('IDN')");
    OK(aster_document_destroy(child));
    OK(aster_document_create(s->owner,&child));
    OK(dom_navigation_blank(child,&(AsterResourceLoadOptions){.base=doc->address,.referrer=doc->address}));
    CHECK(child->secure_context && !strcmp(child->address,"about:blank") && !strcmp(child->origin_host,doc->origin_host));
    AsterDocument *blank_copy;
    OK(dom_clone_document(child,false,&blank_copy));
    OK(aster_document_destroy(child));
    CHECK(!strcmp(blank_copy->address,"about:blank") && !strcmp(blank_copy->origin_host,"xn--bcher-kva.example"));
    OK(aster_document_destroy(blank_copy));
    OK(dom_address_install(doc,"index.html",NULL));
    check_js(s,"if(document.domain!=='')throw Error('local origin')");
    finish(s,&memory);
}
static void behavior(void)
{
    TestMemory m={0};AsterScript *s=start(&m);
    check_js(s,
        "function ok(v,label){if(!v)throw Error(label)}"
        "const doc=document, log=[]; onpopstate=e=>log.push(['pop',e.state===history.state,e.state]);"
        "onhashchange=e=>log.push(['hash',e.oldURL,e.newURL]);"
        "ok(history.state===null && history.length===1,'initial');"
        "let calls=0, a=[,2,,], b=new ArrayBuffer(8), map=new Map, set=new Set;"
        "a.extra='value'; const data={a,b,view:new DataView(b,1,3),bytes:new Uint8Array(b,2,2),map,set,"
        "get value(){++calls;return 14n},regexp:/a+/g,date:new Date(92)};"
        "data.self=data; data.error=new RangeError('range',{cause:data});map.set(map,data);set.add(set);"
        "history.replaceState(data,'','#first');let saved=history.state;"
        "ok(calls===1 && saved===history.state && saved!==data && saved.self===saved,'snapshot');"
        "ok(saved.value===14n && !(0 in saved.a) && !(2 in saved.a) && saved.a.length===3 && saved.a.extra==='value','sparse array');"
        "ok(saved.view.buffer===saved.b && saved.view.byteOffset===1 && saved.bytes.buffer===saved.b,'shared backing');"
        "ok(saved.map.get(saved.map)===saved && saved.set.has(saved.set),'collection cycles');"
        "ok(saved.regexp.source==='a+' && saved.regexp.global && +saved.date===92,'builtins');"
        "ok(saved.error instanceof RangeError && saved.error.message==='range' && saved.error.cause===saved,'error graph');"
        "ok(location.hash==='#first' && !document.querySelector(':target'),'silent rewrite');"
        "for(const v of [()=>0,Symbol(),new WeakMap,new Proxy({},{}),document]){"
        "let name;try{history.pushState(v,'','other')}catch(e){name=e.name}ok(name==='DataCloneError','reject '+typeof v)}"
        "let marker={};try{history.pushState({get a(){throw marker}},'');throw 0}catch(e){ok(e===marker,'getter exception')}"
        "for(const u of ['https://elsewhere.test','http://site.test','https://name@site.test','https://site.test:444']){"
        "let n;try{history.replaceState({},'',u)}catch(e){n=e.name}ok(n==='SecurityError','origin')}"
        "ok(history.state===saved && history.length===1,'failed write atomicity');"
        "history.scrollRestoration='manual';history.pushState({id:2},'', '../next?q=1#other');"
        "ok(history.scrollRestoration==='manual','scroll mode inheritance');history.scrollRestoration='auto';history.replaceState({id:3},'','');"
        "ok(history.length===2 && location.href==='https://site.test/next?q=1#other' && document.baseURI===location.href,'address');"
        "ok(document===doc && log.length===0,'no synchronous events');history.back();"
        "ok(location.pathname==='/next','asynchronous traversal');");
    pump(s->owner);
    check_js(s,
        "ok(location.pathname==='/guide/start' && location.hash==='#first' && document===doc && history.scrollRestoration==='manual','back address');"
        "ok(log.length===2 && log[0][0]==='pop' && log[0][1] && log[0][2].map instanceof Map && log[1][0]==='hash','traversal order');"
        "log.length=0;history.forward();");
    pump(s->owner);
    check_js(s,
        "ok(location.pathname==='/next' && history.state.id===3,'forward');"
        "history.back();");
    pump(s->owner);
    check_js(s,
        "history.pushState(undefined,'','?branch');ok(history.length===2 && history.state===undefined,'truncate');"
        "log.length=0;history.pushState(null,'','?another');history.back()");
    pump(s->owner);
    check_js(s,"ok(log.length===1 && log[0][0]==='pop' && history.state===undefined,'no hash event on same fragment')");
    finish(s,&m);
}
static void faults(void)
{
    size_t positions=0;
    for(size_t fail=0;fail<=positions;++fail){
        TestMemory m={0};AsterScript *s=start(&m);JSContext *ctx=s->context;
        check_js(s,"history.replaceState({old:1},'','#before');globalThis.saved=history.state;"
                   "globalThis.change=()=>history.pushState({list:[1,2,3],map:new Map([[1,2]])},'', '?next#after')");
        JSValue fn=eval(s,"change");size_t before=m.calls;
        if(fail)m.fail_at=before+fail;
        JSValue out=JS_Call(ctx,fn,JS_UNDEFINED,0,NULL);m.fail_at=0;
        if(!fail){positions=m.calls-before;CHECK(!JS_IsException(out));}
        if(JS_IsException(out)){
            JS_FreeValue(ctx,JS_GetException(ctx));
            check_js(s,"if(history.length!==1 || history.state!==saved || location.hash!=='#before')throw Error('partial history write')");
        }else check_js(s,"if(history.length!==2 || history.state.map.get(1)!==2 || location.hash!=='#after')throw Error('lost state')");
        JS_FreeValue(ctx,out);JS_FreeValue(ctx,fn);finish(s,&m);
    }
    printf("history write allocation positions=%zu\n",positions);
}
static void structured_clone(void)
{
    TestMemory memory={0};AsterScript *s=start(&memory);
    check_js(s,
        "function ok(v,msg){if(!v)throw Error(msg)}"
        "function throws(name,f){try{f()}catch(e){ok(e.name===name,e);return}throw Error('missing '+name)}"
        "const b=new ArrayBuffer(4,{maxByteLength:32}), view=new Uint8Array(b), spare=new ArrayBuffer(2);"
        "const v={b,view,get late(){view[0]=42;return b}};v.self=v;"
        "const c=structuredClone(v,{transfer:new Set([b,spare])});"
        "ok(b.detached&&spare.detached&&c===c.self&&c.view.buffer===c.b&&c.late===c.b&&c.view[0]===42,'move');"
        "c.b.resize(12);ok(c.view.length===12,'tracking view');"
        "const a=new ArrayBuffer(2),sentinel={};"
        "throws('DataCloneError',()=>structuredClone(0,{transfer:[a,a]}));ok(!a.detached,'duplicate');"
        "throws('DataCloneError',()=>structuredClone(()=>1,{transfer:[a]}));ok(!a.detached,'invalid graph');"
        "try{structuredClone({get x(){throw sentinel}},{transfer:[a]});throw Error('missing getter exception')}"
        "catch(e){ok(e===sentinel&&!a.detached,'getter exception')}"
        "function* sequence(){yield {};throw sentinel}"
        "try{structuredClone(0,{transfer:sequence()});throw Error('missing iterator exception')}"
        "catch(e){ok(e===sentinel,'iteration precedes validation')}"
        "throws('TypeError',()=>structuredClone());throws('TypeError',()=>structuredClone(1,{transfer:[1]}));"
        "throws('TypeError',()=>structuredClone(1,{transfer:null}));"
        "throws('DataCloneError',()=>structuredClone(1,{transfer:[a,b]}));ok(a.detached,'ordered detachment');"
        "ok(structuredClone(undefined)===undefined&&structuredClone(-0)===0,'primitives');");
    finish(s,&memory);

    size_t positions=0;
    for(size_t fail=0;fail<=positions;++fail){
        TestMemory m={0};s=start(&m);JSContext *ctx=s->context;
        check_js(s,"const b=new ArrayBuffer(8),a={map:new Map([[1,b]]),b};a.self=a;"
                   "function copy(){return structuredClone(a,{transfer:[b]})}");
        JSValue fn=eval(s,"copy");size_t before=m.calls;
        if(fail)m.fail_at=before+fail;
        JSValue result=JS_Call(ctx,fn,JS_UNDEFINED,0,NULL);m.fail_at=0;
        if(!fail){positions=m.calls-before;CHECK(!JS_IsException(result));}
        if(JS_IsException(result))JS_FreeValue(ctx,JS_GetException(ctx));
        JS_FreeValue(ctx,result);JS_FreeValue(ctx,fn);
        check_js(s,"if(structuredClone({v:2}).v!==2)throw Error('unusable after allocation failure')");
        finish(s,&m);
    }
    printf("structuredClone allocation positions=%zu\n",positions);
}
static void media(void)
{
    TestMemory m={0};AsterScript *s=start(&m);
    CssDocumentStyle *styles;OK(css_document_style_acquire(s->document,&styles));
    CssComputeEnvironment env={.width=800,.height=480};
    css_document_style_configure(styles,&env,NULL);
    check_js(s,
        "function ok(v,label){if(!v)throw Error(label)}"
        "let q=matchMedia('(min-width: 640px)'), second=matchMedia('(orientation: landscape)'),log=[];"
        "ok(q instanceof EventTarget && q instanceof MediaQueryList && q.matches && second.matches,'initial matches');"
        "ok(matchMedia(' all AND ( min-width:640px ) , screen and ').media==='(min-width: 640px), not all','media serialization');"
        "ok(matchMedia('(prefers-color-scheme: light)').matches && matchMedia('(prefers-reduced-motion: no-preference)').matches,'preferences');"
        "let cb=e=>{ok(e instanceof MediaQueryListEvent && e.target===q && e.media===q.media && e.matches===q.matches,'event data');log.push(e.matches)};"
        "second.onchange=()=>log.push('second');q.addListener(cb);");
    env.width=390;env.height=844;css_document_style_configure(styles,&env,NULL);
    check_js(s,"ok(!q.matches && !second.matches && !log.length,'live read before change event')");
    OK(script_media_tick(s));
    check_js(s,"ok(log.join(',')==='false,second','event order');q.removeListener(cb);");
    env.width=900;env.height=600;css_document_style_configure(styles,&env,NULL);OK(script_media_tick(s));
    check_js(s,"ok(log.join(',')==='false,second,second','unsubscription');second.onchange=null;");
    finish(s,&m);
}
int main(int argc,char **argv)
{
    if(argc==2 && !strcmp(argv[1],"media"))media();
    else if(argc==2 && !strcmp(argv[1],"clone"))structured_clone();
    else{referrer_source();secure_contexts();document_origin();behavior();faults();}
    return 0;
}
