/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "select.h"
#include "select_bytecode.inc"
static JSValue select_api_impl(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);if(argc<3)return JS_ThrowTypeError(ctx,"Select receiver required");
    AsterNode *n=script_node(ctx,argv[0]);if(!n)return JS_EXCEPTION;int32_t kind,op;
    if(JS_ToInt32(ctx,&kind,argv[1])<0||JS_ToInt32(ctx,&op,argv[2])<0)return JS_EXCEPTION;
    static const char *const names[]={"select","option","optgroup"};
    if(kind<0||kind>2||!dom_is(n,names[kind]))return JS_ThrowTypeError(ctx,"Illegal select control receiver");
    if(s->owner->closed)return script_status(ctx,ASTER_CLOSED);
    if(op==-1)return JS_UNDEFINED;
    if(op==0)return JS_NewUint32(ctx,dom_select_size(n,false));
    if(op==1){AsterNode *select=kind?dom_select_owner(n):n;int32_t i=0;if(!kind)return JS_NewInt32(ctx,dom_select_index(n));
        if(select)for(AsterNode *p=dom_select_next(select,NULL);p&&p!=n;p=dom_select_next(select,p))++i;return JS_NewInt32(ctx,i);}
    if(op==2){int32_t index;if(argc<4||JS_ToInt32(ctx,&index,argv[3])<0)return JS_EXCEPTION;dom_select_index_set(n,index);return JS_UNDEFINED;}
    if(op==3||op==14||op==15){
        AsterNode *option=kind?n:dom_select_item(n,(uint32_t)dom_select_index(n));HtmlBuffer text={0};
        AsterStatus status=option?dom_option_string(option,op==3?1:op==14?2:0,&text):ASTER_OK;
        JSValue result=status==ASTER_OK?JS_NewStringLen(ctx,html_string(&text),text.length):script_status(ctx,status);html_buffer_free(s->owner,&text);return result;
    }
    if(op==4){size_t length;const char *value=argc>3?JS_ToCStringLen(ctx,&length,argv[3]):NULL;if(!value)return JS_EXCEPTION;
        AsterStatus status=dom_select_value_set(n,value,length);JS_FreeCString(ctx,value);return script_status(ctx,status);}
    if(op==5)return JS_NewUint32(ctx,dom_select_count(n));
    if(op==6){uint32_t length;if(argc<4||JS_ToUint32(ctx,&length,argv[3])<0)return JS_EXCEPTION;
        AsterStatus status=dom_select_length_set(n,length);if(status==ASTER_OK)status=script_sync(s);return script_status(ctx,status);}
    if(op==8){uint32_t index;if(argc<5||JS_ToUint32(ctx,&index,argv[3])<0)return JS_EXCEPTION;
        AsterNode *option=JS_IsNull(argv[4])||JS_IsUndefined(argv[4])?NULL:script_node(ctx,argv[4]);
        if(!JS_IsNull(argv[4])&&!JS_IsUndefined(argv[4])&&(!option||!dom_is(option,"option")))return JS_ThrowTypeError(ctx,"Expected an option or null");
        AsterStatus status=dom_select_replace(n,index,option);if(status==ASTER_INVALID)return script_dom_error(ctx,"HierarchyRequestError","Invalid option insertion");
        if(status==ASTER_OK)status=script_sync(s);return script_status(ctx,status);
    }
    if(op==9){
        AsterNode *element=argc>3?script_node(ctx,argv[3]):NULL;if(!element||!dom_name_in(element,"option optgroup"))return JS_ThrowTypeError(ctx,"Expected option or optgroup");
        for(AsterNode *p=n;p;p=p->parent)if(p==element)return script_dom_error(ctx,"HierarchyRequestError","Element is an ancestor of select");
        AsterNode *before=NULL;
        if(argc>4&&!JS_IsNull(argv[4])&&!JS_IsUndefined(argv[4])){
            if(JS_IsObject(argv[4])){
                before=script_node(ctx,argv[4]);if(!before||before->ns!=ASTER_NS_HTML)return JS_ThrowTypeError(ctx,"Expected HTMLElement");
                AsterNode *p=before->parent;while(p&&p!=n)p=p->parent;
                if(!p)return script_dom_error(ctx,"NotFoundError","Reference is outside select");
            }else {int32_t index;if(JS_ToInt32(ctx,&index,argv[4])<0)return JS_EXCEPTION;if(index>=0)before=dom_select_item(n,(uint32_t)index);}
        }
        if(element==before)return JS_UNDEFINED;
        AsterStatus status=aster_node_insert(before?before->parent:n,element,before);
        if(status==ASTER_INVALID)return script_dom_error(ctx,"HierarchyRequestError","Invalid select insertion");
        if(status==ASTER_OK)status=script_sync(s);return script_status(ctx,status);
    }
    if(op==10){int32_t index;if(argc<4||JS_ToInt32(ctx,&index,argv[3])<0)return JS_EXCEPTION;
        if(index>=0){AsterNode *option=dom_select_item(n,(uint32_t)index);if(option)dom_unlink(option);}return script_status(ctx,script_sync(s));}
    if(op==11){AsterNode *select=kind?dom_select_owner(n):n;return script_wrap(s,select?select->form_owner:NULL);}
    if(op==12)return JS_NewBool(ctx,n->selected);
    if(op==13){dom_option_selected(n,argc>3&&JS_ToBool(ctx,argv[3]),true);return JS_UNDEFINED;}
    if(op==17){n->selected=argc>3&&JS_ToBool(ctx,argv[3]);return JS_UNDEFINED;}
    return JS_ThrowTypeError(ctx,"Unknown select operation");
}
static JSValue select_api(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    JSValue result=select_api_impl(ctx,self,argc,argv);if(JS_IsException(result)||argc<3)return result;
    int32_t op;if(JS_ToInt32(ctx,&op,argv[2])<0){JS_FreeValue(ctx,result);return JS_EXCEPTION;}
    if(op==2||op==4||op==6||op==8||op==9||op==10||op==13){
        AsterNode *n=script_node(ctx,argv[0]);AsterStatus status=n?dom_controls_flush(n->document):ASTER_INVALID;
        if(status==ASTER_OK)status=script_sync(script_context(ctx));
        if(status!=ASTER_OK){JS_FreeValue(ctx,result);return script_status(ctx,status);}
    }
    return result;
}
int script_select_init(AsterScript *s,JSValueConst state)
{
    JSContext *ctx=s->context;JSValue init=script_eval_builtin(ctx,select_bytecode,sizeof(select_bytecode));
    JSValue args[]={JS_NewCFunction(ctx,select_api,"select",3),JS_DupValue(ctx,s->helpers),JS_DupValue(ctx,state),JS_NewCFunction(ctx,script_collection,"collectionRead",4)};
    JSValue result=JS_EXCEPTION;bool valid=!JS_IsException(init);for(size_t i=0;i<4;++i)valid&=!JS_IsException(args[i]);
    if(valid)result=JS_Call(ctx,init,JS_UNDEFINED,4,args);int error=JS_IsException(result)?-1:0;
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,init);for(size_t i=0;i<4;++i)JS_FreeValue(ctx,args[i]);return error;
}
/* Native indexed properties keep a select a native Node. No Proxy or parallel
 * JS list is placed between DOM identity, GC graph edges and event dispatch. */
int script_index_atom(JSContext *ctx,JSAtom atom,uint32_t *out)
{
    return aster_qjs_atom_array_index(ctx,atom,out);
}
static AsterNode *wrapped_node(JSContext *ctx,JSValueConst obj)
{ScriptNode *b=script_binding(script_context(ctx),obj);return b?b->node:NULL;}
static int get_index(JSContext *ctx,JSPropertyDescriptor *desc,JSValueConst obj,JSAtom prop)
{
    AsterNode *n=wrapped_node(ctx,obj);if(!dom_is(n,"select"))return script_named_get(ctx,n,obj,prop,desc);uint32_t index;int found=script_index_atom(ctx,prop,&index);if(found<=0)return found;
    AsterNode *option=dom_select_item(n,index);if(!option)return 0;
    if(desc){JSValue value=script_wrap(script_context(ctx),option);if(JS_IsException(value))return -1;
        *desc=(JSPropertyDescriptor){.flags=JS_PROP_C_W_E,.value=value,.getter=JS_UNDEFINED,.setter=JS_UNDEFINED};}
    return 1;
}
static int own_indices(JSContext *ctx,JSPropertyEnum **out,uint32_t *length,JSValueConst obj)
{
    *out=NULL;*length=0;AsterNode *n=wrapped_node(ctx,obj);if(!dom_is(n,"select"))return script_named_keys(ctx,n,obj,out,length);uint32_t count=dom_select_count(n);if(!count)return 0;
    JSPropertyEnum *p=js_malloc(ctx,(size_t)count*sizeof(*p));if(!p)return -1;
    for(uint32_t i=0;i<count;++i){p[i]=(JSPropertyEnum){.is_enumerable=true,.atom=JS_NewAtomUInt32(ctx,i)};
        if(!p[i].atom){for(uint32_t j=0;j<i;++j)JS_FreeAtom(ctx,p[j].atom);js_free(ctx,p);return -1;}}
    *out=p;*length=count;return 0;
}
static int delete_index(JSContext *ctx,JSValueConst obj,JSAtom prop)
{
    AsterNode *n=wrapped_node(ctx,obj);
    if(!dom_is(n,"select")){
        int found=script_named_get(ctx,n,obj,prop,NULL);
        return found<0?-1:!found;
    }
    uint32_t index;int found=script_index_atom(ctx,prop,&index);
    return found<0?-1:!(found && dom_select_item(n,index));
}
static int define_index(JSContext *ctx,JSValueConst obj,JSAtom prop,JSValueConst value,JSValueConst getter,JSValueConst setter,int flags)
{
    AsterNode *n=wrapped_node(ctx,obj);uint32_t index=0;int found=0;
    if(dom_is(n,"select"))found=script_index_atom(ctx,prop,&index);
    else {
        int readonly=dom_is(n,"form")?script_index_atom(ctx,prop,&index):0;
        if(!readonly)readonly=script_named_get(ctx,n,obj,prop,NULL);
        if(readonly<0)return -1;
        if(readonly){
            if(flags&JS_PROP_THROW){JS_ThrowTypeError(ctx,"Read-only DOM property");return -1;}
            return 0;
        }
    }
    if(found<0)return -1;
    if(!found)return JS_DefineProperty(ctx,obj,prop,value,getter,setter,flags|JS_PROP_NO_EXOTIC);
    if(flags&(JS_PROP_HAS_GET|JS_PROP_HAS_SET))return 0;
    JSValue args[]={JS_DupValue(ctx,obj),JS_NewInt32(ctx,0),JS_NewInt32(ctx,8),JS_NewUint32(ctx,index),JS_DupValue(ctx,value)};
    JSValue result=select_api(ctx,JS_UNDEFINED,5,args);int success=JS_IsException(result)?-1:1;
    JS_FreeValue(ctx,result);for(size_t i=0;i<5;++i)JS_FreeValue(ctx,args[i]);return success;
}
JSClassExoticMethods script_node_exotic={.get_own_property=get_index,.get_own_property_names=own_indices,.delete_property=delete_index,.define_own_property=define_index};
