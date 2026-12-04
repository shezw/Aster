/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tree_internal.h"
#include "json_runtime.h"
#include "aster/script.h"
#include "test_memory.h"
typedef struct { JSContext *js; JSValue errors; unsigned count; } Errors;
static void script_log(void *context,bool error,const char *text,size_t length)
{ (void)context; if (error) fprintf(stderr,"Script: %.*s\n",(int)length,text); }
static void error(void *context,const char *code,size_t line,size_t col)
{
    Errors *e=context; JSValue entry=JS_NewObject(e->js);
    JS_SetPropertyStr(e->js,entry,"code",JS_NewString(e->js,code));
    JS_SetPropertyStr(e->js,entry,"line",JS_NewInt64(e->js,(int64_t)line));
    JS_SetPropertyStr(e->js,entry,"col",JS_NewInt64(e->js,(int64_t)col));
    JS_SetPropertyUint32(e->js,e->errors,e->count++,entry);
}
static void prop(JSContext *js,JSValue o,const char *key,const HtmlBuffer *b)
{ CHECK(JS_SetPropertyStr(js,o,key,JS_NewStringLen(js,html_string(b),b->length))>=0); }
typedef struct { AsterNode *node; unsigned depth; bool content; } Entry;
static JSValue dump(JSContext *js,AsterDocument *d,AsterNode *root)
{
    /* Test-host work stack. The runtime traversal/collector does not allocate it. */
    size_t capacity=1,count=0;
    for (AsterDocument *owner=d->owner->documents;owner;owner=owner->next) capacity+=owner->node_count*2;
    Entry *stack=malloc(capacity*sizeof(*stack)); CHECK(stack);
    for (AsterNode *n=root->last;n;n=n->prev) stack[count++]=(Entry){n,0,false};
    JSValue result=JS_NewArray(js); unsigned index=0;
    while (count) {
        Entry entry=stack[--count]; AsterNode *n=entry.node; JSValue row=JS_NewObject(js);
        JS_SetPropertyStr(js,row,"depth",JS_NewInt32(js,(int32_t)entry.depth));
        if (entry.content) JS_SetPropertyStr(js,row,"type",JS_NewString(js,"content"));
        else {
            JS_SetPropertyStr(js,row,"type",JS_NewInt32(js,n->type));
            JS_SetPropertyStr(js,row,"ns",JS_NewInt32(js,n->ns));
            prop(js,row,"name",&n->name); prop(js,row,"data",&n->data);
            const HtmlBuffer empty={0};
            const DomDocumentType *doctype=n->type==ASTER_NODE_DOCTYPE ? (const DomDocumentType *)n : NULL;
            prop(js,row,"public",doctype ? &doctype->public_id : &empty);
            prop(js,row,"system",doctype ? &doctype->system_id : &empty);
            JSValue attrs=JS_NewArray(js);
            for (size_t i=0;i<n->attribute_count;++i) {
                DomAttribute *a=&n->attributes[i]; JSValue attr=JS_NewObject(js);
                prop(js,attr,"name",&a->name); prop(js,attr,"prefix",&a->prefix); prop(js,attr,"value",&a->value);
                JS_SetPropertyStr(js,attr,"ns",JS_NewInt32(js,a->ns)); JS_SetPropertyUint32(js,attrs,(uint32_t)i,attr);
            }
            JS_SetPropertyStr(js,row,"attrs",attrs);
        }
        JS_SetPropertyUint32(js,result,index++,row);
        if (!entry.content && n->template_content) { CHECK(count<capacity); stack[count++]=(Entry){n->template_content,entry.depth+1,true}; }
        for (AsterNode *child=n->last;child;child=child->prev) { CHECK(count<capacity); stack[count++]=(Entry){child,entry.depth+1,false}; }
    }
    free(stack); return result;
}
static JSValue process(JSContext *js,JSValue request)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
    Errors errors={.js=js,.errors=JS_NewArray(js)};
    JSValue v=JS_GetPropertyStr(js,request,"script"); bool scripting=JS_ToBool(js,v); JS_FreeValue(js,v);
    v=JS_GetPropertyStr(js,request,"context"); AsterNode *context=NULL;
    if (!JS_IsNull(v)) {
        const char *name=JS_ToCString(js,v); CHECK(name); AsterNamespace ns=ASTER_NS_HTML; const char *local=name;
        if (!strncmp(name,"svg ",4)) { ns=ASTER_NS_SVG; local=name+4; }
        else if (!strncmp(name,"math ",5)) { ns=ASTER_NS_MATHML; local=name+5; }
        OK(aster_node_create(d,ASTER_NODE_ELEMENT,ns,local,NULL,0,&context)); JS_FreeCString(js,name);
    }
    JS_FreeValue(js,v);
    AsterScript *script=NULL;
    AsterScriptConfig script_config={.log=script_log,.stack_limit=1024*1024};
    if (scripting) {
        AsterStatus init=aster_script_create(d,&script_config,&script);
        if (init!=ASTER_OK) {
            AsterMemoryStats stats=aster_memory_stats(a);
            fprintf(stderr,"Script creation failed: live=%zu peak=%zu allocation_failures=%llu\n",
                stats.live_bytes,stats.peak_bytes,(unsigned long long)stats.allocation_failures);
        }
        OK(init);
    }
    AsterHTMLOptions options={scripting,error,&errors}; AsterHTMLParser *parser;
    OK(aster_html_parser_create(d,context,&options,&parser));
    v=JS_GetPropertyStr(js,request,"chunk"); uint32_t chunk=0; JS_ToUint32(js,&chunk,v); JS_FreeValue(js,v); CHECK(chunk);
    JSValue points=JS_GetPropertyStr(js,request,"points"); v=JS_GetPropertyStr(js,points,"length");
    uint32_t length=0; JS_ToUint32(js,&length,v); JS_FreeValue(js,v);
    uint32_t *data=malloc(((size_t)length+1)*sizeof(*data)); CHECK(data);
    for (uint32_t i=0;i<length;++i) { v=JS_GetPropertyUint32(js,points,i); CHECK(JS_ToUint32(js,&data[i],v)==0); JS_FreeValue(js,v); }
    JS_FreeValue(js,points);
    AsterStatus status=ASTER_OK;
    for (size_t i=0;i<length && status==ASTER_OK;) {
        size_t n=length-i; if (n>chunk) n=chunk;
        status=html_tokenizer_codepoints(&parser->tokenizer,data+i,n,false); i+=n;
    }
    if (status==ASTER_OK) status=html_tokenizer_codepoints(&parser->tokenizer,NULL,0,true);
    free(data);
    JSValue result=JS_NewObject(js);
    JS_SetPropertyStr(js,result,"tree",dump(js,d,aster_html_parser_result(parser)));
    JS_SetPropertyStr(js,result,"errors",errors.errors);
    JS_SetPropertyStr(js,result,"mode",JS_NewInt32(js,d->mode));
    JS_SetPropertyStr(js,result,"status",JS_NewString(js,aster_status_string(status)));
    JS_SetPropertyStr(js,result,"nodes",JS_NewInt64(js,(int64_t)d->node_count));
    JS_SetPropertyStr(js,result,"peak",JS_NewInt64(js,(int64_t)aster_memory_stats(a).peak_bytes));
    aster_html_parser_destroy(parser); aster_node_release(context);
    aster_script_destroy(script);
    OK(aster_document_destroy(d)); CHECK(aster_memory_stats(a).live_blocks==1);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks); return result;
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
