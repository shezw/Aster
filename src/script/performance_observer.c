/* Aster | PerformanceObserver registrations, records and task delivery | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "timing_internal.h"
#include <stdlib.h>

typedef struct {
    TimingEntry *entry;
    JSValue object;
    size_t order;
} Record;
typedef struct {Record *data;size_t count,capacity;} Records;
typedef struct PerformanceWatch {
    struct PerformanceWatch *previous,*next;
    JSValue self,callback;
    Records pending;
    unsigned mode,types;
    bool report_drops;
} Watch;
static JSClassID watch_class,list_class;

static void release(JSRuntime *rt,Records *records)
{
    for(size_t i=0;i<records->count;++i)JS_FreeValueRT(rt,records->data[i].object);
    js_free_rt(rt,records->data);*records=(Records){0};
}
static void trace(JSRuntime *rt,const Records *records,JS_MarkFunc *mark)
{
    for(size_t i=0;i<records->count;++i)JS_MarkValue(rt,records->data[i].object,mark);
}
static void watch_finalize(JSRuntime *rt,JSValue obj)
{
    Watch *w=JS_GetOpaque(obj,watch_class);
    if(w){release(rt,&w->pending);JS_FreeValueRT(rt,w->callback);js_free_rt(rt,w);}
}
static void watch_mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark)
{
    Watch *w=JS_GetOpaque(obj,watch_class);
    if(w){JS_MarkValue(rt,w->callback,mark);trace(rt,&w->pending,mark);}
}
static void list_finalize(JSRuntime *rt,JSValue obj)
{
    Records *r=JS_GetOpaque(obj,list_class);
    if(r){release(rt,r);js_free_rt(rt,r);}
}
static void list_mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark)
{
    Records *r=JS_GetOpaque(obj,list_class);if(r)trace(rt,r,mark);
}
static int append(AsterScript *s,Records *r,TimingEntry *entry)
{
    if(r->count==r->capacity){
        if(r->capacity>SIZE_MAX/2/sizeof(Record)){JS_ThrowOutOfMemory(s->context);return -1;}
        size_t capacity=r->capacity?2*r->capacity:4;
        Record *data=js_realloc(s->context,r->data,capacity*sizeof(*data));
        if(!data)return -1;
        r->data=data;r->capacity=capacity;
    }
    JSValue object=script_timing_object(s,entry);
    if(JS_IsException(object))return -1;
    r->data[r->count]=(Record){entry,object,r->count};++r->count;return 0;
}
static JSValue array(JSContext *ctx,const Records *r,int filter,JSValueConst name)
{
    JSAtom atom=JS_ATOM_NULL;
    size_t length=0;const char *url=NULL;
    if(!JS_IsUndefined(name)){
        atom=JS_ValueToAtom(ctx,name);if(!atom)return JS_EXCEPTION;
        if(!filter || filter>=RESOURCE_ENTRY){
            url=JS_ToCStringLen(ctx,&length,name);
            if(!url){JS_FreeAtom(ctx,atom);return JS_EXCEPTION;}
        }
    }
    JSValue result=JS_NewArray(ctx);uint32_t index=0;
    if(!JS_IsException(result))for(size_t i=0;i<r->count;++i){
        const Record *record=r->data+i;
        if(!script_timing_matches(record->entry,filter,atom,url,length))continue;
        if(JS_DefinePropertyValueUint32(ctx,result,index++,JS_DupValue(ctx,record->object),JS_PROP_C_W_E)<0){
            JS_FreeValue(ctx,result);result=JS_EXCEPTION;break;
        }
    }
    JS_FreeCString(ctx,url);JS_FreeAtom(ctx,atom);return result;
}
static bool chronological_before(Record a,Record b)
{
    if(a.entry->start!=b.entry->start)return a.entry->start<b.entry->start;
    return a.order<b.order;
}
static void sort_records(Record *data,size_t count)
{
    for(size_t gap=count/2;gap>0;gap/=2){
        for(size_t i=gap;i<count;++i){
            Record cur=data[i];
            size_t j=i;
            while(j>=gap && chronological_before(cur,data[j-gap])){
                data[j]=data[j-gap];
                j-=gap;
            }
            data[j]=cur;
        }
    }
}
static void deliver(AsterScript *s,Watch *w)
{
    JSContext *ctx=s->context;
    if(!w->pending.count)return;
    JSValue list=JS_NewObjectClass(ctx,list_class);
    if(JS_IsException(list)){script_report_exception(s);return;}
    JSValue options=JS_NewObject(ctx);
    if(JS_IsException(options)){script_report_exception(s);JS_FreeValue(ctx,list);return;}
    if(w->report_drops && JS_DefinePropertyValueStr(ctx,options,"droppedEntriesCount",
            JS_NewFloat64(ctx,(w->types&(1u<<RESOURCE_ENTRY))?(double)s->dropped_resources:0),JS_PROP_C_W_E)<0){
        script_report_exception(s);
    }else{
        Records *batch=js_malloc(ctx,sizeof(*batch));
        if(!batch)script_report_exception(s);
        else{
            *batch=w->pending;w->pending=(Records){0};w->report_drops=false;
            if(batch->count>1)sort_records(batch->data,batch->count);
            JS_SetOpaque(list,batch);
            JSValueConst args[]={list,w->self,options};
            JSValue ret=JS_Call(ctx,w->callback,w->self,3,args);
            if(JS_IsException(ret))script_report_uncaught(s,NULL,false);
            JS_FreeValue(ctx,ret);
        }
    }
    JS_FreeValue(ctx,options);JS_FreeValue(ctx,list);
}
static void notify(Aster *a,void *opaque)
{
    AsterScript *s=opaque;size_t count=0;
    for(Watch *w=s->first_performance_watch;w;w=w->next)++count;
    if(!count)return;
    JSValue *snapshot=js_malloc(s->context,count*sizeof(*snapshot));
    if(!snapshot){script_report_exception(s);return;}
    size_t used=0;
    for(Watch *w=s->first_performance_watch;w;w=w->next)snapshot[used++]=JS_DupValue(s->context,w->self);
    /* Snapshot registrations, but take each buffer immediately before its
     * callback. Earlier callbacks may drain, disconnect or enqueue records. */
    script_enter(s);
    for(size_t i=0;i<used;++i){
        if(!a->closed)deliver(s,JS_GetOpaque(snapshot[i],watch_class));
        JS_FreeValue(s->context,snapshot[i]);
    }
    script_leave(s);js_free(s->context,snapshot);
}
static void schedule(AsterScript *s)
{
    if(!s->performance_delivery.queued_in)(void)aster_defer(s->owner,&s->performance_delivery,notify,s);
}
void script_performance_observer_queue(AsterScript *s,TimingEntry *entry)
{
    for(Watch *w=s->first_performance_watch;w;w=w->next)if(w->types&(1u<<entry->type)){
        if(append(s,&w->pending,entry)<0){
            /* Observational allocation failure must not fail a completed resource. */
            JS_FreeValue(s->context,JS_GetException(s->context));
        }else schedule(s);
    }
}
static void unlink_watch(AsterScript *s,Watch *w)
{
    if(w->previous)w->previous->next=w->next;else s->first_performance_watch=w->next;
    if(w->next)w->next->previous=w->previous;else s->last_performance_watch=w->previous;
    w->next=w->previous=NULL;w->types=0;JS_FreeValue(s->context,w->self);
}
void script_performance_observer_clear(AsterScript *s)
{
    aster_deferred_cancel(s->owner,&s->performance_delivery);
    while(s->first_performance_watch)unlink_watch(s,s->first_performance_watch);
}
static JSValue construct(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(argc!=2 || !JS_IsFunction(ctx,argv[1]))return JS_ThrowTypeError(ctx,"Observer callback required");
    JSValue object=JS_NewObjectProtoClass(ctx,argv[0],watch_class);
    if(JS_IsException(object))return object;
    Watch *w=js_mallocz(ctx,sizeof(*w));
    if(!w){JS_FreeValue(ctx,object);return JS_EXCEPTION;}
    w->self=object;w->callback=JS_DupValue(ctx,argv[1]);JS_SetOpaque(object,w);return object;
}
static JSValue observe(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;uint32_t types,mode;
    if(argc!=4)return JS_ThrowTypeError(ctx,"Missing observe options");
    Watch *w=JS_GetOpaque2(ctx,argv[0],watch_class);
    if(!w || JS_ToUint32(ctx,&mode,argv[1]) || JS_ToUint32(ctx,&types,argv[2]))return JS_EXCEPTION;
    if(w->mode && w->mode!=mode)return script_dom_error(ctx,"InvalidModificationError","Observer mode already set");
    w->mode=mode;w->report_drops=true;
    if(!types)return JS_UNDEFINED;
    AsterScript *s=script_context(ctx);
    if(!w->types){
        JS_DupValue(ctx,w->self);
        w->previous=s->last_performance_watch;
        if(w->previous)w->previous->next=w;else s->first_performance_watch=w;
        s->last_performance_watch=w;
    }
    w->types=mode==1?(w->types|types):types;
    if(JS_ToBool(ctx,argv[3])){
        for(TimingEntry *e=s->first_timing;e;e=e->next)if(types&(1u<<e->type)){
            if(append(s,&w->pending,e)<0)return JS_EXCEPTION;
        }
        if(w->pending.count)schedule(s);
    }
    return JS_UNDEFINED;
}
static JSValue drain(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int disconnect)
{
    (void)self;
    Watch *w=argc?JS_GetOpaque2(ctx,argv[0],watch_class):NULL;
    if(!w)return JS_EXCEPTION;
    JSValue result=disconnect?JS_UNDEFINED:array(ctx,&w->pending,0,JS_UNDEFINED);
    if(JS_IsException(result))return result;
    release(JS_GetRuntime(ctx),&w->pending);
    if(disconnect && w->types)unlink_watch(script_context(ctx),w);
    return result;
}
static JSValue filtered(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;int32_t filter;
    if(argc!=3)return JS_ThrowTypeError(ctx,"Missing list arguments");
    Records *r=JS_GetOpaque2(ctx,argv[0],list_class);
    if(!r || JS_ToInt32(ctx,&filter,argv[2]))return JS_EXCEPTION;
    return array(ctx,r,filter,argv[1]);
}
static JSValue bind_list(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;if(argc!=1)return JS_ThrowTypeError(ctx,"Missing list prototype");
    JS_SetClassProto(ctx,list_class,JS_DupValue(ctx,argv[0]));return JS_UNDEFINED;
}
int script_performance_observer_install(AsterScript *s,JSValueConst bindings)
{
    JS_NewClassID(&watch_class);JS_NewClassID(&list_class);
    JSClassDef watch={.class_name="PerformanceObserver",.finalizer=watch_finalize,.gc_mark=watch_mark};
    JSClassDef list={.class_name="PerformanceObserverEntryList",.finalizer=list_finalize,.gc_mark=list_mark};
    if(script_ensure_class(s->runtime,watch_class,&watch)<0 || script_ensure_class(s->runtime,list_class,&list)<0)return -1;
    static const JSCFunctionListEntry methods[]={
        JS_CFUNC_DEF("newObserver",2,construct),JS_CFUNC_DEF("observe",4,observe),
        JS_CFUNC_MAGIC_DEF("takeRecords",1,drain,0),JS_CFUNC_MAGIC_DEF("disconnect",1,drain,1),
        JS_CFUNC_DEF("listEntries",3,filtered),JS_CFUNC_DEF("bindEntryList",1,bind_list)
    };
    return JS_SetPropertyFunctionList(s->context,bindings,methods,sizeof(methods)/sizeof(*methods));
}
