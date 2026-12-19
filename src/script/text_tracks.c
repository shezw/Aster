/* Aster | HTML text tracks and media track list notifications | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"

static JSClassID list_class,track_class;
static const char *const kinds[]={"subtitles","captions","descriptions","chapters","metadata"};
static const char *const modes[]={"disabled","hidden","showing"};
enum { KIND,LABEL,LANG,IDENT,MODE,DISPATCH_TYPE,SRC,DEFAULT_TRACK };
static const char *const fields[]={"kind","label","srclang","id"};

typedef struct {
    JSValue records,media;
    JSValue *added;  /* Tracks from addTextTrack follow track elements in tree order. */
    uint32_t count,capacity;
    bool change_pending;
} TrackList;
typedef struct {
    JSValue records,owner,label,language;
    unsigned kind,mode;
    bool authored;
} TextTrack;
typedef struct TrackTask {
    struct TrackTask *next,*prev;
    JSValue list,track;
    const char *type;
    uint64_t timer;
} TrackTask;

static void list_free(JSRuntime *rt,JSValue value)
{
    TrackList *list=JS_GetOpaque(value,list_class);
    if(!list)return;
    for(uint32_t i=0;i<list->count;i++)JS_FreeValueRT(rt,list->added[i]);
    JS_FreeValueRT(rt,list->records);JS_FreeValueRT(rt,list->media);
    js_free_rt(rt,list->added);js_free_rt(rt,list);
}
static void list_mark(JSRuntime *rt,JSValueConst value,JS_MarkFunc *mark)
{
    TrackList *list=JS_GetOpaque(value,list_class);
    if(!list)return;
    for(uint32_t i=0;i<list->count;i++)JS_MarkValue(rt,list->added[i],mark);
    JS_MarkValue(rt,list->records,mark);JS_MarkValue(rt,list->media,mark);
}
static void track_free(JSRuntime *rt,JSValue value)
{
    TextTrack *track=JS_GetOpaque(value,track_class);
    if(!track)return;
    JS_FreeValueRT(rt,track->records);JS_FreeValueRT(rt,track->owner);
    JS_FreeValueRT(rt,track->label);JS_FreeValueRT(rt,track->language);js_free_rt(rt,track);
}
static void track_mark(JSRuntime *rt,JSValueConst value,JS_MarkFunc *mark)
{
    TextTrack *track=JS_GetOpaque(value,track_class);
    if(!track)return;
    JS_MarkValue(rt,track->records,mark);JS_MarkValue(rt,track->owner,mark);
    JS_MarkValue(rt,track->label,mark);JS_MarkValue(rt,track->language,mark);
}
JSValue script_track_records(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    TextTrack *track=argc?JS_GetOpaque(argv[0],track_class):NULL;
    if(argc>1)return JS_NewBool(ctx,track!=NULL);
    TrackList *list=argc?JS_GetOpaque(argv[0],list_class):NULL;
    JSValue *slot=track?&track->records:list?&list->records:NULL;
    if(!slot)return JS_ThrowTypeError(ctx,"Illegal EventTarget receiver");
    if(JS_IsUndefined(*slot)){
        JSValue records=JS_NewObjectProto(ctx,JS_NULL);
        if(JS_IsException(records))return records;
        *slot=records;
    }
    return JS_DupValue(ctx,*slot);
}
static JSValue media_list(JSContext *ctx,JSValueConst media)
{
    ScriptNode *b=script_binding2(ctx,media);
    if(!b || !(b->node->script_flags & DOM_MEDIA_ELEMENT))return JS_ThrowTypeError(ctx,"HTMLMediaElement required");
    JSValue *slot=script_text_track_slot(b);
    if(JS_IsUndefined(*slot)){
        JSValue value=JS_NewObjectClass(ctx,list_class);
        if(JS_IsException(value))return value;
        TrackList *list=js_mallocz(ctx,sizeof(*list));
        if(!list){JS_FreeValue(ctx,value);return JS_EXCEPTION;}
        list->records=JS_UNDEFINED;list->media=JS_DupValue(ctx,media);
        JS_SetOpaque(value,list);*slot=value;
    }
    return JS_DupValue(ctx,*slot);
}
static JSValue new_track(JSContext *ctx,JSValueConst owner,bool authored,unsigned kind,JSValueConst label,JSValueConst lang)
{
    JSValue value=JS_NewObjectClass(ctx,track_class);
    if(JS_IsException(value))return value;
    TextTrack *track=js_malloc(ctx,sizeof(*track));
    if(!track){JS_FreeValue(ctx,value);return JS_EXCEPTION;}
    *track=(TextTrack){.records=JS_UNDEFINED,.owner=JS_DupValue(ctx,owner),
        .label=JS_DupValue(ctx,label),.language=JS_DupValue(ctx,lang),.kind=kind,.mode=authored?0:1,.authored=authored};
    JS_SetOpaque(value,track);return value;
}
static ScriptTrackElement *element_receiver(JSContext *ctx,JSValueConst value)
{
    ScriptNode *b=script_binding2(ctx,value);
    if(b && (b->node->script_flags & DOM_TRACK_ELEMENT))return (ScriptTrackElement *)b;
    JS_ThrowTypeError(ctx,"HTMLTrackElement required");return NULL;
}
static JSValue element_track(JSContext *ctx,JSValueConst element)
{
    ScriptTrackElement *b=element_receiver(ctx,element);
    if(!b)return JS_EXCEPTION;
    if(JS_IsUndefined(b->track)){
        JSValue value=new_track(ctx,element,true,0,JS_UNDEFINED,JS_UNDEFINED);
        if(JS_IsException(value))return value;
        b->track=value;
    }
    return JS_DupValue(ctx,b->track);
}
static JSValue child_track(JSContext *ctx,AsterNode *child)
{
    JSValue element=script_wrap_pending(script_context(ctx),child);
    JSValue result=JS_IsException(element)?JS_EXCEPTION:element_track(ctx,element);
    JS_FreeValue(ctx,element);return result;
}
static int enum_index(AsterStringView value,const char *const *names,unsigned count,bool fold)
{
    for(unsigned i=0;i<count;i++){
        if(strlen(names[i])!=value.length)continue;
        size_t j=0;
        for(;j<value.length;j++){
            unsigned ch=(unsigned char)value.data[j];
            if((fold?html_lower(ch):ch)!=(unsigned)names[i][j])break;
        }
        if(j==value.length)return (int)i;
    }
    return -1;
}
static JSValue element_field(JSContext *ctx,AsterNode *n,int field)
{
    bool present;
    AsterStringView v=dom_control_attr(n,field==SRC?"src":field==DEFAULT_TRACK?"default":fields[field],&present);
    if(field==KIND){
        int i=enum_index(v,kinds,5,true);
        return JS_NewString(ctx,kinds[i>=0?i:present?4:0]);
    }
    if(field==SRC)return script_media_url(ctx,n,v,present,true);
    if(field==DEFAULT_TRACK)return JS_NewBool(ctx,present);
    return JS_NewStringLen(ctx,v.data?v.data:"",v.length);
}
static JSValue element_get(JSContext *ctx,JSValueConst self,int field)
{
    ScriptTrackElement *b=element_receiver(ctx,self);
    return b?element_field(ctx,b->binding.node,field):JS_EXCEPTION;
}
static JSValue element_set(JSContext *ctx,JSValueConst self,JSValueConst value,int field)
{
    ScriptTrackElement *b=element_receiver(ctx,self);
    if(!b)return JS_EXCEPTION;
    AsterNode *n=b->binding.node;AsterStatus st;
    if(field==DEFAULT_TRACK){
        st=JS_ToBool(ctx,value)?aster_node_set_attribute(n,"default","",0):aster_node_remove_attribute(n,"default");
        if(st==ASTER_NOT_FOUND)st=ASTER_OK;
    }else{
        size_t len;const char *v=JS_ToCStringLen(ctx,&len,value);
        if(!v)return JS_EXCEPTION;
        st=aster_node_set_attribute(n,field==SRC?"src":fields[field],v,len);JS_FreeCString(ctx,v);
    }
    return script_status(ctx,st);
}
static JSValue track_field(JSContext *ctx,JSValueConst self,int field)
{
    TextTrack *track=JS_GetOpaque2(ctx,self,track_class);if(!track)return JS_EXCEPTION;
    if(field==MODE)return JS_NewString(ctx,modes[track->mode]);
    if(field==DISPATCH_TYPE)return JS_NewString(ctx,"");
    if(track->authored)return element_field(ctx,script_node(ctx,track->owner),field);
    if(field==KIND)return JS_NewString(ctx,kinds[track->kind]);
    if(field==IDENT)return JS_NewString(ctx,"");
    return JS_DupValue(ctx,field==LABEL?track->label:track->language);
}
static uint32_t list_count(JSContext *ctx,TrackList *list)
{
    AsterNode *n=script_node(ctx,list->media);uint32_t count=list->count;
    for(AsterNode *child=n->first;child;child=child->next)if(child->script_flags & DOM_TRACK_ELEMENT)++count;
    return count;
}
static JSValue length_get(JSContext *ctx,JSValueConst self)
{
    TrackList *list=JS_GetOpaque2(ctx,self,list_class);
    return list?JS_NewUint32(ctx,list_count(ctx,list)):JS_EXCEPTION;
}
static JSValue by_id(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    TrackList *list=JS_GetOpaque2(ctx,self,list_class);
    if(!list)return JS_EXCEPTION;
    if(!argc)return JS_ThrowTypeError(ctx,"Track id required");
    size_t len;const char *id=JS_ToCStringLen(ctx,&len,argv[0]);if(!id)return JS_EXCEPTION;
    AsterNode *media=script_node(ctx,list->media);JSValue value=JS_NULL;
    for(AsterNode *n=media->first;n;n=n->next){
        if(!(n->script_flags & DOM_TRACK_ELEMENT))continue;
        AsterStringView attr=dom_control_attr(n,"id",NULL);
        if(attr.length==len && (!len || !memcmp(attr.data,id,len))){value=child_track(ctx,n);break;}
    }
    if(JS_IsNull(value) && !len && list->count)value=JS_DupValue(ctx,list->added[0]);
    JS_FreeCString(ctx,id);return value;
}
static int indexed(JSContext *ctx,JSPropertyDescriptor *desc,JSValueConst obj,JSAtom prop)
{
    uint32_t i;int index=script_index_atom(ctx,prop,&i);
    if(index<=0)return index;
    TrackList *list=JS_GetOpaque(obj,list_class);if(!list)return 0;
    AsterNode *child=script_node(ctx,list->media)->first;
    for(;child;child=child->next){
        if(!(child->script_flags & DOM_TRACK_ELEMENT))continue;
        if(!i)break;
        --i;
    }
    if(!child && i>=list->count)return 0;
    if(desc){
        JSValue value=child?child_track(ctx,child):JS_DupValue(ctx,list->added[i]);
        if(JS_IsException(value))return -1;
        *desc=(JSPropertyDescriptor){.flags=JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE,.value=value,.getter=JS_UNDEFINED,.setter=JS_UNDEFINED};
    }
    return 1;
}
static int indices(JSContext *ctx,JSPropertyEnum **out,uint32_t *length,JSValueConst obj)
{
    *out=NULL;*length=0;
    TrackList *list=JS_GetOpaque(obj,list_class);
    uint32_t count=list?list_count(ctx,list):0;
    if(!count)return 0;
    JSPropertyEnum *keys=js_malloc(ctx,count*sizeof(*keys));if(!keys)return -1;
    for(uint32_t i=0;i<count;i++){
        keys[i]=(JSPropertyEnum){.is_enumerable=true,.atom=JS_NewAtomUInt32(ctx,i)};
        if(!keys[i].atom){while(i)JS_FreeAtom(ctx,keys[--i].atom);js_free(ctx,keys);return -1;}
    }
    *out=keys;*length=count;return 0;
}
static int define_index(JSContext *ctx,JSValueConst obj,JSAtom prop,JSValueConst val,JSValueConst get,JSValueConst set,int flags)
{
    uint32_t i;int index=script_index_atom(ctx,prop,&i);
    if(index<0)return -1;
    if(index){
        if(flags&JS_PROP_THROW){JS_ThrowTypeError(ctx,"Read-only track index");return -1;}
        return 0;
    }
    return JS_DefineProperty(ctx,obj,prop,val,get,set,flags|JS_PROP_NO_EXOTIC);
}
static int delete_index(JSContext *ctx,JSValueConst obj,JSAtom prop)
{
    int present=indexed(ctx,NULL,obj,prop);return present<0?-1:!present;
}
static JSClassExoticMethods list_exotic={.get_own_property=indexed,.get_own_property_names=indices,
    .define_own_property=define_index,.delete_property=delete_index};

static void unlink_task(AsterScript *s,TrackTask *t)
{
    if(t->next)t->next->prev=t->prev;
    if(t->prev)t->prev->next=t->next;else s->track_tasks=t->next;
}
static void free_task(AsterScript *s,TrackTask *t)
{
    JS_FreeValue(s->context,t->list);JS_FreeValue(s->context,t->track);aster_free(s->owner,t);
}
static void fire_track(Aster *owner,void *opaque)
{
    TrackTask *t=opaque;AsterScript *s=owner->script;
    unlink_task(s,t);
    if(JS_IsNull(t->track))((TrackList *)JS_GetOpaque(t->list,list_class))->change_pending=false;
    script_enter(s);JSContext *ctx=s->context;
    JSValue fn=JS_GetPropertyStr(ctx,s->helpers,"dispatchTrackEvent");
    JSValue args[]={t->list,JS_NewString(ctx,t->type),t->track};
    JSValue result=JS_IsException(fn)||JS_IsException(args[1])?JS_EXCEPTION:JS_Call(ctx,fn,JS_UNDEFINED,3,args);
    if(JS_IsException(result))script_report_exception(s);
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,args[1]);JS_FreeValue(ctx,fn);
    script_leave(s);free_task(s,t);
}
static AsterStatus enqueue(AsterScript *s,JSValueConst list,const char *type,JSValueConst track)
{
    TrackList *state=JS_GetOpaque(list,list_class);bool change=JS_IsNull(track);
    if(change && state->change_pending)return ASTER_OK;
    TrackTask *t=aster_allocate(s->owner,sizeof(*t));if(!t)return ASTER_NOMEM;
    *t=(TrackTask){.list=JS_DupValue(s->context,list),.track=JS_DupValue(s->context,track),.type=type};
    AsterStatus st=aster_timer_start(s->owner,0,0,fire_track,t,&t->timer);
    if(st!=ASTER_OK){free_task(s,t);return st;}
    t->next=s->track_tasks;if(t->next)t->next->prev=t;s->track_tasks=t;
    if(change)state->change_pending=true;
    return ASTER_OK;
}
void script_tracks_close(AsterScript *s)
{
    while(s->track_tasks){
        TrackTask *t=s->track_tasks;aster_timer_cancel(s->owner,t->timer);
        unlink_task(s,t);free_task(s,t);
    }
}
void script_track_membership(void *opaque,AsterNode *media,AsterNode *child,bool removing)
{
    AsterScript *s=opaque;
    if(!s || s->owner->closed || (media->document!=s->document && media->document->binding_owner!=s))return;
    JSContext *ctx=s->context;
    JSValue owner=script_wrap_pending(s,media);
    JSValue list=JS_IsException(owner)?JS_EXCEPTION:media_list(ctx,owner);
    JSValue track=JS_IsException(list)?JS_EXCEPTION:child_track(ctx,child);
    AsterStatus st=JS_IsException(track)?ASTER_NOMEM:enqueue(s,list,removing?"removetrack":"addtrack",track);
    if(st!=ASTER_OK)s->control_error=st;
    JS_FreeValue(ctx,track);JS_FreeValue(ctx,list);JS_FreeValue(ctx,owner);
}
static JSValue mode_set(JSContext *ctx,JSValueConst self,JSValueConst value,int field)
{
    (void)field;TextTrack *track=JS_GetOpaque2(ctx,self,track_class);if(!track)return JS_EXCEPTION;
    size_t len;const char *str=JS_ToCStringLen(ctx,&len,value);if(!str)return JS_EXCEPTION;
    int mode=enum_index((AsterStringView){str,len},modes,3,false);JS_FreeCString(ctx,str);
    if(mode<0 || track->mode==(unsigned)mode)return JS_UNDEFINED;
    AsterNode *owner=script_node(ctx,track->owner);
    AsterNode *media=track->authored?owner->parent:owner;
    if(media && (media->script_flags & DOM_MEDIA_ELEMENT)){
        AsterScript *s=script_context(ctx);JSValue wrapper=script_wrap_pending(s,media);
        JSValue list=JS_IsException(wrapper)?JS_EXCEPTION:media_list(ctx,wrapper);
        JS_FreeValue(ctx,wrapper);
        if(JS_IsException(list))return list;
        AsterStatus st=enqueue(s,list,"change",JS_NULL);JS_FreeValue(ctx,list);
        if(st!=ASTER_OK)return script_status(ctx,st);
    }
    track->mode=(unsigned)mode;return JS_UNDEFINED;
}
static JSValue add_track(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    JSValue obj=media_list(ctx,self);if(JS_IsException(obj))return obj;
    JSValue value=JS_EXCEPTION,label=JS_UNDEFINED,lang=JS_UNDEFINED;
    size_t len;const char *raw=argc?JS_ToCStringLen(ctx,&len,argv[0]):NULL;
    if(!raw){if(!argc)JS_ThrowTypeError(ctx,"Track kind required");goto done;}
    int kind=enum_index((AsterStringView){raw,len},kinds,5,false);JS_FreeCString(ctx,raw);
    if(kind<0){JS_ThrowTypeError(ctx,"Invalid text track kind");goto done;}
    label=argc>1 && !JS_IsUndefined(argv[1])?JS_ToString(ctx,argv[1]):JS_NewString(ctx,"");
    if(JS_IsException(label))goto done;
    lang=argc>2 && !JS_IsUndefined(argv[2])?JS_ToString(ctx,argv[2]):JS_NewString(ctx,"");
    if(JS_IsException(lang))goto done;
    TrackList *list=JS_GetOpaque(obj,list_class);
    if(list->count==list->capacity){
        uint32_t capacity=list->capacity?2*list->capacity:4;
        if(capacity<=list->capacity || SIZE_MAX/capacity<sizeof(JSValue)){JS_ThrowOutOfMemory(ctx);goto done;}
        JSValue *added=js_realloc(ctx,list->added,(size_t)capacity*sizeof(*added));
        if(!added)goto done;
        list->added=added;list->capacity=capacity;
    }
    value=new_track(ctx,self,false,(unsigned)kind,label,lang);
    if(!JS_IsException(value)){
        AsterStatus st=enqueue(script_context(ctx),obj,"addtrack",value);
        if(st==ASTER_OK)list->added[list->count++]=JS_DupValue(ctx,value);
        else {JS_FreeValue(ctx,value);value=script_status(ctx,st);}
    }
done:
    JS_FreeValue(ctx,label);JS_FreeValue(ctx,lang);JS_FreeValue(ctx,obj);return value;
}
static int install_class(JSContext *ctx,JSValueConst global,JSClassID *id,const JSClassDef *def,
                         const JSCFunctionListEntry *props,int count)
{
    JS_NewClassID(id);
    if(script_ensure_class(JS_GetRuntime(ctx),*id,def)<0)return -1;
    JSValue ctor=JS_GetPropertyStr(ctx,global,def->class_name);
    JSValue proto=JS_IsException(ctor)?JS_EXCEPTION:JS_GetPropertyStr(ctx,ctor,"prototype");
    int result=JS_IsException(proto)?-1:JS_SetPropertyFunctionList(ctx,proto,props,count);
    if(result>=0)JS_SetClassProto(ctx,*id,JS_DupValue(ctx,proto));
    JS_FreeValue(ctx,proto);JS_FreeValue(ctx,ctor);return result;
}
#define COUNT(a) (int)(sizeof(a)/sizeof(*(a)))
#define ATTR(name,id) JS_CGETSET_MAGIC_DEF(name,element_get,element_set,id)
int script_tracks_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    JSClassDef ld={.class_name="TextTrackList",.finalizer=list_free,.gc_mark=list_mark,.exotic=&list_exotic};
    JSClassDef td={.class_name="TextTrack",.finalizer=track_free,.gc_mark=track_mark};
    static const JSCFunctionListEntry lp[]={JS_CGETSET_DEF("length",length_get,NULL),JS_CFUNC_DEF("getTrackById",1,by_id)};
    static const JSCFunctionListEntry tp[]={JS_CGETSET_MAGIC_DEF("kind",track_field,NULL,KIND),
        JS_CGETSET_MAGIC_DEF("id",track_field,NULL,IDENT),JS_CGETSET_MAGIC_DEF("label",track_field,NULL,LABEL),
        JS_CGETSET_MAGIC_DEF("language",track_field,NULL,LANG),JS_CGETSET_MAGIC_DEF("mode",track_field,mode_set,MODE),
        JS_CGETSET_MAGIC_DEF("inBandMetadataTrackDispatchType",track_field,NULL,DISPATCH_TYPE)};
    static const JSCFunctionListEntry mp[]={JS_CGETSET_DEF("textTracks",media_list,NULL),JS_CFUNC_DEF("addTextTrack",1,add_track)};
    static const JSCFunctionListEntry ep[]={JS_CGETSET_DEF("track",element_track,NULL),ATTR("kind",KIND),ATTR("label",LABEL),
        ATTR("srclang",LANG),ATTR("src",SRC),ATTR("default",DEFAULT_TRACK)};
    JSValue global=JS_GetGlobalObject(ctx);
    int status=install_class(ctx,global,&list_class,&ld,lp,COUNT(lp));
    if(status>=0)status=install_class(ctx,global,&track_class,&td,tp,COUNT(tp));
    if(status>=0)status=JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_MEDIA],mp,COUNT(mp));
    if(status>=0)status=JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_TRACK],ep,COUNT(ep));
    JS_FreeValue(ctx,global);return status;
}
