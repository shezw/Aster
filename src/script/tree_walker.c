/* Aster | Live DOM TreeWalker traversal and NodeFilter bindings | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"

static JSClassID walker_class;
enum { ACCEPT=1, REJECT, SKIP };
enum { ROOT, CURRENT, SHOW, FILTER };
enum { PARENT, FIRST, LAST, PREVIOUS_SIBLING, NEXT_SIBLING, PREVIOUS_NODE, NEXT_NODE };

typedef struct {
    JSValue root_value, current_value, filter;
    AsterNode *root, *current;
    uint32_t show;
    bool active;
} TreeWalker;

typedef struct {
    JSContext *ctx;
    TreeWalker *walker;
    /* The filter may detach the candidate, move the cursor and collect garbage. */
    JSValue candidate;
} Walk;

static void finalize(JSRuntime *rt,JSValue obj)
{
    TreeWalker *w=JS_GetOpaque(obj,walker_class);
    if(!w)return;
    JS_FreeValueRT(rt,w->root_value);
    JS_FreeValueRT(rt,w->current_value);
    JS_FreeValueRT(rt,w->filter);
    js_free_rt(rt,w);
}

static void mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *visit)
{
    TreeWalker *w=JS_GetOpaque(obj,walker_class);
    if(!w)return;
    JS_MarkValue(rt,w->root_value,visit);
    JS_MarkValue(rt,w->current_value,visit);
    JS_MarkValue(rt,w->filter,visit);
}

static JSValue illegal(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{
    (void)target;(void)argc;(void)argv;
    return JS_ThrowTypeError(ctx,"Illegal constructor");
}

static JSValue create(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *doc=script_node(ctx,self);
    if(!doc)return JS_EXCEPTION;
    if(doc->type!=ASTER_NODE_DOCUMENT || !argc)return JS_ThrowTypeError(ctx,"Document and root required");
    AsterNode *root=script_node(ctx,argv[0]);
    if(!root)return JS_EXCEPTION;
    uint32_t show=UINT32_MAX;
    if(argc>1 && !JS_IsUndefined(argv[1]) && JS_ToUint32(ctx,&show,argv[1])<0)return JS_EXCEPTION;
    JSValue filter=argc>2 && !JS_IsUndefined(argv[2])?argv[2]:JS_NULL;
    if(!JS_IsNull(filter) && !JS_IsObject(filter))return JS_ThrowTypeError(ctx,"NodeFilter object required");
    JSValue obj=JS_NewObjectClass(ctx,walker_class);
    if(JS_IsException(obj))return obj;
    TreeWalker *w=js_mallocz(ctx,sizeof(*w));
    if(!w){JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    w->root_value=JS_DupValue(ctx,argv[0]);
    w->current_value=JS_DupValue(ctx,argv[0]);
    w->filter=JS_DupValue(ctx,filter);
    w->root=w->current=root;
    w->show=show;
    JS_SetOpaque(obj,w);
    return obj;
}

static JSValue get(JSContext *ctx,JSValueConst self,int field)
{
    TreeWalker *w=JS_GetOpaque2(ctx,self,walker_class);
    if(!w)return JS_EXCEPTION;
    if(field==SHOW)return JS_NewUint32(ctx,w->show);
    return JS_DupValue(ctx,field==ROOT?w->root_value:field==FILTER?w->filter:w->current_value);
}

static void move_to(JSContext *ctx,TreeWalker *w,AsterNode *node,JSValueConst value)
{
    JSValue old=w->current_value;
    w->current_value=JS_DupValue(ctx,value);
    w->current=node;
    JS_FreeValue(ctx,old);
}

static JSValue set_current(JSContext *ctx,JSValueConst self,JSValueConst value,int field)
{
    (void)field;
    TreeWalker *w=JS_GetOpaque2(ctx,self,walker_class);
    if(!w)return JS_EXCEPTION;
    AsterNode *node=script_node(ctx,value);
    if(!node)return JS_EXCEPTION;
    move_to(ctx,w,node,value);
    return JS_UNDEFINED;
}

/* Negative means an exception; any unsigned short is a valid filter result. */
int script_node_filter(JSContext *ctx,AsterNode *node,uint32_t show,JSValueConst callback,
                       bool *active,JSValue *candidate)
{
    if(*active){
        script_dom_error(ctx,"InvalidStateError","Recursive NodeFilter invocation");
        return -1;
    }
    if(!(show & (UINT32_C(1)<<(node->type-1))))return SKIP;
    if(JS_IsNull(callback))return ACCEPT;

    JSValue arg=script_wrap(script_context(ctx),node);
    if(JS_IsException(arg))return -1;
    JS_FreeValue(ctx,*candidate);
    *candidate=arg;
    *active=true;
    bool callable=JS_IsFunction(ctx,callback);
    JSValue fn=callable?JS_DupValue(ctx,callback):JS_GetPropertyStr(ctx,callback,"acceptNode");
    JSValue value=JS_IsException(fn)?JS_EXCEPTION:JS_Call(ctx,fn,callable?JS_UNDEFINED:callback,1,&arg);
    uint32_t result=0;
    bool ok=!JS_IsException(value) && JS_ToUint32(ctx,&result,value)>=0;
    JS_FreeValue(ctx,fn);
    JS_FreeValue(ctx,value);
    *active=false;
    return ok?(int)(uint16_t)result:-1;
}

static int filter(Walk *walk,AsterNode *node)
{
    TreeWalker *w=walk->walker;
    return script_node_filter(walk->ctx,node,w->show,w->filter,&w->active,&walk->candidate);
}

static AsterNode *child(AsterNode *node,bool forward){return forward?node->first:node->last;}
static AsterNode *sibling(AsterNode *node,bool forward){return forward?node->next:node->prev;}

static AsterNode *walk_parent(Walk *walk,AsterNode *node)
{
    while(node && node!=walk->walker->root){
        node=node->parent;
        if(node){
            int result=filter(walk,node);
            if(result<0 || result==ACCEPT)return result<0?NULL:node;
        }
    }
    return NULL;
}

static AsterNode *walk_child(Walk *walk,AsterNode *node,bool forward)
{
    node=child(node,forward);
    while(node){
        int result=filter(walk,node);
        if(result<0 || result==ACCEPT)return result<0?NULL:node;
        if(result==SKIP && child(node,forward)){node=child(node,forward);continue;}
        while(!sibling(node,forward)){
            node=node->parent;
            if(!node || node==walk->walker->root || node==walk->walker->current)return NULL;
        }
        node=sibling(node,forward);
    }
    return NULL;
}

static AsterNode *walk_sibling(Walk *walk,AsterNode *node,bool forward)
{
    if(node==walk->walker->root)return NULL;
    for(;;){
        AsterNode *next=sibling(node,forward);
        while(next){
            node=next;
            int result=filter(walk,node);
            if(result<0 || result==ACCEPT)return result<0?NULL:node;
            next=child(node,forward);
            if(!next || result==REJECT)next=sibling(node,forward);
        }
        node=node->parent;
        if(!node || node==walk->walker->root)return NULL;
        int result=filter(walk,node);
        if(result<0 || result==ACCEPT)return NULL;
    }
}

static AsterNode *walk_previous(Walk *walk,AsterNode *node)
{
    while(node!=walk->walker->root){
        while(node->prev){
            node=node->prev;
            int result=filter(walk,node);
            while(result>=0 && result!=REJECT && node->last){
                node=node->last;
                result=filter(walk,node);
            }
            if(result<0 || result==ACCEPT)return result<0?NULL:node;
        }
        if(node==walk->walker->root || !node->parent)return NULL;
        node=node->parent;
        int result=filter(walk,node);
        if(result<0 || result==ACCEPT)return result<0?NULL:node;
    }
    return NULL;
}

static AsterNode *walk_next(Walk *walk,AsterNode *node)
{
    int result=ACCEPT;
    for(;;){
        if(result!=REJECT && node->first)node=node->first;
        else{
            while(node && node!=walk->walker->root && !node->next)node=node->parent;
            if(!node || node==walk->walker->root)return NULL;
            node=node->next;
        }
        result=filter(walk,node);
        if(result<0 || result==ACCEPT)return result<0?NULL:node;
    }
}

static JSValue navigate(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    (void)argc;(void)argv;
    TreeWalker *w=JS_GetOpaque2(ctx,self,walker_class);
    if(!w)return JS_EXCEPTION;
    Walk walk={ctx,w,JS_UNDEFINED};
    AsterNode *node=w->current;
    switch(op){
    case PARENT:node=walk_parent(&walk,node);break;
    case FIRST:case LAST:node=walk_child(&walk,node,op==FIRST);break;
    case PREVIOUS_SIBLING:case NEXT_SIBLING:node=walk_sibling(&walk,node,op==NEXT_SIBLING);break;
    case PREVIOUS_NODE:node=walk_previous(&walk,node);break;
    default:node=walk_next(&walk,node);break;
    }
    JSValue value=JS_NULL;
    if(JS_HasException(ctx))value=JS_EXCEPTION;
    else if(node)value=JS_IsUndefined(walk.candidate)?script_wrap(script_context(ctx),node):JS_DupValue(ctx,walk.candidate);
    if(node && !JS_IsException(value))move_to(ctx,w,node,value);
    JS_FreeValue(ctx,walk.candidate);
    return value;
}

/* Web IDL prototype operations and attributes are enumerable. */
#define WALK_ATTR(key,setter,field) {key,JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,field, \
    .u.getset={.get.getter_magic=get,.set.setter_magic=setter}}
#define WALK_METHOD(key,op) {key,JS_PROP_C_W_E,JS_DEF_CFUNC,op, \
    .u.func={0,JS_CFUNC_generic_magic,{.generic_magic=navigate}}}

int script_tree_walker_init(AsterScript *s,JSValueConst global)
{
    JSContext *ctx=s->context;
    JS_NewClassID(&walker_class);
    JSClassDef cls={.class_name="TreeWalker",.finalizer=finalize,.gc_mark=mark};
    if(script_ensure_class(s->runtime,walker_class,&cls)<0)return -1;
    static const JSCFunctionListEntry members[]={
        WALK_ATTR("root",NULL,ROOT),WALK_ATTR("whatToShow",NULL,SHOW),
        WALK_ATTR("filter",NULL,FILTER),WALK_ATTR("currentNode",set_current,CURRENT),
        WALK_METHOD("parentNode",PARENT),WALK_METHOD("firstChild",FIRST),
        WALK_METHOD("lastChild",LAST),WALK_METHOD("previousSibling",PREVIOUS_SIBLING),
        WALK_METHOD("nextSibling",NEXT_SIBLING),WALK_METHOD("previousNode",PREVIOUS_NODE),
        WALK_METHOD("nextNode",NEXT_NODE),JS_PROP_STRING_DEF("[Symbol.toStringTag]","TreeWalker",JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry docs[]={{"createTreeWalker",JS_PROP_C_W_E,JS_DEF_CFUNC,0,
        .u.func={1,JS_CFUNC_generic,{.generic=create}}}};
    static const char *const names[]={"SHOW_ELEMENT","SHOW_ATTRIBUTE","SHOW_TEXT","SHOW_CDATA_SECTION",
        "SHOW_ENTITY_REFERENCE","SHOW_ENTITY","SHOW_PROCESSING_INSTRUCTION","SHOW_COMMENT","SHOW_DOCUMENT",
        "SHOW_DOCUMENT_TYPE","SHOW_DOCUMENT_FRAGMENT","SHOW_NOTATION"};
    static const char *const votes[]={"FILTER_ACCEPT","FILTER_REJECT","FILTER_SKIP"};
    JSValue proto=JS_NewObject(ctx),nf=JS_NewCFunction(ctx,illegal,"NodeFilter",0);
    JSValue ctor=JS_NewCFunction2(ctx,illegal,"TreeWalker",0,JS_CFUNC_constructor,0);
    int global_flags=JS_PROP_WRITABLE|JS_PROP_CONFIGURABLE;
    bool ok=!JS_IsException(proto) && !JS_IsException(ctor) && !JS_IsException(nf) &&
        JS_SetConstructor(ctx,ctor,proto)>=0 &&
        JS_SetPropertyFunctionList(ctx,proto,members,sizeof(members)/sizeof(*members))>=0 &&
        JS_SetPropertyFunctionList(ctx,s->prototypes[1],docs,1)>=0;
    for(unsigned i=0;ok && i<sizeof(votes)/sizeof(*votes);++i)
        ok=JS_DefinePropertyValueStr(ctx,nf,votes[i],JS_NewUint32(ctx,i+1),JS_PROP_ENUMERABLE)>=0;
    if(ok)ok=JS_DefinePropertyValueStr(ctx,nf,"SHOW_ALL",JS_NewUint32(ctx,UINT32_MAX),JS_PROP_ENUMERABLE)>=0;
    for(unsigned i=0;ok && i<sizeof(names)/sizeof(*names);++i)
        ok=JS_DefinePropertyValueStr(ctx,nf,names[i],JS_NewUint32(ctx,1u<<i),JS_PROP_ENUMERABLE)>=0;
    if(ok){
        JS_SetClassProto(ctx,walker_class,JS_DupValue(ctx,proto));
        ok=JS_DefinePropertyValueStr(ctx,global,"TreeWalker",JS_DupValue(ctx,ctor),global_flags)>=0 &&
           JS_DefinePropertyValueStr(ctx,global,"NodeFilter",JS_DupValue(ctx,nf),global_flags)>=0;
    }
    JS_FreeValue(ctx,nf);JS_FreeValue(ctx,ctor);JS_FreeValue(ctx,proto);
    return ok?0:-1;
}
