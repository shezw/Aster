/* Aster | XMLHttpRequest lifecycle and trusted event ordering | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "network_internal.h"

enum {UNSENT, OPENED, HEADERS_RECEIVED, LOADING, DONE};
typedef struct {
    JSValue emit;
    unsigned state;
    uint64_t generation;
    bool sending,upload_pending;
} Xhr;

static JSClassID xhr_class;

static void finalize(JSRuntime *rt,JSValue value)
{
    Xhr *x=JS_GetOpaque(value,xhr_class);
    if(x){JS_FreeValueRT(rt,x->emit);js_free_rt(rt,x);}
}

static void mark(JSRuntime *rt,JSValueConst value,JS_MarkFunc *visit)
{
    Xhr *x=JS_GetOpaque(value,xhr_class);
    if(x)JS_MarkValue(rt,x->emit,visit);
}

static JSValue create(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(!argc || !JS_IsFunction(ctx,argv[0]))return JS_ThrowTypeError(ctx,"Missing event callback");
    JSValue obj=JS_NewObjectClass(ctx,xhr_class);
    if(JS_IsException(obj))return obj;
    Xhr *x=js_mallocz(ctx,sizeof(*x));
    if(!x){JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    x->emit=JS_DupValue(ctx,argv[0]);
    JS_SetOpaque(obj,x);
    return obj;
}

static bool fire(JSContext *ctx,Xhr *x,const char *name,JSValueConst loaded,JSValueConst total,bool upload)
{
    JSValue event=JS_NewString(ctx,name);
    if(JS_IsException(event))return false;
    JSValueConst args[]={event,loaded,total,JS_NewBool(ctx,upload)};
    JSValue result=JS_Call(ctx,x->emit,JS_UNDEFINED,4,args);
    JS_FreeValue(ctx,event);
    bool ok=!JS_IsException(result);
    JS_FreeValue(ctx,result);
    return ok;
}

static bool emit(JSContext *ctx,Xhr *x,const char *name,JSValueConst loaded,JSValueConst total)
{
    return fire(ctx,x,name,loaded,total,false);
}
static JSValue ready(JSContext *ctx,JSValueConst self)
{
    Xhr *x=JS_GetOpaque2(ctx,self,xhr_class);
    return x?JS_NewUint32(ctx,x->state):JS_EXCEPTION;
}

static JSValue sending(JSContext *ctx,JSValueConst self)
{
    Xhr *x=JS_GetOpaque2(ctx,self,xhr_class);
    return x?JS_NewBool(ctx,x->sending):JS_EXCEPTION;
}

enum {OPEN, SEND, HEADERS, CHUNK, END, ERROR, TIMEOUT, ABORT, UPLOAD, UPLOADED};

static JSValue advance(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int action)
{
    JSValueConst loaded=argc>0?argv[0]:JS_NewInt32(ctx,0);
    JSValueConst total=argc>1?argv[1]:JS_NewInt32(ctx,0);
    Xhr *x=JS_GetOpaque2(ctx,self,xhr_class);
    if(!x)return JS_EXCEPTION;
    uint64_t generation=x->generation;
    if(action==OPEN){
        ++x->generation;x->sending=false;x->upload_pending=false;
        if(x->state==OPENED)return JS_UNDEFINED;
        x->state=OPENED;
        return emit(ctx,x,"readystatechange",loaded,total)?JS_UNDEFINED:JS_EXCEPTION;
    }
    if(action==SEND){
        if(x->sending || x->state!=OPENED)
            return script_dom_error(ctx,"InvalidStateError","Request must be opened before sending");
        x->sending=true;
        x->upload_pending=argc>2 && JS_ToBool(ctx,argv[2]);
        if(!emit(ctx,x,"loadstart",JS_NewInt32(ctx,0),JS_NewInt32(ctx,0)))return JS_EXCEPTION;
        if(x->generation==generation && x->sending && x->upload_pending &&
           !fire(ctx,x,"loadstart",loaded,total,true))return JS_EXCEPTION;
        return JS_UNDEFINED;
    }
    if(!x->sending){
        if(action==ABORT && x->state==DONE)x->state=UNSENT;
        return JS_UNDEFINED;
    }
    if(action==UPLOAD || action==UPLOADED){
        if(!x->upload_pending)return JS_UNDEFINED;
        if(action==UPLOADED)x->upload_pending=false;
        if(!fire(ctx,x,"progress",loaded,total,true))return JS_EXCEPTION;
        if(action==UPLOADED && (!fire(ctx,x,"load",loaded,total,true) ||
                                !fire(ctx,x,"loadend",loaded,total,true)))return JS_EXCEPTION;
        return JS_UNDEFINED;
    }
    if(action==HEADERS || action==CHUNK){
        x->state=action==HEADERS?HEADERS_RECEIVED:LOADING;
        if(!emit(ctx,x,"readystatechange",loaded,total))return JS_EXCEPTION;
        if(action==CHUNK && x->generation==generation && x->sending && !emit(ctx,x,"progress",loaded,total))return JS_EXCEPTION;
        return JS_UNDEFINED;
    }
    if(action==END){
        if(!emit(ctx,x,"progress",loaded,total))return JS_EXCEPTION;
        if(x->generation!=generation || !x->sending)return JS_UNDEFINED;
    }
    ++x->generation;
    x->state=DONE;x->sending=false;
    const char *terminal=action==END?"load":action==TIMEOUT?"timeout":action==ABORT?"abort":"error";
    bool upload_error=x->upload_pending && action!=END;
    x->upload_pending=false;
    if(!emit(ctx,x,"readystatechange",loaded,total))return JS_EXCEPTION;
    if(upload_error && (!fire(ctx,x,terminal,loaded,total,true) || !fire(ctx,x,"loadend",loaded,total,true)))
        return JS_EXCEPTION;
    if(!emit(ctx,x,terminal,loaded,total) ||
       !emit(ctx,x,"loadend",loaded,total))return JS_EXCEPTION;
    if(action==ABORT && x->state==DONE && x->generation==generation+1)x->state=UNSENT;
    return JS_UNDEFINED;
}

int script_xhr_init(AsterScript *s,JSValueConst native)
{
    JSContext *ctx=s->context;
    JS_NewClassID(&xhr_class);
    JSClassDef cls={.class_name="XMLHttpRequest state",.finalizer=finalize,.gc_mark=mark};
    if(script_ensure_class(s->runtime,xhr_class,&cls)<0)return -1;
    JSValue proto=JS_NewObject(ctx);
    if(JS_IsException(proto))return -1;
    static const JSCFunctionListEntry members[]={
        JS_CGETSET_DEF("ready",ready,NULL),JS_CGETSET_DEF("sending",sending,NULL),
        JS_CFUNC_MAGIC_DEF("open",0,advance,OPEN),JS_CFUNC_MAGIC_DEF("send",0,advance,SEND),
        JS_CFUNC_MAGIC_DEF("upload",2,advance,UPLOAD),JS_CFUNC_MAGIC_DEF("uploaded",2,advance,UPLOADED),
        JS_CFUNC_MAGIC_DEF("headers",0,advance,HEADERS),JS_CFUNC_MAGIC_DEF("chunk",0,advance,CHUNK),
        JS_CFUNC_MAGIC_DEF("end",0,advance,END),JS_CFUNC_MAGIC_DEF("error",0,advance,ERROR),
        JS_CFUNC_MAGIC_DEF("timeout",0,advance,TIMEOUT),JS_CFUNC_MAGIC_DEF("abort",0,advance,ABORT)
    };
    if(JS_SetPropertyFunctionList(ctx,proto,members,sizeof(members)/sizeof(*members))<0){
        JS_FreeValue(ctx,proto);return -1;
    }
    JS_SetClassProto(ctx,xhr_class,proto);
    return JS_DefinePropertyValueStr(ctx,native,"newXHR",JS_NewCFunction(ctx,create,"newXHR",1),JS_PROP_CONFIGURABLE)<0?-1:0;
}
