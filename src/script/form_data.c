/* Aster | Ordered form entries, native control collection and multipart bodies | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "network_internal.h"
#include <string.h>

typedef struct {JSValue name,value;} Field;
typedef struct {Aster *owner;Field *fields;size_t count,capacity;} Form;
static JSClassID form_class;
static void release(JSRuntime *rt,Field f)
{JS_FreeValueRT(rt,f.name);JS_FreeValueRT(rt,f.value);}
static void finalize(JSRuntime *rt,JSValue obj)
{
    Form *f=JS_GetOpaque(obj,form_class);if(!f)return;
    for(size_t i=0;i<f->count;++i)release(rt,f->fields[i]);
    aster_free(f->owner,f->fields);aster_free(f->owner,f);
}
static void trace(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark)
{
    Form *f=JS_GetOpaque(obj,form_class);if(!f)return;
    for(size_t i=0;i<f->count;++i){JS_MarkValue(rt,f->fields[i].name,mark);JS_MarkValue(rt,f->fields[i].value,mark);}
}
static bool append(JSContext *ctx,Form *f,JSValueConst name,JSValueConst value)
{
    if(f->count==f->capacity){
        size_t cap=f->capacity?f->capacity*2:4;
        if(cap<f->capacity || cap>SIZE_MAX/sizeof(Field))return false;
        Field *items=aster_reallocate(f->owner,f->fields,cap*sizeof(*items));
        if(!items)return false;
        f->fields=items;f->capacity=cap;
    }
    f->fields[f->count++]=(Field){JS_DupValue(ctx,name),JS_DupValue(ctx,value)};return true;
}
typedef struct {JSContext *ctx;Form *form;JSValueConst empty_file;} Collector;
static JSValue scalar_value(JSContext *ctx,Aster *owner,AsterStringView value)
{
    HtmlBuffer copy={0};
    AsterStatus status=script_scalar_string(owner,&value,&copy);
    JSValue result=status==ASTER_OK ? JS_NewStringLen(ctx,value.data,value.length) : JS_ThrowOutOfMemory(ctx);
    html_buffer_free(owner,&copy);
    return result;
}
static AsterStatus collect(void *opaque,AsterStringView name,AsterStringView value,bool file)
{
    Collector *c=opaque;JSContext *ctx=c->ctx;
    JSValue key=scalar_value(ctx,c->form->owner,name);
    if(JS_IsException(key))return ASTER_NOMEM;
    JSValue data=file?JS_Call(ctx,c->empty_file,JS_UNDEFINED,0,NULL):scalar_value(ctx,c->form->owner,value);
    bool ok=!JS_IsException(key) && !JS_IsException(data) && append(ctx,c->form,key,data);
    JS_FreeValue(ctx,key);JS_FreeValue(ctx,data);return ok?ASTER_OK:ASTER_NOMEM;
}
enum {CREATE,BRAND,CHECK,APPEND,SET,DELETE,GET,ALL,HAS,AT,COPY,POPULATE,ENCODE};
static JSValue change(JSContext *ctx,Form *f,JSValueConst key,JSValueConst value,int op)
{
    bool found=false;size_t kept=0;
    if(op==APPEND)return append(ctx,f,key,value)?JS_UNDEFINED:JS_ThrowOutOfMemory(ctx);
    for(size_t i=0;i<f->count;++i){
        Field v=f->fields[i];
        if(!JS_StrictEq(ctx,v.name,key)){f->fields[kept++]=v;continue;}
        if(op==SET && !found){
            found=true;JS_FreeValue(ctx,v.value);v.value=JS_DupValue(ctx,value);f->fields[kept++]=v;
        }else release(JS_GetRuntime(ctx),v);
    }
    f->count=kept;
    if(op==SET && !found && !append(ctx,f,key,value))return JS_ThrowOutOfMemory(ctx);
    return JS_UNDEFINED;
}
static JSValue lookup(JSContext *ctx,const Form *f,JSValueConst key,int op)
{
    JSValue result=op==ALL?JS_NewArray(ctx):JS_NULL;if(JS_IsException(result))return result;
    uint32_t count=0;
    for(size_t i=0;i<f->count;++i){
        Field v=f->fields[i];if(!JS_StrictEq(ctx,v.name,key))continue;
        if(op==HAS)return JS_TRUE;
        if(op==GET)return JS_DupValue(ctx,v.value);
        if(JS_DefinePropertyValueUint32(ctx,result,count++,JS_DupValue(ctx,v.value),JS_PROP_C_W_E)<0){
            JS_FreeValue(ctx,result);return JS_EXCEPTION;
        }
    }
    return op==HAS?JS_FALSE:result;
}
typedef struct {Aster *owner;HtmlBuffer data;} Body;
static bool bytes(Body *b,const char *p,size_t n)
{ return !n || html_buffer_append(b->owner,&b->data,p,n); }
static bool literal(Body *b,const char *text)
{ return bytes(b,text,strlen(text)); }
enum {TEXT,NAME,FILENAME};
static bool string_field(JSContext *ctx,Body *b,JSValueConst v,int kind)
{
    size_t length;const char *p=JS_ToCStringLen(ctx,&length,v);if(!p)return false;
    bool ok=true;size_t start=0;
    for(size_t i=0;i<length && ok;++i){
        char c=p[i];
        if(c!='\r' && c!='\n' && !(kind!=TEXT && c=='"'))continue;
        ok=bytes(b,p+start,i-start);
        if(c=='"')ok=ok && literal(b,"%22");
        else if(kind==FILENAME)ok=ok && literal(b,c=='\r'?"%0D":"%0A");
        else{
            if(c=='\r' && i+1<length && p[i+1]=='\n')++i;
            ok=ok && literal(b,kind==TEXT?"\r\n":"%0D%0A");
        }
        start=i+1;
    }
    ok=ok && bytes(b,p+start,length-start);JS_FreeCString(ctx,p);return ok;
}
static bool file_field(JSContext *ctx,Body *b,JSValueConst file,JSValueConst reader)
{
    JSValue parts=JS_Call(ctx,reader,JS_UNDEFINED,1,&file);
    if(JS_IsException(parts))return false;
    JSValue name=JS_GetPropertyUint32(ctx,parts,0),type=JS_GetPropertyUint32(ctx,parts,1),buffer=JS_GetPropertyUint32(ctx,parts,2);
    size_t size=0,length=0;const uint8_t *data=JS_GetArrayBuffer(ctx,&size,buffer);
    const char *mime=JS_ToCStringLen(ctx,&length,type);
    bool ok=mime && !JS_HasException(ctx) && literal(b,"; filename=\"") && string_field(ctx,b,name,FILENAME) &&
        literal(b,"\"\r\nContent-Type: ") && (length?bytes(b,mime,length):literal(b,"application/octet-stream")) &&
        literal(b,"\r\n\r\n") && bytes(b,(const char *)data,size);
    JS_FreeCString(ctx,mime);JS_FreeValue(ctx,name);JS_FreeValue(ctx,type);JS_FreeValue(ctx,buffer);JS_FreeValue(ctx,parts);
    return ok;
}
static void free_body(JSRuntime *rt,void *opaque,void *ptr)
{(void)rt;aster_free(opaque,ptr);}
static JSValue multipart(JSContext *ctx,Form *f,JSValueConst reader)
{
    uint8_t entropy[16];AsterPlatform *p=&f->owner->config.platform;
    if(!p->random_bytes)return script_status(ctx,ASTER_UNSUPPORTED);
    AsterStatus status=p->random_bytes(p->context,entropy,sizeof(entropy));
    if(status!=ASTER_OK)return script_status(ctx,status);
    char boundary[sizeof("----AsterFormBoundary") + 32]="----AsterFormBoundary";
    size_t len=strlen(boundary);const char hex[]="0123456789abcdef";
    for(size_t i=0;i<sizeof(entropy);++i){
        boundary[len++]=hex[entropy[i]>>4];boundary[len++]=hex[entropy[i]&15];
    }
    boundary[len]=0;
    Body b={.owner=f->owner};bool ok=true;
    for(size_t i=0;ok && i<f->count;++i){
        Field entry=f->fields[i];
        ok=literal(&b,"--") && literal(&b,boundary) && literal(&b,"\r\nContent-Disposition: form-data; name=\"") &&
            string_field(ctx,&b,entry.name,NAME) && literal(&b,"\"");
        if(ok && JS_IsString(entry.value))ok=literal(&b,"\r\n\r\n") && string_field(ctx,&b,entry.value,TEXT);
        else if(ok)ok=file_field(ctx,&b,entry.value,reader);
        ok=ok && literal(&b,"\r\n");
    }
    if(!ok || !literal(&b,"--") || !literal(&b,boundary) || !literal(&b,"--\r\n")){
        html_buffer_free(f->owner,&b.data);return JS_HasException(ctx)?JS_EXCEPTION:JS_ThrowOutOfMemory(ctx);
    }
    JSValue buffer=JS_NewArrayBuffer(ctx,(uint8_t *)b.data.data,b.data.length,free_body,f->owner,false);
    if(JS_IsException(buffer)){html_buffer_free(f->owner,&b.data);return JS_EXCEPTION;}
    JSValue result=JS_NewArray(ctx);
    if(JS_IsException(result)){JS_FreeValue(ctx,buffer);return JS_EXCEPTION;}
    if(JS_DefinePropertyValueUint32(ctx,result,0,buffer,JS_PROP_C_W_E)<0 ||
       JS_DefinePropertyValueUint32(ctx,result,1,JS_NewString(ctx,boundary),JS_PROP_C_W_E)<0){
        JS_FreeValue(ctx,result);return JS_EXCEPTION;
    }
    return result;
}
static JSValue operation(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    (void)self;AsterScript *s=script_context(ctx);
    if(op==CREATE){
        JSValue obj=JS_NewObjectProtoClass(ctx,argv[0],form_class);if(JS_IsException(obj))return obj;
        Form *f=aster_allocate(s->owner,sizeof(*f));if(!f){JS_FreeValue(ctx,obj);return JS_ThrowOutOfMemory(ctx);}
        *f=(Form){.owner=s->owner};JS_SetOpaque(obj,f);return obj;
    }
    if(op==BRAND)return JS_NewBool(ctx,argc && JS_GetOpaque(argv[0],form_class));
    Form *f=JS_GetOpaque2(ctx,argc?argv[0]:JS_UNDEFINED,form_class);if(!f)return JS_EXCEPTION;
    if(op==CHECK)return JS_UNDEFINED;
    if(op==ENCODE)return multipart(ctx,f,argv[1]);
    if(op==COPY){
        Form *src=JS_GetOpaque2(ctx,argv[1],form_class);if(!src)return JS_EXCEPTION;
        for(size_t i=0;i<src->count;++i)
            if(!append(ctx,f,src->fields[i].name,src->fields[i].value))return JS_ThrowOutOfMemory(ctx);
        return JS_UNDEFINED;
    }
    if(op==POPULATE){
        AsterNode *form=script_node(ctx,argv[1]);if(!form)return JS_EXCEPTION;
        if(!dom_is(form,"form"))return JS_ThrowTypeError(ctx,"HTMLFormElement required");
        AsterNode *button=NULL;
        if(!JS_IsNull(argv[2])){
            button=script_node(ctx,argv[2]);if(!button)return JS_EXCEPTION;
            if(!dom_submit_button(button))return JS_ThrowTypeError(ctx,"Submit button required");
            if(button->form_owner!=form)return script_dom_error(ctx,"NotFoundError","Submitter has a different owner");
        }
        Collector c={ctx,f,argv[3]};return script_status(ctx,dom_form_entries(form,button,collect,&c));
    }
    if(op==AT){
        uint32_t i;if(JS_ToUint32(ctx,&i,argv[1])<0)return JS_EXCEPTION;
        if(i>=f->count)return JS_NULL;
        JSValue pair=JS_NewArray(ctx);if(JS_IsException(pair))return pair;
        Field v=f->fields[i];
        if(JS_DefinePropertyValueUint32(ctx,pair,0,JS_DupValue(ctx,v.name),JS_PROP_C_W_E)<0 ||
           JS_DefinePropertyValueUint32(ctx,pair,1,JS_DupValue(ctx,v.value),JS_PROP_C_W_E)<0){
            JS_FreeValue(ctx,pair);return JS_EXCEPTION;
        }
        return pair;
    }
    if(op==GET || op==ALL || op==HAS)return lookup(ctx,f,argv[1],op);
    return change(ctx,f,argv[1],argc>=3?argv[2]:JS_UNDEFINED,op);
}
int script_form_data_native(AsterScript *s,JSValueConst native)
{
    JS_NewClassID(&form_class);
    JSClassDef cls={.class_name="FormData",.finalizer=finalize,.gc_mark=trace};
    if(script_ensure_class(s->runtime,form_class,&cls)<0)return -1;
    static const JSCFunctionListEntry methods[]={
        JS_CFUNC_MAGIC_DEF("formCreate",1,operation,CREATE),JS_CFUNC_MAGIC_DEF("formBrand",1,operation,BRAND),
        JS_CFUNC_MAGIC_DEF("formCheck",1,operation,CHECK),JS_CFUNC_MAGIC_DEF("formAppend",3,operation,APPEND),
        JS_CFUNC_MAGIC_DEF("formSet",3,operation,SET),JS_CFUNC_MAGIC_DEF("formDelete",2,operation,DELETE),
        JS_CFUNC_MAGIC_DEF("formGet",2,operation,GET),JS_CFUNC_MAGIC_DEF("formAll",2,operation,ALL),
        JS_CFUNC_MAGIC_DEF("formHas",2,operation,HAS),JS_CFUNC_MAGIC_DEF("formAt",2,operation,AT),
        JS_CFUNC_MAGIC_DEF("formCopy",2,operation,COPY),JS_CFUNC_MAGIC_DEF("formPopulate",4,operation,POPULATE),
        JS_CFUNC_MAGIC_DEF("formEncode",2,operation,ENCODE)};
    return JS_SetPropertyFunctionList(s->context,native,methods,sizeof(methods)/sizeof(*methods));
}
