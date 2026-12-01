/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "ui_bytecode.inc"

typedef struct ScriptWidget {
    DomWidget widget;
    struct ScriptWidget *next,*ready_next;
    AsterScript *script;
    JSValue resolve;
    uint32_t id;
} ScriptWidget;

static void ready(DomWidget *w)
{
    ScriptWidget *r=(ScriptWidget *)w;AsterScript *s=r->script;
    if (s->closing) return;
    if (s->widgets_tail) s->widgets_tail->ready_next=r;else s->widgets_ready=r;
    s->widgets_tail=r;
}
static void release(AsterScript *s,ScriptWidget *r)
{
    html_buffer_free(s->owner,&r->widget.title);
    html_buffer_free(s->owner,&r->widget.message);
    html_buffer_free(s->owner,&r->widget.value);
    html_buffer_free(s->owner,&r->widget.preedit);
    JS_FreeValue(s->context,r->resolve);
}
static JSValue result(JSContext *ctx,const DomWidget *w)
{
    if (w->kind==UI_ALERT) return JS_UNDEFINED;
    if (w->kind==UI_CONFIRM) return JS_NewBool(ctx,w->accepted);
    if (w->kind==UI_PROMPT) return w->accepted?JS_NewStringLen(ctx,html_string(&w->value),w->value.length):JS_NULL;
    return JS_NewString(ctx,w->accepted?"closed":"cancelled");
}
static int string_arg(AsterScript *s,int argc,JSValueConst *argv,int index,HtmlBuffer *buffer)
{
    if (argc<=index || JS_IsUndefined(argv[index])) return 0;
    size_t length;const char *str=JS_ToCStringLen(s->context,&length,argv[index]);if (!str) return -1;
    bool ok=!length || html_buffer_append(s->owner,buffer,str,length);JS_FreeCString(s->context,str);
    if (!ok) JS_ThrowOutOfMemory(s->context);
    return ok?0:-1;
}
static AsterStatus invoke(AsterScript *s,UiAction action,DomWidget *w)
{
    if (s->owner->closed && action!=UI_REMOVE) return ASTER_CLOSED;
    if (s->document->view_widget) return s->document->view_widget(s->document->view,action,w);
    w->done=true;if (w->finished) w->finished(w);return ASTER_OK;
}
static JSValue simple(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int kind)
{
    (void)self;AsterScript *s=script_context(ctx);
    ScriptWidget r={.widget={.kind=(UiKind)kind,.synchronous=true},.resolve=JS_UNDEFINED};
    JSValue answer=JS_EXCEPTION;
    if (string_arg(s,argc,argv,0,&r.widget.message)==0 &&
        (kind!=UI_PROMPT || string_arg(s,argc,argv,1,&r.widget.value)==0)) {
        uint64_t start=aster_now_ns(s->owner);
        s->waiting_dialog=true;AsterStatus status=invoke(s,UI_OPEN,&r.widget);s->waiting_dialog=false;
        uint64_t elapsed=aster_now_ns(s->owner)-start;
        s->deadline=elapsed>UINT64_MAX-s->deadline?UINT64_MAX:s->deadline+elapsed;
        answer=status==ASTER_OK?result(ctx,&r.widget):script_status(ctx,status);
    }
    release(s,&r);return answer;
}
static ScriptWidget *lookup(AsterScript *s,uint32_t id)
{
    for (ScriptWidget *r=s->widgets;r;r=r->next) if (r->id==id) return r;
    return NULL;
}
static JSValue change(AsterScript *s,int op,int argc,JSValueConst *argv)
{
    JSContext *ctx=s->context;uint32_t id;
    if (argc<3 || JS_ToUint32(ctx,&id,argv[1])<0) return JS_EXCEPTION;
    HtmlBuffer text={0};double fraction=-1;
    if (op==5 && (argc<4 || JS_ToFloat64(ctx,&fraction,argv[3])<0 || string_arg(s,argc,argv,2,&text)<0)) return JS_EXCEPTION;
    ScriptWidget *r=lookup(s,id);
    if (!r || r->widget.done) { html_buffer_free(s->owner,&text);return JS_FALSE; }
    if (op==6) r->widget.accepted=!JS_ToBool(ctx,argv[2]);
    else {
        if (!JS_IsUndefined(argv[2])) { html_buffer_free(s->owner,&r->widget.message);r->widget.message=text; }
        r->widget.fraction=fraction;
    }
    AsterStatus status=invoke(s,op==6?UI_REMOVE:UI_UPDATE,&r->widget);
    return status==ASTER_OK?JS_TRUE:script_status(ctx,status);
}
static JSValue service(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);int32_t op;
    if (!argc || JS_ToInt32(ctx,&op,argv[0])<0) return JS_EXCEPTION;
    if (op==5 || op==6) return change(s,op,argc,argv);
    if (op<UI_ALERT || op>UI_PROGRESS || (argc!=7 && argc!=10) || !JS_IsFunction(ctx,argv[6])) return JS_ThrowTypeError(ctx,"Invalid UI request");
    ScriptWidget *r=aster_allocate(s->owner,sizeof(*r));if (!r) return JS_ThrowOutOfMemory(ctx);
    *r=(ScriptWidget){.script=s,.resolve=JS_DupValue(ctx,argv[6]),.widget={.finished=ready,.kind=(UiKind)op,.cancellable=JS_ToBool(ctx,argv[4])}};
    double ms;int32_t tone=0;JSValue value=JS_EXCEPTION;
    if (string_arg(s,argc,argv,1,&r->widget.message)<0 || string_arg(s,argc,argv,2,&r->widget.value)<0 ||
        JS_ToFloat64(ctx,&r->widget.fraction,argv[3])<0 || JS_ToFloat64(ctx,&ms,argv[5])<0) goto fail;
    if (argc==10) {
        if (string_arg(s,argc,argv,7,&r->widget.title)<0 || JS_ToInt32(ctx,&tone,argv[8])<0) goto fail;
        if (tone>=UI_TONE_NONE && tone<=UI_TONE_ERROR) r->widget.tone=(UiTone)tone;
        r->widget.closable=JS_ToBool(ctx,argv[9]);
    }
    if (ms>0) {
        uint64_t now=aster_now_ns(s->owner),delta=(uint64_t)(ms*1000000);
        r->widget.expires=UINT64_MAX-now<delta?UINT64_MAX:now+delta;
    }
    do { r->id=++s->widget_serial; } while (!r->id || lookup(s,r->id));
    AsterStatus status=invoke(s,UI_OPEN,&r->widget);
    if (status!=ASTER_OK) {value=script_status(ctx,status);goto fail;}
    r->next=s->widgets;s->widgets=r;
    return JS_NewUint32(ctx,r->id);
fail:
    release(s,r);aster_free(s->owner,r);return value;
}
static JSValue get_ui(JSContext *ctx,JSValueConst self)
{
    (void)self;AsterScript *s=script_context(ctx);
    if (JS_IsUndefined(s->ui_api)) {
        JSValue init=script_eval_builtin(ctx,ui_bytecode,sizeof(ui_bytecode));
        if (JS_IsException(init)) return init;
        JSValue fn=JS_NewCFunction(ctx,service,"uiService",1);
        JSValue api=JS_IsException(fn)?JS_EXCEPTION:JS_Call(ctx,init,JS_UNDEFINED,1,&fn);
        JS_FreeValue(ctx,init);JS_FreeValue(ctx,fn);if (JS_IsException(api)) return api;
        s->ui_api=api;
    }
    return JS_DupValue(ctx,s->ui_api);
}
int script_widgets_init(AsterScript *s)
{
    JSContext *ctx=s->context;JSValue global=JS_GetGlobalObject(ctx);
    static const JSCFunctionListEntry dialogs[]={JS_CFUNC_MAGIC_DEF("alert",0,simple,UI_ALERT),
        JS_CFUNC_MAGIC_DEF("confirm",0,simple,UI_CONFIRM),JS_CFUNC_MAGIC_DEF("prompt",0,simple,UI_PROMPT)};
    int err=JS_SetPropertyFunctionList(ctx,global,dialogs,3);
    JSValue root=err<0?JS_EXCEPTION:JS_GetPropertyStr(ctx,global,"aster");
    if (JS_IsUndefined(root)) {
        root=JS_NewObject(ctx);
        if (!JS_IsException(root)) err=JS_DefinePropertyValueStr(ctx,global,"aster",JS_DupValue(ctx,root),JS_PROP_ENUMERABLE);
    }
    JSCFunctionListEntry ui[]={JS_CGETSET_DEF("ui",get_ui,NULL)};ui[0].prop_flags=JS_PROP_ENUMERABLE;
    if (JS_IsException(root)) err=-1;
    if (err>=0) err=JS_SetPropertyFunctionList(ctx,root,ui,1);
    if (err>=0) err=script_fps_init(s,root);
    if (err>=0) err=JS_PreventExtensions(ctx,root);
    JS_FreeValue(ctx,root);JS_FreeValue(ctx,global);return err<0?-1:0;
}
AsterStatus script_widgets_checkpoint(AsterScript *s)
{
    while (s->widgets_ready) {
        ScriptWidget *r=s->widgets_ready;
        JSValue value=result(s->context,&r->widget);
        if (JS_IsException(value)) return ASTER_NOMEM;
        s->widgets_ready=r->ready_next;if (!s->widgets_ready) s->widgets_tail=NULL;
        ScriptWidget **slot=&s->widgets;while (*slot!=r) slot=&(*slot)->next;
        *slot=r->next;
        script_enter(s);
        JSValue settled=JS_Call(s->context,r->resolve,JS_UNDEFINED,1,&value);
        script_leave(s);JS_FreeValue(s->context,value);
        bool failed=JS_IsException(settled);JS_FreeValue(s->context,settled);
        release(s,r);aster_free(s->owner,r);if (failed) return ASTER_NOMEM;
    }
    return ASTER_OK;
}
void script_widgets_destroy(AsterScript *s)
{
    while (s->widgets) {
        ScriptWidget *r=s->widgets;s->widgets=r->next;
        if (!r->widget.done) (void)invoke(s,UI_REMOVE,&r->widget);
        release(s,r);aster_free(s->owner,r);
    }
    s->widgets_ready=s->widgets_tail=NULL;
    JS_FreeValue(s->context,s->ui_api);s->ui_api=JS_UNDEFINED;
}
