/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 * JSON-lines conformance host. QuickJS here only transports test JSON;
 * all tokenizer allocations use the independently checked Aster allocator. */
#include "html_internal.h"
#include "json_runtime.h"
#include "test_memory.h"
typedef struct { JSContext *js; JSValue tokens, errors; unsigned token_count, error_count; HtmlBuffer chars; Aster *a; } Output;
static JSValue string(JSContext *js,const HtmlBuffer *b) { return JS_NewStringLen(js,html_string(b),b->length); }
static void set(JSContext *js,JSValue obj,unsigned i,JSValue value) { CHECK(JS_SetPropertyUint32(js,obj,i,value)>=0); }
static void flush(Output *o)
{
    if (!o->chars.length) return;
    JSValue token=JS_NewArray(o->js); set(o->js,token,0,JS_NewString(o->js,"Character")); set(o->js,token,1,string(o->js,&o->chars));
    set(o->js,o->tokens,o->token_count++,token); html_buffer_clear(&o->chars);
}
static AsterStatus receive(HtmlTokenizer *t,const HtmlToken *k,void *context)
{
    Output *o=context; (void)t;
    if (k->type==HTML_CHARACTER) return html_buffer_cp(o->a,&o->chars,k->character) ? ASTER_OK : ASTER_NOMEM;
    flush(o); if (k->type==HTML_EOF) return ASTER_OK;
    JSContext *js=o->js; JSValue token=JS_NewArray(js);
    const char *name=k->type==HTML_START_TAG ? "StartTag" : k->type==HTML_END_TAG ? "EndTag" :
        k->type==HTML_COMMENT ? "Comment" : k->type==HTML_DOCTYPE ? "DOCTYPE" : "ProcessingInstruction";
    set(js,token,0,JS_NewString(js,name));
    if (k->type==HTML_COMMENT) set(js,token,1,string(js,&k->data));
    else if (k->type==HTML_DOCTYPE) {
        set(js,token,1,k->name.length ? string(js,&k->name) : JS_NULL);
        set(js,token,2,k->public_present ? string(js,&k->public_id) : JS_NULL);
        set(js,token,3,k->system_present ? string(js,&k->system_id) : JS_NULL);
        set(js,token,4,JS_NewBool(js,!k->force_quirks));
    } else {
        set(js,token,1,string(js,&k->name));
        if (k->type==HTML_PI) set(js,token,2,string(js,&k->data));
        if (k->type==HTML_START_TAG) {
            JSValue attrs=JS_NewObjectProto(js,JS_NULL);
            for (size_t i=0;i<k->attribute_count;++i) if (!k->attributes[i].duplicate)
                CHECK(JS_SetPropertyStr(js,attrs,html_string(&k->attributes[i].name),string(js,&k->attributes[i].value))>=0);
            set(js,token,2,attrs); if (k->self_closing) set(js,token,3,JS_TRUE);
        }
    }
    set(js,o->tokens,o->token_count++,token); return ASTER_OK;
}
static void parse_error(void *context,const char *code,size_t line,size_t column)
{
    Output *o=context; JSValue e=JS_NewObject(o->js);
    JS_SetPropertyStr(o->js,e,"code",JS_NewString(o->js,code));
    JS_SetPropertyStr(o->js,e,"line",JS_NewInt64(o->js,(int64_t)line));
    JS_SetPropertyStr(o->js,e,"col",JS_NewInt64(o->js,(int64_t)column));
    set(o->js,o->errors,o->error_count++,e);
}
static JSValue process(JSContext *js,JSValue request)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory);
    Output o={.js=js,.tokens=JS_NewArray(js),.errors=JS_NewArray(js),.a=a};
    HtmlTokenizer t; html_tokenizer_init(&t,a,receive,parse_error,&o);
    JSValue v=JS_GetPropertyStr(js,request,"state"); const char *state=JS_ToCString(js,v); CHECK(state);
    if (!strcmp(state,"RCDATA state")) t.state=HT_RCDATA;
    else if (!strcmp(state,"RAWTEXT state")) t.state=HT_RAWTEXT;
    else if (!strcmp(state,"Script data state")) t.state=HT_SCRIPT;
    else if (!strcmp(state,"PLAINTEXT state")) t.state=HT_PLAINTEXT;
    else if (!strcmp(state,"CDATA section state")) t.state=HT_CDATA;
    else CHECK(!strcmp(state,"Data state"));
    JS_FreeCString(js,state); JS_FreeValue(js,v);
    v=JS_GetPropertyStr(js,request,"lastStartTag"); const char *tag=JS_ToCString(js,v); CHECK(tag);
    CHECK(html_tokenizer_last_tag(&t,tag)); JS_FreeCString(js,tag); JS_FreeValue(js,v);
    v=JS_GetPropertyStr(js,request,"chunk"); uint32_t chunk=0; JS_ToUint32(js,&chunk,v); JS_FreeValue(js,v); CHECK(chunk);
    JSValue points=JS_GetPropertyStr(js,request,"points"); v=JS_GetPropertyStr(js,points,"length");
    uint32_t length=0; JS_ToUint32(js,&length,v); JS_FreeValue(js,v);
    uint32_t *data=malloc(((size_t)length+1)*sizeof(*data)); CHECK(data);
    for (uint32_t i=0;i<length;++i) { v=JS_GetPropertyUint32(js,points,i); CHECK(JS_ToUint32(js,&data[i],v)==0); JS_FreeValue(js,v); }
    JS_FreeValue(js,points);
    AsterStatus s=ASTER_OK;
    for (size_t i=0;i<length && s==ASTER_OK;) {
        size_t count=length-i; if (count>chunk) count=chunk;
        s=html_tokenizer_codepoints(&t,data+i,count,false); i+=count;
    }
    if (s==ASTER_OK) s=html_tokenizer_codepoints(&t,NULL,0,true);
    free(data); flush(&o);
    JSValue result=JS_NewObject(js);
    JS_SetPropertyStr(js,result,"output",o.tokens); JS_SetPropertyStr(js,result,"errors",o.errors);
    JS_SetPropertyStr(js,result,"status",JS_NewString(js,aster_status_string(s)));
    JS_SetPropertyStr(js,result,"peak",JS_NewInt64(js,(int64_t)aster_memory_stats(a).peak_bytes));
    html_buffer_free(a,&o.chars); html_tokenizer_destroy(&t);
    CHECK(aster_memory_stats(a).live_blocks==1); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    return result;
}
int main(void)
{
    JSRuntime *rt=json_runtime(); CHECK(rt); JSContext *js=JS_NewContext(rt); CHECK(js);
    char *line=NULL; size_t capacity=0; ssize_t length;
    while ((length=getline(&line,&capacity,stdin))>=0) {
        JSValue request=JS_ParseJSON(js,line,(size_t)length,"conformance"); CHECK(!JS_IsException(request));
        JSValue result=process(js,request); JS_FreeValue(js,request);
        JSValue json=JS_JSONStringify(js,result,JS_UNDEFINED,JS_UNDEFINED); JS_FreeValue(js,result);
        const char *output=JS_ToCString(js,json); CHECK(output); puts(output); fflush(stdout);
        JS_FreeCString(js,output); JS_FreeValue(js,json);
    }
    free(line); JS_FreeContext(js); JS_FreeRuntime(rt); return 0;
}
