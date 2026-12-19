/* Aster | Rendering-step intersection samples and queued Window notifications | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "syntax.h"
#include "intersection_observer_bytecode.inc"
#include <math.h>
#include <stdio.h>

typedef struct Observer Observer;
typedef struct IntersectionWatch {
    struct IntersectionWatch *next,*on_target;
    ScriptNode *target;
    Observer *observer;
    size_t threshold;
    bool intersecting;
} Watch;
typedef struct Sample {
    struct Sample *next;
    JSValue target;
    double time,ratio;
    DomIntersectionGeometry geometry;
} Sample;
struct Observer {
    Observer *next,*pending_next;
    AsterScript *script;
    JSValue self,callback,root,threshold_array;
    DomIntersectionMargin margins[2];
    Watch *targets,*tail;
    Sample *first,*last;
    uint64_t serial;
    size_t threshold_count;
    bool pending;
    double thresholds[];
};
typedef struct IntersectionState {
    Observer *active,*pending,*pending_tail;
    uint64_t serial,generation,task;
    bool dirty;
} State;
static JSClassID observer_class;

static AsterStatus margin(Aster *owner,const char *source,size_t length,DomIntersectionMargin *out)
{
    CssSyntax syntax;
    AsterStatus status=css_tokenize(owner,source,length,false,&syntax);
    if(status!=ASTER_OK)return status;
    double values[4]={0};bool percentages[4]={false};unsigned count=0;
    for(size_t i=0;i<syntax.count;++i){
        const CssToken *t=&syntax.tokens[i];
        if(t->kind==CSS_SPACE || t->kind==CSS_EOF)continue;
        if(count==4){status=ASTER_INVALID;break;}
        double scale=1;
        if(t->kind==CSS_PERCENTAGE)percentages[count]=true;
        else if(t->kind==CSS_DIMENSION){
            if(css_equal(&syntax,t->text,"px",true))scale=1;
            else if(css_equal(&syntax,t->text,"in",true))scale=96;
            else if(css_equal(&syntax,t->text,"cm",true))scale=96/2.54;
            else if(css_equal(&syntax,t->text,"mm",true))scale=96/25.4;
            else if(css_equal(&syntax,t->text,"q",true))scale=96/101.6;
            else if(css_equal(&syntax,t->text,"pt",true))scale=96/72.;
            else if(css_equal(&syntax,t->text,"pc",true))scale=16;
            else{status=ASTER_INVALID;break;}
        }else{status=ASTER_INVALID;break;}
        values[count++]=t->kind==CSS_PERCENTAGE?t->number:trunc(t->number*scale);
    }
    css_syntax_destroy(&syntax);
    if(status!=ASTER_OK)return status;
    for(unsigned i=0;i<4;++i){
        unsigned k=i<count?i:i==3 && count>=2?1:0;
        out->side[i]=values[k];
        if(percentages[k])out->percentages|=1u<<i;
    }
    return ASTER_OK;
}
static void remove_watch(Watch *w)
{
    Observer *o=w->observer;
    Watch **link=&w->target->intersection_watches;
    while(*link!=w)link=&(*link)->on_target;
    *link=w->on_target;
    Watch *previous=NULL;link=&o->targets;
    while(*link!=w){previous=*link;link=&(*link)->next;}
    *link=w->next;
    if(o->tail==w)o->tail=previous;
    if(!o->targets){
        Observer **slot=&o->script->intersection->active;
        while(*slot!=o)slot=&(*slot)->next;
        *slot=o->next;o->next=NULL;
    }
    aster_free(o->script->owner,w);
    JS_FreeValueRT(o->script->runtime,o->self);
}
void script_intersection_node_free(ScriptNode *node)
{ while(node->intersection_watches)remove_watch(node->intersection_watches); }
void script_intersection_node_mark(JSRuntime *rt,ScriptNode *node,JS_MarkFunc *mark)
{
    for(Watch *w=node->intersection_watches;w;w=w->on_target)JS_MarkValue(rt,w->observer->self,mark);
}
static void clear_samples(Observer *o)
{
    while(o->first){
        Sample *s=o->first;o->first=s->next;
        JS_FreeValueRT(o->script->runtime,s->target);aster_free(o->script->owner,s);
    }
    o->last=NULL;
}
static void finalize(JSRuntime *rt,JSValue obj)
{
    Observer *o=JS_GetOpaque(obj,observer_class);
    if(!o)return;
    while(o->targets)remove_watch(o->targets);
    clear_samples(o);
    JS_FreeValueRT(rt,o->callback);JS_FreeValueRT(rt,o->root);JS_FreeValueRT(rt,o->threshold_array);
    aster_free(o->script->owner,o);
}
static void trace(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark)
{
    Observer *o=JS_GetOpaque(obj,observer_class);
    if(!o)return;
    JS_MarkValue(rt,o->callback,mark);JS_MarkValue(rt,o->root,mark);JS_MarkValue(rt,o->threshold_array,mark);
    for(Sample *s=o->first;s;s=s->next)JS_MarkValue(rt,s->target,mark);
}
static JSValue create(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    AsterScript *s=script_context(ctx);
    if(argc<6 || !JS_IsFunction(ctx,argv[1]))return JS_ThrowTypeError(ctx,"Intersection callback required");
    if(!JS_IsNull(argv[2])){
        AsterNode *root=script_node(ctx,argv[2]);
        if(!root)return JS_EXCEPTION;
        if(root->type!=ASTER_NODE_ELEMENT && root->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Invalid intersection root");
    }
    DomIntersectionMargin margins[2]={0};
    for(unsigned i=0;i<2;++i){
        size_t n;const char *str=JS_ToCStringLen(ctx,&n,argv[3+i]);
        if(!str)return JS_EXCEPTION;
        AsterStatus status=margin(s->owner,str,n,&margins[i]);JS_FreeCString(ctx,str);
        if(status!=ASTER_OK)return status==ASTER_INVALID?script_dom_error(ctx,"SyntaxError","Invalid intersection margin"):script_status(ctx,status);
    }
    JSValue length=JS_GetPropertyStr(ctx,argv[5],"length");
    uint32_t count;
    int rc=JS_ToUint32(ctx,&count,length);JS_FreeValue(ctx,length);
    if(rc<0)return JS_EXCEPTION;
    if(!count || (SIZE_MAX-sizeof(Observer))/count<sizeof(double))return JS_ThrowOutOfMemory(ctx);
    if(!s->intersection){
        State *state=aster_allocate(s->owner,sizeof(*state));if(!state)return JS_ThrowOutOfMemory(ctx);
        *state=(State){0};s->intersection=state;
    }
    JSValue obj=JS_NewObjectProtoClass(ctx,argv[0],observer_class);
    if(JS_IsException(obj))return obj;
    Observer *o=aster_allocate(s->owner,sizeof(*o)+count*sizeof(double));
    if(!o){JS_FreeValue(ctx,obj);return JS_ThrowOutOfMemory(ctx);}
    *o=(Observer){.script=s,.self=obj,.callback=JS_DupValue(ctx,argv[1]),.root=JS_DupValue(ctx,argv[2]),
        .threshold_array=JS_DupValue(ctx,argv[5]),.margins={margins[0],margins[1]},.threshold_count=count,.serial=++s->intersection->serial};
    JS_SetOpaque(obj,o);
    for(uint32_t i=0;i<count;++i){
        JSValue v=JS_GetPropertyUint32(ctx,argv[5],i);
        rc=JS_ToFloat64(ctx,&o->thresholds[i],v);JS_FreeValue(ctx,v);
        if(rc<0){JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    }
    return obj;
}
enum {ROOT,ROOT_MARGIN,SCROLL_MARGIN,THRESHOLDS,OBSERVE,UNOBSERVE,DISCONNECT,RECORDS};
static JSValue records(JSContext *ctx,Observer *o)
{
    JSValue array=JS_NewArray(ctx);if(JS_IsException(array))return array;
    uint32_t index=0;
    for(Sample *s=o->first;s;s=s->next){
        DomIntersectionGeometry *g=&s->geometry;
        JSValue args[16]={JS_NewFloat64(ctx,s->time),s->target,JS_NewBool(ctx,g->intersecting),JS_NewFloat64(ctx,s->ratio)};
        const AsterRect rects[]={g->root,g->target,g->intersection};
        for(size_t i=0;i<3;++i){
            const AsterRect *r=&rects[i];JSValue *p=args+4+i*4;
            p[0]=JS_NewFloat64(ctx,r->x);p[1]=JS_NewFloat64(ctx,r->y);
            p[2]=JS_NewFloat64(ctx,r->width);p[3]=JS_NewFloat64(ctx,r->height);
        }
        JSValue entry=JS_Call(ctx,o->script->intersection_entry,JS_UNDEFINED,16,args);
        if(JS_IsException(entry) || JS_DefinePropertyValueUint32(ctx,array,index++,entry,JS_PROP_C_W_E)<0){
            JS_FreeValue(ctx,array);return JS_EXCEPTION;
        }
    }
    clear_samples(o);return array;
}
static JSValue serialize_margin(JSContext *ctx,const DomIntersectionMargin *m)
{
    char buf[256];size_t used=0;
    for(unsigned i=0;i<4;++i){
        JSValue number=JS_NewFloat64(ctx,m->side[i]);
        const char *s=JS_ToCString(ctx,number);if(!s)return JS_EXCEPTION;
        int n=snprintf(buf+used,sizeof(buf)-used,"%s%s%s",i?" ":"",s,m->percentages&(1u<<i)?"%":"px");
        JS_FreeCString(ctx,s);if(n<0 || (size_t)n>=sizeof(buf)-used)return JS_ThrowRangeError(ctx,"Invalid margin");
        used+=(size_t)n;
    }
    return JS_NewStringLen(ctx,buf,used);
}
static JSValue operation(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    (void)self;
    Observer *o=JS_GetOpaque2(ctx,argc?argv[0]:JS_UNDEFINED,observer_class);if(!o)return JS_EXCEPTION;
    if(op==ROOT)return JS_DupValue(ctx,o->root);
    if(op==THRESHOLDS)return JS_DupValue(ctx,o->threshold_array);
    if(op==ROOT_MARGIN || op==SCROLL_MARGIN)return serialize_margin(ctx,&o->margins[op==SCROLL_MARGIN]);
    if(op==RECORDS)return records(ctx,o);
    if(op==DISCONNECT){while(o->targets)remove_watch(o->targets);return JS_UNDEFINED;}
    ScriptNode *b=script_binding2(ctx,argc>1?argv[1]:JS_UNDEFINED);
    if(!b)return JS_EXCEPTION;
    if(b->node->type!=ASTER_NODE_ELEMENT)return JS_ThrowTypeError(ctx,"Expected an Element");
    for(Watch *w=o->targets;w;w=w->next)if(w->target==b){
        if(op==UNOBSERVE)remove_watch(w);
        return JS_UNDEFINED;
    }
    if(op==UNOBSERVE)return JS_UNDEFINED;
    Watch *w=aster_allocate(o->script->owner,sizeof(*w));if(!w)return JS_ThrowOutOfMemory(ctx);
    State *state=o->script->intersection;
    if(!o->targets){
        Observer **slot=&state->active;while(*slot && (*slot)->serial<o->serial)slot=&(*slot)->next;
        o->next=*slot;*slot=o;
    }
    *w=(Watch){.observer=o,.target=b,.threshold=SIZE_MAX,.on_target=b->intersection_watches};
    JS_DupValue(ctx,o->self);b->intersection_watches=w;
    if(o->tail)o->tail->next=w;else o->targets=w;
    o->tail=w;state->dirty=true;o->script->owner->render_requested=true;aster_wake(o->script->owner);
    return JS_UNDEFINED;
}
static void notify(Aster *owner,void *opaque)
{
    AsterScript *s=opaque;State *state=s->intersection;
    state->task=0;
    Observer *batch=state->pending;state->pending=state->pending_tail=NULL;
    while(batch){
        Observer *o=batch;batch=o->pending_next;o->pending_next=NULL;o->pending=false;
        if(o->first && !owner->closed){
            script_enter(s);
            JSValue list=records(s->context,o);
            JSValue args[]={list,o->self};
            JSValue result=JS_IsException(list)?JS_EXCEPTION:JS_Call(s->context,o->callback,o->self,2,args);
            if(JS_IsException(result)){
                if(JS_IsException(list))script_report_exception(s);
                else script_report_uncaught(s,NULL,false);
            }
            JS_FreeValue(s->context,result);JS_FreeValue(s->context,list);script_leave(s);
            if(!owner->closed)(void)aster_script_checkpoint(s);
        }
        JS_FreeValue(s->context,o->self);
    }
}
static AsterStatus queue(Observer *o,Watch *w,const DomIntersectionGeometry *geometry,double ratio,double time)
{
    AsterScript *s=o->script;
    Sample *record=aster_allocate(s->owner,sizeof(*record));if(!record)return ASTER_NOMEM;
    *record=(Sample){.geometry=*geometry,.time=time,.ratio=ratio,.target=JS_DupValue(s->context,w->target->weak)};
    State *state=s->intersection;
    if(!state->task){
        AsterStatus status=aster_timer_start(s->owner,0,0,notify,s,&state->task);
        if(status!=ASTER_OK){
            JS_FreeValue(s->context,record->target);aster_free(s->owner,record);return status;
        }
    }
    if(o->last)o->last->next=record;else o->first=record;
    o->last=record;
    if(!o->pending){
        o->pending=true;JS_DupValue(s->context,o->self);
        if(state->pending_tail)state->pending_tail->pending_next=o;else state->pending=o;
        state->pending_tail=o;
    }
    return ASTER_OK;
}
bool script_intersection_due(AsterScript *s)
{
    State *state=s->intersection;AsterDocument *d=s->document;
    return state && state->active && d->view_intersection &&
        (state->dirty || state->generation!=d->intersection_generation);
}
AsterStatus script_intersection_update(AsterScript *s)
{
    if(!script_intersection_due(s))return ASTER_OK;
    AsterDocument *d=s->document;State *state=s->intersection;
    uint64_t ns=aster_render_now_ns(s->owner);
    double time=ns>=s->time_origin?(double)(ns-s->time_origin)/1000000.:0;
    for(Observer *o=state->active;o;o=o->next){
        ScriptNode *b=script_binding(s,o->root);
        for(Watch *w=o->targets;w;w=w->next){
            DomIntersectionGeometry geometry;
            AsterStatus status=d->view_intersection(d->view,b?b->node:NULL,w->target->node,&o->margins[0],&o->margins[1],&geometry);
            if(status!=ASTER_OK)return status;
            double area=geometry.target.width*geometry.target.height;
            double ratio=area?fmin(1,geometry.intersection.width*geometry.intersection.height/area):(double)geometry.intersecting;
            size_t low=0,high=o->threshold_count;
            while(low<high){
                size_t mid=low+(high-low)/2;
                if(o->thresholds[mid]>ratio)high=mid;else low=mid+1;
            }
            geometry.intersecting=geometry.intersecting && low!=0;
            if(low==w->threshold && geometry.intersecting==w->intersecting)continue;
            status=queue(o,w,&geometry,ratio,time);
            if(status!=ASTER_OK)return status;
            w->threshold=low;w->intersecting=geometry.intersecting;
        }
    }
    state->generation=d->intersection_generation;state->dirty=false;return ASTER_OK;
}
void script_intersection_close(AsterScript *s)
{
    State *state=s->intersection;
    if(state){
        if(state->task)aster_timer_cancel(s->owner,state->task);
        while(state->active)remove_watch(state->active->targets);
        while(state->pending){
            Observer *o=state->pending;state->pending=o->pending_next;o->pending=false;clear_samples(o);
            JS_FreeValue(s->context,o->self);
        }
        aster_free(s->owner,state);s->intersection=NULL;
    }
    JS_FreeValue(s->context,s->intersection_entry);s->intersection_entry=JS_UNDEFINED;
}
int script_intersection_init(AsterScript *s)
{
    JS_NewClassID(&observer_class);
    JSClassDef cls={.class_name="IntersectionObserver",.gc_mark=trace,.finalizer=finalize};
    if(script_ensure_class(s->runtime,observer_class,&cls)<0)return -1;
    static const JSCFunctionListEntry ops[]={
        JS_CFUNC_DEF("create",6,create),JS_CFUNC_MAGIC_DEF("root",1,operation,ROOT),
        JS_CFUNC_MAGIC_DEF("rootMargin",1,operation,ROOT_MARGIN),JS_CFUNC_MAGIC_DEF("scrollMargin",1,operation,SCROLL_MARGIN),
        JS_CFUNC_MAGIC_DEF("thresholds",1,operation,THRESHOLDS),JS_CFUNC_MAGIC_DEF("observe",2,operation,OBSERVE),
        JS_CFUNC_MAGIC_DEF("unobserve",2,operation,UNOBSERVE),JS_CFUNC_MAGIC_DEF("disconnect",1,operation,DISCONNECT),
        JS_CFUNC_MAGIC_DEF("takeRecords",1,operation,RECORDS)};
    JSContext *ctx=s->context;JSValue api=JS_NewObject(ctx);
    if(JS_IsException(api))return -1;
    bool ok=JS_SetPropertyFunctionList(ctx,api,ops,sizeof(ops)/sizeof(*ops))>=0;
    JSValue init=ok?script_eval_builtin(ctx,intersection_observer_bytecode,sizeof(intersection_observer_bytecode)):JS_EXCEPTION;
    s->intersection_entry=JS_IsException(init)?JS_EXCEPTION:JS_Call(ctx,init,JS_UNDEFINED,1,&api);
    JS_FreeValue(ctx,init);JS_FreeValue(ctx,api);return JS_IsFunction(ctx,s->intersection_entry)?0:-1;
}
