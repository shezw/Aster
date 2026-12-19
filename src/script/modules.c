/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../resource/data_url.h"
#include "qjs_modules.h"
struct ScriptPromise { ScriptPromise *next; JSValue value; };
struct ScriptRejection { ScriptRejection *next; JSValue promise; };
typedef struct RejectionTask {
    struct RejectionTask *next;
    AsterScript *script;
    ScriptRejection *items;
    uint64_t timer;
    bool handled;
} RejectionTask;

static void release_records(AsterScript *s,ScriptRejection *list)
{
    while(list){
        ScriptRejection *next=list->next;
        JS_FreeValue(s->context,list->promise);
        aster_free(s->owner,list);
        list=next;
    }
}

static void notify_rejections(Aster *owner,void *opaque)
{
    RejectionTask *task=opaque;
    AsterScript *s=task->script;
    RejectionTask **slot=&s->rejection_tasks;
    while(*slot!=task)slot=&(*slot)->next;
    *slot=task->next;
    JSContext *ctx=s->context;
    script_enter(s);
    for(ScriptRejection *r=task->items;r && !owner->closed;r=r->next){
        if(!task->handled && aster_qjs_promise_handled(r->promise))continue;
        uint64_t failures=owner->memory.allocation_failures;
        AsterStatus previous=s->native_event_status;
        s->native_event_status=ASTER_OK;
        JSValue event=script_new_rejection_event(s,r->promise,task->handled);
        JSValue window=JS_GetGlobalObject(ctx);
        JSValue result=JS_IsException(event)?JS_EXCEPTION:script_dispatch(s,window,event,true,true);
        AsterStatus status=s->native_event_status;
        s->native_event_status=previous;
        if(JS_IsException(result)){
            if(owner->memory.allocation_failures!=failures)status=ASTER_NOMEM;
            if(status!=ASTER_OK && owner->task_error==ASTER_OK)owner->task_error=status;
            if(owner->closed)JS_FreeValue(ctx,JS_GetException(ctx));
            else script_report_exception(s);
        }else if(!task->handled && !owner->closed){
            if(JS_ToBool(ctx,result)){
                JS_Throw(ctx,JS_PromiseResult(ctx,r->promise));
                script_report_exception(s);
            }
            if(!aster_qjs_promise_handled(r->promise))
                aster_qjs_exchange_reported(r->promise,1);
        }
        JS_FreeValue(ctx,result);
        JS_FreeValue(ctx,window);
        JS_FreeValue(ctx,event);
    }
    script_leave(s);
    release_records(s,task->items);
    aster_free(owner,task);
}

/* Each checkpoint seals one FIFO batch. Rejections from an event listener
 * belong to a later task, even when dispatch runs a nested checkpoint. */
static void queue_notifications(AsterScript *s,ScriptRejection *items,bool handled)
{
    RejectionTask *task=aster_allocate(s->owner,sizeof(*task));
    if(task){
        *task=(RejectionTask){.script=s,.items=items,.handled=handled,.next=s->rejection_tasks};
        if(aster_timer_start(s->owner,0,0,notify_rejections,task,&task->timer)==ASTER_OK){
            s->rejection_tasks=task;
            return;
        }
        aster_free(s->owner,task);
    }
    release_records(s,items);
    s->rejection_lost=true;
}

static void rejected(JSContext *ctx,JSValueConst promise,JSValueConst reason,JS_BOOL handled,void *opaque)
{
    (void)reason;
    AsterScript *s=script_context(ctx);
    if(!s)s=opaque;
    if(!s || s->closing || aster_qjs_running_script_muted(ctx))return;
    if(handled && !aster_qjs_exchange_reported(promise,0))return;
    ScriptRejection *r=aster_allocate(s->owner,sizeof(*r));
    if(!r){s->rejection_lost=true;return;}
    *r=(ScriptRejection){.promise=JS_DupValue(ctx,promise)};
    if(handled){queue_notifications(s,r,true);return;}
    if(s->rejections_tail)s->rejections_tail->next=r;
    else s->rejections=r;
    s->rejections_tail=r;
}
int script_track_module(AsterScript *s,JSValueConst value)
{
    if ((int)JS_PromiseState(s->context,value)<0) return 0;
    ScriptPromise *pending=aster_allocate(s->owner,sizeof(*pending));
    if (!pending) { JS_ThrowOutOfMemory(s->context); return -1; }
    aster_qjs_consume_module_rejection(s->context,value);
    *pending=(ScriptPromise){s->promises,JS_DupValue(s->context,value)}; s->promises=pending;
    return 0;
}
bool script_modules_checkpoint(AsterScript *s)
{
    bool failed=false; ScriptPromise **slot=&s->promises;
    while (*slot) {
        ScriptPromise *pending=*slot; JSPromiseStateEnum state=JS_PromiseState(s->context,pending->value);
        if (state==JS_PROMISE_PENDING) { slot=&pending->next; continue; }
        if (state==JS_PROMISE_REJECTED) {
            JS_Throw(s->context,JS_PromiseResult(s->context,pending->value));
            script_report_exception(s); failed=true;
        }
        *slot=pending->next; JS_FreeValue(s->context,pending->value); aster_free(s->owner,pending);
    }
    ScriptRejection **cursor=&s->rejections;
    while(*cursor){
        ScriptRejection *r=*cursor;
        if(!aster_qjs_promise_handled(r->promise)){cursor=&r->next;continue;}
        *cursor=r->next;r->next=NULL;
        release_records(s,r);
    }
    if(s->rejections)queue_notifications(s,s->rejections,false);
    s->rejections=s->rejections_tail=NULL;
    return failed;
}
void script_modules_destroy(AsterScript *s)
{
    script_module_graph_destroy(s);
    script_import_map_destroy(s);
#if ENABLE_IFRAME
    if(!s->shared_runtime)
#endif
        JS_SetHostPromiseRejectionTracker(s->runtime,NULL,NULL);
    while (s->promises) {
        ScriptPromise *pending=s->promises; s->promises=pending->next;
        JS_FreeValue(s->context,pending->value); aster_free(s->owner,pending);
    }
    release_records(s,s->rejections);
    s->rejections=s->rejections_tail=NULL;
    while(s->rejection_tasks){
        RejectionTask *task=s->rejection_tasks;
        s->rejection_tasks=task->next;
        aster_timer_cancel(s->owner,task->timer);
        release_records(s,task->items);
        aster_free(s->owner,task);
    }
}
static AsterStatus resource_path(AsterScript *s,const char *base,const char *request,HtmlBuffer *out)
{
    if (!request || !*request || !out) return ASTER_INVALID;
    /* Package path restrictions and remote URL resolution belong to the
     * shared loader. An authority, path or query may contain a colon. */
    if(strchr(request,'\\'))return ASTER_DENIED;
    AsterStatus status=dom_resource_name(s->owner,base,request,out);
    if(status!=ASTER_OK || s->owner->config.policy.remote_to_local)return status;
    /* A base element can change URL resolution, never the initiating document. */
    const char *document=dom_resource_path(s->document);
    bool remote_document=!strncmp(document,"http://",7) || !strncmp(document,"https://",8);
    const char *name=html_string(out);
    if(remote_document && strncmp(name,"http://",7) && strncmp(name,"https://",8))return ASTER_DENIED;
    return ASTER_OK;
}

static bool blob_url_view(AsterStringView src,AsterStringView *trimmed)
{
    while(src.length && html_space((unsigned char)src.data[0])){++src.data;--src.length;}
    while(src.length && html_space((unsigned char)src.data[src.length-1]))--src.length;
    if(src.length>=5 &&
       html_lower((unsigned char)src.data[0])=='b' &&
       html_lower((unsigned char)src.data[1])=='l' &&
       html_lower((unsigned char)src.data[2])=='o' &&
       html_lower((unsigned char)src.data[3])=='b' &&
       src.data[4]==':'){
        *trimmed=src;
        return true;
    }
    return false;
}
AsterStatus script_element_url(AsterScript *s,const char *base,const char *base_override,AsterStringView src,HtmlBuffer *out)
{
    AsterStringView blob={0};
    if(blob_url_view(src,&blob)){
        if(!html_buffer_append(s->owner,out,"blob:",5) ||
           !html_buffer_append(s->owner,out,blob.data+5,blob.length-5))return ASTER_NOMEM;
        return ASTER_OK;
    }
    AsterStatus st=web_data_url_name(s->owner,src,out);
    if(st!=ASTER_NOT_FOUND)return st;
    HtmlBuffer resolved={0};
    st=base_override?dom_address_resolve(s->document,base_override,src.data,true,&resolved):ASTER_OK;
    if(st==ASTER_OK)st=resource_path(s,base,base_override?html_string(&resolved):src.data,out);
    html_buffer_free(s->owner,&resolved);
    return st;
}
AsterStatus script_module_url(AsterScript *s,const char *base,const char *request,HtmlBuffer *out)
{
    if(!request)return ASTER_INVALID;
    HtmlBuffer url={0};
    AsterStatus st=script_import_url(s,base,(AsterStringView){request,strlen(request)},&url);
    if(st==ASTER_OK && (!strncmp(html_string(&url),"data:",5) || !strncmp(html_string(&url),"blob:",5))){
        *out=url;
        return ASTER_OK;
    }
    if(st==ASTER_OK)st=resource_path(s,base,html_string(&url),out);
    html_buffer_free(s->owner,&url);return st;
}

static char *normalize(JSContext *ctx,const char *base,const char *name,void *opaque)
{
    AsterScript *s=script_context(ctx);
    if(!s)s=opaque;
    HtmlBuffer path={0};
    AsterStatus status=script_module_url(s,script_module_base(s,base),name,&path); char *result=NULL;
    if (status==ASTER_OK) {
        result=js_malloc(ctx,path.length+1);
        if (result) memcpy(result,html_string(&path),path.length+1);
    } else script_status(ctx,status);
    html_buffer_free(s->owner,&path); return result;
}
static bool ascii_ci_equal(AsterStringView value,const char *name)
{
    size_t len=strlen(name);
    if(value.length!=len)return false;
    for(size_t i=0;i<len;++i)if(html_lower((unsigned char)value.data[i])!=(unsigned char)name[i])return false;
    return true;
}
bool script_json_mime(AsterStringView type)
{
    if(!type.data || !type.length)return false;
    if(ascii_ci_equal(type,"application/json") || ascii_ci_equal(type,"text/json"))return true;
    const char *slash=memchr(type.data,'/',type.length);
    if(!slash || slash==type.data)return false;
    size_t sub_len=type.length-(size_t)(slash-type.data)-1;
    if(sub_len<6)return false;
    AsterStringView suffix={type.data+type.length-5,5};
    return ascii_ci_equal(suffix,"+json");
}
int script_parse_module_type(JSContext *ctx,JSValueConst attributes)
{
    if(JS_IsUndefined(attributes))return SCRIPT_MODULE_JS;
    JSPropertyEnum *properties=NULL;uint32_t count=0;
    if(JS_GetOwnPropertyNames(ctx,&properties,&count,attributes,JS_GPN_ENUM_ONLY|JS_GPN_STRING_MASK)<0)return -1;
    bool has_type=false;
    int result=SCRIPT_MODULE_JS;
    for(uint32_t i=0;i<count;++i){
        size_t len=0;const char *key=JS_AtomToCStringLen(ctx,&len,properties[i].atom);
        if(!key){result=-1;break;}
        if(len==4 && !memcmp(key,"type",4))has_type=true;
        else{JS_ThrowTypeError(ctx,"Unsupported import attribute '%s'",key);result=-1;}
        JS_FreeCString(ctx,key);
        if(result<0)break;
    }
    JS_FreePropertyEnum(ctx,properties,count);
    if(result<0 || !has_type)return result;
    JSValue val=JS_GetPropertyStr(ctx,attributes,"type");
    if(JS_IsException(val))return -1;
    if(!JS_IsString(val)){
        JS_FreeValue(ctx,val);
        JS_ThrowTypeError(ctx,"Import attribute 'type' must be a string");
        return -1;
    }
    size_t vlen=0;const char *type=JS_ToCStringLen(ctx,&vlen,val);
    JS_FreeValue(ctx,val);
    if(!type)return -1;
    if(vlen==4 && !memcmp(type,"json",4))result=SCRIPT_MODULE_JSON;
    else{JS_ThrowTypeError(ctx,"Unsupported module type '%s'",type);result=-1;}
    JS_FreeCString(ctx,type);
    return result;
}
static int check_attributes(JSContext *ctx,void *opaque,JSValueConst attributes)
{
    (void)opaque;
    if (JS_IsUndefined(attributes)) return 0;
    JSPropertyEnum *properties=NULL; uint32_t count=0;
    if (JS_GetOwnPropertyNames(ctx,&properties,&count,attributes,JS_GPN_ENUM_ONLY|JS_GPN_STRING_MASK)<0) return -1;
    int ret=0;
    for(uint32_t i=0;i<count;++i){
        size_t len=0;const char *key=JS_AtomToCStringLen(ctx,&len,properties[i].atom);
        if(!key){ret=-1;break;}
        if(!(len==4 && !memcmp(key,"type",4))){
            JS_ThrowTypeError(ctx,"Unsupported import attribute '%s'",key);
            ret=-1;
        }
        JS_FreeCString(ctx,key);
        if(ret<0)break;
    }
    JS_FreePropertyEnum(ctx,properties,count);
    return ret;
}
static JSModuleDef *load(JSContext *ctx,const char *name,void *opaque,JSValueConst attributes)
{
    AsterScript *s=script_context(ctx);
    if(!s)s=opaque;
    int type=script_parse_module_type(ctx,attributes);
    if(type<0)return NULL;
    return script_module_cached_typed(s,name,(ScriptModuleType)type);
}
void script_modules_init(AsterScript *s)
{
#if ENABLE_IFRAME
    if(!s->shared_runtime)
#endif
        JS_SetModuleLoaderFunc2(s->runtime,normalize,load,check_attributes,s);
    script_module_graph_init(s);
#if ENABLE_IFRAME
    if(!s->shared_runtime)
#endif
        JS_SetHostPromiseRejectionTracker(s->runtime,rejected,s);
}
