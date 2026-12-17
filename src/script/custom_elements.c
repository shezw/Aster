/* Aster | Autonomous custom elements and their reaction queues | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"

enum { CONNECTED, DISCONNECTED, MOVED, ADOPTED, ATTRIBUTE, UPGRADE };
typedef struct Construction {
    struct Construction *previous;
    JSValue element;
    bool used;
} Construction;
typedef struct CustomDefinition {
    struct CustomDefinition *next;
    Construction *construction;
    const char *name;
    JSValue constructor, callbacks[5];
    AsterStringView *observed;
    uint32_t observed_count;
    bool disable_shadow, disable_internals, form_associated;
} Definition;
typedef struct CustomPromise {
    struct CustomPromise *next;
    const char *name;
    JSValue promise, resolve;
} Pending;
typedef struct Reaction {
    struct Reaction *next;
    Definition *definition;
    unsigned kind, argc;
    JSValue args[4];
} Reaction;
typedef struct CustomState {
    Reaction *head,*tail;
    Definition *definition;
} State;
/* A reaction belongs to an element. Each API invocation drains its own
 * element queue; nested DOM calls can invoke pending reactions on that same
 * element before the outer callback returns. */
typedef struct CustomTarget {
    struct CustomTarget *next;
    JSValue element;
} Target;

static Definition *by_name(AsterScript *s,const char *name)
{
    for(Definition *d=s->definitions;d;d=d->next)
        if(!strcmp(d->name,name))return d;
    return NULL;
}
static bool custom_shadow_disabled_cb(void *opaque,AsterNode *node)
{ return script_custom_shadow_disabled(opaque,node); }
bool script_custom_shadow_disabled(AsterScript *s,AsterNode *node)
{
    if(!dom_custom_name(html_string(&node->name),node->name.length))return false;
    Definition *d=by_name(s,html_string(&node->name));
    return d && d->disable_shadow;
}
static Definition *by_constructor(AsterScript *s,JSValueConst constructor)
{
    for(Definition *d=s->definitions;d;d=d->next)
        if(JS_StrictEq(s->context,d->constructor,constructor))return d;
    return NULL;
}
static State *state_for(AsterScript *s,ScriptNode *b)
{
    if(!b->custom){
        b->custom=aster_allocate(s->owner,sizeof(*b->custom));
        if(b->custom)*b->custom=(State){0};
    }
    return b->custom;
}
static bool connected(AsterNode *n)
{
    return dom_tree_root(n,true)->type==ASTER_NODE_DOCUMENT;
}
static void free_reaction(AsterScript *s,Reaction *r)
{
    for(unsigned i=0;i<r->argc;++i)JS_FreeValue(s->context,r->args[i]);
    aster_free(s->owner,r);
}
static void clear_reactions(AsterScript *s,State *state)
{
    while(state->head){
        Reaction *r=state->head;state->head=r->next;
        free_reaction(s,r);
    }
    state->tail=NULL;
}
void script_custom_node_free(ScriptNode *b)
{
    if(b->custom){clear_reactions(b->script,b->custom);aster_free(b->script->owner,b->custom);}
}
void script_custom_node_mark(JSRuntime *rt,ScriptNode *b,JS_MarkFunc *mark)
{
    if(!b || !b->custom)return;
    for(Reaction *r=b->custom->head;r;r=r->next)
        for(unsigned i=0;i<r->argc;++i)JS_MarkValue(rt,r->args[i],mark);
}
static JSValue drain_backup(JSContext *,int,JSValueConst *);
static void enqueue(AsterScript *s,AsterNode *node,Definition *d,unsigned kind,
                    unsigned argc,JSValue *args,bool schedule)
{
    if(kind!=UPGRADE && JS_IsUndefined(d->callbacks[kind]))goto done;
    JSValue value=script_wrap_pending(s,node);
    if(JS_IsException(value)){s->custom_oom=true;goto done;}
    ScriptNode *b=node->binding;
    State *state=state_for(s,b);
    Reaction *r=state?aster_allocate(s->owner,sizeof(*r)):NULL;
    Target *target=NULL;
    bool backup=!s->executing && !s->document->custom_parser_scope;
    Target **head=backup?&s->custom_backup:&s->custom_head;
    Target **tail=backup?&s->custom_backup_tail:&s->custom_tail;
    if(r && schedule && !(*tail && JS_StrictEq(s->context,(*tail)->element,value))){
        target=aster_allocate(s->owner,sizeof(*target));
        if(target && backup && !s->custom_job){
            if(JS_EnqueueJob(s->context,drain_backup,0,NULL)<0){aster_free(s->owner,target);target=NULL;}
            else s->custom_job=true;
        }
        if(!target){aster_free(s->owner,r);r=NULL;}
    }
    if(!r){s->custom_oom=true;JS_FreeValue(s->context,value);goto done;}
    *r=(Reaction){.definition=d,.kind=kind,.argc=argc};
    for(unsigned i=0;i<argc;++i)r->args[i]=args[i];
    if(state->tail)state->tail->next=r;else state->head=r;
    state->tail=r;
    if(target){
        *target=(Target){.element=value};
        if(*tail)(*tail)->next=target;else *head=target;
        *tail=target;
    }else JS_FreeValue(s->context,value);
    return;
done:
    for(unsigned i=0;i<argc;++i)JS_FreeValue(s->context,args[i]);
}
static JSValue buffer_value(JSContext *ctx,const HtmlBuffer *b)
{ return b?JS_NewStringLen(ctx,html_string(b),b->length):JS_NULL; }
static void attribute_reaction(AsterScript *s,AsterNode *n,Definition *d,const DomAttribute *attr,
                               const HtmlBuffer *old,const HtmlBuffer *value,bool schedule)
{
    for(uint32_t i=0;i<d->observed_count;++i){
        if(d->observed[i].length!=attr->name.length ||
           memcmp(d->observed[i].data,html_string(&attr->name),attr->name.length))continue;
        AsterStringView uri=dom_namespace_uri(n->document,attr->ns);
        JSValue args[]={buffer_value(s->context,&attr->name),buffer_value(s->context,old),
            buffer_value(s->context,value),uri.length?JS_NewStringLen(s->context,uri.data,uri.length):JS_NULL};
        for(unsigned j=0;j<4;++j)if(JS_IsException(args[j])){
            for(unsigned k=0;k<4;++k)JS_FreeValue(s->context,args[k]);
            s->custom_oom=true;return;
        }
        enqueue(s,n,d,ATTRIBUTE,4,args,schedule);
        break;
    }
}
static void attribute_changed(AsterNode *n,const DomAttribute *attr,const HtmlBuffer *old,const HtmlBuffer *value)
{
    ScriptNode *b=n->binding;
    if(b && b->custom && b->custom->definition)
        attribute_reaction(b->script,n,b->custom->definition,attr,old,value,true);
}
static AsterNode *next_in_tree(AsterNode *n,AsterNode *root)
{
    return dom_including_next(n,root);
}
static void scan(AsterScript *s,AsterNode *root,bool insertion,bool removal,Definition *only)
{
    for(AsterNode *n=root;n;n=next_in_tree(n,root)){
        if(n->type!=ASTER_NODE_ELEMENT || n->custom_status==DOM_UNCUSTOMIZED)continue;
        ScriptNode *b=n->binding;
        State *state=b?b->custom:NULL;
        if(n->custom_status==DOM_CUSTOM_FAILED)continue;
        if(state && state->definition){
            if(insertion || removal)enqueue(s,n,state->definition,insertion?CONNECTED:DISCONNECTED,0,NULL,true);
        }else if(!removal && n->document==s->document){
            Definition *d=only?only:by_name(s,html_string(&n->name));
            if(d && (!only || !strcmp(only->name,html_string(&n->name))))enqueue(s,n,d,UPGRADE,0,NULL,true);
        }
    }
}
void script_custom_candidates(AsterScript *s,AsterNode *root)
{ if(s->definitions)scan(s,root,false,false,NULL); }
static void tree_changed(AsterNode *root,bool insertion)
{
    if((root->type==ASTER_NODE_ELEMENT || root->first) && connected(root))
        scan(root->document->owner->script,root,insertion,!insertion,NULL);
}
static void adopted(AsterNode *n,AsterDocument *old,AsterDocument *destination)
{
    ScriptNode *b=n->binding;
    if(!b || !b->custom || !b->custom->definition)return;
    destination->custom_tree=tree_changed;destination->custom_adopt=adopted;
    destination->custom_attribute=attribute_changed;
    Definition *d=b->custom->definition;
    if(JS_IsUndefined(d->callbacks[ADOPTED]))return;
    AsterScript *s=b->script;
    JSValue args[]={script_wrap_pending(s,old->root),script_wrap_pending(s,destination->root)};
    if(JS_IsException(args[0]) || JS_IsException(args[1])){
        JS_FreeValue(s->context,args[0]);JS_FreeValue(s->context,args[1]);s->custom_oom=true;return;
    }
    enqueue(s,n,d,ADOPTED,2,args,true);
}
static void upgrade(AsterScript *s,ScriptNode *b,Definition *d)
{
    State *state=b->custom;
    if(state->definition || b->node->custom_status!=DOM_CUSTOM_CANDIDATE)return;
    AsterNode *n=b->node;
    for(size_t i=0;i<n->attribute_count;++i)
        attribute_reaction(s,n,d,&n->attributes[i],NULL,&n->attributes[i].value,false);
    if(connected(n))enqueue(s,n,d,CONNECTED,0,NULL,false);
    Construction frame={.previous=d->construction,.element=b->weak};
    d->construction=&frame;
    n->custom_status=DOM_CUSTOM_FAILED; /* An in-progress upgrade must not be queued again. */
    JSValue result=d->disable_shadow && dom_shadow_root(n)
        ? script_dom_error(s->context,"NotSupportedError","Custom element disables shadow DOM")
        : JS_CallConstructor(s->context,d->constructor,0,NULL);
    d->construction=frame.previous;
    if(!JS_IsException(result) && !JS_StrictEq(s->context,result,b->weak)){
        JS_FreeValue(s->context,result);
        result=JS_ThrowTypeError(s->context,"Constructor returned another object during upgrade");
    }
    if(JS_IsException(result)){
        state->definition=NULL;clear_reactions(s,state);script_report_uncaught(s,NULL,false);
    }else{state->definition=d;n->custom_status=DOM_CUSTOM;dom_changed(n->document);}
    JS_FreeValue(s->context,result);
}
static void invoke_queue(AsterScript *s,Target *batch)
{
    script_enter(s);
    while(batch){
        Target *target=batch;batch=target->next;
        ScriptNode *b=script_binding(s,target->element);
        State *state=b->custom;
        while(state->head){
            Reaction *r=state->head;
            state->head=r->next;if(!state->head)state->tail=NULL;
            if(!s->owner->closed && !s->interrupted && !s->custom_oom){
                if(r->kind==UPGRADE)upgrade(s,b,r->definition);
                else{
                    JSValue result=JS_Call(s->context,r->definition->callbacks[r->kind],target->element,r->argc,r->args);
                    if(JS_IsException(result))script_report_uncaught(s,NULL,false);
                    JS_FreeValue(s->context,result);
                }
            }
            free_reaction(s,r);
        }
        JS_FreeValue(s->context,target->element);aster_free(s->owner,target);
    }
    script_leave(s);
}
void script_custom_flush(AsterScript *s)
{
    if(!s->custom_head)return;
    Target *batch=s->custom_head;s->custom_head=s->custom_tail=NULL;
    invoke_queue(s,batch);
}
static JSValue drain_backup(JSContext *ctx,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    AsterScript *s=script_context(ctx);
    Target *batch=s->custom_backup;
    s->custom_backup=s->custom_backup_tail=NULL;s->custom_job=false;
    invoke_queue(s,batch);
    return JS_UNDEFINED;
}
static void drain_parser(void *opaque)
{
    AsterScript *s=opaque;
    if(!s->custom_head)return;
    ++s->custom_parser_depth;script_custom_flush(s);--s->custom_parser_depth;
}

JSValue script_html_constructor(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    AsterScript *s=script_context(ctx);
    if(JS_StrictEq(ctx,target,s->html_constructor))return JS_ThrowTypeError(ctx,"Illegal constructor");
    Definition *d=by_constructor(s,target);
    if(!d)return JS_ThrowTypeError(ctx,"Unregistered HTML element constructor");
    Construction *frame=d->construction;
    JSValue proto=JS_GetPropertyStr(ctx,target,"prototype");
    if(JS_IsException(proto))return proto;
    if(!JS_IsObject(proto)){JS_FreeValue(ctx,proto);proto=JS_DupValue(ctx,s->prototypes[4]);}
    JSValue result;
    if(frame){
        if(frame->used){JS_FreeValue(ctx,proto);return JS_ThrowTypeError(ctx,"Element already constructed");}
        frame->used=true;result=JS_DupValue(ctx,frame->element);
    }else{
        AsterNode *n=dom_new(s->document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,d->name,NULL,0);
        result=n?script_wrap_pending(s,n):JS_ThrowOutOfMemory(ctx);
    }
    if(!JS_IsException(result)){
        ScriptNode *b=script_binding(s,result);
        State *state=state_for(s,b);
        if(!state || JS_SetPrototype(ctx,result,proto)<0){
            JS_FreeValue(ctx,result);result=state?JS_EXCEPTION:JS_ThrowOutOfMemory(ctx);
        }else if(!frame){state->definition=d;b->node->custom_status=DOM_CUSTOM;}
    }
    JS_FreeValue(ctx,proto);
    return result;
}
JSValue script_custom_create(AsterScript *s,AsterDocument *doc,const char *name,const char *prefix)
{
    Definition *d=strchr(name,'-')?by_name(s,name):NULL;
    if(!d)return JS_UNDEFINED;
    JSContext *ctx=s->context;
    JSValue value=JS_CallConstructor(ctx,d->constructor,0,NULL);
    ScriptNode *b=script_binding(s,value);
    if(!JS_IsException(value) && (!b || !b->custom || !b->custom->definition ||
       b->node->document!=doc || b->node->attribute_count || b->node->first || b->node->parent ||
       strcmp(html_string(&b->node->name),name))){
        JS_FreeValue(ctx,value);
        value=script_dom_error(ctx,"NotSupportedError","Invalid element returned from custom element constructor");
    }
    if(JS_IsException(value)){
        script_report_exception(s);
        AsterNode *fallback=dom_new(doc,ASTER_NODE_ELEMENT,ASTER_NS_HTML,name,NULL,0);
        value=fallback?script_wrap_pending(s,fallback):JS_ThrowOutOfMemory(ctx);
        if(JS_IsException(value))return value;
        b=fallback->binding;
        if(!state_for(s,b)){JS_FreeValue(ctx,value);return JS_ThrowOutOfMemory(ctx);}
        b->node->custom_status=DOM_CUSTOM_FAILED;
        if(JS_SetPrototype(ctx,value,s->prototypes[SCRIPT_UNKNOWN])<0){JS_FreeValue(ctx,value);return JS_EXCEPTION;}
    }
    if(prefix){
        char *copy=aster_allocate(s->owner,strlen(prefix)+1);
        if(!copy){JS_FreeValue(ctx,value);return JS_ThrowOutOfMemory(ctx);}
        strcpy(copy,prefix);aster_free(s->owner,b->node->prefix);b->node->prefix=copy;
    }
    return value;
}
static AsterStatus parser_create(AsterDocument *doc,const char *name,AsterNode **out)
{
    AsterScript *s=doc->script;
    if(!strchr(name,'-') || !by_name(s,name))return ASTER_OK;
    script_enter(s);
    ++s->custom_parser_depth;
    JSValue value=script_custom_create(s,doc,name,NULL);
    --s->custom_parser_depth;
    AsterStatus status=ASTER_OK;
    if(JS_IsException(value)){script_report_exception(s);status=ASTER_NOMEM;}
    else{
        ScriptNode *b=script_binding(s,value);
        script_binding_changed(b);*out=b->node;
    }
    JS_FreeValue(s->context,value);script_leave(s);
    return status;
}
static void free_definition(AsterScript *s,Definition *d)
{
    JSContext *ctx=s->context;
    for(size_t i=0;i<5;++i)JS_FreeValue(ctx,d->callbacks[i]);
    for(uint32_t i=0;i<d->observed_count;++i)JS_FreeCString(ctx,d->observed[i].data);
    JS_FreeValue(ctx,d->constructor);JS_FreeCString(ctx,d->name);
    aster_free(s->owner,d->observed);aster_free(s->owner,d);
}
static bool capture(AsterScript *s,Definition *d,JSValueConst reader)
{
    JSContext *ctx=s->context;
    JSValue data=JS_Call(ctx,reader,JS_UNDEFINED,1,&d->constructor);
    if(JS_IsException(data))return false;
    JSValue callbacks=JS_GetPropertyUint32(ctx,data,0),observed=JS_GetPropertyUint32(ctx,data,1);
    JSValue disabled=JS_GetPropertyUint32(ctx,data,2),no_internals=JS_GetPropertyUint32(ctx,data,3);
    JSValue form_assoc=JS_GetPropertyUint32(ctx,data,4);
    bool ok=!JS_IsException(callbacks) && !JS_IsException(observed) && !JS_IsException(disabled) &&
            !JS_IsException(no_internals) && !JS_IsException(form_assoc);
    d->disable_shadow=ok && JS_ToBool(ctx,disabled);
    d->disable_internals=ok && JS_ToBool(ctx,no_internals);
    d->form_associated=ok && JS_ToBool(ctx,form_assoc);
    JS_FreeValue(ctx,disabled);JS_FreeValue(ctx,no_internals);JS_FreeValue(ctx,form_assoc);
    for(unsigned i=0;ok && i<5;++i){
        d->callbacks[i]=JS_GetPropertyUint32(ctx,callbacks,i);
        ok=!JS_IsException(d->callbacks[i]);
    }
    uint32_t count=0;
    if(ok){
        JSValue length=JS_GetPropertyStr(ctx,observed,"length");
        ok=!JS_IsException(length) && JS_ToUint32(ctx,&count,length)==0;
        JS_FreeValue(ctx,length);
    }
    if(ok && count){
        if(SIZE_MAX/count<sizeof(*d->observed) || !(d->observed=aster_allocate(s->owner,count*sizeof(*d->observed)))){
            JS_ThrowOutOfMemory(ctx);ok=false;
        }
    }
    for(uint32_t i=0;ok && i<count;++i){
        JSValue item=JS_GetPropertyUint32(ctx,observed,i);
        d->observed[i].data=JS_IsException(item)?NULL:JS_ToCStringLen(ctx,&d->observed[i].length,item);
        ok=d->observed[i].data!=NULL;if(ok)++d->observed_count;
        JS_FreeValue(ctx,item);
    }
    JS_FreeValue(ctx,observed);JS_FreeValue(ctx,callbacks);JS_FreeValue(ctx,data);return ok;
}
static Pending **promise_slot(AsterScript *s,const char *name)
{
    Pending **p=&s->custom_promises;
    while(*p && strcmp((*p)->name,name))p=&(*p)->next;
    return p;
}
static void free_promise(AsterScript *s,Pending *p)
{
    JS_FreeCString(s->context,p->name);JS_FreeValue(s->context,p->promise);
    JS_FreeValue(s->context,p->resolve);aster_free(s->owner,p);
}
JSValue script_custom_api(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    AsterScript *s=script_context(ctx);
    int32_t op;if(argc<2 || JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    if(op==4){
        AsterNode *n=script_node(ctx,argv[1]);if(!n)return JS_EXCEPTION;
        script_custom_candidates(s,n);script_custom_flush(s);return JS_UNDEFINED;
    }
    if(op>=5 && op<=10){
        AsterNode *n=script_node(ctx,argv[1]);if(!n)return JS_EXCEPTION;
        if(op==5){
            if(n->type!=ASTER_NODE_ELEMENT || n->ns!=ASTER_NS_HTML)
                return JS_ThrowTypeError(ctx,"HTMLElement required");
            if(n->internals_attached)
                return script_dom_error(ctx,"NotSupportedError","ElementInternals already attached");
            if(n->custom_status==DOM_CUSTOM_CANDIDATE)
                return script_dom_error(ctx,"NotSupportedError","Element is not yet upgraded");
            ScriptNode *b=n->binding;
            Definition *d=(b && b->custom)?b->custom->definition:NULL;
            if(!d && dom_custom_name(html_string(&n->name),n->name.length)){
                Definition *cand=by_name(s,html_string(&n->name));
                if(cand && cand->construction)d=cand;
            }
            if(!d || d->disable_internals)
                return script_dom_error(ctx,"NotSupportedError","ElementInternals disabled or unsupported for this element");
            n->internals_attached=true;
            return JS_NewBool(ctx,d->form_associated);
        }
        if(op==6){
            AsterNode *root=dom_shadow_root(n);
            return root?script_wrap(s,root):JS_NULL;
        }
        if(op==7 || op==8){
            if(argc<3)return JS_ThrowTypeError(ctx,"State name required");
            size_t slen;const char *st=JS_ToCStringLen(ctx,&slen,argv[2]);
            if(!st)return JS_EXCEPTION;
            JSValue out=JS_UNDEFINED;
            if(op==7){
                AsterStatus status=dom_custom_state_add(n,(AsterStringView){st,slen});
                if(status!=ASTER_OK)out=status==ASTER_INVALID?JS_ThrowTypeError(ctx,"Invalid custom state"):script_status(ctx,status);
            }else out=JS_NewBool(ctx,dom_custom_state_delete(n,(AsterStringView){st,slen}));
            JS_FreeCString(ctx,st);return out;
        }
        if(op==9){dom_custom_state_clear(n);return JS_UNDEFINED;}
        AsterNode *form=n->form_owner;
        if(!form)for(AsterNode *p=n->parent;p;p=p->parent)if(dom_is(p,"form")){form=p;break;}
        return form?script_wrap(s,form):JS_NULL;
    }
    if(op==2){
        if(!JS_IsFunction(ctx,argv[1]))return JS_ThrowTypeError(ctx,"Expected a callback");
        Definition *d=by_constructor(s,argv[1]);return d?JS_NewString(ctx,d->name):JS_NULL;
    }
    size_t length;const char *name=JS_ToCStringLen(ctx,&length,argv[1]);
    if(!name)return JS_EXCEPTION;
    Definition *found=memchr(name,0,length)?NULL:by_name(s,name);
    JSValue result=JS_UNDEFINED;
    if(op==1){if(found)result=JS_DupValue(ctx,found->constructor);}
    else if(op==0 && (argc<5 || !JS_IsConstructor(ctx,argv[2])))result=JS_ThrowTypeError(ctx,"Expected a constructor");
    else if(!dom_custom_name(name,length))result=script_dom_error(ctx,"SyntaxError","Invalid custom element name");
    else if(op==3){
        Pending **slot=promise_slot(s,name);
        if(*slot)result=JS_DupValue(ctx,(*slot)->promise);
        else{
            JSValue pair[2];
            result=JS_NewPromiseCapability(ctx,pair);
            if(!JS_IsException(result)){
                if(found){JSValue call=JS_Call(ctx,pair[0],JS_UNDEFINED,1,&found->constructor);JS_FreeValue(ctx,call);}
                else{
                    Pending *p=aster_allocate(s->owner,sizeof(*p));
                    if(!p){JS_FreeValue(ctx,result);result=JS_ThrowOutOfMemory(ctx);}
                    else{
                        *p=(Pending){.name=name,.promise=JS_DupValue(ctx,result),.resolve=JS_DupValue(ctx,pair[0])};
                        *slot=p;name=NULL;
                    }
                }
                JS_FreeValue(ctx,pair[0]);JS_FreeValue(ctx,pair[1]);
            }
        }
    }else if(found || by_constructor(s,argv[2]) || !JS_IsUndefined(argv[3]) || s->defining_element)
        result=script_dom_error(ctx,"NotSupportedError","Duplicate, reentrant, or unsupported customized built-in definition");
    else{
        Definition *d=aster_allocate(s->owner,sizeof(*d));
        if(!d)result=JS_ThrowOutOfMemory(ctx);
        else{
            *d=(Definition){.name=name,.constructor=JS_DupValue(ctx,argv[2])};name=NULL;
            s->defining_element=true;
            bool ok=capture(s,d,argv[4]);
            s->defining_element=false;
            if(!ok){free_definition(s,d);result=JS_EXCEPTION;}
            else{
                d->next=s->definitions;s->definitions=d;
                AsterDocument *doc=s->document;
                doc->custom_tree=tree_changed;doc->custom_attribute=attribute_changed;doc->custom_adopt=adopted;
                doc->custom_parse=parser_create;doc->custom_shadow_disabled=custom_shadow_disabled_cb;doc->custom_drain=drain_parser;
                scan(s,doc->root,false,false,d);
                Pending **slot=promise_slot(s,d->name);
                if(*slot){
                    Pending *p=*slot;*slot=p->next;
                    JSValue call=JS_Call(ctx,p->resolve,JS_UNDEFINED,1,&d->constructor);
                    JS_FreeValue(ctx,call);free_promise(s,p);
                }
                script_custom_flush(s);
                if(s->custom_oom)result=JS_ThrowOutOfMemory(ctx);
            }
        }
    }
    JS_FreeCString(ctx,name);return result;
}
void script_custom_close(AsterScript *s)
{
    for(AsterDocument *d=s->owner->documents;d;d=d->next){
        d->custom_tree=NULL;d->custom_attribute=NULL;d->custom_adopt=NULL;
        d->custom_parse=NULL;d->custom_shadow_disabled=NULL;d->custom_drain=NULL;
    }
    if(s->custom_tail)s->custom_tail->next=s->custom_backup;
    else s->custom_head=s->custom_backup;
    s->custom_backup=s->custom_backup_tail=NULL;
    while(s->custom_head){
        Target *t=s->custom_head;s->custom_head=t->next;
        ScriptNode *b=script_binding(s,t->element);
        clear_reactions(s,b->custom);JS_FreeValue(s->context,t->element);aster_free(s->owner,t);
    }
    s->custom_tail=NULL;
    for(ScriptNode *b=s->nodes;b;b=b->next)
        if(b->custom && b->custom->head)clear_reactions(s,b->custom);
    while(s->definitions){Definition *d=s->definitions;s->definitions=d->next;free_definition(s,d);}
    while(s->custom_promises){Pending *p=s->custom_promises;s->custom_promises=p->next;free_promise(s,p);}
}
