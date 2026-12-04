/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "syntax.h"
#include "values.h"
#include "properties.h"
#include "json_runtime.h"
#include "test_memory.h"
static JSValue span(JSContext *ctx,const CssSyntax *s,CssSpan v)
{ AsterStringView text=css_text(s,v); return JS_NewStringLen(ctx,text.data,text.length); }
static JSValue item_json(JSContext *ctx,const CssSyntax *s,CssItem item)
{
    JSValue row=JS_NewObject(ctx);
    JS_SetPropertyStr(ctx,row,"kind",JS_NewInt32(ctx,item.kind));
    JS_SetPropertyStr(ctx,row,"name",span(ctx,s,item.name));
    JS_SetPropertyStr(ctx,row,"begin",JS_NewUint32(ctx,item.prelude.begin));
    JS_SetPropertyStr(ctx,row,"end",JS_NewUint32(ctx,item.prelude.end));
    JS_SetPropertyStr(ctx,row,"block_begin",JS_NewUint32(ctx,item.block.begin));
    JS_SetPropertyStr(ctx,row,"block_end",JS_NewUint32(ctx,item.block.end));
    JS_SetPropertyStr(ctx,row,"has_block",JS_NewBool(ctx,item.has_block));
    JS_SetPropertyStr(ctx,row,"important",JS_NewBool(ctx,item.important));
    return row;
}
static JSValue process(JSContext *ctx,JSValueConst request)
{
    JSValue text=JS_GetPropertyStr(ctx,request,"text"),ranges=JS_GetPropertyStr(ctx,request,"ranges");
    size_t length; const char *source=JS_ToCStringLen(ctx,&length,text); CHECK(source);
    TestMemory memory={0}; Aster *a=test_instance(&memory); CssSyntax syntax;
    AsterStatus status=css_tokenize(a,source,length,JS_ToBool(ctx,ranges),&syntax);
    JS_FreeCString(ctx,source); JS_FreeValue(ctx,text); JS_FreeValue(ctx,ranges);
    JSValue result=JS_NewObject(ctx),tokens=JS_NewArray(ctx);
    if (status==ASTER_OK) for (size_t i=0;i<syntax.count;++i) {
        const CssToken *t=&syntax.tokens[i]; JSValue row=JS_NewObject(ctx);
        JS_SetPropertyStr(ctx,row,"kind",JS_NewInt32(ctx,t->kind));
        JS_SetPropertyStr(ctx,row,"flags",JS_NewUint32(ctx,t->flags));
        JS_SetPropertyStr(ctx,row,"text",span(ctx,&syntax,t->text));
        JS_SetPropertyStr(ctx,row,"representation",span(ctx,&syntax,t->representation));
        JS_SetPropertyStr(ctx,row,"number",JS_NewFloat64(ctx,t->kind==CSS_UNICODE_RANGE ? 0 : t->number));
        JS_SetPropertyStr(ctx,row,"start",JS_NewUint32(ctx,t->start));
        JS_SetPropertyStr(ctx,row,"end",JS_NewUint32(ctx,t->end));
        JS_SetPropertyStr(ctx,row,"match",JS_NewUint32(ctx,t->match));
        JS_SetPropertyStr(ctx,row,"range_start",JS_NewUint32(ctx,t->kind==CSS_UNICODE_RANGE ? t->range_start : 0));
        JS_SetPropertyStr(ctx,row,"range_end",JS_NewUint32(ctx,t->kind==CSS_UNICODE_RANGE ? t->range_end : 0));
        JS_SetPropertyUint32(ctx,tokens,(uint32_t)i,row);
    }
    JS_SetPropertyStr(ctx,result,"tokens",tokens);
    JSValue mode=JS_GetPropertyStr(ctx,request,"mode");
    if (status==ASTER_OK && JS_IsString(mode)) {
        const char *name=JS_ToCString(ctx,mode); CHECK(name);
        CssRange range={0,(uint32_t)syntax.count-1}; CssItem item;
        range.begin=css_space(&syntax,range.begin,range.end);
        JSValue items=JS_NewArray(ctx); uint32_t count=0; const char *error=NULL;
        if (!strcmp(name,"property")) {
            JSValue key=JS_GetPropertyStr(ctx,request,"property"); size_t n;
            const char *property=JS_ToCStringLen(ctx,&n,key); CHECK(property); CssExpansion expansion;
            CssProperty id=css_property_find((AsterStringView){property,n}); bool valid=css_expand(id,&syntax,range,&expansion);
            JS_SetPropertyStr(ctx,result,"valid",JS_NewBool(ctx,valid));
            if (valid) for (size_t i=0;i<expansion.count;++i) {
                CssAssignment *a=&expansion.entries[i]; JSValue row=JS_NewObject(ctx);
                JS_SetPropertyStr(ctx,row,"property",JS_NewString(ctx,css_property_name(a->property)));
                JS_SetPropertyStr(ctx,row,"pending",JS_NewBool(ctx,a->pending));
                const char *value=a->literal; size_t length=value ? strlen(value) : syntax.tokens[a->value.end-1].end-syntax.tokens[a->value.begin].start;
                if (!value) value=syntax.input.data+syntax.tokens[a->value.begin].start;
                JS_SetPropertyStr(ctx,row,"value",JS_NewStringLen(ctx,value,length));
                if (a->second.begin<a->second.end) JS_SetPropertyStr(ctx,row,"second",JS_NewStringLen(ctx,syntax.input.data+syntax.tokens[a->second.begin].start,
                    syntax.tokens[a->second.end-1].end-syntax.tokens[a->second.begin].start));
                JS_SetPropertyUint32(ctx,items,count++,row);
            }
            JS_FreeCString(ctx,property); JS_FreeValue(ctx,key);
        } else if (!strcmp(name,"color")) {
            CssColor color; JSValue value=JS_NULL;
            if (css_color(&syntax,range,&color)) {
                if (color.space==CSS_CURRENT_COLOR) value=JS_NewString(ctx,"currentcolor");
                else {
                    float current[4]={0,0,0,1},rgba[4]; css_color_rgba(&color,current,rgba); value=JS_NewArray(ctx);
                    for (uint32_t c=0;c<4;++c) JS_SetPropertyUint32(ctx,value,c,JS_NewFloat64(ctx,rgba[c]));
                }
            }
            JS_SetPropertyStr(ctx,result,"color",value);
        } else if (!strcmp(name,"An+B")) {
            int32_t a,b; JSValue ab=JS_NULL;
            if (css_anb(&syntax,range,&a,&b)) {
                ab=JS_NewArray(ctx); JS_SetPropertyUint32(ctx,ab,0,JS_NewInt32(ctx,a)); JS_SetPropertyUint32(ctx,ab,1,JS_NewInt32(ctx,b));
            }
            JS_SetPropertyStr(ctx,result,"anb",ab);
        } else if (!strcmp(name,"one_declaration")) {
            uint32_t end=range.begin;
            while (end<range.end && syntax.tokens[end].kind!=CSS_SEMICOLON) end=css_skip(&syntax,end);
            if (range.begin==range.end) error="empty";
            else if (!css_declaration(&syntax,(CssRange){range.begin,end>range.end ? range.end : end},&item)) error="invalid";
            else JS_SetPropertyUint32(ctx,items,count++,item_json(ctx,&syntax,item));
        } else {
            CssParseMode parsing=!strcmp(name,"stylesheet") ? CSS_STYLESHEET :
                !strcmp(name,"declaration_list") ? CSS_DECLARATIONS :
                !strcmp(name,"blocks_contents") ? CSS_BLOCK_CONTENTS : CSS_RULE_LIST;
            while (css_next_item(&syntax,&range,parsing,&item)) {
                JS_SetPropertyUint32(ctx,items,count++,item_json(ctx,&syntax,item));
                if (!strcmp(name,"one_rule")) {
                    if (css_space(&syntax,range.begin,range.end)<range.end) error="extra-input";
                    break;
                }
            }
            if (!strcmp(name,"one_rule") && !count) error="empty";
        }
        JS_SetPropertyStr(ctx,result,"items",items);
        if (error) JS_SetPropertyStr(ctx,result,"error",JS_NewString(ctx,error));
        JS_FreeCString(ctx,name);
    }
    JS_FreeValue(ctx,mode);
    JS_SetPropertyStr(ctx,result,"status",JS_NewString(ctx,aster_status_string(status)));
    JS_SetPropertyStr(ctx,result,"peak",JS_NewInt64(ctx,(int64_t)aster_memory_stats(a).peak_bytes));
    css_syntax_destroy(&syntax); CHECK(aster_memory_stats(a).live_blocks==1);
    OK(aster_destroy(a)); CHECK(!memory.blocks); return result;
}
int main(void)
{
    JSRuntime *runtime=json_runtime(); CHECK(runtime); JSContext *ctx=JS_NewContext(runtime); CHECK(ctx);
    char *line=NULL; size_t capacity=0; ssize_t length;
    while ((length=getline(&line,&capacity,stdin))>=0) {
        JSValue request=JS_ParseJSON(ctx,line,(size_t)length,"css-test"); CHECK(!JS_IsException(request));
        JSValue result=process(ctx,request); JS_FreeValue(ctx,request);
        JSValue json=JS_JSONStringify(ctx,result,JS_UNDEFINED,JS_UNDEFINED); JS_FreeValue(ctx,result);
        const char *output=JS_ToCString(ctx,json); CHECK(output); puts(output); fflush(stdout);
        JS_FreeCString(ctx,output); JS_FreeValue(ctx,json);
    }
    free(line); JS_FreeContext(ctx); JS_FreeRuntime(runtime); return 0;
}
