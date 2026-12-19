/* Aster | Editing command bindings and clipboard string data | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../dom/editor_commands.h"
#include "../resource/web_url.h"

typedef struct TransferItem {
    struct TransferItem *next;
    JSAtom format;
    JSValue value;
} TransferItem;

typedef struct {
    TransferItem *items;
    JSValue types;
    bool active;
} TextTransfer;
static JSClassID transfer_class;

static void clear_items(JSRuntime *rt,TextTransfer *transfer)
{
    JS_FreeValueRT(rt,transfer->types);transfer->types=JS_UNDEFINED;
    while(transfer->items){
        TransferItem *item=transfer->items;
        transfer->items=item->next;
        JS_FreeAtomRT(rt,item->format);JS_FreeValueRT(rt,item->value);js_free_rt(rt,item);
    }
}
static void finalize(JSRuntime *rt,JSValue object)
{
    TextTransfer *transfer=JS_GetOpaque(object,transfer_class);
    if(transfer){clear_items(rt,transfer);js_free_rt(rt,transfer);}
}
static void mark(JSRuntime *rt,JSValueConst object,JS_MarkFunc *visit)
{
    TextTransfer *t=JS_GetOpaque(object,transfer_class);
    if(t){
        JS_MarkValue(rt,t->types,visit);
        for(TransferItem *item=t->items;item;item=item->next)JS_MarkValue(rt,item->value,visit);
    }
}
static JSValue create_transfer(JSContext *ctx,JSValueConst proto)
{
    JSValue object=JS_NewObjectProtoClass(ctx,proto,transfer_class);
    if(JS_IsException(object))return object;
    TextTransfer *t=js_mallocz(ctx,sizeof(*t));
    if(!t){JS_FreeValue(ctx,object);return JS_EXCEPTION;}
    t->types=JS_UNDEFINED;t->active=true;JS_SetOpaque(object,t);return object;
}
JSValue script_new_transfer(JSContext *ctx)
{
    JSValue proto=JS_GetClassProto(ctx,transfer_class);
    JSValue obj=create_transfer(ctx,proto);JS_FreeValue(ctx,proto);return obj;
}
JSValue script_new_transfer_text(JSContext *ctx,const char *text,size_t length,bool read_only)
{
    JSValue obj=script_new_transfer(ctx);
    if(JS_IsException(obj))return obj;
    TextTransfer *t=JS_GetOpaque(obj,transfer_class);
    if(t){
        if(text && length){
            JSAtom plain=JS_NewAtom(ctx,"text/plain");
            TransferItem *item=plain?js_mallocz(ctx,sizeof(*item)):NULL;
            JSValue val=item?JS_NewStringLen(ctx,text,length):JS_EXCEPTION;
            if(!plain || !item || JS_IsException(val)){
                if(plain)JS_FreeAtom(ctx,plain);
                if(item)js_free(ctx,item);
                JS_FreeValue(ctx,obj);
                return JS_EXCEPTION;
            }
            item->format=plain;item->value=val;t->items=item;
        }
        if(read_only)t->active=false;
    }
    return obj;
}
static JSValue construct(JSContext *ctx,JSValueConst new_target,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    JSValue proto=JS_GetPropertyStr(ctx,new_target,"prototype");
    if(JS_IsException(proto))return proto;
    if(!JS_IsObject(proto)){JS_FreeValue(ctx,proto);proto=JS_GetClassProto(ctx,transfer_class);}
    JSValue obj=create_transfer(ctx,proto);JS_FreeValue(ctx,proto);return obj;
}
bool script_is_transfer(JSValueConst object){return JS_GetOpaque(object,transfer_class)!=NULL;}

static JSAtom format_atom(JSContext *ctx,JSValueConst value,bool *url)
{
    size_t length;
    const char *raw=JS_ToCStringLen(ctx,&length,value);
    if(!raw)return JS_ATOM_NULL;
    char *lower=js_malloc(ctx,length+1);
    if(!lower){JS_FreeCString(ctx,raw);return JS_ATOM_NULL;}
    for(size_t i=0;i<length;++i)lower[i]=(char)html_lower((unsigned char)raw[i]);
    JS_FreeCString(ctx,raw);
    JSAtom atom;
    *url=length==3 && !memcmp(lower,"url",3);
    if(*url)atom=JS_NewAtom(ctx,"text/uri-list");
    else if(length==4 && !memcmp(lower,"text",4))atom=JS_NewAtom(ctx,"text/plain");
    else atom=JS_NewAtomLen(ctx,lower,length);
    js_free(ctx,lower);return atom;
}
static JSValue first_url(JSContext *ctx,JSValueConst value)
{
    size_t length;
    const char *text=JS_ToCStringLen(ctx,&length,value);
    if(!text)return JS_EXCEPTION;
    Aster *a=script_context(ctx)->owner;
    HtmlBuffer href={0};AsterStatus status=ASTER_OK;
    for(size_t start=0;start<length;){
        size_t end=start;
        while(end<length && text[end]!='\r' && text[end]!='\n')++end;
        if(start!=end && text[start]!='#'){
            WebUrl url={0};
            status=web_url_parse(a,text+start,end-start,NULL,&url);
            if(status==ASTER_OK)status=web_url_read(a,&url,WEB_HREF,&href);
            web_url_free(a,&url);
            if(status!=ASTER_INVALID)break;
            status=ASTER_OK;
        }
        start=end<length?end+1:length;
    }
    JS_FreeCString(ctx,text);
    JSValue result=status==ASTER_OK?JS_NewStringLen(ctx,html_string(&href),href.length):script_status(ctx,status);
    html_buffer_free(a,&href);return result;
}

enum { GET_DATA, SET_DATA, CLEAR_DATA };
static JSValue transfer_method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int kind)
{
    TextTransfer *t=JS_GetOpaque2(ctx,self,transfer_class);
    if(!t)return JS_EXCEPTION;
    if(kind==CLEAR_DATA && (!argc || JS_IsUndefined(argv[0]))){
        if(t->active && t->items)clear_items(JS_GetRuntime(ctx),t);
        return JS_UNDEFINED;
    }
    if(argc<(kind==SET_DATA?2:1))return JS_ThrowTypeError(ctx,"Missing DataTransfer argument");
    bool url=false;
    JSAtom atom=format_atom(ctx,argv[0],&url);
    if(!atom)return JS_EXCEPTION;
    JSValue result=JS_UNDEFINED;
    JSValue value=kind==SET_DATA?JS_ToString(ctx,argv[1]):JS_UNDEFINED;
    if(JS_IsException(value)){JS_FreeAtom(ctx,atom);return JS_EXCEPTION;}
    TransferItem **slot=&t->items;
    while(*slot && (*slot)->format!=atom)slot=&(*slot)->next;
    TransferItem *item=*slot;
    if(kind==GET_DATA){
        if(!item)result=JS_NewString(ctx,"");
        else result=url?first_url(ctx,item->value):JS_DupValue(ctx,item->value);
    }else if(t->active && kind==SET_DATA){
        if(item){
            *slot=item->next;
            while(*slot)slot=&(*slot)->next;
            item->next=NULL;
        }else{
            item=js_mallocz(ctx,sizeof(*item));
            if(item){item->format=JS_DupAtom(ctx,atom);item->value=JS_UNDEFINED;}
        }
        if(item){
            *slot=item;
            JS_FreeValue(ctx,t->types);t->types=JS_UNDEFINED;
            JS_FreeValue(ctx,item->value);item->value=JS_DupValue(ctx,value);
        }else result=JS_EXCEPTION;
    }else if(t->active && item){
        JS_FreeValue(ctx,t->types);t->types=JS_UNDEFINED;
        *slot=item->next;JS_FreeValue(ctx,item->value);JS_FreeAtom(ctx,item->format);js_free(ctx,item);
    }
    JS_FreeValue(ctx,value);JS_FreeAtom(ctx,atom);return result;
}
static JSValue types(JSContext *ctx,JSValueConst self)
{
    TextTransfer *t=JS_GetOpaque2(ctx,self,transfer_class);
    if(!t)return JS_EXCEPTION;
    if(!JS_IsUndefined(t->types))return JS_DupValue(ctx,t->types);
    JSValue array=JS_NewArray(ctx);
    if(JS_IsException(array))return array;
    uint32_t index=0;
    for(TransferItem *i=t->items;i;i=i->next){
        JSValue key=JS_AtomToString(ctx,i->format);
        if(JS_IsException(key) || JS_DefinePropertyValueUint32(ctx,array,index++,key,JS_PROP_ENUMERABLE)<0)goto fail;
    }
    if(JS_DefinePropertyValueStr(ctx,array,"length",JS_NewUint32(ctx,index),0)<0 ||
       JS_PreventExtensions(ctx,array)<0)goto fail;
    t->types=JS_DupValue(ctx,array);return array;
fail:
    JS_FreeValue(ctx,array);return JS_EXCEPTION;
}
AsterStatus script_finish_transfer(AsterScript *s,JSValueConst value,DomClipboardWrite *data,bool capture)
{
    TextTransfer *t=JS_GetOpaque(value,transfer_class);
    if(!t)return ASTER_INVALID;
    AsterStatus status=ASTER_OK;
    if(capture){
        JSAtom plain=JS_NewAtom(s->context,"text/plain");
        if(!plain)status=ASTER_NOMEM;
        for(TransferItem *i=t->items;i && plain;i=i->next)if(i->format==plain){
            size_t length;
            const char *text=JS_ToCStringLen(s->context,&length,i->value);
            if(!text || !html_buffer_append(s->owner,&data->plain,text,length))status=ASTER_NOMEM;
            JS_FreeCString(s->context,text);data->supplied=status==ASTER_OK;break;
        }
        JS_FreeAtom(s->context,plain);
    }
    t->active=false;clear_items(s->runtime,t);
    return status;
}

enum { SUPPORTED, ENABLED, EXECUTE, STATE, INDETERM, VALUE };
static JSValue command(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int kind)
{
    AsterNode *node=script_node(ctx,self);
    if(!node)return JS_EXCEPTION;
    if(node->type!=ASTER_NODE_DOCUMENT || argc<1)return JS_ThrowTypeError(ctx,"Expected a Document and command");
    size_t length;
    const char *name=JS_ToCStringLen(ctx,&length,argv[0]);
    if(!name)return JS_EXCEPTION;
    DomEditCommand id=dom_edit_command_name(name,length);
    JS_FreeCString(ctx,name);
    const char *val_str="";
    size_t val_len=0;
    bool free_val=false;
    if(kind==EXECUTE && argc>2 && !JS_IsUndefined(argv[2])){
        val_str=JS_ToCStringLen(ctx,&val_len,argv[2]);
        if(!val_str)return JS_EXCEPTION;
        free_val=true;
    }
    AsterDocument *d=node->document;
    if(d->xml_kind && d->xml_kind!=3){
        if(free_val)JS_FreeCString(ctx,val_str);
        return script_dom_error(ctx,"InvalidStateError","Editing commands require an HTML or XHTML document");
    }
    if(kind==VALUE){if(free_val)JS_FreeCString(ctx,val_str);return JS_NewString(ctx,"");}
    if(kind==SUPPORTED){if(free_val)JS_FreeCString(ctx,val_str);return JS_NewBool(ctx,dom_edit_command_supported(d,id));}
    if(kind==ENABLED){if(free_val)JS_FreeCString(ctx,val_str);return JS_NewBool(ctx,dom_edit_command_enabled(d,id));}
    if(kind!=EXECUTE){if(free_val)JS_FreeCString(ctx,val_str);return JS_FALSE;}
    bool performed=false;
    AsterStatus status=dom_edit_command_run_value(d,id,(AsterStringView){val_str,val_len},false,&performed);
    if(free_val)JS_FreeCString(ctx,val_str);
    return status==ASTER_OK?JS_NewBool(ctx,performed):script_status(ctx,status);
}
#define METHOD(name,length,fn,id) {name,JS_PROP_C_W_E,JS_DEF_CFUNC,id,.u.func={length,JS_CFUNC_generic_magic,{.generic_magic=fn}}}
int script_editor_commands_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    JS_NewClassID(&transfer_class);
    JSClassDef cls={.class_name="DataTransfer",.finalizer=finalize,.gc_mark=mark};
    if(script_ensure_class(s->runtime,transfer_class,&cls)<0)return -1;
    JSValue proto=JS_NewObject(ctx),global=JS_GetGlobalObject(ctx);
    JSValue ctor=JS_NewCFunction2(ctx,construct,"DataTransfer",0,JS_CFUNC_constructor,0);
    static const JSCFunctionListEntry methods[]={
        METHOD("getData",1,transfer_method,GET_DATA),METHOD("setData",2,transfer_method,SET_DATA),
        METHOD("clearData",0,transfer_method,CLEAR_DATA),{"types",JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE,JS_DEF_CGETSET,0,.u.getset={.get.getter=types}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]","DataTransfer",JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry commands[]={
        METHOD("queryCommandSupported",1,command,SUPPORTED),METHOD("queryCommandEnabled",1,command,ENABLED),
        METHOD("queryCommandState",1,command,STATE),METHOD("queryCommandIndeterm",1,command,INDETERM),
        METHOD("queryCommandValue",1,command,VALUE),METHOD("execCommand",1,command,EXECUTE)
    };
    bool ok=!JS_IsException(proto) && !JS_IsException(ctor) && JS_SetConstructor(ctx,ctor,proto)>=0 &&
        JS_SetPropertyFunctionList(ctx,proto,methods,sizeof(methods)/sizeof(*methods))>=0 &&
        JS_SetPropertyFunctionList(ctx,s->prototypes[1],commands,sizeof(commands)/sizeof(*commands))>=0;
    if(ok){
        JS_SetClassProto(ctx,transfer_class,JS_DupValue(ctx,proto));
        ok=JS_DefinePropertyValueStr(ctx,global,"DataTransfer",JS_DupValue(ctx,ctor),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE)>=0;
    }
    JS_FreeValue(ctx,ctor);JS_FreeValue(ctx,proto);JS_FreeValue(ctx,global);return ok?0:-1;
}
