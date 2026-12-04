/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
struct ScriptScrollRequest {
    struct ScriptScrollRequest *next;
    AsterScript *script;
    JSValue resolve,result;
    size_t pending;
    bool ready,immediate,interrupted,abandoned;
};
static void release(ScriptScrollRequest *r)
{
    AsterScript *s=r->script;JS_FreeValue(s->context,r->resolve);JS_FreeValue(s->context,r->result);aster_free(s->owner,r);
}
static void unlink_request(AsterScript *s,ScriptScrollRequest *r)
{
    ScriptScrollRequest **link=&s->scroll_requests;while (*link!=r) link=&(*link)->next;
    *link=r->next;r->next=NULL;
}
static void retain(void *opaque)
{
    ScriptScrollRequest *r=opaque;
    ++r->pending;
}
static void finished(void *opaque,bool interrupted,bool immediate)
{
    ScriptScrollRequest *r=opaque;AsterScript *s=r->script;
    r->interrupted|=interrupted;
    r->immediate&=immediate;
    if(--r->pending)return;
    unlink_request(s,r);
    if(r->abandoned){release(r);return;}
    r->ready=true;
    if(r->immediate)return;
    if(s->scroll_ready_tail)s->scroll_ready_tail->next=r;else s->scroll_ready=r;
    s->scroll_ready_tail=r;
}
static AsterStatus settle(ScriptScrollRequest *r)
{
    AsterScript *s=r->script;JSContext *ctx=s->context;uint64_t failures=s->owner->memory.allocation_failures;
    /* The ordinary result object and its own data property were reserved before
     * changing the native state. Resolution may execute an author-defined then
     * getter, so this is only called outside view mutation/iteration. */
    if(JS_SetPropertyStr(ctx,r->result,"interrupted",JS_NewBool(ctx,r->interrupted))<0)return ASTER_NOMEM;
    JSValue result=JS_Call(ctx,r->resolve,JS_UNDEFINED,1,&r->result);
    AsterStatus status=JS_IsException(result)?(s->owner->memory.allocation_failures!=failures?ASTER_NOMEM:ASTER_INVALID):ASTER_OK;
    JS_FreeValue(ctx,result);return s->owner->closed?ASTER_CLOSED:status;
}
JSValue script_scroll(AsterScript *s,AsterDocument *d,AsterNode *node,double x,double y,unsigned behavior,const DomScrollIntoOptions *into,JSValueConst resolve)
{
    JSContext *ctx=s->context;if(!JS_IsFunction(ctx,resolve))return JS_ThrowTypeError(ctx,"Scroll resolver required");
    ScriptScrollRequest *r=aster_allocate(s->owner,sizeof(*r));if(!r)return JS_ThrowOutOfMemory(ctx);
    *r=(ScriptScrollRequest){.pending=1,.immediate=true,.script=s,.resolve=JS_DupValue(ctx,resolve),.result=JS_NewObject(ctx)};
    if(JS_IsException(r->result) || JS_DefinePropertyValueStr(ctx,r->result,"interrupted",JS_FALSE,JS_PROP_C_W_E)<0){release(r);return JS_EXCEPTION;}
    r->next=s->scroll_requests;s->scroll_requests=r;
    DomScrollCompletion completion={finished,r,retain};
    AsterStatus status=ASTER_OK;
    if(d->view_scroll){
        if(!into)retain(r);
        status=d->view_scroll(d->view,node,x,y,behavior,into,completion);
        if(status!=ASTER_OK && !into)finished(r,false,true);
    }
    /* Hold one reference during submission, including across synchronous
     * no-ops. Already scheduled inner motions may outlive a later failure. */
    r->abandoned=status!=ASTER_OK;
    finished(r,false,true);
    if(status!=ASTER_OK)return script_status(ctx,status);
    if(r->ready && r->immediate){status=settle(r);release(r);if(status!=ASTER_OK)return JS_HasException(ctx)?JS_EXCEPTION:script_status(ctx,status);}
    return JS_UNDEFINED;
}
AsterStatus script_scroll_checkpoint(AsterScript *s)
{
    if(s->settling_scroll || !s->scroll_ready)return ASTER_OK;
    if(s->owner->closed)return ASTER_CLOSED;
    s->settling_scroll=true;script_enter(s);
    ScriptScrollRequest *list=s->scroll_ready,*tail=s->scroll_ready_tail;s->scroll_ready=s->scroll_ready_tail=NULL;
    AsterStatus status=ASTER_OK;
    while(list){
        ScriptScrollRequest *r=list;
        status=settle(r);
        if(status!=ASTER_OK){
            tail->next=s->scroll_ready;s->scroll_ready=list;if(!s->scroll_ready_tail)s->scroll_ready_tail=tail;
            if(JS_HasException(s->context))script_report_exception(s);
            break;
        }
        list=r->next;release(r);
    }
    script_leave(s);s->settling_scroll=false;return status;
}
void script_scroll_destroy(AsterScript *s)
{
    if(s->document->view_forget_scroll_requests)s->document->view_forget_scroll_requests(s->document->view);
    while(s->scroll_requests){ScriptScrollRequest *r=s->scroll_requests;s->scroll_requests=r->next;release(r);}
    while(s->scroll_ready){ScriptScrollRequest *r=s->scroll_ready;s->scroll_ready=r->next;release(r);}
    s->scroll_ready_tail=NULL;
}
