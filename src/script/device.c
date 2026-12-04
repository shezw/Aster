/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "device_internal.h"
#include "aster/device_config.h"
#include "device_bytecode.inc"
#include <math.h>
typedef struct ScriptDevices ScriptDevices;
typedef struct DeviceJSHandle DeviceJSHandle;
typedef struct DeviceJSRequest DeviceJSRequest;
typedef struct DeviceJSWatch DeviceJSWatch;
struct ScriptDevices {AsterScript *script;DeviceJSHandle *handles;DeviceJSRequest *requests;DeviceJSWatch *watches;JSClassID class_id;};
struct DeviceJSHandle {DeviceJSHandle *next;ScriptDevices *service;AsterDevice *native;JSValue weak;};
struct DeviceJSRequest {DeviceJSRequest *next;ScriptDevices *service;uint64_t id;JSValue resolve,reject;};
struct DeviceJSWatch {DeviceJSWatch *next;DeviceJSHandle *handle;uint64_t id;JSValue callback;};
static JSClassID class_id;
static JSValue error_value(JSContext *ctx,AsterStatus status)
{
    JSValue v=JS_NewError(ctx);if(JS_IsException(v))return v;
    if(JS_SetPropertyStr(ctx,v,"name",JS_NewString(ctx,"DeviceError"))<0 ||
       JS_SetPropertyStr(ctx,v,"message",JS_NewString(ctx,aster_status_string(status)))<0 ||
       JS_SetPropertyStr(ctx,v,"code",JS_NewInt32(ctx,status))<0){JS_FreeValue(ctx,v);return JS_EXCEPTION;}
    return v;
}
static JSValue throw_status(JSContext *ctx,AsterStatus status)
{JSValue e=error_value(ctx,status);return JS_IsException(e)?e:JS_Throw(ctx,e);}
static JSValue field_data(JSContext *ctx,const AsterDeviceField *f)
{
    switch(f->type_e){
    case ASTER_DEVICE_BOOL:return JS_NewBool(ctx,*(const uint8_t *)f->data);
    case ASTER_DEVICE_NUMBER:{double v;memcpy(&v,f->data,8);return JS_NewFloat64(ctx,v);}
    case ASTER_DEVICE_U32:{uint32_t v;memcpy(&v,f->data,4);return JS_NewUint32(ctx,v);}
    case ASTER_DEVICE_I32:{int32_t v;memcpy(&v,f->data,4);return JS_NewInt32(ctx,v);}
    case ASTER_DEVICE_U64:{uint64_t v;memcpy(&v,f->data,8);return JS_NewBigUint64(ctx,v);}
    case ASTER_DEVICE_I64:{int64_t v;memcpy(&v,f->data,8);return JS_NewBigInt64(ctx,v);}
    case ASTER_DEVICE_STRING:return JS_NewStringLen(ctx,f->data?f->data:"",f->data_len);
    default:return JS_NewArrayBufferCopy(ctx,f->data,f->data_len);
    }
}
static JSValue fields_value(JSContext *ctx,const AsterDeviceField *fields,size_t count)
{
    JSValue object=JS_NewObject(ctx),list=JS_NewArray(ctx),values=JS_NewObjectProto(ctx,JS_NULL);
    if(JS_IsException(object) || JS_IsException(list) || JS_IsException(values))goto fail;
    for(uint32_t i=0;i<count;++i){const AsterDeviceField *f=&fields[i];
        JSValue item=JS_NewObject(ctx),data=field_data(ctx,f);
        if(JS_IsException(item) || JS_IsException(data)){JS_FreeValue(ctx,item);JS_FreeValue(ctx,data);goto fail;}
        JSAtom key=JS_NewAtomLen(ctx,f->name,f->name_len);
        if(key==JS_ATOM_NULL){JS_FreeValue(ctx,item);JS_FreeValue(ctx,data);goto fail;}
        int status=JS_SetProperty(ctx,values,key,JS_DupValue(ctx,data));JS_FreeAtom(ctx,key);
        if(status<0){JS_FreeValue(ctx,item);JS_FreeValue(ctx,data);goto fail;}
        status=JS_SetPropertyStr(ctx,item,"data",data);
        if(status<0 || JS_SetPropertyStr(ctx,item,"id_e",JS_NewUint32(ctx,f->id_e))<0 ||
           JS_SetPropertyStr(ctx,item,"type_e",JS_NewUint32(ctx,f->type_e))<0 ||
           JS_SetPropertyStr(ctx,item,"name_len",JS_NewUint32(ctx,f->name_len))<0 ||
           JS_SetPropertyStr(ctx,item,"name",JS_NewStringLen(ctx,f->name,f->name_len))<0 ||
           JS_SetPropertyStr(ctx,item,"data_len",JS_NewUint32(ctx,f->data_len))<0){JS_FreeValue(ctx,item);goto fail;}
        if(JS_SetPropertyUint32(ctx,list,i,item)<0)goto fail;
    }
    if(JS_SetPropertyStr(ctx,object,"fields",list)<0){list=JS_UNDEFINED;goto fail;}list=JS_UNDEFINED;
    if(JS_SetPropertyStr(ctx,object,"values",values)<0){values=JS_UNDEFINED;goto fail;}values=JS_UNDEFINED;
    return object;
fail:JS_FreeValue(ctx,object);JS_FreeValue(ctx,list);JS_FreeValue(ctx,values);return JS_EXCEPTION;
}
static JSValue info_value(JSContext *ctx,const AsterDeviceInfo *info)
{
    JSValue item=fields_value(ctx,info->fields,info->count);if(JS_IsException(item))return item;
#define FIELD(key, expression) if(JS_SetPropertyStr(ctx,item,key,expression)<0)goto fail
    FIELD("name",JS_NewString(ctx,info->name));FIELD("kind",JS_NewInt32(ctx,info->kind));
    FIELD("registrationId",JS_NewBigUint64(ctx,info->registration_id));
    FIELD("syncMethods",JS_NewBigUint64(ctx,info->sync_methods));FIELD("asyncMethods",JS_NewBigUint64(ctx,info->async_methods));
#undef FIELD
    return item;
fail:JS_FreeValue(ctx,item);return JS_EXCEPTION;
}
static JSValue state_value(JSContext *ctx,AsterDevice *device)
{
    if(!device)return throw_status(ctx,ASTER_CLOSED);
    AsterDeviceState state;AsterStatus st=aster_device_state(device,&state);
    if(st!=ASTER_OK)return throw_status(ctx,st);
    JSValue obj=fields_value(ctx,state.fields,state.count);if(JS_IsException(obj))return obj;
    if(JS_SetPropertyStr(ctx,obj,"revision",JS_NewBigUint64(ctx,state.revision))<0 ||
       JS_SetPropertyStr(ctx,obj,"timestamp",JS_NewFloat64(ctx,(double)state.timestamp_ns/1000000.0))<0){
        JS_FreeValue(ctx,obj);return JS_EXCEPTION;
    }return obj;
}
static void remove_watch(ScriptDevices *b,DeviceJSWatch *w)
{
    DeviceJSWatch **p=&b->watches;while(*p!=w)p=&(*p)->next;*p=w->next;
    (void)aster_device_unsubscribe(b->script->owner,w->id);
    JS_FreeValueRT(b->script->runtime,w->callback);aster_free(b->script->owner,w);
}
static void close_handle(DeviceJSHandle *h)
{
    ScriptDevices *b=h->service;
    /* Releasing a listener can collect another handle and unlink its watches. */
    for(;;){DeviceJSWatch *w=b->watches;while(w && w->handle!=h)w=w->next;if(!w)break;remove_watch(b,w);}
    if(h->native){(void)aster_device_close(h->native);h->native=NULL;}
}
static void finalize(JSRuntime *rt,JSValue value)
{
    DeviceJSHandle *h=JS_GetOpaque(value,class_id);if(!h)return;
    ScriptDevices *b=h->service;close_handle(h);
    DeviceJSHandle **p=&b->handles;while(*p!=h)p=&(*p)->next;*p=h->next;
    (void)rt;aster_free(b->script->owner,h);
}
static void mark(JSRuntime *rt,JSValueConst value,JS_MarkFunc *mark_func)
{
    DeviceJSHandle *h=JS_GetOpaque(value,class_id);if(!h)return;
    for(DeviceJSWatch *w=h->service->watches;w;w=w->next)if(w->handle==h)JS_MarkValue(rt,w->callback,mark_func);
}
static void unlink_request(DeviceJSRequest *r)
{DeviceJSRequest **p=&r->service->requests;while(*p!=r)p=&(*p)->next;*p=r->next;}
static void free_request(DeviceJSRequest *r)
{
    AsterScript *s=r->service->script;JS_FreeValueRT(s->runtime,r->resolve);JS_FreeValueRT(s->runtime,r->reject);aster_free(s->owner,r);
}
static JSValue result_value(JSContext *ctx,uint32_t value,const void *data,size_t length)
{
    JSValue obj=JS_NewObject(ctx);if(JS_IsException(obj))return obj;
    if(JS_SetPropertyStr(ctx,obj,"value",JS_NewUint32(ctx,value))<0 ||
       JS_SetPropertyStr(ctx,obj,"data",JS_NewArrayBufferCopy(ctx,data,length))<0){JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    return obj;
}
static void completed(Aster *a,const AsterDeviceResult *result,void *context)
{
    DeviceJSRequest *r=context;AsterScript *s=r->service->script;JSContext *ctx=s->context;
    unlink_request(r);script_enter(s);
    JSValue value=result->status==ASTER_OK?result_value(ctx,result->value,result->data,result->length):error_value(ctx,result->status);
    JSValue function=result->status==ASTER_OK?r->resolve:r->reject;
    if(JS_IsException(value)){value=JS_GetException(ctx);function=r->reject;}
    JSValue ret=JS_Call(ctx,function,JS_UNDEFINED,1,&value);
    if(JS_IsException(ret)){script_report_exception(s);a->task_error=ASTER_NOMEM;}
    JS_FreeValue(ctx,ret);JS_FreeValue(ctx,value);free_request(r);script_leave(s);
}
static void notified(Aster *a,const AsterDeviceEvent *event,void *context)
{
    DeviceJSWatch *w=context;AsterScript *s=w->handle->service->script;JSContext *ctx=s->context;
    /* Listener may unsubscribe, close its handle, unregister native hardware
     * through a host callback or trigger GC. Retain only the values we need. */
    JSValue hold=JS_DupValue(ctx,w->handle->weak),callback=JS_DupValue(ctx,w->callback);
    script_enter(s);bool state=event->type==ASTER_DEVICE_STATE_CHANGED;
    JSValue value=state?state_value(ctx,w->handle->native):result_value(ctx,event->value,event->data,event->length);
    if(!state && !JS_IsException(value) && JS_SetPropertyStr(ctx,value,"timestamp",JS_NewFloat64(ctx,(double)event->timestamp_ns/1000000.0))<0){JS_FreeValue(ctx,value);value=JS_EXCEPTION;}
    JSValue ret=JS_IsException(value)?JS_EXCEPTION:JS_Call(ctx,callback,JS_UNDEFINED,1,&value);
    if(JS_IsException(ret)){script_report_exception(s);a->task_error=ASTER_INVALID;}
    JS_FreeValue(ctx,ret);JS_FreeValue(ctx,value);JS_FreeValue(ctx,callback);JS_FreeValue(ctx,hold);script_leave(s);
}
static bool uint_argument(JSContext *ctx,JSValueConst value,uint64_t maximum,uint64_t *out)
{
    double number;if(JS_ToFloat64(ctx,&number,value)<0)return false;
    if(!isfinite(number) || number<0 || number>maximum || floor(number)!=number){JS_ThrowRangeError(ctx,"Device argument is outside its integer range");return false;}
    *out=(uint64_t)number;return true;
}
static JSValue access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);ScriptDevices *b=s->device_binding;
    int32_t operation;if(argc<1 || JS_ToInt32(ctx,&operation,argv[0])<0)return JS_EXCEPTION;
#if DEVICE_KV_SET_ENABLE
    if(operation==10){
        DeviceSystem *system=s->owner->devices;
        return JS_NewInt64(ctx,system?(int64_t)system->limits.payload_bytes:0);
    }
#endif
#if DEVICE_WLAN_CONNECT_ENABLE || DEVICE_WLAN_SET_CREDENTIALS_ENABLE || DEVICE_WLAN_START_AP_ENABLE || DEVICE_KV_GET_ENABLE || DEVICE_KV_SET_ENABLE || DEVICE_KV_REMOVE_ENABLE
    if(operation==9 && argc>=2){
        if(!JS_IsString(argv[1]))return JS_ThrowTypeError(ctx,"Expected a device string");
        size_t length;const char *text=JS_ToCStringLen(ctx,&length,argv[1]);if(!text)return JS_EXCEPTION;
        DeviceSystem *system=s->owner->devices;
        if(!system || length>system->limits.payload_bytes){JS_FreeCString(ctx,text);return throw_status(ctx,ASTER_LIMIT);}
        JSValue data=JS_NewArrayBufferCopy(ctx,(const uint8_t *)text,length);JS_FreeCString(ctx,text);return data;
    }
#endif
    if(operation==0){
        JSValue list=JS_NewArray(ctx);if(JS_IsException(list))return list;
        for(uint32_t i=0;;++i){
            AsterDeviceInfo info;AsterStatus st=aster_device_info(s->owner,i,&info);if(st==ASTER_NOT_FOUND)break;
            if(st!=ASTER_OK){JS_FreeValue(ctx,list);return throw_status(ctx,st);}
            JSValue item=info_value(ctx,&info);
            if(JS_IsException(item)){JS_FreeValue(ctx,list);return JS_EXCEPTION;}
            if(JS_SetPropertyUint32(ctx,list,i,item)<0){JS_FreeValue(ctx,list);return JS_EXCEPTION;}
        }
        return list;
    }
    if(operation==1 && argc>=2){
        size_t length;const char *name=JS_ToCStringLen(ctx,&length,argv[1]);if(!name)return JS_EXCEPTION;
        if(length>ASTER_DEVICE_NAME_MAX || memchr(name,0,length)){JS_FreeCString(ctx,name);return throw_status(ctx,ASTER_INVALID);}
        DeviceJSHandle *h=aster_allocate(s->owner,sizeof(*h));if(!h){JS_FreeCString(ctx,name);return JS_ThrowOutOfMemory(ctx);}
        *h=(DeviceJSHandle){.service=b};AsterStatus st=aster_device_open(s->owner,name,&h->native);JS_FreeCString(ctx,name);
        if(st!=ASTER_OK){aster_free(s->owner,h);return throw_status(ctx,st);}
        JSValue object=JS_NewObjectClass(ctx,b->class_id);
        if(JS_IsException(object)){aster_device_close(h->native);aster_free(s->owner,h);return object;}
        h->weak=object;h->next=b->handles;b->handles=h;JS_SetOpaque(object,h);
        AsterDeviceInfo info;st=aster_device_get_info(h->native,&info);
        if(st!=ASTER_OK){JS_FreeValue(ctx,object);return throw_status(ctx,st);}
        if(JS_SetPropertyStr(ctx,object,"info",info_value(ctx,&info))<0){JS_FreeValue(ctx,object);return JS_EXCEPTION;}
        return object;
    }
    if((operation==5 || operation==6) && argc>=2){
        int64_t signed_id;if(JS_ToBigInt64(ctx,&signed_id,argv[1])<0)return JS_EXCEPTION;
        uint64_t id=(uint64_t)signed_id;
        if(operation==6)return JS_NewBool(ctx,aster_device_cancel(s->owner,id));
        for(DeviceJSWatch *w=b->watches;w;w=w->next)if(w->id==id){remove_watch(b,w);return JS_TRUE;}
        return JS_FALSE;
    }
    if(argc<2)return JS_ThrowTypeError(ctx,"Missing device handle");
    DeviceJSHandle *h=JS_GetOpaque2(ctx,argv[1],b->class_id);if(!h)return JS_EXCEPTION;
    if(operation==2){close_handle(h);return JS_UNDEFINED;}
    if(!h->native)return throw_status(ctx,ASTER_CLOSED);
    if(operation==7)return state_value(ctx,h->native);
    if((operation==3 || operation==8) && argc>=9){
        uint64_t op,selector,value,capacity,milliseconds;
        if(!uint_argument(ctx,argv[2],UINT32_MAX,&op) || !uint_argument(ctx,argv[3],UINT32_MAX,&selector) ||
           !uint_argument(ctx,argv[4],UINT32_MAX,&value) || !uint_argument(ctx,argv[6],UINT32_MAX,&capacity) ||
           !uint_argument(ctx,argv[7],UINT32_MAX,&milliseconds))return JS_EXCEPTION;
        uint64_t offset,length_arg;
        if(!uint_argument(ctx,argv[8],UINT32_MAX,&offset))return JS_EXCEPTION;
        if(argc>=10 && !uint_argument(ctx,argv[9],UINT32_MAX,&length_arg))return JS_EXCEPTION;
        /* Numeric conversion can execute JS and detach a buffer. Borrow its
         * storage only after every conversion, then copy in the native call. */
        size_t length;unsigned char *data=JS_GetArrayBuffer(ctx,&length,argv[5]);if(!data && JS_HasException(ctx))return JS_EXCEPTION;
        if(offset>length)return throw_status(ctx,ASTER_INVALID);
        if(argc<10)length_arg=length-offset;
        if(length_arg>length-offset)return throw_status(ctx,ASTER_INVALID);
        AsterDeviceCall call={.operation=(AsterDeviceOperation)op,.selector=(uint32_t)selector,.value=(uint32_t)value,
            .data=data?data+offset:NULL,.length=(size_t)length_arg,.result_capacity=(size_t)capacity,.timeout_ns=milliseconds*1000000};
        /* Argument coercion may run JS that closes the handle. */
        if(!h->native)return throw_status(ctx,ASTER_CLOSED);
        if(operation==8){
            if(capacity>h->native->system->limits.payload_bytes)return throw_status(ctx,ASTER_LIMIT);
            void *output=capacity?aster_allocate(s->owner,(size_t)capacity):NULL;
            if(capacity && !output)return JS_ThrowOutOfMemory(ctx);
            AsterDeviceSyncResult result;
            AsterStatus st=aster_device_call_sync(h->native,&call,output,&result);
            JSValue answer=st==ASTER_OK?result_value(ctx,result.value,output,result.length):throw_status(ctx,st);
            aster_free(s->owner,output);return answer;
        }
        DeviceJSRequest *r=aster_allocate(s->owner,sizeof(*r));if(!r)return JS_ThrowOutOfMemory(ctx);
        JSValue functions[2];JSValue promise=JS_NewPromiseCapability(ctx,functions);
        if(JS_IsException(promise)){aster_free(s->owner,r);return promise;}
        *r=(DeviceJSRequest){.service=b,.resolve=functions[0],.reject=functions[1]};
        AsterStatus st=aster_device_call(h->native,&call,completed,r,&r->id);
        if(st!=ASTER_OK){free_request(r);JS_FreeValue(ctx,promise);return throw_status(ctx,st);}
        r->next=b->requests;b->requests=r;JSValue object=JS_NewObject(ctx);
        if(JS_IsException(object)){JS_FreeValue(ctx,promise);goto request_fail;}
        if(JS_SetPropertyStr(ctx,object,"promise",promise)<0 || JS_SetPropertyStr(ctx,object,"id",JS_NewBigUint64(ctx,r->id))<0){JS_FreeValue(ctx,object);goto request_fail;}
        return object;
request_fail:
        device_request_forget(s->owner,r->id);unlink_request(r);free_request(r);return JS_EXCEPTION;
    }
    if(operation==4 && argc>=6){
        uint64_t type,capacity,count;if(!uint_argument(ctx,argv[2],UINT32_MAX,&type) ||
            !uint_argument(ctx,argv[4],UINT32_MAX,&capacity) || !uint_argument(ctx,argv[5],UINT32_MAX,&count))return JS_EXCEPTION;
        if(!JS_IsFunction(ctx,argv[3]))return JS_ThrowTypeError(ctx,"Device listener must be a function");
        DeviceJSWatch *w=aster_allocate(s->owner,sizeof(*w));if(!w)return JS_ThrowOutOfMemory(ctx);
        *w=(DeviceJSWatch){.handle=h,.callback=JS_DupValue(ctx,argv[3])};
        AsterStatus st=aster_device_subscribe(h->native,(AsterDeviceEventType)type,(size_t)capacity,(size_t)count,notified,w,&w->id);
        if(st!=ASTER_OK){JS_FreeValue(ctx,w->callback);aster_free(s->owner,w);return throw_status(ctx,st);}
        w->next=b->watches;b->watches=w;JSValue id=JS_NewBigUint64(ctx,w->id);
        if(JS_IsException(id))remove_watch(b,w);
        return id;
    }
    return JS_ThrowTypeError(ctx,"Invalid device operation");
}
int script_devices_init(AsterScript *s)
{
    ScriptDevices *b=aster_allocate(s->owner,sizeof(*b));if(!b)return -1;
    *b=(ScriptDevices){.script=s};s->device_binding=b;
    b->class_id=JS_NewClassID(&class_id);JSClassDef cls={.class_name="AsterDeviceHandle",.finalizer=finalize,.gc_mark=mark};
    if(JS_NewClass(s->runtime,b->class_id,&cls)<0)return -1;
    JSContext *ctx=s->context;JSValue native=JS_NewCFunction(ctx,access,"deviceAccess",2);
    JSValue init=JS_IsException(native)?JS_EXCEPTION:script_eval_builtin(ctx,device_bytecode,sizeof(device_bytecode));
    JSValue result=JS_IsException(init)?JS_EXCEPTION:JS_Call(ctx,init,JS_UNDEFINED,1,&native);
    int status=JS_IsException(result)?-1:0;
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,init);JS_FreeValue(ctx,native);return status;
}
void script_devices_destroy(AsterScript *s)
{
    ScriptDevices *b=s->device_binding;if(!b)return;
    while(b->requests){DeviceJSRequest *r=b->requests;device_request_forget(s->owner,r->id);unlink_request(r);free_request(r);}
    while(b->handles){DeviceJSHandle *h=b->handles;JS_SetOpaque(h->weak,NULL);close_handle(h);b->handles=h->next;aster_free(s->owner,h);}
    s->device_binding=NULL;aster_free(s->owner,b);
}
