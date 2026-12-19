/* Aster | Live CSS media queries for the Window event loop | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "document_style.h"
#include "media.h"

typedef struct ScriptMediaQuery {
    struct ScriptMediaQuery *next;
    CssSyntax syntax;
    JSValue text, target;
    uint64_t order;
    bool last;
} MediaQuery;
static JSClassID media_class;
static void finalize(JSRuntime *rt,JSValue object)
{
    MediaQuery *q=JS_GetOpaque(object,media_class);
    if(q){css_syntax_destroy(&q->syntax);JS_FreeValueRT(rt,q->text);js_free_rt(rt,q);}
}
int script_media_init(AsterScript *s)
{
    JS_NewClassID(&media_class);
    JSClassDef def={.class_name="MediaQuery",.finalizer=finalize};
    return script_ensure_class(s->runtime,media_class,&def);
}
static JSValue make(AsterScript *s,JSValueConst value)
{
    JSContext *ctx=s->context;
    size_t length;const char *text=JS_ToCStringLen(ctx,&length,value);
    if(!text)return JS_EXCEPTION;
    MediaQuery *q=js_mallocz(ctx,sizeof(*q));
    if(!q){JS_FreeCString(ctx,text);return JS_EXCEPTION;}
    AsterStatus st=css_tokenize(s->owner,text,length,false,&q->syntax);
    JS_FreeCString(ctx,text);
    HtmlBuffer media={0};
    if(st==ASTER_OK)st=css_media_text(s->owner,&q->syntax,(CssRange){0,(uint32_t)q->syntax.count-1},&media);
    q->text=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&media),media.length):JS_UNDEFINED;
    html_buffer_free(s->owner,&media);
    JSValue object=st!=ASTER_OK?script_status(ctx,st):
        JS_IsException(q->text)?JS_EXCEPTION:JS_NewObjectClass(ctx,media_class);
    if(JS_IsException(object)){
        css_syntax_destroy(&q->syntax);JS_FreeValue(ctx,q->text);js_free(ctx,q);return object;
    }
    q->target=JS_UNDEFINED;q->order=++s->media_serial;
    q->last=css_document_media_matches(s->document,&q->syntax);
    JS_SetOpaque(object,q);return object;
}
JSValue script_media_access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);int32_t op;
    if(argc<2 || JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    if(op==0)return make(s,argv[1]);
    MediaQuery *q=JS_GetOpaque2(ctx,argv[1],media_class);if(!q)return JS_EXCEPTION;
    if(op==1)return JS_DupValue(ctx,q->text);
    if(op==2)return JS_NewBool(ctx,css_document_media_matches(s->document,&q->syntax));
    if(op!=3 || argc!=3)return JS_ThrowTypeError(ctx,"Invalid MediaQueryList operation");
    bool active=!JS_IsNull(argv[2]);
    if(active==!JS_IsUndefined(q->target))return JS_UNDEFINED;
    MediaQuery **slot=&s->media_list;
    while(*slot && (*slot)->order<q->order)slot=&(*slot)->next;
    if(active){
        q->last=css_document_media_matches(s->document,&q->syntax);
        q->target=JS_DupValue(ctx,argv[2]);q->next=*slot;*slot=q;
    }else{
        *slot=q->next;q->next=NULL;JSValue target=q->target;q->target=JS_UNDEFINED;JS_FreeValue(ctx,target);
    }
    return JS_UNDEFINED;
}
typedef struct { MediaQuery *query;JSValue args[3]; } MediaChange;
AsterStatus script_media_tick(AsterScript *s)
{
    uint64_t version=css_document_environment_revision(s->document->style);
    if(!s->media_list || version==s->media_generation)return ASTER_OK;
    JSContext *ctx=s->context;size_t count=0,capacity=0;
    MediaChange *changes=NULL;
    for(MediaQuery *q=s->media_list;q;q=q->next){
        bool match=css_document_media_matches(s->document,&q->syntax);
        if(match==q->last)continue;
        if(count==capacity){
            if(capacity>SIZE_MAX/2/sizeof(*changes))goto no_memory;
            size_t next=capacity?capacity*2:4;
            MediaChange *larger=aster_reallocate(s->owner,changes,next*sizeof(*changes));
            if(!larger)goto no_memory;
            changes=larger;capacity=next;
        }
        changes[count++]=(MediaChange){q,{JS_DupValue(ctx,q->target),JS_DupValue(ctx,q->text),JS_NewBool(ctx,match)}};
    }
    /* Commit a single environment snapshot before listeners can change the
     * viewport or remove another listener. Dispatch consults live listeners. */
    for(size_t i=0;i<count;++i)changes[i].query->last=JS_ToBool(ctx,changes[i].args[2]);
    s->media_generation=version;
    for(size_t i=0;i<count;++i){
        if(!s->owner->closed){
            script_enter(s);
            JSValue result=JS_Call(ctx,s->media_notify,JS_UNDEFINED,3,changes[i].args);
            if(JS_IsException(result))script_report_exception(s);
            JS_FreeValue(ctx,result);script_leave(s);
        }
        JS_FreeValue(ctx,changes[i].args[0]);JS_FreeValue(ctx,changes[i].args[1]);
    }
    aster_free(s->owner,changes);return ASTER_OK;
no_memory:
    for(size_t i=0;i<count;++i){JS_FreeValue(ctx,changes[i].args[0]);JS_FreeValue(ctx,changes[i].args[1]);}
    aster_free(s->owner,changes);return ASTER_NOMEM;
}
void script_media_close(AsterScript *s)
{
    while(s->media_list){
        MediaQuery *q=s->media_list;s->media_list=q->next;q->next=NULL;
        JSValue target=q->target;q->target=JS_UNDEFINED;JS_FreeValue(s->context,target);
    }
    JS_FreeValue(s->context,s->media_notify);s->media_notify=JS_UNDEFINED;
}
