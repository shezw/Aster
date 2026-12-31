/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "script_stack_budget.h"
#include "qjs_modules.h"
#include "pbt_natv.h"
#include "../resource/resource_internal.h"
#include "libregexp.h"
#include "document_style.h"
#if ENABLE_IFRAME
#include "../dom/iframe.h"
#endif
#include <stdlib.h>
#if ENABLE_CMD_CONSOLE || ASTER_INSPECTOR_ENABLE
#include "inspect.h"
#endif
JSValue script_eval_builtin(JSContext *ctx, const unsigned char *bytes, size_t size)
{
    int flags = JS_READ_OBJ_BYTECODE;
#ifdef ASTER_BUILTIN_ROM_DATA
    /* QuickJS may reference immutable instructions directly when atoms match.
     * Big-endian readers must byte-swap instructions in writable storage. */
    flags |= JS_READ_OBJ_ROM_DATA;
#endif
    JSValue unit = JS_ReadObject(ctx, bytes, size, flags);
    return JS_IsException(unit) ? unit : JS_EvalFunction(ctx, unit);
}

static JSClassID node_class_id, exotic_node_class_id;
static size_t usable(const void *ptr)
{ return ptr ? ((const AsterAllocation *)ptr-1)->data.size : 0; }
static void *allocate(JSMallocState *m,size_t size)
{
    if (!size || size>m->malloc_limit || m->malloc_size>m->malloc_limit-size) return NULL;
    void *ptr=aster_allocate(m->opaque,size);
    if (ptr) {
        m->malloc_size+=size; ++m->malloc_count;
        Aster *a=(Aster *)m->opaque;
        if (a->script) ((AsterScript *)a->script)->qjs_alloc_since_gc+=size;
    }
    return ptr;
}
static void release(JSMallocState *m,void *ptr)
{
    if (!ptr) return;
    m->malloc_size-=usable(ptr); --m->malloc_count; aster_free(m->opaque,ptr);
}
static void *resize(JSMallocState *m,void *ptr,size_t size)
{
    if (!ptr) return allocate(m,size);
    if (!size) { release(m,ptr); return NULL; }
    size_t old=usable(ptr);
    if (size>m->malloc_limit || m->malloc_size-old>m->malloc_limit-size) return NULL;
    void *result=aster_reallocate(m->opaque,ptr,size);
    if (result) {
        size_t nw=usable(result);
        m->malloc_size=m->malloc_size-old+nw;
        if (nw>old) {
            Aster *a=(Aster *)m->opaque;
            if (a->script) ((AsterScript *)a->script)->qjs_alloc_since_gc+=nw-old;
        }
    }
    return result;
}
static const JSMallocFunctions memory={allocate,release,resize,usable};
static int interrupt(JSRuntime *rt,void *opaque)
{
    (void)rt; AsterScript *s=opaque;
#if ENABLE_IFRAME
    if(s && s->rt_active)s=s->rt_active;
#endif
    if(s->owner->closed)return 1;
    if(s->owner->config.platform.now_ns(s->owner->config.platform.context)>s->deadline){s->interrupted=true;return 1;}
    return 0;
}
/* A native control can be queried inside a script or by a scriptless host. */
static bool regexp_guard(void *opaque,bool stack)
{
    AsterScript *s=opaque;
    return s->executing && (stack ? lre_check_stack_overflow(s->context,2048) : interrupt(s->runtime,s));
}
void script_enter(AsterScript *s)
{
    ++s->owner->callback_depth;
    if (!s->executing++) {
#if ENABLE_IFRAME
        AsterScript *rt_owner = s->rt_owner ? s->rt_owner : s;
        s->prev_rt_active = rt_owner->rt_active;
        rt_owner->rt_active = s;
#endif
        s->interrupted=false;
        s->interrupt_logged=false;
        uint64_t now=s->owner->config.platform.now_ns(s->owner->config.platform.context);
        uint64_t limit=s->config.execution_limit_ns ? s->config.execution_limit_ns : UINT64_C(1000000000);
        s->enter_now=now;
        s->deadline=UINT64_MAX-now<limit ? UINT64_MAX : now+limit;
        JS_UpdateStackTop(s->runtime);
    }
}
void script_leave(AsterScript *s)
{
    if (!--s->executing) {
#if ENABLE_IFRAME
        AsterScript *rt_owner = s->rt_owner ? s->rt_owner : s;
        if (rt_owner->rt_active == s) rt_owner->rt_active = s->prev_rt_active;
        s->prev_rt_active = NULL;
#endif
    }
    --s->owner->callback_depth;
}
void script_log(AsterScript *s,bool error,const char *text,size_t length)
{
    if (!s->config.log) return;
    script_enter(s); s->config.log(s->config.context,error,text,length); script_leave(s);
}
/* Console diagnostics and HTML's report-an-exception algorithm have distinct
 * callers. A rejected Promise already has its own notification algorithm. */
static void log_error_value(AsterScript *s,JSValueConst message,JSValueConst error)
{
    if(!s->config.log)return;
    JSContext *ctx=s->context;
    size_t message_length=0,stack_length=0;
    const char *text=JS_IsString(message)?JS_ToCStringLen(ctx,&message_length,message):NULL;
    JSValue stack=aster_qjs_error_stack(ctx,error);
    const char *trace=JS_IsString(stack)?JS_ToCStringLen(ctx,&stack_length,stack):NULL;
    HtmlBuffer report={0};
    if(text && trace && html_buffer_append(s->owner,&report,text,message_length) &&
       html_buffer_cp(s->owner,&report,10) && html_buffer_append(s->owner,&report,trace,stack_length))
        script_log(s,true,report.data,report.length);
    else if(text)script_log(s,true,text,message_length);
    else script_log(s,true,"JavaScript exception",20);
    html_buffer_free(s->owner,&report);
    JS_FreeCString(ctx,trace);
    JS_FreeCString(ctx,text);
    JS_FreeValue(ctx,stack);
}

static void deliver_error(AsterScript *s,JSValueConst error,AsterQJSErrorSite site,const char *source,bool notify)
{
    JSContext *ctx=s->context;
    script_enter(s);
    JSValue message=aster_qjs_error_text(ctx,error);
    bool handled=false;
    if(notify && !s->reporting_error && !s->closing && !s->owner->closed && !s->interrupted &&
       JS_IsObject(s->helpers) && !JS_IsException(message)){
        s->reporting_error=true;
        JSValue filename=site.muted || !site.filename?JS_NewString(ctx,!site.muted && source?source:""):JS_AtomToString(ctx,site.filename);
        JSValue visible=site.muted?JS_NewString(ctx,"Script error."):JS_DupValue(ctx,message);
        JSValue event=JS_IsException(visible)||JS_IsException(filename)?JS_EXCEPTION:
            script_new_error_event(s,site.muted?JS_NULL:error,visible,filename,
                                   site.muted?0:site.line,site.muted?0:site.column);
        JSValue window=JS_GetGlobalObject(ctx);
        JSValue result=JS_IsException(event)?JS_EXCEPTION:script_dispatch(s,window,event,true,false);
        handled=!JS_IsException(result) && !JS_ToBool(ctx,result);
        JS_FreeValue(ctx,result);
        JS_FreeValue(ctx,window);
        JS_FreeValue(ctx,event);
        JS_FreeValue(ctx,visible);
        JS_FreeValue(ctx,filename);
        s->reporting_error=false;
    }
    if(!handled){
        if(s->interrupted)s->interrupt_logged=true;
        else if(s->owner->turn_ctx)s->owner->turn_ctx->had_exception=true;
        log_error_value(s,message,error);
    }
    JS_FreeValue(ctx,message);
    JS_FreeAtom(ctx,site.filename);
    if(JS_HasException(ctx))JS_FreeValue(ctx,JS_GetException(ctx));
    script_leave(s);
}

void script_report_uncaught(AsterScript *s,const char *source,bool muted)
{
    if(!JS_HasException(s->context))return;
    AsterQJSErrorSite site=aster_qjs_take_error_site(s->context);
    JSValue error=JS_GetException(s->context);
    site.muted|=muted;
    deliver_error(s,error,site,source,true);
    JS_FreeValue(s->context,error);
}

void script_report_exception(AsterScript *s)
{
    if(!JS_HasException(s->context))return;
    AsterQJSErrorSite site=aster_qjs_take_error_site(s->context);
    JSValue error=JS_GetException(s->context);
    deliver_error(s,error,site,NULL,false);
    JS_FreeValue(s->context,error);
}

JSValue script_report_handler_error(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(argc){
        AsterScript *s=script_context(ctx);
        deliver_error(s,argv[0],aster_qjs_take_error_site(ctx),dom_resource_path(s->document),true);
    }
    return JS_UNDEFINED;
}

JSValue script_window_report_error(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    if(!argc)return JS_ThrowTypeError(ctx,"reportError requires a value");
    JSValue window=JS_GetGlobalObject(ctx);
    bool valid=JS_IsUndefined(self)||JS_IsNull(self)||JS_StrictEq(ctx,self,window);
    JS_FreeValue(ctx,window);
    if(!valid)return JS_ThrowTypeError(ctx,"Illegal Window receiver");
    deliver_error(script_context(ctx),argv[0],aster_qjs_current_site(ctx),NULL,true);
    return JS_UNDEFINED;
}
JSValue script_status(JSContext *ctx,AsterStatus status)
{
    if (status==ASTER_OK) return JS_UNDEFINED;
    if (status==ASTER_NOMEM) return JS_ThrowOutOfMemory(ctx);
    return JS_ThrowTypeError(ctx,"%s",aster_status_string(status));
}
static void close_script(void *opaque) { aster_script_destroy(opaque); }
static bool checkpoint_pending(void *opaque)
{
    AsterScript *s=opaque;
    return s && (s->checkpoint_pending || s->pending_script_finish || JS_IsJobPending(s->runtime) ||
                 s->custom_head || s->widgets_ready || s->scroll_ready);
}
static AsterStatus checkpoint(void *opaque)
{
    AsterScript *s=opaque;
    if (!s->checkpoint_pending) script_network_checkpoint(s);
    return script_checkpoint_turn(s);
}

#if defined(ASTER_SCRIPT_NATIVE_STACK)
size_t aster_script_native_stack_available(void);
#endif

static bool script_is_desktop_tier(const Aster *a)
{
#if ASTER_DESKTOP_ENABLE && !MCU_OPTIMIZE
    return aster_budget_tier(a) == ASTER_BUDGET_TIER_DESKTOP;
#else
    (void)a;
    return false;
#endif
}

static size_t script_resolve_gc_threshold(const Aster *a)
{
    size_t limit = a->config.memory_limit;
    if (script_is_desktop_tier(a)) {
        if (limit == SIZE_MAX) return SCRIPT_DESKTOP_GC_THRESHOLD;
        size_t usable = limit > a->config.reserved_bytes ? (limit - a->config.reserved_bytes) : 0;
        size_t gc_threshold = usable / 4u;
        if (gc_threshold < SCRIPT_DEFAULT_GC_THRESHOLD_MIN) gc_threshold = SCRIPT_DEFAULT_GC_THRESHOLD_MIN;
        if (gc_threshold > SCRIPT_DESKTOP_GC_THRESHOLD) gc_threshold = SCRIPT_DESKTOP_GC_THRESHOLD;
        return gc_threshold;
    }
    size_t gc_threshold = SCRIPT_DEFAULT_GC_THRESHOLD_MAX;
    if (limit != SIZE_MAX) {
        gc_threshold = limit / 32u;
        if (gc_threshold < SCRIPT_DEFAULT_GC_THRESHOLD_MIN) gc_threshold = SCRIPT_DEFAULT_GC_THRESHOLD_MIN;
        if (gc_threshold > SCRIPT_DEFAULT_GC_THRESHOLD_MAX) gc_threshold = SCRIPT_DEFAULT_GC_THRESHOLD_MAX;
    }
    return gc_threshold;
}

AsterScriptLimits aster_script_limits(const AsterScript *s)
{
    if (!s) return (AsterScriptLimits){0};
#if ASTER_DESKTOP_ENABLE && !MCU_OPTIMIZE
    return s->limits;
#else
    return (AsterScriptLimits){
        .stack_limit = s->config.stack_limit ? s->config.stack_limit : SCRIPT_DEFAULT_STACK_LIMIT,
        .gc_threshold = script_resolve_gc_threshold(s->owner)
    };
#endif
}

static AsterStatus script_create_internal(AsterDocument *d,const AsterScriptConfig *config,JSRuntime *shared_rt,AsterScript **out)
{
    if (!d || !out) return ASTER_INVALID;
    *out=NULL; if (d->owner->closed) return ASTER_CLOSED;
    if(config && config->local_storage && !config->local_storage->perform)return ASTER_INVALID;
    if (d->owner->script || d->script) return ASTER_BUSY;
    Aster *a=d->owner; AsterScript *s=aster_allocate(a,sizeof(*s)); if (!s) return ASTER_NOMEM;
    uint64_t failures=a->memory.allocation_failures;AsterStatus failure_status=ASTER_NOMEM;
    *s=(AsterScript){.owner=a,.document=d,.ui_api=JS_UNDEFINED,.helpers=JS_UNDEFINED,.current_window_event=JS_UNDEFINED,
        .font_prototype=JS_UNDEFINED,.font_set=JS_UNDEFINED,.font_ready=JS_UNDEFINED,.font_resolve=JS_UNDEFINED,
        .navigator_plugins=JS_UNDEFINED,.navigator_mime_types=JS_UNDEFINED,
        .location_get=JS_UNDEFINED,.location_set=JS_UNDEFINED,.navigator=JS_UNDEFINED,.screen=JS_UNDEFINED,.visual_viewport=JS_UNDEFINED,
        .resource_prototype=JS_UNDEFINED,.resource_buffer_event=JS_UNDEFINED,.navigation_prototype=JS_UNDEFINED,.resource_capacity=250,
        .crypto=JS_UNDEFINED,.crypto_prototype=JS_UNDEFINED,
        .html_constructor=JS_UNDEFINED,.navigator_languages=JS_UNDEFINED,.history_state=JS_NULL,.selection_object=JS_UNDEFINED,.selection_range=JS_UNDEFINED,.nodelist_proto=JS_UNDEFINED,.htmlcoll_proto=JS_UNDEFINED,.radio_proto=JS_UNDEFINED,.form_controls_proto=JS_UNDEFINED,.media_notify=JS_UNDEFINED,.next_timer=1,.next_frame=1
#if ENABLE_IFRAME
        ,.iframe_handles=JS_UNDEFINED,.iframe_dispatch_msg=JS_UNDEFINED,.iframe_wrap_xorigin=JS_UNDEFINED
#endif
    };
    if (config) s->config=*config;
    for (size_t i=0;i<SCRIPT_PROTOTYPES;++i) s->prototypes[i]=JS_UNDEFINED;
    s->time_origin=a->config.platform.now_ns(a->config.platform.context);
    if(a->config.platform.wall_time_ms)s->wall_time_origin_ms=a->config.platform.wall_time_ms(a->config.platform.context);
#if ENABLE_IFRAME
    if (shared_rt) {
        s->runtime=shared_rt;
        s->shared_runtime=true;
        s->rt_owner=JS_GetRuntimeOpaque(shared_rt);
    } else
#else
    (void)shared_rt;
#endif
    {
        s->runtime=JS_NewRuntime2(&memory,a); if (!s->runtime) goto fail;
        JS_SetRuntimeOpaque(s->runtime,s);
#if ASTER_DESKTOP_ENABLE && !MCU_OPTIMIZE
        size_t available = 0;
#if defined(ASTER_SCRIPT_NATIVE_STACK)
        if (script_is_desktop_tier(a)) available = aster_script_native_stack_available();
#endif
        s->limits = script_stack_budget(script_is_desktop_tier(a), s->config.stack_limit, available);
        s->limits.gc_threshold = script_resolve_gc_threshold(a);
#endif
        AsterScriptLimits limits = aster_script_limits(s);
        JS_SetMaxStackSize(s->runtime,limits.stack_limit);
        JS_SetGCThreshold(s->runtime,limits.gc_threshold);
        JS_SetLazyCompile(s->runtime, script_is_desktop_tier(a));
        JS_SetInterruptHandler(s->runtime,interrupt,s);
    }
    script_enter(s); s->context=JS_NewContext(s->runtime); script_leave(s);
    if (!s->context) goto fail;
    JS_SetContextOpaque(s->context,s);
    script_modules_init(s);
    JSClassDef cls, exotic_cls; script_node_class(s,&cls); script_exotic_node_class(s,&exotic_cls);
    s->node_class=JS_NewClassID(&node_class_id);
    s->exotic_node_class=JS_NewClassID(&exotic_node_class_id);
    a->binding_changed=script_binding_changed;
    if (script_ensure_class(s->runtime,s->node_class,&cls)<0 ||
        script_ensure_class(s->runtime,s->exotic_node_class,&exotic_cls)<0 ||
        script_dom_init(s)<0) goto fail;
#if ASTER_SYSTEM_INTL
    /* System ICU owns shared process caches outside an instance allocator. */
    if (a->config.memory_limit==SIZE_MAX && script_intl_context_init(s->context,a->config.preferred_language)<0) goto fail;
#endif
    if (script_tasks_init(s)<0 || script_web_init(s)<0) goto fail;
#if EMB_ENABLE
    script_enter(s);int emb_status=script_emb_init(s);script_leave(s);
    if(emb_status<0)goto fail;
#endif
    script_enter(s);int slot_status=script_slot_init(s);script_leave(s);
    if(slot_status<0)goto fail;
    script_enter(s);int media_status=script_media_apis_init(s);script_leave(s);
    if(media_status<0)goto fail;
#if ASTER_RTC_ENABLE
    script_enter(s);int rtc_status=script_rtc_init(s);script_leave(s);
    if(rtc_status<0)goto fail;
#endif
#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
    {
        extern int script_web3d_init(AsterScript *);
        script_enter(s);int w3d_status=script_web3d_init(s);script_leave(s);
        if(w3d_status<0)goto fail;
    }
#endif
    script_enter(s);int ui_status=script_widgets_init(s);script_leave(s);
    if(ui_status<0)goto fail;
    script_enter(s); int network_status=script_network_init(s); script_leave(s);
    if(network_status<0)goto fail;
    d->toggle_or_close_task=script_toggle_or_close_task; d->script=s; d->script_event=script_native_event;d->script_visual_event=script_visual_event; d->script_ui_event=script_ui_event; a->script=s; a->script_close=close_script;
    a->script_regexp_guard=regexp_guard;
    a->content_attribute=script_content_attribute; a->track_membership=script_track_membership;
    /* The public embedder can attach scripting after parsing a document. */
    d->media_source_change=script_playback_change;
    for(AsterNode *n=d->nodes;n;n=n->all_next){
        if(n->ns!=ASTER_NS_HTML)continue;
        if(n->script_flags & DOM_MEDIA_ELEMENT){
            bool selection_started;dom_control_attr(n,"src",&selection_started);
            if(selection_started)script_playback_change(s,n,NULL,false);
            /* The allocation list can run backwards. A late script attachment
             * must enqueue track events in the media element's child order. */
            for(AsterNode *child=n->first;child;child=child->next){
                if(child->script_flags & DOM_TRACK_ELEMENT)script_track_membership(s,n,child,false);
                else if(!selection_started && dom_is(child,"source")){
                    script_playback_change(s,n,child,false);selection_started=true;
                }
            }
        }
        for(size_t i=0;i<n->attribute_count;++i){
            const DomAttribute *attr=&n->attributes[i];
            const char *name=html_string(&attr->name);
            if(attr->ns==ASTER_NS_NONE && name[0]=='o' && name[1]=='n' && name[2])
                script_content_attribute(s,n,name+2,html_string(&attr->value),attr->value.length);
        }
    }
    if(s->control_error!=ASTER_OK)goto fail;
    css_document_scripting_changed(d);
    d->selection_changed=script_selection_changed;
    script_loading_init(s);
    a->script_checkpoint=checkpoint;a->script_checkpoint_pending=checkpoint_pending;a->script_frame=script_frame_pump;a->script_frame_delay=script_frame_delay;a->script_activity=script_frame_activity;
    a->script_idle=script_idle_pump;a->script_idle_delay=script_idle_delay;
    d->script_secure_context=script_secure_context;d->script_resource_timing=script_record_resource;
    d->script_navigation_timing=script_record_navigation;
#if ENABLE_IFRAME
    script_iframe_install_hooks(s);
#endif
    *out=s; return ASTER_OK;
fail:
    if(a->closed)failure_status=ASTER_CLOSED;
    else if(a->memory.allocation_failures!=failures)failure_status=ASTER_NOMEM;
    else if(s->interrupted)failure_status=ASTER_LIMIT;
    else if(s->context && JS_HasException(s->context))failure_status=ASTER_INVALID;
    if (s->context && JS_HasException(s->context)) script_report_exception(s);
    /* Once published, undo all document/owner hooks as on normal detach. */
    if(d->script==s){aster_script_destroy(s);return failure_status;}
    if(s->context){
#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
        extern void script_web3d_destroy(AsterScript *);
        script_web3d_destroy(s);
#endif
#if ASTER_RTC_ENABLE
        script_rtc_destroy(s);
#endif
        script_media_apis_destroy(s);script_slot_destroy(s);script_idb_destroy(s);script_custom_close(s);script_font_set_close(s);script_intersection_close(s);script_resize_close(s);script_observers_close(s);script_widgets_destroy(s);
    }
    script_network_destroy(s);
#if EMB_ENABLE
    script_emb_destroy(s);
#endif
    if (s->context) { script_controls_destroy(s); script_modules_destroy(s); }
    script_blob_urls_destroy(s);
    script_crypto_destroy(s);
    script_tasks_destroy(s);
    if (s->context) for (size_t i=0;i<SCRIPT_PROTOTYPES;++i) JS_FreeValue(s->context,s->prototypes[i]);
    if (s->context){
        JS_FreeValue(s->context,s->html_constructor);JS_FreeValue(s->context,s->helpers);JS_FreeValue(s->context,s->location_get);JS_FreeValue(s->context,s->location_set);
        JS_FreeValue(s->context,s->navigator_plugins);JS_FreeValue(s->context,s->navigator_mime_types);
        JS_FreeValue(s->context,s->crypto);JS_FreeValue(s->context,s->crypto_prototype);JS_FreeValue(s->context,s->screen);JS_FreeValue(s->context,s->visual_viewport);JS_FreeValue(s->context,s->navigator);JS_FreeValue(s->context,s->navigator_languages);JS_FreeValue(s->context,s->history_state);JS_FreeValue(s->context,s->nodelist_proto);JS_FreeValue(s->context,s->htmlcoll_proto);JS_FreeValue(s->context,s->radio_proto);JS_FreeValue(s->context,s->form_controls_proto);script_media_close(s);script_selection_close(s);
    }
    a->binding_changed=NULL;
    if (s->context) {
#if ENABLE_IFRAME
        script_iframe_destroy_state(s);
        JS_FreeValue(s->context, s->iframe_handles);
        s->iframe_handles = JS_UNDEFINED;
#endif
        script_release_activity(s);
#if ENABLE_IFRAME
        if (s->shared_runtime) script_detach_all_wrappers(s);
#endif
        JS_SetContextOpaque(s->context, NULL);
        JS_FreeContext(s->context);
    }
    if (s->runtime) {
        JS_FreeAtomRT(s->runtime,s->click_atom); JS_FreeAtomRT(s->runtime,s->load_atom);
        JS_FreeAtomRT(s->runtime,s->atom_length); JS_FreeAtomRT(s->runtime,s->atom_flags);
        JS_FreeAtomRT(s->runtime,s->atom_callback); JS_FreeAtomRT(s->runtime,s->atom_handle_event);
        JS_FreeAtomRT(s->runtime,s->atom_window_records); JS_FreeAtomRT(s->runtime,s->atom_activation);
        JS_FreeAtomRT(s->runtime,s->atom_begin); JS_FreeAtomRT(s->runtime,s->atom_finish);
        JS_FreeAtomRT(s->runtime,s->atom_event_prototypes);
#if ENABLE_IFRAME
        if (!s->shared_runtime) JS_FreeRuntime(s->runtime);
        else JS_RunGC(s->runtime);
#else
        JS_FreeRuntime(s->runtime);
#endif
    }
    script_collect_documents(s,true);
    aster_free(a,s); aster_document_collect(d); return failure_status;
}
AsterStatus aster_script_create(AsterDocument *d,const AsterScriptConfig *config,AsterScript **out)
{
    return script_create_internal(d, config, NULL, out);
}
#if ENABLE_IFRAME
AsterStatus script_create_with_runtime(AsterDocument *d,const AsterScriptConfig *config,JSRuntime *shared_rt,AsterScript **out)
{
    return script_create_internal(d, config, shared_rt, out);
}
#endif
static JSValue script_eval_pbt_or_source(AsterScript *s,const char *source,size_t length,
                                         const char *name,bool muted,uint32_t line,uint32_t column)
{
    Aster *a=s->owner;
    if(source && length>=32 && !s->document->script_created && !s->document->inert_template){
        uint8_t sha[32];
        pbt_sha256(source,length,sha);
        bool natv_bound=false;
        const PbtMappedFile *pbt=aster_pbt_bundle(a);
        if(pbt){
            JSValue unit=pbt_script_load_from_bundle_fd(s->context,pbt->base,pbt->size,
                                                        pbt->fd,true,sha,&natv_bound);
            if(!JS_IsUndefined(unit))return JS_EvalFunction(s->context,unit);
        }
        /* Optional 1-to-1 <script>.jsb sidecar when app.pbt does not contain this script. */
        if(name && length>=256){
            size_t nlen=strlen(name);
            if(nlen>3 && !strcmp(name+nlen-3,".js") && nlen+2<512){
                char jsb_name[512];
                memcpy(jsb_name,name,nlen);jsb_name[nlen]='b';jsb_name[nlen+1]=0;
                PbtMappedFile mf;
                if(aster_pbt_map_local(a,jsb_name,&mf)){
                    JSValue unit=pbt_script_load_jsb_fd(s->context,mf.base,mf.size,mf.fd,0,false,sha,&natv_bound);
                    aster_pbt_unmap(a,&mf);
                    if(!JS_IsUndefined(unit))return JS_EvalFunction(s->context,unit);
                }else{
                    unsigned char *bytes=NULL;size_t size=0;
                    if(aster_resource_read_all(a,jsb_name,a->memory.limit_bytes,&bytes,&size)==ASTER_OK){
                        JSValue unit=pbt_script_load_jsb(s->context,bytes,size,sha,&natv_bound);
                        aster_free(a,bytes);
                        if(!JS_IsUndefined(unit))return JS_EvalFunction(s->context,unit);
                    }
                }
            }
        }
    }
    int flags=JS_EVAL_TYPE_GLOBAL|ASTER_QJS_HOST_CLASSIC|(muted?ASTER_QJS_EVAL_MUTED:0);
#if ASTER_PBT_JIT_ENABLE
    if(getenv("ASTER_PBT_FORCE_JIT")){
        JSValue unit=aster_qjs_eval_at(s->context,source,length,name,flags|JS_EVAL_FLAG_COMPILE_ONLY,line,column);
        if(JS_IsException(unit))return unit;
        (void)pbt_natv_compile_and_bind_host(s->context,unit);
        return JS_EvalFunction(s->context,unit);
    }
#endif
    return aster_qjs_eval_at(s->context,source,length,name,flags,line,column);
}
#if ENABLE_CMD_CONSOLE || ASTER_INSPECTOR_ENABLE
AsterStatus script_run_classic(AsterScript *s,const char *source,size_t length,
                               const char *name,AsterScriptBytecode bytecode,bool muted,uint32_t line,uint32_t column,ScriptInspect inspect,void *inspect_context)
#else
AsterStatus script_evaluate_classic(AsterScript *s,const char *source,size_t length,
                                    const char *name,AsterScriptBytecode bytecode,bool muted,uint32_t line,uint32_t column)
#endif
{
    if (s->owner->closed) return ASTER_CLOSED;
    if (s->waiting_dialog) return ASTER_BUSY;
    uint64_t failures=s->owner->memory.allocation_failures;
    if (script_sync(s)!=ASTER_OK) return ASTER_NOMEM;
    script_enter(s);
    JSValue result=bytecode.data ? script_eval_builtin(s->context,bytecode.data,bytecode.size) :
        script_eval_pbt_or_source(s,source,length,name,muted,line,column);
    AsterStatus status=JS_IsException(result) ?
        (s->owner->memory.allocation_failures!=failures ? ASTER_NOMEM : s->interrupted ? ASTER_LIMIT : ASTER_INVALID) : ASTER_OK;
#if ENABLE_CMD_CONSOLE || ASTER_INSPECTOR_ENABLE
    if (inspect) {
        bool threw=JS_IsException(result);
        if (threw) result=JS_GetException(s->context);
        ScriptNode *wrapper=script_binding(s,result);
        inspect(s->context,result,threw,wrapper ? wrapper->node : NULL,inspect_context);
    } else
#endif
    if (status!=ASTER_OK) script_report_uncaught(s,name,muted);
    JS_FreeValue(s->context,result); script_leave(s);
    return s->owner->closed ? ASTER_CLOSED : status;
}
#if ENABLE_CMD_CONSOLE || ASTER_INSPECTOR_ENABLE
AsterStatus script_evaluate_classic(AsterScript *s,const char *source,size_t length,
                                    const char *name,AsterScriptBytecode bytecode,bool muted,uint32_t line,uint32_t column)
{
    return script_run_classic(s,source,length,name,bytecode,muted,line,column,NULL,NULL);
}
#endif
AsterStatus aster_script_evaluate(AsterScript *s,const char *source,size_t length,const char *filename,bool module)
{
    if (!s || (!source && length)) return ASTER_INVALID;
    if (s->owner->closed) return ASTER_CLOSED;
    if (s->waiting_dialog) return ASTER_BUSY;
    const char *name=filename ? filename : "index.html";
    if (module) {
        if (script_sync(s)!=ASTER_OK) return ASTER_NOMEM;
        script_enter(s);
        AsterStatus status=script_module_submit(s,name,source,length);
        script_leave(s);
        return s->owner->closed ? ASTER_CLOSED : status;
    }
    /* The public source buffer may lack QuickJS's trailing NUL. */
    HtmlBuffer code={0};
    if (!html_buffer_append(s->owner,&code,source,length)) return ASTER_NOMEM;
    AsterStatus status=script_evaluate_classic(s,html_string(&code),length,name,(AsterScriptBytecode){0},false,0,0);
    html_buffer_free(s->owner,&code);
    return status;
}
static void report_interrupt_once(AsterScript *s)
{
    if (s->owner->closed || s->interrupt_logged) return;
    s->interrupted=true;
    if (JS_HasException(s->context)) {
        script_report_uncaught(s,NULL,false);
        return;
    }
    s->interrupt_logged=true;
    static const char message[]="InternalError: interrupted";
    script_log(s,true,message,sizeof(message)-1);
}
static AsterStatus script_drain_jobs_ex(AsterScript *s,bool allow_yield,bool *out_yielded)
{
    *out_yielded=false;
    Aster *a=s->owner;
    AsterTurnContext *tc=(allow_yield && !s->executing)?a->turn_ctx:NULL;
    uint64_t hard_limit=s->config.execution_limit_ns ? s->config.execution_limit_ns : UINT64_C(1000000000);
    bool failed=s->checkpoint_pending && s->checkpoint_failed;
    if (!JS_IsJobPending(s->runtime)) {
        s->checkpoint_pending=false;
        s->checkpoint_failed=false;
        s->checkpoint_elapsed_ns=0;
        return failed?ASTER_INVALID:ASTER_OK;
    }
    if (s->checkpoint_pending && s->checkpoint_elapsed_ns>=hard_limit) {
        s->checkpoint_pending=false;
        s->checkpoint_failed=false;
        s->checkpoint_elapsed_ns=0;
        script_enter(s);
        report_interrupt_once(s);
        script_leave(s);
        return a->closed ? ASTER_CLOSED : ASTER_LIMIT;
    }
    if (tc) {
        bool made_progress=tc->tasks_run>0 || tc->microtasks_run>0;
        bool count_hit=tc->max_microtasks>0 && tc->microtasks_run>=tc->max_microtasks;
        bool time_hit=!count_hit && tc->turn_deadline_ns!=UINT64_MAX &&
            a->config.platform.now_ns(a->config.platform.context)>=tc->turn_deadline_ns;
        if (made_progress && (count_hit || time_hit)) {
            s->checkpoint_pending=true;
            s->checkpoint_failed=failed;
            tc->yielded=true;
            *out_yielded=true;
            return ASTER_OK;
        }
    }
    uint64_t remaining_hard=(s->checkpoint_pending && s->checkpoint_elapsed_ns<hard_limit)
        ? (hard_limit-s->checkpoint_elapsed_ns) : hard_limit;
    script_enter(s);
    uint64_t slice_start=s->enter_now;
    if (s->executing==1) {
        s->deadline=UINT64_MAX-slice_start<remaining_hard ? UINT64_MAX : slice_start+remaining_hard;
    }
    JSContext *context=NULL; int result;
    while ((result=JS_ExecutePendingJob(s->runtime,&context))!=0) {
        if (a->turn_ctx) ++a->turn_ctx->microtasks_run;
        if (result<0) {
            AsterScript *job_s = (context && script_context(context)) ? script_context(context) : s;
            script_report_uncaught(job_s,NULL,false);
            failed=true;
        }
        if (s->interrupted || interrupt(s->runtime,s)) {
            report_interrupt_once(s);
            s->checkpoint_pending=false;
            s->checkpoint_failed=false;
            s->checkpoint_elapsed_ns=0;
            script_leave(s);
            return a->closed ? ASTER_CLOSED : ASTER_LIMIT;
        }
        if (tc) {
            bool count_hit=tc->max_microtasks>0 && tc->microtasks_run>=tc->max_microtasks;
            uint64_t now=0;
            bool has_now=false;
            bool time_hit=false;
            if (!count_hit && tc->turn_deadline_ns!=UINT64_MAX) {
                now=a->config.platform.now_ns(a->config.platform.context);
                has_now=true;
                time_hit=now>=tc->turn_deadline_ns;
            }
            if ((count_hit || time_hit) && JS_IsJobPending(s->runtime)) {
                uint64_t slice_end=has_now ? now : a->config.platform.now_ns(a->config.platform.context);
                uint64_t slice_elapsed=slice_end>=slice_start ? slice_end-slice_start : 0;
                s->checkpoint_elapsed_ns=UINT64_MAX-s->checkpoint_elapsed_ns<slice_elapsed
                    ? UINT64_MAX : s->checkpoint_elapsed_ns+slice_elapsed;
                if (s->checkpoint_elapsed_ns>=hard_limit) {
                    report_interrupt_once(s);
                    s->checkpoint_pending=false;
                    s->checkpoint_failed=false;
                    s->checkpoint_elapsed_ns=0;
                    script_leave(s);
                    return a->closed ? ASTER_CLOSED : ASTER_LIMIT;
                }
                s->checkpoint_pending=true;
                s->checkpoint_failed=failed;
                tc->yielded=true;
                *out_yielded=true;
                script_leave(s);
                return ASTER_OK;
            }
        }
    }
    s->checkpoint_pending=false;
    s->checkpoint_failed=false;
    s->checkpoint_elapsed_ns=0;
    script_leave(s);
    return failed?ASTER_INVALID:ASTER_OK;
}
AsterStatus script_drain_jobs(AsterScript *s)
{
    bool yielded=false;
    return script_drain_jobs_ex(s,false,&yielded);
}
static AsterStatus script_checkpoint_ex(AsterScript *s,bool allow_yield)
{
    if (!s) return ASTER_INVALID;
    if (s->owner->closed) return ASTER_CLOSED;
    if (s->waiting_dialog) return ASTER_BUSY;
    bool resuming=s->checkpoint_pending;
    if(s->custom_head)script_custom_flush(s);
    if(s->custom_oom){s->custom_oom=false;return ASTER_NOMEM;}
    if(s->observer_oom){s->observer_oom=false;return ASTER_NOMEM;}
    if(s->control_error!=ASTER_OK){AsterStatus status=s->control_error;s->control_error=ASTER_OK;return status;}
    for (AsterDocument *d=s->owner->documents;d;d=d->next) if (d==s->document || d->binding_owner==s) {
        AsterStatus controls=dom_controls_flush(d); if (controls!=ASTER_OK) return controls;
    }
    if (script_sync(s)!=ASTER_OK) { script_report_exception(s); return ASTER_NOMEM; }
    if (!resuming) {
        AsterStatus ui_status=script_widgets_checkpoint(s);if(ui_status!=ASTER_OK)return ui_status;
        AsterStatus scroll_status=script_scroll_checkpoint(s); if (scroll_status!=ASTER_OK) return scroll_status;
    }
    bool yielded=false;
    AsterStatus jobs=script_drain_jobs_ex(s,allow_yield,&yielded);
    if(yielded)return ASTER_OK;
    if(jobs!=ASTER_OK && jobs!=ASTER_INVALID)return jobs;
    if(!s->executing)script_idb_checkpoint(s);
    bool failed=jobs==ASTER_INVALID;
    script_enter(s);
    if (script_modules_checkpoint(s)) failed=true;
    if (s->rejection_lost) { s->rejection_lost=false; script_leave(s); return ASTER_NOMEM; }
    if (s->executing<=1) {
        size_t limit=s->owner->config.memory_limit;
        bool ran_gc=false;
        if (limit!=SIZE_MAX && s->owner->memory.live_bytes>=(limit/10u)*7u) {
            size_t gc_step=limit/32u;
            if (gc_step<32u*1024u) gc_step=32u*1024u;
            if (gc_step>128u*1024u) gc_step=128u*1024u;
            if (s->qjs_alloc_since_gc>=gc_step) {
                s->qjs_alloc_since_gc=0;
                JS_RunGC(s->runtime);
                script_collect_documents(s,false);
                ran_gc=true;
            }
        }
        if (!ran_gc) script_safepoint(s);
        if (!ran_gc && s->owner->dom_roots_changed) {
            bool need_collect=false;
            for (AsterDocument *d=s->owner->documents;d;d=d->next) {
                if (d->detached_nodes || d->script_created || d->inert_template) { need_collect=true; break; }
            }
            if (need_collect) {
                /* Sweep unreferenced DOM nodes without moving s->gc_nodes;
                 * s->gc_nodes tracks the post-JS_RunGC baseline so cyclic
                 * detached wrapper subtrees still trigger script_safepoint. */
                dom_collect_managed(s->owner);
                s->collected_revision=s->owner->document_revision;
                s->owner->dom_roots_changed=false;
                size_t live_nodes=0;
                for (AsterDocument *d=s->owner->documents;d;d=d->next)
                    if (d==s->document || d->binding_owner==s) live_nodes+=d->node_count;
                if (live_nodes<s->gc_nodes) s->gc_nodes=live_nodes;
            }
            else { s->owner->dom_roots_changed=false; s->collected_revision=s->owner->document_revision; }
        }
    }
    script_leave(s);
    AsterStatus loading=script_loading_checkpoint(s);if(loading!=ASTER_OK)return loading;
    return failed ? ASTER_INVALID : ASTER_OK;
}
AsterStatus script_checkpoint_turn(AsterScript *s)
{
    return script_checkpoint_ex(s, s && s->owner->turn_ctx != NULL);
}
AsterStatus aster_script_checkpoint(AsterScript *s)
{
    return script_checkpoint_ex(s, false);
}
void aster_script_collect(AsterScript *s)
{
    if (!s) return;
    if (script_sync(s)!=ASTER_OK) { script_report_exception(s); return; }
    uint64_t t0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    s->qjs_alloc_since_gc=0;
    JS_RunGC(s->runtime); script_collect_documents(s,false);
    if(t0){++s->hotpath.gc_cnt;s->hotpath.gc_ns+=aster_now_ns(s->owner)-t0;}
}
void aster_script_hotpath_enable(AsterScript *s, bool enabled)
{
    if (!s) return;
    s->hotpath_enabled=enabled;
}
void aster_script_hotpath_reset(AsterScript *s)
{
    if (!s) return;
    uint64_t live=s->hotpath.wrappers_live;
    memset(&s->hotpath,0,sizeof(s->hotpath));
    s->hotpath.wrappers_live=live;
}
void aster_script_hotpath_snapshot(AsterScript *s, AsterHotpathStats *out)
{
    if (!s || !out) return;
    *out=s->hotpath;
    if (s->runtime) {
        JSMemoryUsage mem;
        JS_ComputeMemoryUsage(s->runtime,&mem);
        out->qjs_malloc_size=(uint64_t)mem.malloc_size;
        out->qjs_malloc_count=(uint64_t)mem.malloc_count;
        out->qjs_obj_count=(uint64_t)mem.obj_count;
        out->qjs_obj_size=(uint64_t)mem.obj_size;
        out->qjs_prop_count=(uint64_t)mem.prop_count;
        out->qjs_str_count=(uint64_t)mem.str_count;
        out->qjs_str_size=(uint64_t)mem.str_size;
        out->qjs_array_count=(uint64_t)mem.array_count;
        out->qjs_atom_count=(uint64_t)mem.atom_count;
    }
}
AsterStatus aster_script_destroy(AsterScript *s)
{
    if (!s || s->closing) return ASTER_OK;
    if (s->executing) return ASTER_BUSY;
    s->closing=true; Aster *a=s->owner; AsterDocument *d=s->document;
#if ENABLE_IFRAME
    if (!s->shared_runtime && d->iframes) {
        dom_iframe_destroy_document(d);
    }
#endif
    d->media_source_change=NULL;a->track_membership=NULL;script_tracks_close(s);script_playback_close(s);
    if(s->context){
#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
        extern void script_web3d_destroy(AsterScript *);
        script_web3d_destroy(s);
#endif
#if ASTER_RTC_ENABLE
        script_rtc_destroy(s);
#endif
        script_media_apis_destroy(s);script_slot_destroy(s);script_idb_destroy(s);script_custom_close(s);script_font_set_close(s);script_intersection_close(s);script_resize_close(s);script_observers_close(s);script_widgets_destroy(s);
    }
    script_network_destroy(s);
#if EMB_ENABLE
    script_emb_destroy(s);
#endif
    if (d->view_cancel_events) d->view_cancel_events(d->view);
    a->content_attribute=NULL;
    d->toggle_or_close_task=NULL; d->script_event=NULL;d->script_visual_event=NULL; d->script_ui_event=NULL; script_scroll_destroy(s);
    script_controls_destroy(s); script_loading_destroy(s); script_modules_destroy(s);
    script_blob_urls_destroy(s);
    script_crypto_destroy(s);
    script_tasks_destroy(s); JS_FreeValue(s->context,s->html_constructor);JS_FreeValue(s->context,s->helpers);JS_FreeValue(s->context,s->location_get);JS_FreeValue(s->context,s->location_set);
    JS_FreeValue(s->context,s->navigator_plugins);JS_FreeValue(s->context,s->navigator_mime_types);
    JS_FreeValue(s->context,s->crypto);JS_FreeValue(s->context,s->crypto_prototype);JS_FreeValue(s->context,s->screen);JS_FreeValue(s->context,s->visual_viewport);JS_FreeValue(s->context,s->navigator);JS_FreeValue(s->context,s->navigator_languages);JS_FreeValue(s->context,s->history_state);JS_FreeValue(s->context,s->nodelist_proto);JS_FreeValue(s->context,s->htmlcoll_proto);JS_FreeValue(s->context,s->radio_proto);JS_FreeValue(s->context,s->form_controls_proto);script_media_close(s);script_selection_close(s);
    for (size_t i=0;i<SCRIPT_PROTOTYPES;++i) JS_FreeValue(s->context,s->prototypes[i]);
    a->binding_changed=NULL;
#if ENABLE_IFRAME
    script_iframe_destroy_state(s);
    JS_FreeValue(s->context, s->iframe_handles);
    s->iframe_handles = JS_UNDEFINED;
#endif
    script_release_activity(s);
#if ENABLE_IFRAME
    if (s->shared_runtime) script_detach_all_wrappers(s);
#endif
    JS_SetContextOpaque(s->context, NULL);
    JS_FreeContext(s->context);
    JS_FreeAtomRT(s->runtime,s->click_atom); JS_FreeAtomRT(s->runtime,s->load_atom);
    JS_FreeAtomRT(s->runtime,s->atom_length); JS_FreeAtomRT(s->runtime,s->atom_flags);
    JS_FreeAtomRT(s->runtime,s->atom_callback); JS_FreeAtomRT(s->runtime,s->atom_handle_event);
    JS_FreeAtomRT(s->runtime,s->atom_window_records); JS_FreeAtomRT(s->runtime,s->atom_activation);
    JS_FreeAtomRT(s->runtime,s->atom_begin); JS_FreeAtomRT(s->runtime,s->atom_finish);
    JS_FreeAtomRT(s->runtime,s->atom_event_prototypes);
#if ENABLE_IFRAME
    if (!s->shared_runtime) JS_FreeRuntime(s->runtime);
    else JS_RunGC(s->runtime);
#else
    JS_FreeRuntime(s->runtime);
#endif
    script_collect_documents(s,true);
    d->script_navigation_timing=NULL;d->script_resource_timing=NULL;d->script_secure_context=NULL;d->script=NULL; d->script_element=NULL; d->script_finish=NULL;d->script_abort=NULL; a->script=NULL; a->script_close=NULL; a->script_regexp_guard=NULL;
    css_document_scripting_changed(d);
    a->script_checkpoint=NULL;a->script_checkpoint_pending=NULL;a->script_frame=NULL;a->script_frame_delay=NULL;a->script_activity=NULL;
    a->script_idle=NULL;a->script_idle_delay=NULL;
    a->rendering=false;a->render_phase=0;
    aster_free(a,s); aster_document_collect(d);
    return ASTER_OK;
}
