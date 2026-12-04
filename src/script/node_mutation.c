/* Aster | ChildNode and ParentNode mutation bindings | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"

enum { BRAND_DOCUMENT,BRAND_FRAGMENT,BRAND_ELEMENT,BRAND_CHARACTER,BRAND_DOCTYPE,BRAND_COUNT };
static bool accepts(int brand,AsterNodeType type)
{
    switch(brand){
    case BRAND_DOCUMENT:return type==ASTER_NODE_DOCUMENT;
    case BRAND_FRAGMENT:return type==ASTER_NODE_FRAGMENT;
    case BRAND_ELEMENT:return type==ASTER_NODE_ELEMENT;
    case BRAND_CHARACTER:return type==ASTER_NODE_TEXT || type==ASTER_NODE_CDATA || type==ASTER_NODE_PI || type==ASTER_NODE_COMMENT;
    default:return type==ASTER_NODE_DOCTYPE;
    }
}

static JSValue mutate(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int magic)
{
    AsterScript *s=script_context(ctx);
    AsterNode *node=script_node(ctx,self);
    if(!node)return JS_EXCEPTION;
    if(!accepts(magic%BRAND_COUNT,node->type))return JS_ThrowTypeError(ctx,"Illegal DOM mutation receiver");
    DomTreeEdit op=(DomTreeEdit)(magic/BRAND_COUNT);
    size_t count=op==DOM_REMOVE?0:(size_t)argc;
    DomTreeArgument local[4],*args=local;
    if(count>sizeof(local)/sizeof(*local)){
        if(count>SIZE_MAX/sizeof(*args))return JS_ThrowOutOfMemory(ctx);
        args=js_malloc(ctx,count*sizeof(*args));
        if(!args)return JS_EXCEPTION;
    }
    size_t converted=0;
    for(;converted<count;++converted){
        ScriptNode *binding=script_binding(s,argv[converted]);
        DomTreeArgument *arg=&args[converted];
        *arg=(DomTreeArgument){.node=binding?binding->node:NULL};
        if(!binding){
            arg->text.data=JS_ToCStringLen(ctx,&arg->text.length,argv[converted]);
            if(!arg->text.data)break;
        }
    }
    AsterStatus status=ASTER_OK;
    if(converted==count)status=dom_edit_nodes(node,op,args,count);
    for(size_t i=0;i<converted;++i)if(args[i].text.data)JS_FreeCString(ctx,args[i].text.data);
    if(args!=local)js_free(ctx,args);
    if(converted!=count)return JS_EXCEPTION;
    if(s->custom_head)script_custom_flush(s);
    AsterStatus sync=script_sync(s);
    if(sync!=ASTER_OK)return JS_EXCEPTION;
    if(status==ASTER_INVALID)return script_dom_error(ctx,"HierarchyRequestError","Invalid tree insertion");
    return script_status(ctx,status);
}

int script_node_mutations_init(AsterScript *s)
{
    static const int prototypes[]={1,2,3,8,12};
    static const char *const names[]={"append","prepend","replaceChildren","before","after","replaceWith","remove"};
    for(int brand=0;brand<BRAND_COUNT;++brand){
        int first=brand<=BRAND_ELEMENT?DOM_APPEND:DOM_BEFORE;
        int last=brand>=BRAND_ELEMENT?DOM_REMOVE:DOM_REPLACE_CHILDREN;
        for(int op=first;op<=last;++op){
            JSValue fn=JS_NewCFunctionMagic(s->context,mutate,names[op],0,JS_CFUNC_generic_magic,op*BRAND_COUNT+brand);
            if(JS_IsException(fn) || JS_DefinePropertyValueStr(s->context,s->prototypes[prototypes[brand]],
                                                               names[op],fn,JS_PROP_C_W_E)<0)return -1;
        }
    }
    return 0;
}
