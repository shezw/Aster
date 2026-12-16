/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "document_style.h"
struct ScriptFrame { ScriptFrame *next;JSValue callback;uint32_t id; };
bool script_window_receiver(JSContext *ctx,JSValueConst self)
{
    if(JS_IsUndefined(self)||JS_IsNull(self))return true;
    JSValue global=JS_GetGlobalObject(ctx);
    bool valid=JS_IsObject(self)&&JS_VALUE_GET_PTR(self)==JS_VALUE_GET_PTR(global);
    JS_FreeValue(ctx,global);return valid;
}
static bool has_id(const ScriptFrame *f,uint32_t id)
{for(;f;f=f->next)if(f->id==id)return true;return false;}
static void release(AsterScript *s,ScriptFrame *f)
{JS_FreeValue(s->context,f->callback);aster_free(s->owner,f);}
static JSValue request(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);
    if(!script_window_receiver(ctx,self))return JS_ThrowTypeError(ctx,"Illegal invocation");
    if(!argc||!JS_IsFunction(ctx,argv[0]))return JS_ThrowTypeError(ctx,"requestAnimationFrame requires a function");
    if(s->owner->closed)return script_status(ctx,ASTER_CLOSED);
    ScriptFrame *f=aster_allocate(s->owner,sizeof(*f));if(!f)return JS_ThrowOutOfMemory(ctx);
    uint32_t id;
    do{id=s->next_frame++;}while(!id||has_id(s->frames,id)||has_id(s->frame_batch,id));
    *f=(ScriptFrame){.callback=JS_DupValue(ctx,argv[0]),.id=id};
    if(s->frames_tail)s->frames_tail->next=f;else s->frames=f;s->frames_tail=f;
    if(s->owner->config.platform.wake)s->owner->config.platform.wake(s->owner->config.platform.context);
    return JS_NewInt64(ctx,id);
}
static bool cancel_list(AsterScript *s,ScriptFrame **head,ScriptFrame **tail,uint32_t id)
{
    ScriptFrame *previous=NULL,**slot=head;
    while(*slot && (*slot)->id!=id){previous=*slot;slot=&(*slot)->next;}
    if(!*slot)return false;
    ScriptFrame *f=*slot;*slot=f->next;if(tail && *tail==f)*tail=previous;release(s,f);return true;
}
static JSValue cancel(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);uint32_t id;
    if(!script_window_receiver(ctx,self))return JS_ThrowTypeError(ctx,"Illegal invocation");
    if(!argc)return JS_ThrowTypeError(ctx,"cancelAnimationFrame requires a handle");
    if(JS_ToUint32(ctx,&id,argv[0])<0)return JS_EXCEPTION;
    if(!cancel_list(s,&s->frames,&s->frames_tail,id))cancel_list(s,&s->frame_batch,NULL,id);
    return JS_UNDEFINED;
}
int script_frames_init(AsterScript *s)
{
    JSContext *ctx=s->context;JSValue global=JS_GetGlobalObject(ctx);
    int flags=JS_PROP_WRITABLE|JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE;
    JSValue function=JS_NewCFunction(ctx,request,"requestAnimationFrame",1);
    int status=JS_IsException(function)?-1:JS_DefinePropertyValueStr(ctx,global,"requestAnimationFrame",function,flags);
    if(status>=0){function=JS_NewCFunction(ctx,cancel,"cancelAnimationFrame",1);
        status=JS_IsException(function)?-1:JS_DefinePropertyValueStr(ctx,global,"cancelAnimationFrame",function,flags);}
    JS_FreeValue(ctx,global);return status<0?-1:0;
}
static JSValue fps_get(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;
    AsterScript *s=script_context(ctx);
    return JS_NewUint32(ctx,aster_get_fps(s->owner));
}
static JSValue fps_get_tier(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;
    AsterScript *s=script_context(ctx);
    AsterFpsTier tier=aster_get_fps_tier(s->owner);
    return tier==ASTER_FPS_MAX?JS_NewString(ctx,"max"):JS_NewUint32(ctx,(uint32_t)tier);
}
static JSValue fps_set(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    AsterScript *s=script_context(ctx);
    if(!argc)return JS_ThrowRangeError(ctx,"aster.fps.set requires a tier");
    AsterFpsTier tier=ASTER_FPS_60;
    if(JS_IsString(argv[0])){
        const char *str=JS_ToCString(ctx,argv[0]);
        if(!str)return JS_EXCEPTION;
        AsterStatus parsed=aster_fps_parse_tier(str,&tier);
        JS_FreeCString(ctx,str);
        if(parsed!=ASTER_OK)return JS_ThrowRangeError(ctx,"Invalid FPS tier");
    }else if(JS_IsNumber(argv[0])){
        double value=0;
        if(JS_ToFloat64(ctx,&value,argv[0])<0)return JS_EXCEPTION;
        if(!(value>=0 && value<=120) || value!=(double)(uint32_t)value ||
           !aster_fps_tier_valid((AsterFpsTier)(uint32_t)value))
            return JS_ThrowRangeError(ctx,"Invalid FPS tier");
        tier=(AsterFpsTier)(uint32_t)value;
    }else{
        return JS_ThrowRangeError(ctx,"Invalid FPS tier");
    }
    if(s->owner->closed)return script_status(ctx,ASTER_CLOSED);
    if(!s->owner->config.allow_script_fps_control)return JS_FALSE;
    AsterStatus status=aster_set_fps_tier(s->owner,tier);
    if(status!=ASTER_OK)return script_status(ctx,status);
    return JS_TRUE;
}
static JSValue fps_get_js(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;
    AsterScript *s=script_context(ctx);
    return JS_NewUint32(ctx,aster_get_js_fps(s->owner));
}
static JSValue fps_is_js_fixed(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;
    AsterScript *s=script_context(ctx);
    return JS_NewBool(ctx,aster_is_js_fps_fixed(s->owner));
}
int script_fps_init(AsterScript *s,JSValueConst root)
{
    JSContext *ctx=s->context;
    JSValue api=JS_NewObject(ctx);
    if(JS_IsException(api))return -1;
    static const JSCFunctionListEntry methods[]={
        JS_CFUNC_DEF("get",0,fps_get),
        JS_CFUNC_DEF("getTier",0,fps_get_tier),
        JS_CFUNC_DEF("set",1,fps_set),
        JS_CFUNC_DEF("getJsFps",0,fps_get_js),
        JS_CFUNC_DEF("isJsFixed",0,fps_is_js_fixed)
    };
    int err=JS_SetPropertyFunctionList(ctx,api,methods,sizeof(methods)/sizeof(methods[0]));
    if(err>=0)err=JS_DefinePropertyValueStr(ctx,api,"max",JS_NewUint32(ctx,aster_fps_max()),JS_PROP_ENUMERABLE);
    if(err>=0)err=JS_DefinePropertyValueStr(ctx,api,"MAX",JS_NewString(ctx,"max"),JS_PROP_ENUMERABLE);
    if(err>=0){
        static const uint32_t numeric_tiers[]={0,1,5,10,30,60,90,120};
        JSValue tiers=JS_NewArray(ctx);
        if(JS_IsException(tiers))err=-1;
        for(uint32_t i=0;err>=0 && i<sizeof(numeric_tiers)/sizeof(numeric_tiers[0]);++i)
            err=JS_DefinePropertyValueUint32(ctx,tiers,i,JS_NewUint32(ctx,numeric_tiers[i]),JS_PROP_ENUMERABLE);
        if(err>=0)err=JS_DefinePropertyValueUint32(ctx,tiers,8,JS_NewString(ctx,"max"),JS_PROP_ENUMERABLE);
        if(err>=0)err=JS_PreventExtensions(ctx,tiers);
        if(err>=0)err=JS_DefinePropertyValueStr(ctx,api,"tiers",tiers,JS_PROP_ENUMERABLE);
        else JS_FreeValue(ctx,tiers);
    }
    if(err>=0)err=JS_PreventExtensions(ctx,api);
    if(err>=0)err=JS_DefinePropertyValueStr(ctx,root,"fps",api,JS_PROP_ENUMERABLE);
    else JS_FreeValue(ctx,api);
    return err<0?-1:0;
}
void script_frames_destroy(AsterScript *s)
{
    /* The primary timeline exists with or without a view. No pending CSS
     * event may cross into a replacement JS realm. */
    script_motion_destroy(s);
    css_document_style_cancel_events(s->document->style);
    while(s->frames){ScriptFrame *f=s->frames;s->frames=f->next;release(s,f);}
    while(s->frame_batch){ScriptFrame *f=s->frame_batch;s->frame_batch=f->next;release(s,f);}
    s->frames_tail=NULL;s->frame_dispatching=false;
    aster_js_frame_reset(s->owner);
}
static AsterStatus callbacks(AsterScript *s,size_t *remaining,bool *complete)
{
    Aster *a=s->owner;uint64_t now=aster_render_now_ns(a);*complete=true;
    if(!s->frame_dispatching){
        s->ran_frame_callbacks=false;
        if(!s->frames || !aster_js_frame_due(a,now))return ASTER_OK;
        s->frame_batch=s->frames;s->frames=s->frames_tail=NULL;s->frame_dispatching=true;s->ran_frame_callbacks=true;
    }
    AsterStatus status=ASTER_OK;*complete=false;
    while(*remaining && s->frame_batch && !a->closed && status==ASTER_OK){
        ScriptFrame *f=s->frame_batch;s->frame_batch=f->next;--*remaining;
        if(a->turn_ctx)++a->turn_ctx->tasks_run;
        JSValue callback=f->callback;aster_free(a,f); /* One-shot removal before invocation. */
        JSValue timestamp=JS_NewFloat64(s->context,now>=s->time_origin?(double)(now-s->time_origin)/1000000:0);
        uint64_t failures=a->memory.allocation_failures;script_enter(s);
        JSValue value=JS_Call(s->context,callback,JS_UNDEFINED,1,&timestamp);
        if(JS_IsException(value)){
            if(a->memory.allocation_failures!=failures)status=ASTER_NOMEM;
            else if(s->interrupted)status=ASTER_LIMIT;
            script_report_uncaught(s,NULL,false);
        }
        JS_FreeValue(s->context,value);JS_FreeValue(s->context,callback);script_leave(s);
        if(status==ASTER_OK && !a->closed){status=script_checkpoint_turn(s);if(status==ASTER_INVALID)status=ASTER_OK;}
        if(status==ASTER_OK && !a->closed && aster_turn_budget_exhausted(a))break;
    }
    if(!s->frame_batch){
        s->frame_dispatching=false;*complete=true;
        aster_js_frame_mark(a,now);
    }
    return a->closed?ASTER_CLOSED:status;
}
AsterStatus script_frame_pump(void *opaque,unsigned phase,size_t *remaining,bool *complete)
{
    AsterScript *s=opaque;*complete=true;
    if(phase==ASTER_FRAME_RESIZE){
        AsterStatus status=s->resize_wait_frame?ASTER_OK:script_resize_deliver(s,remaining,complete);
        if(status==ASTER_OK && *complete)status=script_fonts_after_layout(s);
        if(status==ASTER_OK && *complete && !s->resize_wait_frame)status=script_intersection_update(s);
        return status;
    }
    if(phase==ASTER_FRAME_CALLBACKS){
        /* A rendering opportunity deferred by the frame clock cannot deliver
         * resize observations ahead of already requested animation callbacks. */
        uint64_t js_interval=aster_get_js_frame_interval_ns(s->owner);
        s->resize_wait_frame=s->frames && !s->frame_dispatching && js_interval!=UINT64_MAX &&
            !aster_js_frame_due(s->owner,aster_render_now_ns(s->owner));
        AsterStatus status=script_motion_events(s,remaining,complete);
        if(status!=ASTER_OK || !*complete)return status;
        status=script_media_tick(s);
        return status==ASTER_OK?callbacks(s,remaining,complete):status;
    }
    /* The primary document has a timeline even without a layout/graphics host.
     * Detached factory documents have no browsing context and are not pumped. */
    if(!s->document->root->first && !s->document->style)return ASTER_OK;
    CssDocumentStyle *styles=NULL;AsterStatus status=css_document_style_acquire(s->document,&styles);
    if(status!=ASTER_OK)return status;
    CssMotionMask changed=0;bool structural=false;uint64_t now=aster_render_now_ns(s->owner);
    bool visual_due=aster_view_frame_due(s->owner);
    bool need_flush=css_document_style_needs_update(styles);
    if(visual_due || need_flush){
        status=css_document_style_tick(styles,now,&changed,&structural);
        if(status==ASTER_OK)status=css_document_style_flush_at(styles,now);
    }
    if(status==ASTER_OK && phase==ASTER_FRAME_EVENTS){
        status=css_document_style_dispatch(styles,remaining);*complete=!css_document_style_batch_pending(styles);
        if(status==ASTER_OK && *complete){
            if(css_document_style_motion_active(styles)){
                if(visual_due)aster_view_frame_mark(s->owner,now);
            }else{
                s->owner->view_frame_has_last=false;
            }
        }
    }
    return status;
}
uint32_t script_frame_activity(const void *opaque)
{
    const AsterScript *s=opaque;
    return s && (s->frames || s->frame_batch) ? ASTER_ACTIVITY_RAF : ASTER_ACTIVITY_NONE;
}
uint64_t script_frame_delay(void *opaque)
{
    AsterScript *s=opaque;uint64_t delay=script_motion_delay(s);
    if(s->frame_batch || script_font_set_due(s))return 0;
    if(s->frames){uint64_t frames=aster_js_frame_delay_ns(s->owner);if(frames<delay)delay=frames;}
    if(!s->document->view && !s->document->style && s->document->root->first)return 0;
    if(!s->document->view && s->document->style){
        CssDocumentStyle *d=s->document->style;
        if(css_document_style_needs_update(d)||css_document_style_events_pending(d))return 0;
        if(css_document_style_motion_active(d)){
            uint64_t interval=aster_view_frame_delay_ns(s->owner);
            if(interval<delay)delay=interval;
        }
    }
    if(script_intersection_due(s)){
        uint64_t frames=s->frames?aster_js_frame_delay_ns(s->owner):0;
        return frames==UINT64_MAX?0:frames;
    }
    uint64_t resize=script_resize_delay(s);
    return resize<delay?resize:delay;
}
