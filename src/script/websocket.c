/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "network_internal.h"
#include "net_internal.h"
#include "aster/websocket.h"
struct ScriptSocket {ScriptSocket *next;ScriptNetwork *network;uint64_t id;JSValue weak,callback,hold;bool listeners;};
static JSClassID socket_class;
static void unlink_socket(ScriptSocket *h)
{ScriptSocket **p=&h->network->sockets;while(*p!=h)p=&(*p)->next;*p=h->next;}
static void release_socket(ScriptSocket *h)
{
    AsterScript *s=h->network->script;if(h->id)net_websocket_forget(s->owner,h->id);
    JS_FreeValueRT(s->runtime,h->callback);JS_FreeValueRT(s->runtime,h->hold);aster_free(s->owner,h);
}
static void finalized(JSRuntime *rt,JSValue value)
{(void)rt;ScriptSocket *h=JS_GetOpaque(value,socket_class);if(h){unlink_socket(h);release_socket(h);}}
static void mark(JSRuntime *rt,JSValueConst value,JS_MarkFunc *fn)
{ScriptSocket *h=JS_GetOpaque(value,socket_class);if(h)JS_MarkValue(rt,h->callback,fn);/* hold is an external activity root. */}
static int property(JSContext *ctx,JSValue object,const char *name,JSValue value)
{return JS_DefinePropertyValueStr(ctx,object,name,value,JS_PROP_C_W_E);}
static void event(Aster *a,const AsterWebSocketEvent *e,void *context)
{
    ScriptSocket *h=context;AsterScript *s=h->network->script;JSContext *ctx=s->context;
    JSValue hold=JS_DupValue(ctx,h->weak),callback=JS_DupValue(ctx,h->callback);script_enter(s);
    if(e->type==ASTER_WS_EVENT_CLOSE)h->id=0;
    JSValue value=JS_NewObject(ctx);
    if(!JS_IsException(value)){
        JSValue data=e->type==ASTER_WS_EVENT_MESSAGE&&e->binary?JS_NewArrayBufferCopy(ctx,e->data,e->length):JS_NewStringLen(ctx,e->data?e->data:"",e->length);
        if(property(ctx,value,"data",data)<0 || property(ctx,value,"type",JS_NewInt32(ctx,e->type))<0 ||
           property(ctx,value,"binary",JS_NewBool(ctx,e->binary))<0 || property(ctx,value,"code",JS_NewInt32(ctx,e->close_code))<0 ||
           property(ctx,value,"clean",JS_NewBool(ctx,e->was_clean))<0 || property(ctx,value,"protocol",JS_NewString(ctx,e->protocol))<0){JS_FreeValue(ctx,value);value=JS_EXCEPTION;}
    }
    JSValue result=JS_IsException(value)?JS_EXCEPTION:JS_Call(ctx,callback,JS_UNDEFINED,1,&value);
    if(JS_IsException(result)){script_report_exception(s);a->task_error=ASTER_NOMEM;if(h->id)aster_websocket_abort(a,h->id);}
    if(e->type==ASTER_WS_EVENT_CLOSE){JSValue old=h->hold;h->hold=JS_UNDEFINED;JS_FreeValue(ctx,old);
        old=h->callback;h->callback=JS_UNDEFINED;JS_FreeValue(ctx,old);}
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,value);JS_FreeValue(ctx,callback);JS_FreeValue(ctx,hold);script_leave(s);
}
static void retain_socket(ScriptSocket *h)
{
    AsterScript *s=h->network->script;
    bool keep=h->id && (h->listeners || aster_websocket_buffered_amount(s->owner,h->id)>0);
    if(keep){if(JS_IsUndefined(h->hold))h->hold=JS_DupValue(s->context,h->weak);}
    else{JSValue old=h->hold;h->hold=JS_UNDEFINED;JS_FreeValue(s->context,old);}
}
void script_sockets_checkpoint(ScriptNetwork *n)
{
    /* Releasing an external root can run other handle finalizers. Restart the
     * walk after each release instead of keeping an unowned next pointer. */
    for(;;){ScriptSocket *release=NULL;
        for(ScriptSocket *h=n->sockets;h;h=h->next)
            if(!JS_IsUndefined(h->hold) && (!h->id || (!h->listeners && !aster_websocket_buffered_amount(n->script->owner,h->id)))){release=h;break;}
        if(!release)break;retain_socket(release);
    }
}
static JSValue throw_status(JSContext *ctx,AsterStatus status)
{JSValue error=script_network_error(ctx,status);return JS_IsException(error)?error:JS_Throw(ctx,error);}
JSValue script_socket_access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);ScriptNetwork *n=s->network_binding;
    int32_t op;if(argc<2 || JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    if(op==0 && argc>=4){
        if(!JS_IsFunction(ctx,argv[3]))return JS_ThrowTypeError(ctx,"Missing WebSocket callback");
        size_t length;const char *url=JS_ToCStringLen(ctx,&length,argv[1]);if(!url)return JS_EXCEPTION;
        if(memchr(url,0,length)){JS_FreeCString(ctx,url);return throw_status(ctx,ASTER_INVALID);}
        JSValue size=JS_GetPropertyStr(ctx,argv[2],"length");uint32_t count=0;int st=JS_ToUint32(ctx,&count,size);JS_FreeValue(ctx,size);
        const char *protocols[16]={0};AsterStatus status=ASTER_OK;
        if(st<0 || count>16){JS_FreeCString(ctx,url);return st<0?JS_EXCEPTION:throw_status(ctx,ASTER_LIMIT);}
        for(uint32_t i=0;i<count;++i){JSValue p=JS_GetPropertyUint32(ctx,argv[2],i);protocols[i]=JS_IsException(p)?NULL:JS_ToCStringLen(ctx,&length,p);JS_FreeValue(ctx,p);
            if(!protocols[i] || memchr(protocols[i],0,length)){status=ASTER_INVALID;break;}}
        AsterHttpHeader hdrs[32]={0};uint32_t hcount=0;
        if(status==ASTER_OK && argc>=5 && JS_IsArray(ctx,argv[4])){
            JSValue hlen=JS_GetPropertyStr(ctx,argv[4],"length");
            if(JS_ToUint32(ctx,&hcount,hlen)<0)status=ASTER_INVALID;
            JS_FreeValue(ctx,hlen);
            if(hcount>32)status=ASTER_LIMIT;
            for(uint32_t i=0;status==ASTER_OK && i<hcount;++i){
                JSValue pair=JS_GetPropertyUint32(ctx,argv[4],i);
                JSValue k=JS_GetPropertyUint32(ctx,pair,0),v=JS_GetPropertyUint32(ctx,pair,1);
                size_t kl=0,vl=0;
                hdrs[i].name=JS_ToCStringLen(ctx,&kl,k);hdrs[i].value=JS_ToCStringLen(ctx,&vl,v);
                JS_FreeValue(ctx,k);JS_FreeValue(ctx,v);JS_FreeValue(ctx,pair);
                if(!hdrs[i].name || !hdrs[i].value || memchr(hdrs[i].name,0,kl) || memchr(hdrs[i].value,0,vl))status=ASTER_INVALID;
            }
        }
        ScriptSocket *h=status==ASTER_OK?aster_allocate(s->owner,sizeof(*h)):NULL;
        JSValue object=h?JS_NewObjectClass(ctx,n->socket_class):JS_EXCEPTION;
        if(status==ASTER_OK && (!h || JS_IsException(object)))status=ASTER_NOMEM;
        if(status==ASTER_OK){
            *h=(ScriptSocket){.network=n,.weak=object,.callback=JS_DupValue(ctx,argv[3]),.hold=JS_UNDEFINED};
            AsterWebSocketConfig config={.url=url,.protocols=protocols,.protocol_count=count,
                .headers=hcount?hdrs:NULL,.header_count=hcount};
            status=aster_websocket_connect(s->owner,&config,event,h,&h->id);
            if(status!=ASTER_OK)JS_FreeValue(ctx,h->callback);
        }
        JS_FreeCString(ctx,url);for(uint32_t i=0;i<count;++i)JS_FreeCString(ctx,protocols[i]);
        for(uint32_t i=0;i<hcount;++i){if(hdrs[i].name)JS_FreeCString(ctx,hdrs[i].name);if(hdrs[i].value)JS_FreeCString(ctx,hdrs[i].value);}
        if(status!=ASTER_OK){aster_free(s->owner,h);JS_FreeValue(ctx,object);return JS_HasException(ctx)?JS_EXCEPTION:throw_status(ctx,status);}
        h->next=n->sockets;n->sockets=h;JS_SetOpaque(object,h);return object;
    }
    ScriptSocket *h=JS_GetOpaque2(ctx,argv[1],n->socket_class);if(!h)return JS_EXCEPTION;
    if(op==1 && argc>=4){
        bool binary=JS_ToBool(ctx,argv[2]);size_t length;const void *data=JS_GetArrayBuffer(ctx,&length,argv[3]);
        if(!data && JS_HasException(ctx))return JS_EXCEPTION;
        AsterStatus st=h->id?aster_websocket_send(s->owner,h->id,binary,data,length):ASTER_CLOSED;if(st==ASTER_OK)retain_socket(h);return st==ASTER_OK?JS_UNDEFINED:throw_status(ctx,st);
    }
    if(op==2 && argc>=4){
        uint32_t code;if(JS_ToUint32(ctx,&code,argv[2])<0)return JS_EXCEPTION;
        size_t length;const char *reason=JS_ToCStringLen(ctx,&length,argv[3]);if(!reason)return JS_EXCEPTION;
        AsterStatus st=h->id?aster_websocket_close(s->owner,h->id,(uint16_t)code,reason,length):ASTER_OK;JS_FreeCString(ctx,reason);
        return st==ASTER_OK?JS_UNDEFINED:throw_status(ctx,st);
    }
    if(op==3){
        JSValue pair=JS_NewArray(ctx);if(JS_IsException(pair))return pair;
        if(JS_DefinePropertyValueUint32(ctx,pair,0,JS_NewInt32(ctx,h->id?aster_websocket_state(s->owner,h->id):ASTER_WS_CLOSED),JS_PROP_C_W_E)<0 ||
           JS_DefinePropertyValueUint32(ctx,pair,1,JS_NewFloat64(ctx,(double)(h->id?aster_websocket_buffered_amount(s->owner,h->id):0)),JS_PROP_C_W_E)<0){JS_FreeValue(ctx,pair);return JS_EXCEPTION;}return pair;
    }
    if(op==4 && argc>=3){
        h->listeners=JS_ToBool(ctx,argv[2]);retain_socket(h);return JS_UNDEFINED;
    }
    if(op==5)return JS_NewBool(ctx,h->id && aster_websocket_abort(s->owner,h->id));
    return JS_ThrowTypeError(ctx,"Invalid WebSocket operation");
}
int script_sockets_init(ScriptNetwork *n)
{
    n->socket_class=JS_NewClassID(&socket_class);
    JSClassDef cls={.class_name="AsterWebSocket",.finalizer=finalized,.gc_mark=mark};return script_ensure_class(n->script->runtime,n->socket_class,&cls);
}
void script_sockets_destroy(ScriptNetwork *n)
{
    while(n->sockets){ScriptSocket *h=n->sockets;n->sockets=h->next;JS_SetOpaque(h->weak,NULL);release_socket(h);}
}
