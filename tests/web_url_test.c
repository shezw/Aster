/* Aster | URL ownership, failed writes and live query parameter lifetime | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../src/resource/web_url.h"
#include "../src/resource/data_url.h"
#include "test_memory.h"

static void close_instance(Aster *a,TestMemory *memory)
{
    aster_close(a);
    CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));
    OK(aster_destroy(a));CHECK(!memory->bytes && !memory->blocks);
}
static const char initial[]="https://example.test:8080/read?a=b#heading";
static const char unicode_url[]="https://猫.例子.测试:443/本/../文?搜索=一#章";

static void fault_test(void)
{
    size_t calls=0,peak=0;
    for(size_t fail=0;!fail || fail<=calls;++fail){
        TestMemory m={0};Aster *a=test_instance(&m);
        WebUrl u={0};OK(web_url_parse(a,initial,strlen(initial),NULL,&u));
        size_t start=m.calls;if(fail)m.fail_at=start+fail;
        AsterStatus st=web_url_set(a,&u,WEB_HREF,unicode_url,strlen(unicode_url));
        if(!fail){
            OK(st);calls=m.calls-start;peak=aster_memory_stats(a).peak_bytes;
        }else CHECK(st==ASTER_NOMEM);
        m.fail_at=0;
        HtmlBuffer href={0};OK(web_url_read(a,&u,WEB_HREF,&href));
        if(fail)CHECK(!strcmp(html_string(&href),initial));
        html_buffer_free(a,&href);web_url_free(a,&u);close_instance(a,&m);
    }
    printf("URL href allocation positions=%zu peak_including_instance=%zu\n",calls,peak);
}

static void data_bodies(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);
    a->config.resource_limit_bytes=4;
    AsterStringView type={0};HtmlBuffer body={0};
    size_t start=memory.calls;
    CHECK(web_data_url_decode(a,"data:,12345",&body,&type)==ASTER_LIMIT);
    CHECK(web_data_url_decode(a,"data:;base64,MTIzNDU=",&body,&type)==ASTER_LIMIT);
    CHECK(web_data_url_decode(a,"data:;base64,A",&body,&type)==ASTER_CORRUPT);
    CHECK(web_data_url_decode(a,"data:missing-comma",&body,&type)==ASTER_CORRUPT);
    OK(web_data_url_decode(a,"data:,#ignored",&body,&type));
    CHECK(memory.calls==start && !body.data && !body.length && web_mime_is(type,"text/plain"));
    memory.fail_at=start+1;
    CHECK(web_data_url_decode(a,"data:,abc",&body,&type)==ASTER_NOMEM && !body.data);
    memory.fail_at=0;
    OK(web_data_url_decode(a,"data:Text/X; BASE64,%41AECAw%3D%3D#ignored",&body,&type));
    CHECK(web_mime_is(type,"text/x") && body.length==4 && body.capacity==5);
    CHECK(!memcmp(body.data,"\0\1\2\3",4) && body.data[4]==0);
    html_buffer_free(a,&body);
    OK(web_data_url_decode(a,"data:text /invalid,%zz?",&body,&type));
    CHECK(web_mime_is(type,"text/plain") && body.length==4 && !strcmp(body.data,"%zz?"));
    html_buffer_free(a,&body);
    close_instance(a,&memory);
}

static JSValue evaluate(AsterScript *script,const char *source)
{
    JSValue result=JS_Eval(script->context,source,strlen(source),"<url-test>",JS_EVAL_TYPE_GLOBAL);
    if(JS_IsException(result))script_report_exception(script);
    CHECK(!JS_IsException(result));return result;
}
static void data_script_lifecycle(void)
{
    const char page[]="<!doctype html><script>let hits='';</script>"
        "<script src='data:,hits+=1234567890' onerror='hits+=1'></script>"
        "<script src='data:,hits+=2'></script><script>hits+=3</script>"
        "<script type=module src='data:text/javascript,hits+=1234567890' onerror='hits+=4'></script>";
    for(unsigned cancel=0;cancel<3;++cancel){
        TestMemory memory={0};Aster *a=test_instance(&memory);
        AsterDocument *doc;AsterScript *script;AsterHTMLParser *parser;
        a->config.resource_limit_bytes=8;
        a->config.policy.network=false;
        a->config.policy.local_files=false;
        OK(aster_document_create(a,&doc));
        AsterScriptConfig config={.stack_limit=1048576};
        OK(aster_script_create(doc,&config,&script));
        AsterHTMLOptions options={.scripting=true};
        OK(aster_html_parser_create(doc,NULL,&options,&parser));
        OK(aster_html_parser_feed(parser,page,sizeof(page)-1,true));
        CHECK(aster_html_parser_paused(parser));
        if(cancel==1)OK(aster_html_parser_destroy(parser));
        else if(cancel==2)OK(aster_script_destroy(script));
        else{
            for(unsigned n=0;n<10;++n)OK(aster_pump(a,64,NULL));
            CHECK(!aster_html_parser_paused(parser));
            JSValue result=evaluate(script,"hits==='1234'");
            CHECK(JS_ToBool(script->context,result));JS_FreeValue(script->context,result);
            OK(aster_html_parser_destroy(parser));
        }
        OK(aster_pump(a,64,NULL));
        close_instance(a,&memory);
    }
}

static void params_fault_test(void)
{
    size_t required=0;
    for(size_t fail=0;!fail || fail<=required;++fail){
        TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *doc;AsterScript *s;
        OK(aster_document_create(a,&doc));AsterScriptConfig config={.stack_limit=1048576};
        OK(aster_script_create(doc,&config,&s));JSContext *ctx=s->context;
        JSValue u=evaluate(s,"new URL('https://example.org/?a=old')");
        JSValue p=JS_GetPropertyStr(ctx,u,"searchParams"),fn=JS_GetPropertyStr(ctx,p,"set");
        JSValue args[]={JS_NewString(ctx,"a"),JS_NewString(ctx,"+ new")};
        size_t start=m.calls;if(fail)m.fail_at=start+fail;
        JSValue result=JS_Call(ctx,fn,p,2,args);m.fail_at=0;
        bool failed=JS_IsException(result);
        if(!fail){CHECK(!failed);required=m.calls-start;}
        if(failed)JS_FreeValue(ctx,JS_GetException(ctx));
        else JS_FreeValue(ctx,result);
        JSValue text=JS_GetPropertyStr(ctx,u,"search");const char *query=JS_ToCString(ctx,text);
        CHECK(query && !strcmp(query,failed?"?a=old":"?a=%2B+new"));
        JS_FreeCString(ctx,query);JS_FreeValue(ctx,text);
        JSValue live=JS_ToString(ctx,p);query=JS_ToCString(ctx,live);
        CHECK(query && !strcmp(query,failed?"a=old":"a=%2B+new"));
        JS_FreeCString(ctx,query);JS_FreeValue(ctx,live);
        JS_FreeValue(ctx,args[0]);JS_FreeValue(ctx,args[1]);JS_FreeValue(ctx,fn);
        JS_FreeValue(ctx,p);JS_FreeValue(ctx,u);close_instance(a,&m);
    }
    printf("URLSearchParams live mutation allocation positions=%zu\n",required);
}
static void lifetime(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *doc;AsterScript *s;
    OK(aster_document_create(a,&doc));AsterScriptConfig config={.stack_limit=1048576};
    OK(aster_script_create(doc,&config,&s));
    JSValue test=evaluate(s,"(function(){"
        "let u=new URL('https://example.com/?a=0'),p=u.searchParams;"
        "if(p!==u.searchParams)throw Error('identity');"
        "for(let i=0;i<100;i++){u.search='?a='+i;p.append('a','tail');"
        "if(u.search!=='?a='+i+'&a=tail'||p.get('a')!==String(i))throw Error('live query');}"
        "u=null;p.sort();return p.getAll('a').join(',')==='99,tail';})");
    JSContext *ctx=s->context;
    size_t after_warmup=0;
    for(size_t cycle=0;cycle<=100;++cycle){
        JSValue result=JS_Call(ctx,test,JS_UNDEFINED,0,NULL);
        CHECK(!JS_IsException(result) && JS_ToBool(ctx,result));JS_FreeValue(ctx,result);
        JS_RunGC(s->runtime);
        if(!cycle)after_warmup=m.bytes;else CHECK(m.bytes==after_warmup);
    }
    printf("URL live parameters: cycles=100 updates_per_cycle=100 steady_bytes=%zu heap_peak=%zu\n",
           after_warmup,aster_memory_stats(a).peak_bytes);
    JS_FreeValue(ctx,test);close_instance(a,&m);
}
static void blob_url_lifecycle(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *doc;AsterScript *s;
    OK(aster_document_create(a,&doc));AsterScriptConfig config={.stack_limit=1048576};
    OK(aster_script_create(doc,&config,&s));
    const char *test_js=
        "globalThis.blobDone=false;globalThis.blobErr=null;"
        "(async()=>{"
        "  let threw=false;try{URL.createObjectURL({});}catch(e){threw=e instanceof TypeError;}"
        "  if(!threw)throw Error('non-blob accepted');"
        "  const b1=new Blob(['export const val=123;'],{type:'text/javascript'});"
        "  const u1=URL.createObjectURL(b1);"
        "  if(!u1.startsWith('blob:'))throw Error('bad blob url: '+u1);"
        "  const r1=await fetch(u1);if(r1.status!==200||await r1.text()!=='export const val=123;')throw Error('fetch blob failed');"
        "  const m1=await import(u1);if(m1.val!==123)throw Error('import blob module failed');"
        "  const b2=new Blob(['{\"ok\":99}'],{type:'application/json'});"
        "  const u2=URL.createObjectURL(b2);"
        "  const m2=await import(u2,{with:{type:'json'}});if(m2.default.ok!==99)throw Error('import json blob failed');"
        "  const b3=new Blob(['globalThis.blobClassic=77;'],{type:'text/javascript'});"
        "  const u3=URL.createObjectURL(b3);"
        "  const html=document.createElement('html');document.appendChild(html);"
        "  const sc=document.createElement('script');sc.src=u3;"
        "  await new Promise((res,rej)=>{sc.onload=res;sc.onerror=()=>rej(Error('blob script err'));html.appendChild(sc);});"
        "  if(globalThis.blobClassic!==77)throw Error('classic blob script failed');"
        "  URL.revokeObjectURL(u1);URL.revokeObjectURL(u2);URL.revokeObjectURL(u3);"
        "  let fetchFailed=false;try{await fetch(u1);}catch(e){fetchFailed=true;}"
        "  if(!fetchFailed)throw Error('revoked blob still fetchable');"
        "  globalThis.blobDone=true;"
        "})().catch(e=>{globalThis.blobErr=String(e);});";
    JSValue res=evaluate(s,test_js);JS_FreeValue(s->context,res);
    for(unsigned n=0;n<30;++n){OK(aster_pump(a,64,NULL));OK(aster_script_checkpoint(s));}
    JSValue err=evaluate(s,"globalThis.blobErr");
    if(!JS_IsNull(err)){
        const char *es=JS_ToCString(s->context,err);
        fprintf(stderr,"blob test error: %s\n",es?es:"?");
        JS_FreeCString(s->context,es);
    }
    CHECK(JS_IsNull(err));JS_FreeValue(s->context,err);
    JSValue done=evaluate(s,"globalThis.blobDone");
    CHECK(JS_ToBool(s->context,done));JS_FreeValue(s->context,done);
    close_instance(a,&m);
}
int main(void){data_bodies();data_script_lifecycle();fault_test();params_fault_test();lifetime();blob_url_lifecycle();return 0;}
