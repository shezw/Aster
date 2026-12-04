/* Aster | Server-Timing field parsing | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "timing_internal.h"
#include "network_internal.h"
#include <math.h>

static bool space(char c){return c==' ' || c=='\t';}
static char *trim(char *text)
{
    while(space(*text))++text;
    char *end=text+strlen(text);
    while(end>text && space(end[-1]))--end;
    *end=0;return text;
}
/* Split in-place without treating quoted punctuation as delimiters. */
static char *part(char **cursor,char delimiter)
{
    char *start=*cursor,*p=start;bool quoted=false;
    for(;*p;++p){
        if(*p=='\\' && quoted && p[1]){++p;continue;}
        if(*p=='"')quoted=!quoted;
        else if(*p==delimiter && !quoted){*p=0;*cursor=p+1;return start;}
    }
    *cursor=p;return start;
}
static char *parameter(char *p)
{
    p=trim(p);
    if(*p!='"')return p;
    char *out=++p,*start=out;
    while(*p && *p!='"'){
        if(*p=='\\' && p[1])++p;
        *out++=*p++;
    }
    *out=0;return start;
}
static bool keyword(const char *p,const char *lower)
{
    while(*p && *lower){
        char c=*p++;
        if(c>='A' && c<='Z')c=(char)(c-'A'+'a');
        if(c!=*lower++)return false;
    }
    return !*p && !*lower;
}
static bool digit(char c){return c>='0' && c<='9';}
static bool decimal(const char *s)
{
    if(*s=='-' || *s=='+')++s;
    const char *whole=s;
    while(digit(*s))++s;
    bool digits=s!=whole;
    if(*s=='.'){
        const char *fraction=++s;
        while(digit(*s))++s;
        digits|=s!=fraction;
    }
    if(!digits)return false;
    if(*s=='e' || *s=='E'){
        ++s;if(*s=='+' || *s=='-')++s;
        if(!digit(*s))return false;
        while(digit(*s))++s;
    }
    return !*s;
}
static JSValue metric(JSContext *ctx,JSValueConst create,char *name,char *params)
{
    char *description=NULL,*duration=NULL;
    while(*params){
        char *key=part(&params,';');
        char *value=strchr(key,'=');
        if(value)*value++=0;else value=key+strlen(key);
        key=trim(key);
        if(!description && keyword(key,"desc"))description=parameter(value);
        else if(!duration && keyword(key,"dur"))duration=parameter(value);
    }
    double ms=0;
    if(duration && decimal(duration)){
        JSValue number=JS_NewString(ctx,duration);
        if(JS_IsException(number))return JS_EXCEPTION;
        int err=JS_ToFloat64(ctx,&ms,number);JS_FreeValue(ctx,number);
        if(err<0)return JS_EXCEPTION;
        if(!isfinite(ms))ms=0;
    }
    if(!description)description="";
    JSValue args[]={script_network_latin1(ctx,name,strlen(name)),JS_NewFloat64(ctx,ms),JS_UNDEFINED};
    if(!JS_IsException(args[0]))args[2]=script_network_latin1(ctx,description,strlen(description));
    JSValue value=JS_IsException(args[0]) || JS_IsException(args[2])?JS_EXCEPTION:
        JS_Call(ctx,create,JS_UNDEFINED,3,(JSValueConst *)args);
    for(int i=0;i<3;++i)JS_FreeValue(ctx,args[i]);
    return value;
}
JSValue script_server_metrics(JSContext *ctx,const char *fields,JSValueConst create)
{
    JSValue list=JS_NewArray(ctx);
    if(JS_IsException(list) || !fields || !*fields)return list;
    char *storage=js_strdup(ctx,fields);
    if(!storage){JS_FreeValue(ctx,list);return JS_EXCEPTION;}
    char *remaining=storage;uint32_t index=0;
    while(*remaining){
        char *params=part(&remaining,',');
        char *name=trim(part(&params,';'));
        if(!*name)continue;
        JSValue item=metric(ctx,create,name,params);
        if(JS_IsException(item) || JS_DefinePropertyValueUint32(ctx,list,index++,item,JS_PROP_C_W_E)<0){
            JS_FreeValue(ctx,list);list=JS_EXCEPTION;break;
        }
    }
    js_free(ctx,storage);return list;
}
