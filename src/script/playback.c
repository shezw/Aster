/* Aster | HTML media selection on hosts without decoders | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "document_style.h"
#include "../resource/resource_internal.h"
#include <math.h>

/* Only audio/video wrappers carry these slots. The media task source pins a
 * wrapper while it has work; an idle detached element can be collected. */
typedef struct PlayPromise {
    struct PlayPromise *next;
    JSValue reject;
} PlayPromise;
typedef struct {
    ScriptNode binding;
    JSValue current_src,error,tracks;
    PlayPromise *pending,*tail;
    AsterNode *cursor; /* Child preceding the selection pointer, updated before unlink. */
    AsterNode *candidate; /* Held by the pending resource task, cleared on removal. */
    uint32_t generation;
    unsigned network;
    bool selecting,waiting,delaying,unpaused,muted,muted_set;
    double position,volume;
} Playback;
typedef enum { ABORT,EMPTIED,PLAY,WAITING,TIMEUPDATE,PAUSE,LOADSTART,DIRECT_ERROR,SOURCE_ERROR,SKIPPED_SOURCE,VOLUME_CHANGE } TaskKind;
typedef struct PlaybackTask {
    struct PlaybackTask *next,*prev;
    Playback *media;
    JSValue hold,source;
    PlayPromise *promises;
    uint64_t id;
    AsterResourceLoad *resource;
    TaskKind kind;
    bool delays_load;
} PlaybackTask;
static JSClassID error_class,ranges_class;
static const char *const events[]={"abort","emptied","play","waiting","timeupdate","pause","loadstart","error","error","error","volumechange"};

ScriptNode *script_playback_node(AsterScript *s)
{
    Playback *m=aster_allocate(s->owner,sizeof(*m));
    if(!m)return NULL;
    *m=(Playback){.current_src=JS_UNDEFINED,.error=JS_NULL,.tracks=JS_UNDEFINED,.volume=1};
    return &m->binding;
}
JSValue *script_text_track_slot(ScriptNode *b){return &((Playback *)b)->tracks;}
static void clear_promises(JSRuntime *rt,Aster *a,PlayPromise *p)
{
    while(p){
        PlayPromise *next=p->next;
        JS_FreeValueRT(rt,p->reject);aster_free(a,p);p=next;
    }
}
void script_playback_free(JSRuntime *rt,ScriptNode *b)
{
    Playback *m=(Playback *)b;
    if(m->delaying)--b->script->playback_delays;
    clear_promises(rt,b->script->owner,m->pending);
    JS_FreeValueRT(rt,m->tracks);JS_FreeValueRT(rt,m->current_src);JS_FreeValueRT(rt,m->error);
}
void script_playback_mark(JSRuntime *rt,ScriptNode *b,JS_MarkFunc *mark)
{
    Playback *m=(Playback *)b;
    JS_MarkValue(rt,m->tracks,mark);JS_MarkValue(rt,m->current_src,mark);JS_MarkValue(rt,m->error,mark);
    for(PlayPromise *p=m->pending;p;p=p->next)JS_MarkValue(rt,p->reject,mark);
}
static void delay_load(Playback *m,bool delay)
{
    if(m->delaying==delay)return;
    if(delay)++m->binding.script->playback_delays;
    else --m->binding.script->playback_delays;
    m->delaying=delay;
}
static PlayPromise *take(Playback *m)
{
    PlayPromise *p=m->pending;
    m->pending=m->tail=NULL;return p;
}
static void reject(AsterScript *s,PlayPromise *p,const char *name)
{
    if(!p)return;
    JSContext *ctx=s->context;
    script_dom_error(ctx,name,name);
    JSValue error=JS_GetException(ctx);
    for(PlayPromise *it=p;it;it=it->next){
        JSValue result=JS_Call(ctx,it->reject,JS_UNDEFINED,1,&error);
        if(JS_IsException(result))script_report_exception(s);
        JS_FreeValue(ctx,result);
    }
    JS_FreeValue(ctx,error);clear_promises(s->runtime,s->owner,p);
}
static void unlink_task(AsterScript *s,PlaybackTask *t)
{
    if(t->prev)t->prev->next=t->next;else s->playback_tasks=t->next;
    if(t->next)t->next->prev=t->prev;else s->playback_tail=t->prev;
}
static void free_task(AsterScript *s,PlaybackTask *t)
{
    if(t->resource)aster_resource_load_release(t->resource);
    if(t->delays_load)--s->playback_delays;
    clear_promises(s->runtime,s->owner,t->promises);
    JS_FreeValue(s->context,t->source);JS_FreeValue(s->context,t->hold);
    aster_free(s->owner,t);
}
static void cancel_tasks(AsterScript *s,Playback *m)
{
    for(PlaybackTask *t=s->playback_tasks,*next;t;t=next){
        next=t->next;
        if(m && t->media!=m)continue;
        if(t->id)aster_timer_cancel(s->owner,t->id);
        unlink_task(s,t);
        if(m && t->promises){
            reject(s,t->promises,t->kind==DIRECT_ERROR?"NotSupportedError":"AbortError");
            t->promises=NULL;
        }
        free_task(s,t);
    }
}
void script_playback_close(AsterScript *s){cancel_tasks(s,NULL);}
static void fire(Aster *,void *);
static void probe_complete(Aster *owner,const AsterResourceLoadResult *result,void *opaque)
{
    /* No decoder accepts the representation. Failure is delivered on the media
     * task source after the load, including transport/size/policy failures. */
    (void)result;
    PlaybackTask *t=opaque;
    aster_resource_load_release(t->resource);t->resource=NULL;
    AsterScript *s=t->media->binding.script;
    AsterStatus st=aster_timer_start(owner,0,0,fire,t,&t->id);
    if(st!=ASTER_OK){
        t->media->candidate=NULL;delay_load(t->media,false);
        s->control_error=st;unlink_task(s,t);free_task(s,t);
    }
}
static bool keyword(AsterStringView,const char *);
static AsterStatus schedule(PlaybackTask *t)
{
    Playback *m=t->media;AsterScript *s=m->binding.script;AsterNode *n=m->binding.node;
    if((t->kind==DIRECT_ERROR || t->kind==SOURCE_ERROR) && JS_IsString(m->current_src) &&
       (t->kind==SOURCE_ERROR || dom_control_attr(n,"src",NULL).length)){
        const char *url=JS_ToCString(s->context,m->current_src);
        if(!url)return ASTER_NOMEM;
        bool remote=!strncmp(url,"https://",8) || !strncmp(url,"http://",7);
        AsterStatus st=ASTER_INVALID;
        if(remote){
            AsterDocument *d=n->document;
            const char *base=dom_resource_path(d);
            bool from_remote=!strncmp(base,"http://",7) || !strncmp(base,"https://",8);
            size_t limit=d->owner->config.resource_limit_bytes;
            AsterResourceLoadOptions options={.url=url,.remote_initiator=from_remote,
                .referrer=d->address,.referrer_policy=d->outgoing_policy,.max_bytes=limit<512?limit:512};
            st=dom_load_subresource(d,&options,dom_is(n,"video")?"video":"audio",probe_complete,t,&t->resource);
            bool cors;AsterStringView attr=dom_control_attr(n,"crossorigin",&cors);
            if(st==ASTER_OK && cors)resource_set_cors(t->resource,
                keyword(attr,"use-credentials"));
        }
        JS_FreeCString(s->context,url);
        if(st==ASTER_OK || st==ASTER_NOMEM)return st;
    }
    return aster_timer_start(s->owner,0,0,fire,t,&t->id);
}
static AsterStatus queue(Playback *m,TaskKind kind,AsterNode *child,PlayPromise **promises)
{
    AsterScript *s=m->binding.script;JSContext *ctx=s->context;
    PlaybackTask *t=aster_allocate(s->owner,sizeof(*t));
    if(!t)return ASTER_NOMEM;
    *t=(PlaybackTask){.media=m,.hold=JS_DupValue(ctx,m->binding.weak),
        .source=child?script_wrap_pending(s,child):JS_UNDEFINED,.kind=kind,.prev=s->playback_tail};
    AsterStatus st=JS_IsException(t->source)?ASTER_NOMEM:schedule(t);
    if(st!=ASTER_OK){free_task(s,t);return st;}
    if(t->prev)t->prev->next=t;else s->playback_tasks=t;
    s->playback_tail=t;
    if(kind==SKIPPED_SOURCE){t->delays_load=true;++s->playback_delays;}
    if(promises){t->promises=*promises;*promises=NULL;}
    return ASTER_OK;
}
/* Publish transitions in pairs so a failed second allocation cannot leave
 * an event for a state change that the caller never committed. */
static AsterStatus queue_pair(Playback *m,TaskKind first,TaskKind second,PlayPromise **promises)
{
    AsterScript *s=m->binding.script;
    AsterStatus st=queue(m,first,NULL,NULL);
    if(st!=ASTER_OK)return st;
    PlaybackTask *queued=s->playback_tail;
    st=queue(m,second,NULL,promises);
    if(st!=ASTER_OK){
        aster_timer_cancel(s->owner,queued->id);unlink_task(s,queued);free_task(s,queued);
    }
    return st;
}
static AsterStatus current_url(Playback *m,AsterNode *n,AsterStringView raw)
{
    JSContext *ctx=m->binding.script->context;
    JSValue url=script_media_url(ctx,n,raw,true,false);
    if(JS_IsException(url))return ASTER_NOMEM;
    JS_FreeValue(ctx,m->current_src);m->current_src=url;return ASTER_OK;
}
static AsterStatus next_candidate(Playback *);
static JSValue continue_candidates(JSContext *ctx,int argc,JSValueConst *argv)
{
    (void)argc;AsterScript *s=script_context(ctx);
    Playback *m=(Playback *)script_binding(s,argv[0]);
    uint32_t generation;
    if(JS_ToUint32(ctx,&generation,argv[1])<0)return JS_EXCEPTION;
    if(!m || m->generation!=generation || s->owner->closed)return JS_UNDEFINED;
    AsterStatus st=next_candidate(m);
    if(st!=ASTER_OK)delay_load(m,false);
    return script_status(ctx,st);
}
static AsterStatus selection_job(Playback *m,JSJobFunc *job)
{
    JSContext *ctx=m->binding.script->context;
    JSValue args[]={m->binding.weak,JS_NewUint32(ctx,m->generation)};
    int result=JS_EnqueueJob(ctx,job,2,args);JS_FreeValue(ctx,args[1]);
    return result<0?ASTER_NOMEM:ASTER_OK;
}
static AsterStatus next_candidate(Playback *m)
{
    AsterNode *n=m->cursor?m->cursor->next:m->binding.node->first;
    for(;n;n=n->next){
        m->cursor=n;
        if(!dom_is(n,"source"))continue;
        AsterStringView src=dom_control_attr(n,"src",NULL),type=dom_control_attr(n,"type",NULL);
        bool usable=src.length && !type.length;
        AsterStringView media=dom_control_attr(n,"media",NULL);
        if(usable && media.length){
            CssSyntax query={0};
            AsterStatus st=css_tokenize(n->document->owner,media.data,media.length,false,&query);
            if(st==ASTER_OK)usable=css_document_media_matches(n->document,&query);
            css_syntax_destroy(&query);
            if(st!=ASTER_OK)return st;
        }
        if(usable){
            JSContext *ctx=m->binding.script->context;
            JSValue url=script_media_url(ctx,n,src,true,false);
            if(JS_IsException(url))return ASTER_NOMEM;
            if(JS_ToBool(ctx,url)){
                JS_FreeValue(ctx,m->current_src);m->current_src=url;
                AsterStatus st=queue(m,SOURCE_ERROR,n,NULL);
                if(st==ASTER_OK)m->candidate=n;
                return st;
            }
            JS_FreeValue(ctx,url);
        }
        /* Skip invalid candidates at stable state. Their error events remain
         * queued even when script subsequently removes the source element. */
        AsterStatus st=queue(m,SKIPPED_SOURCE,n,NULL);
        return st==ASTER_OK?selection_job(m,continue_candidates):st;
    }
    m->network=3;m->waiting=true;delay_load(m,false);return ASTER_OK;
}
static AsterStatus select_source(Playback *m)
{
    AsterNode *n=m->binding.node;
    bool has_src;AsterStringView src=dom_control_attr(n,"src",&has_src);
    if(!has_src){
        AsterNode *child=n->first;
        while(child && !dom_is(child,"source"))child=child->next;
        if(!child){m->network=0;delay_load(m,false);return ASTER_OK;}
    }
    m->network=2;
    AsterStatus st=queue(m,LOADSTART,NULL,NULL);
    if(st!=ASTER_OK)return st;
    if(!has_src)return next_candidate(m);
    if(src.length && (st=current_url(m,n,src))!=ASTER_OK)return st;
    return queue(m,DIRECT_ERROR,NULL,NULL);
}
static JSValue stable_selection(JSContext *ctx,int argc,JSValueConst *argv)
{
    (void)argc;AsterScript *s=script_context(ctx);
    Playback *m=(Playback *)script_binding(s,argv[0]);
    uint32_t generation;
    if(JS_ToUint32(ctx,&generation,argv[1])<0)return JS_EXCEPTION;
    if(!m || !m->selecting || m->generation!=generation || s->owner->closed)return JS_UNDEFINED;
    m->selecting=false;
    AsterStatus st=select_source(m);
    if(st!=ASTER_OK)delay_load(m,false);
    return script_status(ctx,st);
}
static AsterStatus select_later(Playback *m)
{
    if(m->selecting)return ASTER_OK;
    AsterStatus st=selection_job(m,stable_selection);
    if(st!=ASTER_OK)return st;
    m->selecting=true;m->network=3;delay_load(m,true);return ASTER_OK;
}
static void fire(Aster *owner,void *opaque)
{
    PlaybackTask *t=opaque;Playback *m=t->media;AsterScript *s=m->binding.script;
    JSContext *ctx=s->context;uint32_t generation=m->generation;
    unlink_task(s,t);script_enter(s);
    AsterStatus st=ASTER_OK;
    if(t->kind==DIRECT_ERROR){
        JSValue error=JS_NewObjectClass(ctx,error_class);
        if(JS_IsException(error))st=ASTER_NOMEM;
        else {JS_FreeValue(ctx,m->error);m->error=error;m->network=3;}
        t->promises=take(m);
    }
    AsterNode *target=JS_IsUndefined(t->source)?m->binding.node:script_node(ctx,t->source);
    bool deliver=t->kind!=SOURCE_ERROR || m->candidate==target;
    if(t->kind==SOURCE_ERROR)m->candidate=NULL;
    if(st==ASTER_OK && deliver)st=aster_script_dispatch_event(s,target,events[t->kind],false,false,NULL);
    if(t->promises){reject(s,t->promises,t->kind==DIRECT_ERROR?"NotSupportedError":"AbortError");t->promises=NULL;}
    if(generation==m->generation && !owner->closed){
        if(t->kind==DIRECT_ERROR)delay_load(m,false);
        else if(t->kind==SOURCE_ERROR && st==ASTER_OK)st=selection_job(m,continue_candidates);
        if(st!=ASTER_OK)delay_load(m,false);
    }
    if(st!=ASTER_OK && st!=ASTER_CLOSED){
        s->control_error=st;
        if(JS_HasException(ctx))script_report_exception(s);
    }
    script_leave(s);free_task(s,t);
}
static AsterStatus load(Playback *m)
{
    AsterScript *s=m->binding.script;
    ++m->generation;m->selecting=m->waiting=false;m->cursor=m->candidate=NULL;
    cancel_tasks(s,m);delay_load(m,false);
    AsterStatus st=ASTER_OK;
    if(m->network==1 || m->network==2)st=queue(m,ABORT,NULL,NULL);
    if(m->network && st==ASTER_OK)st=queue(m,EMPTIED,NULL,NULL);
    if(m->unpaused){m->unpaused=false;m->binding.node->media_playing=false;dom_changed(m->binding.node->document);reject(s,take(m),"AbortError");}
    m->position=0;
    JS_FreeValue(s->context,m->error);m->error=JS_NULL;
    return st==ASTER_OK?select_later(m):st;
}
void script_playback_change(void *opaque,AsterNode *node,AsterNode *child,bool removing)
{
    AsterScript *s=opaque;
    if(!s || node->document!=s->document || s->owner->closed)return;
    if(removing){
        Playback *m=node->binding;
        if(m && m->cursor==child)m->cursor=child->prev;
        if(m && m->candidate==child)m->candidate=NULL;
        return;
    }
    JSValue hold=script_wrap_pending(s,node);Playback *m=node->binding;
    AsterStatus st=ASTER_OK;
    if(JS_IsException(hold))st=ASTER_NOMEM;
    else if(!child)st=load(m);
    else if(!m->network)st=select_later(m);
    else if(m->waiting){
        m->network=2;m->waiting=false;delay_load(m,true);st=selection_job(m,continue_candidates);
    }
    if(st!=ASTER_OK){if(m)delay_load(m,false);s->control_error=st;}
    JS_FreeValue(s->context,hold);
}

static Playback *receiver(JSContext *ctx,JSValueConst value)
{
    AsterNode *n=script_node(ctx,value);
    if(!n)return NULL;
    if(n->script_flags & DOM_MEDIA_ELEMENT)return n->binding;
    JS_ThrowTypeError(ctx,"HTMLMediaElement required");return NULL;
}
static JSValue play(JSContext *ctx,Playback *m)
{
    AsterScript *s=m->binding.script;
    PlayPromise *p=aster_allocate(s->owner,sizeof(*p));
    if(!p)return JS_ThrowOutOfMemory(ctx);
    JSValue funcs[2],promise=JS_NewPromiseCapability(ctx,funcs);
    if(JS_IsException(promise)){aster_free(s->owner,p);return promise;}
    JS_FreeValue(ctx,funcs[0]);*p=(PlayPromise){.reject=funcs[1]};
    if(!JS_IsNull(m->error)){reject(s,p,"NotSupportedError");return promise;}
    AsterStatus st=m->network?ASTER_OK:select_later(m);
    if(st==ASTER_OK && !m->unpaused)st=queue_pair(m,PLAY,WAITING,NULL);
    if(st!=ASTER_OK){clear_promises(s->runtime,s->owner,p);JS_FreeValue(ctx,promise);return script_status(ctx,st);}
    m->unpaused=true;m->binding.node->media_playing=true;dom_changed(m->binding.node->document);
    if(m->tail)m->tail->next=p;else m->pending=p;
    m->tail=p;return promise;
}
static AsterStatus pause(Playback *m)
{
    AsterStatus st=m->network?ASTER_OK:select_later(m);
    if(!m->unpaused || st!=ASTER_OK)return st;
    st=queue_pair(m,TIMEUPDATE,PAUSE,&m->pending);
    if(st==ASTER_OK){m->tail=NULL;m->unpaused=false;m->binding.node->media_playing=false;dom_changed(m->binding.node->document);}
    return st;
}
enum { M_LOAD,M_PLAY,M_PAUSE,M_TYPE };
static JSValue method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int id)
{
    Playback *m=receiver(ctx,self);if(!m)return JS_EXCEPTION;
    if(id==M_TYPE){
        if(!argc)return JS_ThrowTypeError(ctx,"Media type required");
        JSValue type=JS_ToString(ctx,argv[0]);if(JS_IsException(type))return type;
        JS_FreeValue(ctx,type);return JS_NewString(ctx,"");
    }
    if(id==M_PLAY)return play(ctx,m);
    return script_status(ctx,id==M_PAUSE?pause(m):load(m));
}
enum { SRC,POSTER,PRELOAD,CONTROLS,AUTOPLAY,LOOP,DEFAULT_MUTED,INLINE,CROSS_ORIGIN,ERROR_VALUE,CURRENT_SRC,
       NETWORK,READY,PAUSED,ENDED,SEEKING,DURATION,POSITION,VOLUME,MUTED,VIDEO_WIDTH,VIDEO_HEIGHT,RANGES };
static const char *const attrs[]={"src","poster","preload","controls","autoplay","loop","muted","playsinline","crossorigin"};
static bool keyword(AsterStringView v,const char *word)
{
    if(v.length!=strlen(word))return false;
    for(size_t i=0;i<v.length;++i)if(html_lower((unsigned char)v.data[i])!=(uint32_t)word[i])return false;
    return true;
}
static JSValue get(JSContext *ctx,JSValueConst self,int id)
{
    Playback *m=receiver(ctx,self);if(!m)return JS_EXCEPTION;
    AsterNode *n=m->binding.node;
    if(id<=CROSS_ORIGIN){
        if((id==POSTER || id==INLINE) && !dom_is(n,"video"))return JS_ThrowTypeError(ctx,"HTMLVideoElement required");
        bool present;AsterStringView v=dom_control_attr(n,attrs[id],&present);
        if(id==SRC || id==POSTER)return script_media_url(ctx,n,v,present,true);
        if(id==CROSS_ORIGIN)return present?JS_NewString(ctx,keyword(v,"use-credentials")?"use-credentials":"anonymous"):JS_NULL;
        if(id==PRELOAD){
            if(present && (!v.length || keyword(v,"auto")))return JS_NewString(ctx,"auto");
            if(present && keyword(v,"none"))return JS_NewString(ctx,"none");
            return JS_NewString(ctx,"metadata");
        }
        return JS_NewBool(ctx,present);
    }
    switch(id){
    case RANGES:return JS_NewObjectClass(ctx,ranges_class);
    case ERROR_VALUE:return JS_DupValue(ctx,m->error);
    case CURRENT_SRC:return JS_IsUndefined(m->current_src)?JS_NewString(ctx,""):JS_DupValue(ctx,m->current_src);
    case NETWORK:return JS_NewInt32(ctx,(int)m->network);
    case PAUSED:return JS_NewBool(ctx,!m->unpaused);
    case ENDED:case SEEKING:return JS_FALSE;
    case DURATION:return JS_NewFloat64(ctx,NAN);
    case POSITION:return JS_NewFloat64(ctx,m->position);
    case VOLUME:return JS_NewFloat64(ctx,m->volume);
    case MUTED:{bool present;dom_control_attr(n,"muted",&present);return JS_NewBool(ctx,m->muted_set?m->muted:present);}
    case VIDEO_WIDTH:case VIDEO_HEIGHT:if(!dom_is(n,"video"))return JS_ThrowTypeError(ctx,"HTMLVideoElement required");break;
    }
    return JS_NewInt32(ctx,0);
}
static JSValue set(JSContext *ctx,JSValueConst self,JSValueConst v,int id)
{
    Playback *m=receiver(ctx,self);if(!m)return JS_EXCEPTION;
    AsterNode *n=m->binding.node;AsterStatus st;
    if((id==POSTER || id==INLINE) && !dom_is(n,"video"))return JS_ThrowTypeError(ctx,"HTMLVideoElement required");
    if(id==CROSS_ORIGIN && JS_IsNull(v)){
        st=aster_node_remove_attribute(n,attrs[id]);if(st==ASTER_NOT_FOUND)st=ASTER_OK;
    }else if(id<=PRELOAD || id==CROSS_ORIGIN){
        size_t len;const char *str=JS_ToCStringLen(ctx,&len,v);if(!str)return JS_EXCEPTION;
        st=aster_node_set_attribute(n,attrs[id],str,len);JS_FreeCString(ctx,str);
    }else if(id<=INLINE){
        st=JS_ToBool(ctx,v)?aster_node_set_attribute(n,attrs[id],"",0):aster_node_remove_attribute(n,attrs[id]);
        if(st==ASTER_NOT_FOUND)st=ASTER_OK;
    }else if(id==MUTED || id==VOLUME){
        double value=0;
        if(id==VOLUME){
            if(JS_ToFloat64(ctx,&value,v)<0)return JS_EXCEPTION;
            if(!isfinite(value))return JS_ThrowTypeError(ctx,"Finite volume required");
            if(value<0 || value>1)return script_dom_error(ctx,"IndexSizeError","Volume outside [0,1]");
            if(value==m->volume)return JS_UNDEFINED;
        }else if(m->muted_set && (JS_ToBool(ctx,v)!=0)==m->muted)return JS_UNDEFINED;
        st=queue(m,VOLUME_CHANGE,NULL,NULL);
        if(st==ASTER_OK){if(id==VOLUME)m->volume=value;else {m->muted=JS_ToBool(ctx,v)!=0;m->muted_set=true;}}
    }else{
        double value;if(JS_ToFloat64(ctx,&value,v)<0)return JS_EXCEPTION;
        if(!isfinite(value))return JS_ThrowTypeError(ctx,"Finite playback time required");
        m->position=value;return JS_UNDEFINED;
    }
    if(st==ASTER_OK)st=script_sync(m->binding.script);
    return script_status(ctx,st);
}
static JSValue illegal(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{(void)self;(void)argc;(void)argv;return JS_ThrowTypeError(ctx,"Illegal constructor");}
static JSValue error_value(JSContext *ctx,JSValueConst self,int id)
{
    if(JS_GetClassID(self)!=error_class)return JS_ThrowTypeError(ctx,"MediaError required");
    return id?JS_NewString(ctx,"No supported decoder"):JS_NewInt32(ctx,4);
}
static JSValue ranges_length(JSContext *ctx,JSValueConst self)
{
    if(JS_GetClassID(self)!=ranges_class)return JS_ThrowTypeError(ctx,"TimeRanges required");
    return JS_NewInt32(ctx,0);
}
static JSValue range_boundary(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    if(JS_GetClassID(self)!=ranges_class || !argc)return JS_ThrowTypeError(ctx,"TimeRanges and index required");
    uint32_t index;if(JS_ToUint32(ctx,&index,argv[0])<0)return JS_EXCEPTION;
    return script_dom_error(ctx,"IndexSizeError","No buffered time range at this index");
}
static int install_value(JSContext *ctx,JSValueConst global,JSClassID *class_id,const char *name,
                         const JSCFunctionListEntry *props,int count)
{
    JS_NewClassID(class_id);
    JSClassDef def={.class_name=name};
    if(JS_NewClass(JS_GetRuntime(ctx),*class_id,&def)<0)return -1;
    JSValue proto=JS_NewObject(ctx),ctor=JS_NewCFunction2(ctx,illegal,name,0,JS_CFUNC_constructor,0);
    int status=-1;
    if(JS_IsException(proto)||JS_IsException(ctor) || JS_SetPropertyFunctionList(ctx,proto,props,count)<0)goto done;
    JS_SetConstructor(ctx,ctor,proto);
    if(class_id==&error_class){
        static const char *const names[]={"MEDIA_ERR_ABORTED","MEDIA_ERR_NETWORK","MEDIA_ERR_DECODE","MEDIA_ERR_SRC_NOT_SUPPORTED"};
        for(unsigned i=0;i<4;++i){
            if(JS_DefinePropertyValueStr(ctx,proto,names[i],JS_NewInt32(ctx,(int)i+1),JS_PROP_ENUMERABLE)<0 ||
               JS_DefinePropertyValueStr(ctx,ctor,names[i],JS_NewInt32(ctx,(int)i+1),JS_PROP_ENUMERABLE)<0)goto done;
        }
    }
    JS_SetClassProto(ctx,*class_id,JS_DupValue(ctx,proto));
    status=JS_DefinePropertyValueStr(ctx,global,name,JS_DupValue(ctx,ctor),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
done:
    JS_FreeValue(ctx,proto);JS_FreeValue(ctx,ctor);return status;
}
static JSValue audio(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);AsterNode *node;
    JSValue src=argc && !JS_IsUndefined(argv[0])?JS_ToString(ctx,argv[0]):JS_UNDEFINED;
    if(JS_IsException(src))return src;
    AsterStatus st=aster_node_create(s->document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"audio",NULL,0,&node);
    if(st!=ASTER_OK){JS_FreeValue(ctx,src);return script_status(ctx,st);}
    JSValue result=script_wrap_pending(s,node);
    if(!JS_IsException(result)){
        st=aster_node_set_attribute(node,"preload","auto",4);
        if(st==ASTER_OK && !JS_IsUndefined(src)){
            size_t len;const char *text=JS_ToCStringLen(ctx,&len,src);
            if(!text)st=ASTER_NOMEM;
            else {st=aster_node_set_attribute(node,"src",text,len);JS_FreeCString(ctx,text);}
        }
        JSValue proto=JS_GetPropertyStr(ctx,target,"prototype");
        if(st==ASTER_OK && (JS_IsException(proto) || (JS_IsObject(proto) && JS_SetPrototype(ctx,result,proto)<0)))st=ASTER_NOMEM;
        JS_FreeValue(ctx,proto);
        if(st!=ASTER_OK){JS_FreeValue(ctx,result);result=script_status(ctx,st);}
    }
    aster_node_release(node);JS_FreeValue(ctx,src);return result;
}
#define RW(name,id) JS_CGETSET_MAGIC_DEF(name,get,set,id)
#define RO(name,id) JS_CGETSET_MAGIC_DEF(name,get,NULL,id)
int script_playback_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    static const JSCFunctionListEntry props[]={
        JS_CFUNC_MAGIC_DEF("load",0,method,M_LOAD),JS_CFUNC_MAGIC_DEF("play",0,method,M_PLAY),
        JS_CFUNC_MAGIC_DEF("pause",0,method,M_PAUSE),JS_CFUNC_MAGIC_DEF("canPlayType",1,method,M_TYPE),
        RW("src",SRC),RW("crossOrigin",CROSS_ORIGIN),RW("preload",PRELOAD),RW("autoplay",AUTOPLAY),RW("controls",CONTROLS),RW("loop",LOOP),
        RW("defaultMuted",DEFAULT_MUTED),RW("muted",MUTED),RW("volume",VOLUME),RW("currentTime",POSITION),
        RO("buffered",RANGES),RO("played",RANGES),RO("seekable",RANGES),RO("duration",DURATION),RO("ended",ENDED),RO("seeking",SEEKING),RO("paused",PAUSED),
        RO("networkState",NETWORK),RO("readyState",READY),RO("currentSrc",CURRENT_SRC),RO("error",ERROR_VALUE)};
    static const JSCFunctionListEntry video[]={RW("playsInline",INLINE),RW("poster",POSTER),
        RO("videoWidth",VIDEO_WIDTH),RO("videoHeight",VIDEO_HEIGHT)};
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_MEDIA],props,sizeof(props)/sizeof(*props))<0 ||
       JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_VIDEO],video,sizeof(video)/sizeof(*video))<0)return -1;
    JSValue global=JS_GetGlobalObject(ctx);
    JSValue ctor=JS_GetPropertyStr(ctx,global,"HTMLMediaElement");
    static const JSCFunctionListEntry error_props[]={
        JS_CGETSET_MAGIC_DEF("code",error_value,NULL,0),JS_CGETSET_MAGIC_DEF("message",error_value,NULL,1)};
    static const JSCFunctionListEntry ranges_props[]={JS_CGETSET_DEF("length",ranges_length,NULL),
        JS_CFUNC_DEF("start",1,range_boundary),JS_CFUNC_DEF("end",1,range_boundary)};
    int result=JS_IsException(ctor)?-1:install_value(ctx,global,&error_class,"MediaError",error_props,2);
    if(result>=0)result=install_value(ctx,global,&ranges_class,"TimeRanges",ranges_props,3);
    if(result>=0){
        JSValue factory=JS_NewCFunction2(ctx,audio,"Audio",0,JS_CFUNC_constructor,0);
        if(JS_IsException(factory) || JS_DefinePropertyValueStr(ctx,factory,"prototype",JS_DupValue(ctx,s->prototypes[SCRIPT_AUDIO]),0)<0)result=-1;
        else result=JS_DefinePropertyValueStr(ctx,global,"Audio",JS_DupValue(ctx,factory),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
        JS_FreeValue(ctx,factory);
    }
    static const char *const constants[]={"NETWORK_EMPTY","NETWORK_IDLE","NETWORK_LOADING","NETWORK_NO_SOURCE",
        "HAVE_NOTHING","HAVE_METADATA","HAVE_CURRENT_DATA","HAVE_FUTURE_DATA","HAVE_ENOUGH_DATA"};
    for(unsigned i=0;i<9 && result>=0;++i){
        unsigned value=i<4?i:i-4;
        if(JS_DefinePropertyValueStr(ctx,ctor,constants[i],JS_NewUint32(ctx,value),JS_PROP_ENUMERABLE)<0 ||
           JS_DefinePropertyValueStr(ctx,s->prototypes[SCRIPT_MEDIA],constants[i],JS_NewUint32(ctx,value),JS_PROP_ENUMERABLE)<0)result=-1;
    }
    JS_FreeValue(ctx,ctor);JS_FreeValue(ctx,global);return result;
}
