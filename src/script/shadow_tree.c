/* Aster | ShadowRoot, root lookup and slot assignment bindings | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"

static JSValue attach(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *host=script_node(ctx,self);
    if(!host)return JS_EXCEPTION;
    if(host->type!=ASTER_NODE_ELEMENT || !argc || !JS_IsObject(argv[0]))return JS_ThrowTypeError(ctx,"ShadowRootInit required");
    DomShadow init={0};
    const char *const keys[]={"clonable","delegatesFocus","mode","serializable","slotAssignment"};
    for(unsigned i=0;i<5;++i){
        JSValue v=JS_GetPropertyStr(ctx,argv[0],keys[i]);
        if(JS_IsException(v))return v;
        if(i==2 || (i==4 && !JS_IsUndefined(v))){
            const char *value=JS_ToCString(ctx,v);
            if(!value){JS_FreeValue(ctx,v);return JS_EXCEPTION;}
            bool valid;
            if(i==2){init.closed=!strcmp(value,"closed");valid=init.closed || !strcmp(value,"open");}
            else{init.manual=!strcmp(value,"manual");valid=init.manual || !strcmp(value,"named");}
            JS_FreeCString(ctx,value);
            if(!valid){JS_FreeValue(ctx,v);return JS_ThrowTypeError(ctx,"Invalid shadow root option");}
        }else if(i==0)init.clonable=JS_ToBool(ctx,v);
        else if(i==1)init.delegates_focus=JS_ToBool(ctx,v);
        else if(i==3)init.serializable=JS_ToBool(ctx,v);
        JS_FreeValue(ctx,v);
    }
    if(script_custom_shadow_disabled(script_context(ctx),host))
        return script_dom_error(ctx,"NotSupportedError","Custom element disables shadow DOM");
    AsterNode *root=NULL;
    AsterStatus status=dom_attach_shadow(host,&init,&root);
    if(status==ASTER_UNSUPPORTED)return script_dom_error(ctx,"NotSupportedError","Element cannot attach this shadow root");
    if(status!=ASTER_OK)return script_status(ctx,status);
    return script_wrap(script_context(ctx),root);
}

enum {SHADOW_ROOT,HOST,MODE,FOCUS,CLONE,SERIALIZE,SLOTS,ASSIGNED};
static JSValue read(JSContext *ctx,JSValueConst self,int which)
{
    AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    AsterScript *s=script_context(ctx);
    if(which==SHADOW_ROOT){
        if(n->type!=ASTER_NODE_ELEMENT)return JS_ThrowTypeError(ctx,"Element required");
        return script_wrap(s,n->shadow && !n->shadow->closed?dom_shadow_root(n):NULL);
    }
    if(which==ASSIGNED){
        AsterNode *slot=dom_assigned_slot(n);
        return script_wrap(s,slot && !n->parent->shadow->closed?slot:NULL);
    }
    if(!dom_shadow_host(n))return JS_ThrowTypeError(ctx,"ShadowRoot required");
    switch(which){
        case HOST:return script_wrap(s,n->shadow->host);
        case MODE:return JS_NewString(ctx,n->shadow->closed?"closed":"open");
        case FOCUS:return JS_NewBool(ctx,n->shadow->delegates_focus);
        case CLONE:return JS_NewBool(ctx,n->shadow->clonable);
        case SERIALIZE:return JS_NewBool(ctx,n->shadow->serializable);
        default:return JS_NewString(ctx,n->shadow->manual?"manual":"named");
    }
}
static int option(JSContext *ctx,int argc,JSValueConst *argv,const char *key)
{
    if(!argc || JS_IsNull(argv[0]) || JS_IsUndefined(argv[0]))return 0;
    if(!JS_IsObject(argv[0])){JS_ThrowTypeError(ctx,"Dictionary required");return -1;}
    JSValue v=JS_GetPropertyStr(ctx,argv[0],key);
    if(JS_IsException(v))return -1;
    int result=JS_ToBool(ctx,v);JS_FreeValue(ctx,v);return result;
}
static JSValue get_root(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    int composed=option(ctx,argc,argv,"composed");
    return composed<0?JS_EXCEPTION:script_wrap(script_context(ctx),dom_tree_root(n,composed));
}

static int collect(JSContext *ctx,AsterNode *slot,bool flat,bool elements,JSValue array)
{
    if(!dom_shadow_host(dom_tree_root(slot,false)))return 0;
    AsterNode *p=dom_flat_first(slot);
    if(!flat && p && p->parent==slot)return 0;
    uint32_t index=0;
    while(p){
        if(flat && dom_is(p,"slot") && dom_shadow_host(dom_tree_root(p,false))){
            AsterNode *child=dom_flat_first(p);
            if(child){p=child;continue;}
        }else if(p->type==ASTER_NODE_ELEMENT || (!elements && (p->type==ASTER_NODE_TEXT || p->type==ASTER_NODE_CDATA))){
            JSValue v=script_wrap(script_context(ctx),p);
            if(JS_IsException(v) || JS_DefinePropertyValueUint32(ctx,array,index++,v,JS_PROP_C_W_E)<0)return -1;
        }
        AsterNode *next=dom_flat_next(p);
        while(!next && flat){
            p=dom_flat_parent(p);
            if(!p || p==slot)return 0;
            next=dom_flat_next(p);
        }
        p=next;
    }
    return 0;
}
static JSValue assigned(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int elements)
{
    AsterNode *slot=script_node(ctx,self);if(!slot)return JS_EXCEPTION;
    if(!dom_is(slot,"slot"))return JS_ThrowTypeError(ctx,"Slot required");
    int flat=option(ctx,argc,argv,"flatten");if(flat<0)return JS_EXCEPTION;
    JSValue array=JS_NewArray(ctx);if(JS_IsException(array))return array;
    if(collect(ctx,slot,flat,elements,array)<0){JS_FreeValue(ctx,array);return JS_EXCEPTION;}
    return array;
}
static JSValue assign(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *slot=script_node(ctx,self);
    if(!slot)return JS_EXCEPTION;
    if(!dom_is(slot,"slot"))return JS_ThrowTypeError(ctx,"Slot required");
    Aster *owner=slot->document->owner;
    AsterNode *local[8],**nodes=local;
    if((size_t)argc>sizeof(local)/sizeof(*local)){
        if((size_t)argc>SIZE_MAX/sizeof(*nodes))return JS_ThrowOutOfMemory(ctx);
        nodes=aster_allocate(owner,(size_t)argc*sizeof(*nodes));
        if(!nodes)return JS_ThrowOutOfMemory(ctx);
    }
    JSValue result=JS_UNDEFINED;
    for(int i=0;i<argc;++i){
        AsterNode *node=script_node(ctx,argv[i]);
        if(!node){result=JS_EXCEPTION;break;}
        if(node->type!=ASTER_NODE_ELEMENT && node->type!=ASTER_NODE_TEXT && node->type!=ASTER_NODE_CDATA){
            result=JS_ThrowTypeError(ctx,"Element or Text required");break;
        }
        nodes[i]=node;
    }
    if(!JS_IsException(result)){
        AsterStatus status=dom_manual_assign(slot,nodes,(size_t)argc);
        if(status!=ASTER_OK)result=script_status(ctx,status);
    }
    if(nodes!=local)aster_free(owner,nodes);
    return result;
}
int script_shadow_init(AsterScript *s)
{
    static const JSCFunctionListEntry element[]={JS_CFUNC_DEF("attachShadow",1,attach),JS_CGETSET_MAGIC_DEF("shadowRoot",read,NULL,SHADOW_ROOT)};
    static const JSCFunctionListEntry root[]={JS_CGETSET_MAGIC_DEF("host",read,NULL,HOST),JS_CGETSET_MAGIC_DEF("mode",read,NULL,MODE),
        JS_CGETSET_MAGIC_DEF("delegatesFocus",read,NULL,FOCUS),JS_CGETSET_MAGIC_DEF("clonable",read,NULL,CLONE),
        JS_CGETSET_MAGIC_DEF("serializable",read,NULL,SERIALIZE),JS_CGETSET_MAGIC_DEF("slotAssignment",read,NULL,SLOTS)};
    static const JSCFunctionListEntry node[]={JS_CFUNC_DEF("getRootNode",0,get_root)};
    static const JSCFunctionListEntry slottable[]={JS_CGETSET_MAGIC_DEF("assignedSlot",read,NULL,ASSIGNED)};
    static const JSCFunctionListEntry slot[]={JS_CFUNC_DEF("assign",0,assign),JS_CFUNC_MAGIC_DEF("assignedNodes",0,assigned,0),JS_CFUNC_MAGIC_DEF("assignedElements",0,assigned,1)};
    JSContext *ctx=s->context;
    return JS_SetPropertyFunctionList(ctx,s->prototypes[0],node,1)<0 ||
        JS_SetPropertyFunctionList(ctx,s->prototypes[3],element,2)<0 ||
        JS_SetPropertyFunctionList(ctx,s->prototypes[3],slottable,1)<0 ||
        JS_SetPropertyFunctionList(ctx,s->prototypes[9],slottable,1)<0 ||
        JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_SHADOW_ROOT],root,sizeof(root)/sizeof(*root))<0 ||
        JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_SLOT],slot,sizeof(slot)/sizeof(*slot))<0?-1:0;
}
