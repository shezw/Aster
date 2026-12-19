/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "timing_internal.h"
#include "qjs_modules.h"

typedef struct {
    TimingEntry entry;
    ResourceTiming sample;
    const char *initiator;
    Aster *owner;
    size_t url_length;
    const char *url;
} ResourceEntry;
typedef struct {
    ResourceEntry resource;
    double phases[NAV_LOAD_END+1];
    unsigned redirects;
    const char *kind;
} NavigationEntry;

static JSClassID entry_class;

static void finalize(JSRuntime *rt, JSValue object)
{
    TimingEntry *entry=JS_GetOpaque(object,entry_class);
    if(!entry)return;
    if(entry->type>=RESOURCE_ENTRY){
        ResourceEntry *resource=(ResourceEntry *)entry;
        aster_free(resource->owner,resource);
        return;
    }
    JS_FreeAtomRT(rt,entry->name);
    JS_FreeValueRT(rt,entry->detail);
    js_free_rt(rt,entry);
}

static void mark_children(JSRuntime *rt, JSValueConst object, JS_MarkFunc *visit)
{
    TimingEntry *entry=JS_GetOpaque(object,entry_class);
    if(entry && entry->type<RESOURCE_ENTRY)JS_MarkValue(rt,entry->detail,visit);
}

/* Until first read a resource has only a native allocation. Afterwards its
 * wrapper owns that allocation, and the timeline holds a JS reference. */
static void release_buffered(AsterScript *s,TimingEntry *entry)
{
    if(JS_IsUndefined(entry->buffered_object)){
        aster_free(s->owner,entry);
        return;
    }
    JSValue object=entry->buffered_object;
    entry->buffered_object=JS_UNDEFINED;
    JS_FreeValue(s->context,object);
}

JSValue script_timing_object(AsterScript *s,TimingEntry *entry)
{
    if(JS_IsUndefined(entry->buffered_object)){
        JSValue proto=entry->type==NAVIGATION_ENTRY?s->navigation_prototype:s->resource_prototype;
        JSValue object=JS_NewObjectProtoClass(s->context,proto,entry_class);
        if(JS_IsException(object))return object;
        JS_SetOpaque(object,entry);
        entry->buffered_object=object;
    }
    return JS_DupValue(s->context,entry->buffered_object);
}

/* The timeline holds one external reference. Clearing an entry only releases
 * this reference; script-held marks and snapshots remain valid. */
static void remove_entry(AsterScript *s, TimingEntry *entry)
{
    if(entry->previous)entry->previous->next=entry->next;
    else s->first_timing=entry->next;
    if(entry->next)entry->next->previous=entry->previous;
    else s->last_timing=entry->previous;
    if(entry->type==RESOURCE_ENTRY)--s->resource_count;
    entry->previous=entry->next=NULL;
    release_buffered(s,entry);
}

void script_timing_clear(AsterScript *s)
{
    script_performance_observer_clear(s);
    s->navigation_entry=NULL;
    aster_timer_cancel(s->owner,s->resource_buffer_timer);
    aster_deferred_cancel(s->owner,&s->resource_buffer_fallback);
    while(s->pending_resource){
        TimingEntry *entry=s->pending_resource;s->pending_resource=entry->next;
        release_buffered(s,entry);
    }
    s->last_pending_resource=NULL;s->pending_resource_count=0;
    while(s->first_timing)remove_entry(s,s->first_timing);
    if(s->context){
        JS_FreeValue(s->context,s->resource_prototype);JS_FreeValue(s->context,s->resource_buffer_event);
        JS_FreeValue(s->context,s->navigation_prototype);s->navigation_prototype=JS_UNDEFINED;
        s->resource_prototype=s->resource_buffer_event=JS_UNDEFINED;
    }
}

static void buffer_entry(AsterScript *s, TimingEntry *entry)
{
    /* Ordinary marks append. Explicit timestamps and measures can be earlier;
     * insert after equal times to keep tie order stable. */
    TimingEntry *previous=s->last_timing;
    while(previous && previous->start>entry->start)previous=previous->previous;
    if(entry->type==RESOURCE_ENTRY)++s->resource_count;
    entry->previous=previous;
    entry->next=previous?previous->next:s->first_timing;
    if(previous)previous->next=entry;
    else s->first_timing=entry;
    if(entry->next)entry->next->previous=entry;
    else s->last_timing=entry;
}

static JSValue clone_detail(JSContext *ctx, JSValueConst value)
{
    if(JS_IsUndefined(value))return JS_NULL;
    if(!JS_IsObject(value) && !JS_IsSymbol(value))return JS_DupValue(ctx,value);
    int unsupported=0;
    size_t size;
    uint8_t *bytes=aster_qjs_write_storage(ctx,&size,value,&unsupported);
    if(!bytes){
        if(unsupported)return script_dom_error(ctx,"DataCloneError","Cannot clone entry detail");
        return JS_HasException(ctx)?JS_EXCEPTION:JS_ThrowOutOfMemory(ctx);
    }
    JSValue copy=JS_ReadObject(ctx,bytes,size,JS_READ_OBJ_REFERENCE|ASTER_QJS_READ_STORAGE);
    js_free(ctx,bytes);
    return copy;
}

static JSValue new_entry(JSContext *ctx, JSValueConst prototype, JSValueConst name,
                         double start, double duration, JSValueConst detail, TimingType type, bool buffer)
{
    JSValue copy=clone_detail(ctx,detail);
    if(JS_IsException(copy))return copy;
    JSValue object=JS_NewObjectProtoClass(ctx,prototype,entry_class);
    if(JS_IsException(object)){JS_FreeValue(ctx,copy);return object;}
    TimingEntry *entry=js_mallocz(ctx,sizeof(*entry));
    if(!entry){JS_FreeValue(ctx,copy);JS_FreeValue(ctx,object);return JS_EXCEPTION;}
    entry->detail=copy;
    entry->name=JS_ValueToAtom(ctx,name);
    entry->start=start;
    entry->duration=duration;
    entry->type=type;
    entry->buffered_object=JS_UNDEFINED;
    JS_SetOpaque(object,entry);
    if(!entry->name){JS_FreeValue(ctx,object);return JS_EXCEPTION;}
    if(buffer){
        entry->buffered_object=JS_DupValue(ctx,object);
        buffer_entry(script_context(ctx),entry);
        script_performance_observer_queue(script_context(ctx),entry);
    }
    return object;
}

/* Window reserves the legacy PerformanceTiming attribute names in User Timing. */
static int navigation_name(JSContext *ctx, JSValueConst name)
{
    static const char *const reserved[]={
        "navigationStart","unloadEventStart","unloadEventEnd","redirectStart","redirectEnd",
        "fetchStart","domainLookupStart","domainLookupEnd","connectStart","connectEnd",
        "secureConnectionStart","requestStart","responseStart","responseEnd","domLoading",
        "domInteractive","domContentLoadedEventStart","domContentLoadedEventEnd","domComplete",
        "loadEventStart","loadEventEnd"
    };
    size_t length;
    const char *text=JS_ToCStringLen(ctx,&length,name);
    if(!text)return -1;
    int result=0;
    for(size_t i=0;i<sizeof(reserved)/sizeof(reserved[0]);++i){
        if(length==strlen(reserved[i]) && !memcmp(text,reserved[i],length)){
            result=i==0?1:2;
            break;
        }
    }
    JS_FreeCString(ctx,text);
    return result;
}

static JSValue make_mark(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int buffered)
{
    (void)self;
    if(argc!=4)return JS_ThrowTypeError(ctx,"Missing mark arguments");
    int reserved=navigation_name(ctx,argv[0]);
    if(reserved<0)return JS_EXCEPTION;
    if(reserved)return script_dom_error(ctx,"SyntaxError","Reserved navigation timing name");
    double start;
    if(JS_IsUndefined(argv[1]))start=script_performance_now(script_context(ctx));
    else if(JS_ToFloat64(ctx,&start,argv[1])<0)return JS_EXCEPTION;
    if(start<0)return JS_ThrowTypeError(ctx,"Negative mark time");
    return new_entry(ctx,argv[3],argv[0],start,0,argv[2],MARK_ENTRY,buffered);
}

static int timestamp(JSContext *ctx, JSValueConst value, double *out)
{
    if(!JS_IsString(value)){
        if(JS_ToFloat64(ctx,out,value)<0)return -1;
        if(*out>=0)return 0;
        JS_ThrowTypeError(ctx,"Negative timing value");
        return -1;
    }
    int reserved=navigation_name(ctx,value);
    if(reserved<0)return -1;
    if(reserved==1){*out=0;return 0;}
    if(reserved){script_dom_error(ctx,"InvalidAccessError","Navigation timestamp unavailable");return -1;}
    JSAtom name=JS_ValueToAtom(ctx,value);
    if(!name)return -1;
    TimingEntry *entry=script_context(ctx)->last_timing;
    while(entry && (entry->type!=MARK_ENTRY || entry->name!=name))entry=entry->previous;
    JS_FreeAtom(ctx,name);
    if(!entry){script_dom_error(ctx,"SyntaxError","Mark not found");return -1;}
    *out=entry->start;
    return 0;
}

static JSValue measure(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if(argc!=8)return JS_ThrowTypeError(ctx,"Missing measure arguments");
    bool has_start=!JS_IsUndefined(argv[1]),has_duration=!JS_IsUndefined(argv[2]);
    bool has_end=!JS_IsUndefined(argv[3]),has_end_mark=!JS_IsUndefined(argv[5]);
    bool options=JS_ToBool(ctx,argv[7]) && (has_start || has_duration || has_end || !JS_IsUndefined(argv[4]));
    if(options && (has_end_mark || (!has_start && !has_end) || (has_start && has_duration && has_end)))
        return JS_ThrowTypeError(ctx,"Incompatible measure options");
    double start=0,end=0,duration=0;
    if(has_end_mark || has_end){
        if(timestamp(ctx,has_end_mark?argv[5]:argv[3],&end)<0)return JS_EXCEPTION;
    }else if(has_start && has_duration){
        if(timestamp(ctx,argv[1],&start)<0 || timestamp(ctx,argv[2],&duration)<0)return JS_EXCEPTION;
        end=start+duration;
    }else end=script_performance_now(script_context(ctx));
    if(has_start){
        if(!has_duration && timestamp(ctx,argv[1],&start)<0)return JS_EXCEPTION;
    }else if(has_duration){
        if(timestamp(ctx,argv[2],&duration)<0)return JS_EXCEPTION;
        start=end-duration;
    }
    return new_entry(ctx,argv[6],argv[0],start,end-start,argv[4],MEASURE_ENTRY,true);
}

bool script_timing_matches(const TimingEntry *entry,int filter,JSAtom name,const char *url,size_t length)
{
    if(filter && filter!=(int)entry->type)return false;
    if(!name)return true;
    if(entry->type<RESOURCE_ENTRY)return entry->name==name;
    const ResourceEntry *r=(const ResourceEntry *)entry;
    return url && length==r->url_length && !memcmp(url,r->url,length);
}

static JSValue entries(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int clear)
{
    (void)self;
    int32_t filter;
    if(argc!=2 || JS_ToInt32(ctx,&filter,argv[1])<0)return JS_EXCEPTION;
    JSAtom name=JS_ATOM_NULL;
    if(!JS_IsUndefined(argv[0])){
        name=JS_ValueToAtom(ctx,argv[0]);
        if(!name)return JS_EXCEPTION;
    }
    size_t url_length=0;
    const char *url=NULL;
    if(name && (!filter || filter>=RESOURCE_ENTRY)){
        url=JS_ToCStringLen(ctx,&url_length,argv[0]);
        if(!url){JS_FreeAtom(ctx,name);return JS_EXCEPTION;}
    }
    AsterScript *s=script_context(ctx);
    JSValue result=clear?JS_UNDEFINED:JS_NewArray(ctx);
    if(!JS_IsException(result)){
        uint32_t index=0;
        for(TimingEntry *entry=s->first_timing,*next;entry;entry=next){
            next=entry->next;
            if(!script_timing_matches(entry,filter,name,url,url_length))continue;
            if(clear)remove_entry(s,entry);
            else{
                JSValue item=script_timing_object(s,entry);
                if(JS_IsException(item) || JS_DefinePropertyValueUint32(ctx,result,index++,item,JS_PROP_C_W_E)<0){
                    JS_FreeValue(ctx,result);result=JS_EXCEPTION;break;
                }
            }
        }
    }
    JS_FreeCString(ctx,url);JS_FreeAtom(ctx,name);
    return result;
}

static JSValue entry_field(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int field)
{
    (void)self;
    TimingEntry *entry=argc?JS_GetOpaque2(ctx,argv[0],entry_class):NULL;
    if(!entry)return JS_EXCEPTION;
    switch(field){
    case 0:
        if(entry->type>=RESOURCE_ENTRY)return JS_NewString(ctx,((ResourceEntry *)entry)->url);
        return JS_AtomToString(ctx,entry->name);
    case 1:return JS_NewString(ctx,entry->type==MARK_ENTRY?"mark":entry->type==MEASURE_ENTRY?"measure":
                                   entry->type==RESOURCE_ENTRY?"resource":"navigation");
    case 2:return JS_NewFloat64(ctx,entry->start);
    case 3:return JS_NewFloat64(ctx,entry->duration);
    default:
        if(entry->type!=(field==5?MEASURE_ENTRY:MARK_ENTRY))return JS_ThrowTypeError(ctx,"Invalid timing entry");
        return JS_DupValue(ctx,entry->detail);
    }
}

static void fire_buffer_full(Aster *a,void *context)
{
    AsterScript *s=context;JSContext *ctx=s->context;
    s->resource_buffer_timer=0;script_enter(s);
    while(s->pending_resource && !a->closed){
        size_t before=s->pending_resource_count;
        if(s->resource_count>=s->resource_capacity){
            JSValue result=JS_Call(ctx,s->resource_buffer_event,JS_UNDEFINED,0,NULL);
            if(JS_IsException(result))script_report_exception(s);
            JS_FreeValue(ctx,result);
        }
        while(s->pending_resource && s->resource_count<s->resource_capacity){
            TimingEntry *entry=s->pending_resource;
            s->pending_resource=entry->next;
            entry->next=NULL;
            --s->pending_resource_count;buffer_entry(s,entry);
        }
        if(before<=s->pending_resource_count){
            while(s->pending_resource){
                TimingEntry *entry=s->pending_resource;s->pending_resource=entry->next;
                release_buffered(s,entry);
            }
            s->pending_resource_count=0;
        }
    }
    if(!s->pending_resource)s->last_pending_resource=NULL;
    s->resource_event_pending=false;
    script_leave(s);
}

static double relative_time(const AsterScript *s,uint64_t ns)
{return ns>s->time_origin?(double)(ns-s->time_origin)/1000000.:0;}
/* Copy the resource name and optional HTTP field behind the concrete entry.
 * Main-document and subresource timing use the same ownership contract. */
static ResourceEntry *new_resource_entry(AsterScript *s,size_t bytes,const char *url,
                                         const ResourceTiming *sample)
{
    size_t name=strlen(url);
    if(name>=SIZE_MAX-bytes)return NULL;
    size_t base=bytes+name+1;
    const char *fields=sample->timing_hidden?NULL:sample->server_timing;
    size_t extra=fields?strlen(fields)+1:0;
    if(extra>SIZE_MAX-base)return NULL;
    ResourceEntry *r=aster_allocate(s->owner,base+extra);
    if(!r)return NULL;
    memset(r,0,bytes);
    r->owner=s->owner;r->sample=*sample;r->url_length=name;
    char *dest=(char *)r+bytes;
    r->url=memcpy(dest,url,name+1);
    r->sample.server_timing=extra?memcpy(dest+name+1,fields,extra):NULL;
    r->entry.buffered_object=JS_UNDEFINED;
    return r;
}
static JSValue server_metrics(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    TimingEntry *entry=argc==2?JS_GetOpaque2(ctx,argv[0],entry_class):NULL;
    if(!entry)return JS_EXCEPTION;
    if(entry->type<RESOURCE_ENTRY)return JS_ThrowTypeError(ctx,"Resource timing required");
    return script_server_metrics(ctx,((ResourceEntry *)entry)->sample.server_timing,argv[1]);
}
void script_record_navigation(void *opaque,const char *url,const ResourceTiming *sample,unsigned redirects)
{
    AsterScript *s=opaque;
    if(!url || s->navigation_entry || JS_IsUndefined(s->navigation_prototype))return;
    NavigationEntry *nav=(NavigationEntry *)new_resource_entry(s,sizeof(*nav),url,sample);
    if(!nav)return;
    /* The host may fetch a destination before committing its new realm. */
    if(sample->start && sample->start<s->time_origin && !s->first_timing){
        s->wall_time_origin_ms-=(int64_t)((s->time_origin-sample->start)/1000000);
        s->time_origin=sample->start;
    }
    nav->resource.entry.type=NAVIGATION_ENTRY;nav->resource.initiator="navigation";
    nav->redirects=redirects;
    nav->kind=s->document->reload_load?"reload":s->document->history_traversal_load?"back_forward":"navigate";
    s->navigation_entry=&nav->resource.entry;buffer_entry(s,s->navigation_entry);
}
void script_navigation_phase(AsterScript *s,ScriptNavigationPhase phase)
{
    NavigationEntry *nav=(NavigationEntry *)s->navigation_entry;
    if(!nav)return;
    uint64_t now=aster_now_ns(s->owner);
    if(phase==NAV_INTERACTIVE && !nav->resource.sample.wire.end)nav->resource.sample.wire.end=now;
    nav->phases[phase]=relative_time(s,now);
    if(phase==NAV_LOAD_END){
        nav->resource.entry.duration=nav->phases[phase];
        script_performance_observer_queue(s,&nav->resource.entry);
    }
}
static JSValue navigation_value(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;int32_t field;
    TimingEntry *entry=argc==2?JS_GetOpaque2(ctx,argv[0],entry_class):NULL;
    if(!entry || JS_ToInt32(ctx,&field,argv[1]))return JS_EXCEPTION;
    if(entry->type!=NAVIGATION_ENTRY)return JS_ThrowTypeError(ctx,"Navigation timing required");
    NavigationEntry *nav=(NavigationEntry *)entry;
    if(field>=0 && field<=NAV_LOAD_END)return JS_NewFloat64(ctx,nav->phases[field]);
    if(field==NAV_LOAD_END+1)return JS_NewUint32(ctx,nav->redirects);
    return JS_NewString(ctx,nav->kind);
}
static JSValue epoch(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;return JS_NewFloat64(ctx,(double)script_context(ctx)->wall_time_origin_ms);
}
void script_record_resource(void *opaque,const char *url,const char *kind,const ResourceTiming *sample)
{
    AsterScript *s=opaque;
    if(!s || s->owner->closed || JS_IsUndefined(s->resource_prototype))return;
    ResourceEntry *resource=new_resource_entry(s,sizeof(*resource),url,sample);
    if(!resource)return;
    resource->initiator=kind;
    TimingEntry *entry=&resource->entry;
    entry->type=RESOURCE_ENTRY;entry->start=relative_time(s,sample->start);
    entry->duration=relative_time(s,sample->wire.end)-entry->start;
    script_performance_observer_queue(s,entry);
    if(!s->resource_event_pending && s->resource_count<s->resource_capacity){
        buffer_entry(s,entry);
        return;
    }
    if(s->last_pending_resource)s->last_pending_resource->next=entry;
    else s->pending_resource=entry;
    s->last_pending_resource=entry;
    ++s->pending_resource_count;
    if(s->resource_count>=s->resource_capacity && s->dropped_resources<UINT64_MAX)++s->dropped_resources;
    if(!s->resource_event_pending){
        s->resource_event_pending=true;
        /* Enqueue before a zero-delay author timer installed by a load/error
         * handler. Keep the allocation-free fallback for exhausted budgets. */
        if(aster_timer_start(s->owner,0,0,fire_buffer_full,s,&s->resource_buffer_timer)!=ASTER_OK)
            (void)aster_defer(s->owner,&s->resource_buffer_fallback,fire_buffer_full,s);
    }
}

enum {INITIATOR,FETCH_START,REDIRECT_START,REDIRECT_END,WORKER_START,LOOKUP_START,LOOKUP_END,
      CONNECT_START,CONNECT_END,TLS_START,REQUEST_START,RESPONSE_START,INTERIM_START,FINAL_START,
      RESPONSE_END,PROTOCOL,TRANSFER_SIZE,ENCODED_SIZE,DECODED_SIZE,RESPONSE_STATUS};
static const char *const resource_names[]={
    "initiatorType","fetchStart","redirectStart","redirectEnd","workerStart","domainLookupStart","domainLookupEnd",
    "connectStart","connectEnd","secureConnectionStart","requestStart","responseStart","firstInterimResponseStart",
    "finalResponseHeadersStart","responseEnd","nextHopProtocol","transferSize","encodedBodySize","decodedBodySize","responseStatus"
};
static JSValue resource_value(JSContext *ctx,JSValueConst self,int field)
{
    TimingEntry *entry=JS_GetOpaque2(ctx,self,entry_class);
    if(!entry)return JS_EXCEPTION;
    if(entry->type<RESOURCE_ENTRY)return JS_ThrowTypeError(ctx,"Resource timing entry required");
    const ResourceEntry *fields=(const ResourceEntry *)entry;
    const ResourceTiming *v=&fields->sample;
    const ResourceWireTiming *w=&v->wire;
    uint64_t time=0;bool visible=!v->timing_hidden;
    switch(field){
    case INITIATOR:return JS_NewString(ctx,fields->initiator);
    case FETCH_START:time=visible?v->fetch_start:v->start;break;
    case REDIRECT_START:if(visible && v->redirect_end)time=v->start;break;
    case REDIRECT_END:if(visible)time=v->redirect_end;break;
    case LOOKUP_START:case LOOKUP_END:if(visible)time=v->fetch_start;break;
    case CONNECT_START:if(visible)time=w->connect_start?w->connect_start:v->fetch_start;break;
    case CONNECT_END:if(visible)time=w->connect_end?w->connect_end:v->fetch_start;break;
    case TLS_START:if(visible)time=w->tls_start;break;
    case REQUEST_START:if(visible)time=w->request_start;break;
    case RESPONSE_START:if(visible)time=w->interim?w->interim:w->headers;break;
    case INTERIM_START:if(visible)time=w->interim;break;
    case FINAL_START:if(visible)time=w->headers;break;
    case RESPONSE_END:time=w->end;break;
    case PROTOCOL:return JS_NewString(ctx,visible && w->headers && !w->cached?(w->http11?"http/1.1":"http/1.0"):"");
    case TRANSFER_SIZE:
        /* Keep all three byte counters opaque together, including when the
         * server allows phase timing for a no-CORS image. */
        return JS_NewFloat64(ctx,visible && !v->body_hidden && !w->cached?(w->validated?300:(double)w->encoded+300):0);
    case ENCODED_SIZE:return JS_NewFloat64(ctx,(v->body_hidden || !visible)?0:(double)w->encoded);
    case DECODED_SIZE:return JS_NewFloat64(ctx,(v->body_hidden || !visible)?0:(double)v->decoded);
    case RESPONSE_STATUS:return JS_NewUint32(ctx,v->body_hidden?0:v->status);
    }
    return JS_NewFloat64(ctx,relative_time(script_context(ctx),time));
}
static JSValue resource_json(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(argc!=2)return JS_ThrowTypeError(ctx,"Missing resource timing entry");
    for(size_t i=0;i<sizeof(resource_names)/sizeof(*resource_names);++i){
        JSValue value=resource_value(ctx,argv[0],(int)i);
        if(JS_IsException(value) || JS_DefinePropertyValueStr(ctx,argv[1],resource_names[i],value,JS_PROP_C_W_E)<0)return JS_EXCEPTION;
    }
    return JS_DupValue(ctx,argv[1]);
}
static JSValue bind_resource(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);
    if(argc!=3 || !JS_IsFunction(ctx,argv[1]))return JS_ThrowTypeError(ctx,"Invalid resource timing binding");
    for(size_t i=0;i<sizeof(resource_names)/sizeof(*resource_names);++i){
        JSCFunctionListEntry member=JS_CGETSET_MAGIC_DEF("field",resource_value,NULL,(int)i);
        member.name=resource_names[i];member.prop_flags|=JS_PROP_ENUMERABLE;
        if(JS_SetPropertyFunctionList(ctx,argv[0],&member,1)<0)return JS_EXCEPTION;
    }
    s->resource_prototype=JS_DupValue(ctx,argv[0]);s->resource_buffer_event=JS_DupValue(ctx,argv[1]);
    s->navigation_prototype=JS_DupValue(ctx,argv[2]);
    return JS_UNDEFINED;
}
static JSValue buffer_size(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;uint32_t size;
    if(!argc)return JS_ThrowTypeError(ctx,"Missing buffer size");
    if(JS_ToUint32(ctx,&size,argv[0])<0)return JS_EXCEPTION;
    script_context(ctx)->resource_capacity=size;return JS_UNDEFINED;
}

JSValue script_timing_bindings(AsterScript *s)
{
    JSClassDef def={.class_name="PerformanceEntry",.finalizer=finalize,.gc_mark=mark_children};
    JS_NewClassID(&entry_class);
    if(script_ensure_class(s->runtime,entry_class,&def)<0)return JS_EXCEPTION;
    static const JSCFunctionListEntry methods[]={
        JS_CFUNC_MAGIC_DEF("mark",4,make_mark,1),JS_CFUNC_MAGIC_DEF("construct",4,make_mark,0),
        JS_CFUNC_DEF("serverMetrics",2,server_metrics),
        JS_CFUNC_DEF("resourceJSON",2,resource_json),JS_CFUNC_DEF("bindResource",3,bind_resource),JS_CFUNC_DEF("bufferSize",1,buffer_size),
        JS_CFUNC_DEF("navigation",2,navigation_value),JS_CFUNC_DEF("epoch",0,epoch),
        JS_CFUNC_DEF("measure",8,measure),JS_CFUNC_MAGIC_DEF("entries",2,entries,0),
        JS_CFUNC_MAGIC_DEF("clear",2,entries,1),
        JS_CFUNC_MAGIC_DEF("name",1,entry_field,0),JS_CFUNC_MAGIC_DEF("type",1,entry_field,1),
        JS_CFUNC_MAGIC_DEF("start",1,entry_field,2),JS_CFUNC_MAGIC_DEF("duration",1,entry_field,3),
        JS_CFUNC_MAGIC_DEF("markDetail",1,entry_field,4),JS_CFUNC_MAGIC_DEF("measureDetail",1,entry_field,5)
    };
    JSValue result=JS_NewObject(s->context);
    if(JS_IsException(result))return result;
    if(JS_SetPropertyFunctionList(s->context,result,methods,sizeof(methods)/sizeof(methods[0]))<0 ||
       script_performance_observer_install(s,result)<0){
        JS_FreeValue(s->context,result);return JS_EXCEPTION;
    }
    return result;
}
