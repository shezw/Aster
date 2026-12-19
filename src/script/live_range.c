/* Aster | DOM Range boundary and comparison bindings | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "live_range.h"
#include "edit.h"

static JSClassID range_class;
struct DomLiveRange *script_live_range(JSContext *ctx,JSValueConst obj)
{ return JS_GetOpaque2(ctx,obj,range_class); }
static void finalize(JSRuntime *rt,JSValue obj)
{
    (void)rt;DomLiveRange *range=JS_GetOpaque(obj,range_class);
    if(range)dom_range_free(range);
}
static JSValue create(JSContext *ctx,AsterDocument *doc,JSValueConst proto)
{
    JSValue obj=JS_IsUndefined(proto)?JS_NewObjectClass(ctx,range_class):JS_NewObjectProtoClass(ctx,proto,range_class);
    if(JS_IsException(obj))return obj;
    DomLiveRange *r=dom_range_new(doc);
    if(!r){JS_FreeValue(ctx,obj);return JS_ThrowOutOfMemory(ctx);}
    JS_SetOpaque(obj,r);return obj;
}
static JSValue construct(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    JSValue proto=JS_GetPropertyStr(ctx,target,"prototype");
    if(JS_IsException(proto))return JS_EXCEPTION;
    if(!JS_IsObject(proto)){JS_FreeValue(ctx,proto);proto=JS_UNDEFINED;}
    JSValue obj=create(ctx,script_context(ctx)->document,proto);
    JS_FreeValue(ctx,proto);return obj;
}
static JSValue illegal(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{(void)target;(void)argc;(void)argv;return JS_ThrowTypeError(ctx,"Illegal constructor");}
static JSValue document_range(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    if(n->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
    return create(ctx,n->document,JS_UNDEFINED);
}
enum { START_NODE, START_OFFSET, END_NODE, END_OFFSET, COLLAPSED, COMMON };
static JSValue get(JSContext *ctx,JSValueConst self,int op)
{
    DomLiveRange *r=JS_GetOpaque2(ctx,self,range_class);
    if(!r)return JS_EXCEPTION;
    switch(op){
    case START_OFFSET:return JS_NewUint32(ctx,r->start.offset);
    case END_OFFSET:return JS_NewUint32(ctx,r->end.offset);
    case COLLAPSED:return JS_NewBool(ctx,r->start.node==r->end.node && r->start.offset==r->end.offset);
    case COMMON:return script_wrap(script_context(ctx),dom_common_container(r->start.node,r->end.node));
    default:return script_wrap(script_context(ctx),op==START_NODE?r->start.node:r->end.node);
    }
}
enum { START, END, START_BEFORE, START_AFTER, END_BEFORE, END_AFTER, SELECT_NODE, SELECT_CONTENTS,
       COLLAPSE, CLONE, STRINGIFY, COMPARE, POINT, IN_RANGE, INTERSECTS, DETACH, DELETE_CONTENTS, EXTRACT_CONTENTS, COPY_CONTENTS };
static void cloned_node(void *context,AsterNode *node)
{ script_custom_candidates(context,node); }
static JSValue contents(JSContext *ctx,DomLiveRange *r,DomRangeContents mode)
{
    AsterScript *s=script_context(ctx);AsterNode *fragment=NULL;JSValue result=JS_UNDEFINED;
    if(mode!=DOM_RANGE_DELETE){
        fragment=dom_new(r->start.node->document,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
        if(!fragment)return JS_ThrowOutOfMemory(ctx);
        result=script_wrap(s,fragment);
        if(JS_IsException(result))return result;
    }
    AsterStatus st=dom_range_contents(r,mode,fragment,s->definitions?cloned_node:NULL,s);
    if(s->custom_head)script_custom_flush(s);
    if(st!=ASTER_OK || script_sync(s)!=ASTER_OK){
        JS_FreeValue(ctx,result);
        if(st==ASTER_INVALID)return script_dom_error(ctx,"HierarchyRequestError","A fragment cannot contain a DocumentType");
        return st==ASTER_OK?JS_EXCEPTION:script_status(ctx,st);
    }
    return result;
}
static JSValue contextual_fragment(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    DomLiveRange *range=script_live_range(ctx,self);
    if(!range)return JS_EXCEPTION;
    if(argc<1)return JS_ThrowTypeError(ctx,"Markup is required");
    size_t length;
    const char *text=JS_ToCStringLen(ctx,&length,argv[0]);
    if(!text)return JS_EXCEPTION;

    AsterNode *start=range->start.node,*context=NULL,*fragment=NULL;
    if(start->type==ASTER_NODE_ELEMENT)context=start;
    else if(start->type==ASTER_NODE_TEXT || start->type==ASTER_NODE_CDATA || start->type==ASTER_NODE_COMMENT)
        context=aster_node_parent(start);
    bool body_context=!context || context->type!=ASTER_NODE_ELEMENT ||
                      (!start->document->xml_kind && dom_is(context,"html"));
    if(body_context)context=dom_new(start->document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"body",NULL,0);
    AsterStatus status=context?script_parse_fragment(context,text,length,true,&fragment):ASTER_NOMEM;
    if(body_context)dom_discard(context);
    JS_FreeCString(ctx,text);
    if(status==ASTER_CORRUPT)return script_dom_error(ctx,"SyntaxError","Malformed XML fragment");
    if(status!=ASTER_OK)return script_status(ctx,status);

    AsterScript *s=script_context(ctx);
    script_custom_candidates(s,fragment);
    if(s->custom_head)script_custom_flush(s);
    JSValue result=script_wrap(s,fragment);
    aster_node_release(fragment);
    return result;
}
static bool valid_point(JSContext *ctx,DomPoint p)
{
    if(p.node->type==ASTER_NODE_DOCTYPE){script_dom_error(ctx,"InvalidNodeTypeError","DocumentType boundary");return false;}
    if(p.offset>dom_point_length(p.node)){script_dom_error(ctx,"IndexSizeError","Offset exceeds node length");return false;}
    return true;
}
static JSValue method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    DomLiveRange *r=JS_GetOpaque2(ctx,self,range_class);if(!r)return JS_EXCEPTION;
    if(op==DETACH)return JS_UNDEFINED;
    if(op==DELETE_CONTENTS)return contents(ctx,r,DOM_RANGE_DELETE);
    if(op==EXTRACT_CONTENTS)return contents(ctx,r,DOM_RANGE_EXTRACT);
    if(op==COPY_CONTENTS)return contents(ctx,r,DOM_RANGE_COPY);
    if(op==COLLAPSE){
        DomPoint p=argc && JS_ToBool(ctx,argv[0])?r->start:r->end;
        dom_range_assign(r,p,p);return JS_UNDEFINED;
    }
    if(op==CLONE){
        JSValue clone=create(ctx,r->start.node->document,JS_UNDEFINED);
        if(!JS_IsException(clone))dom_range_assign(JS_GetOpaque(clone,range_class),r->start,r->end);
        return clone;
    }
    if(op==STRINGIFY){
        HtmlBuffer out={0};AsterStatus st=dom_range_text(r,&out);
        JSValue text=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&out),out.length):script_status(ctx,st);
        html_buffer_free(r->owner,&out);return text;
    }
    if(op==COMPARE){
        uint32_t how;
        if(argc<2)return JS_ThrowTypeError(ctx,"Two arguments required");
        if(JS_ToUint32(ctx,&how,argv[0])<0)return JS_EXCEPTION;
        how=(uint16_t)how;
        DomLiveRange *other=JS_GetOpaque2(ctx,argv[1],range_class);
        if(!other)return JS_EXCEPTION;
        if(how>3)return script_dom_error(ctx,"NotSupportedError","Unknown comparison");
        if(dom_point_root(r->start.node)!=dom_point_root(other->start.node))
            return script_dom_error(ctx,"WrongDocumentError","Ranges have different roots");
        return JS_NewInt32(ctx,dom_point_order(how==1 || how==2?r->end:r->start,how>=2?other->end:other->start));
    }
    bool with_offset=op==START || op==END || op==POINT || op==IN_RANGE;
    if(argc<(with_offset?2:1))return JS_ThrowTypeError(ctx,"Missing boundary argument");
    DomPoint p={.node=script_node(ctx,argv[0])};
    if(!p.node || (with_offset && JS_ToUint32(ctx,&p.offset,argv[1])<0))return JS_EXCEPTION;
    if(op==POINT || op==IN_RANGE || op==INTERSECTS){
        if(dom_point_root(r->start.node)!=dom_point_root(p.node))
            return op==POINT?script_dom_error(ctx,"WrongDocumentError","Point has a different root"):JS_FALSE;
        if(op==INTERSECTS){
            if(!p.node->parent)return JS_TRUE;
            DomPoint before={p.node->parent,dom_node_index(p.node)},after={before.node,before.offset+1};
            return JS_NewBool(ctx,dom_point_order(before,r->end)<0 && dom_point_order(after,r->start)>0);
        }
        if(!valid_point(ctx,p))return JS_EXCEPTION;
        int cmp=dom_point_order(p,r->start)<0?-1:dom_point_order(p,r->end)>0?1:0;
        return op==POINT?JS_NewInt32(ctx,cmp):JS_NewBool(ctx,!cmp);
    }
    if(op==START || op==END || op==SELECT_CONTENTS){
        if(!valid_point(ctx,p))return JS_EXCEPTION;
        if(op==SELECT_CONTENTS)dom_range_assign(r,p,(DomPoint){p.node,dom_point_length(p.node)});
        else dom_range_set(r,op==END,p);
    }else{
        if(!p.node->parent)return script_dom_error(ctx,"InvalidNodeTypeError","Node has no parent");
        DomPoint before={p.node->parent,dom_node_index(p.node)},after={before.node,before.offset+1};
        if(op==SELECT_NODE)dom_range_assign(r,before,after);
        else dom_range_set(r,op==END_BEFORE || op==END_AFTER,op==START_AFTER || op==END_AFTER?after:before);
    }
    return JS_UNDEFINED;
}
static const JSCFunctionListEntry bounds[]={
    JS_CGETSET_MAGIC_DEF("startContainer",get,NULL,START_NODE),JS_CGETSET_MAGIC_DEF("startOffset",get,NULL,START_OFFSET),
    JS_CGETSET_MAGIC_DEF("endContainer",get,NULL,END_NODE),JS_CGETSET_MAGIC_DEF("endOffset",get,NULL,END_OFFSET),
    JS_CGETSET_MAGIC_DEF("collapsed",get,NULL,COLLAPSED)
};
static const JSCFunctionListEntry constants[]={
    JS_PROP_INT32_DEF("START_TO_START",0,JS_PROP_ENUMERABLE),JS_PROP_INT32_DEF("START_TO_END",1,JS_PROP_ENUMERABLE),
    JS_PROP_INT32_DEF("END_TO_END",2,JS_PROP_ENUMERABLE),JS_PROP_INT32_DEF("END_TO_START",3,JS_PROP_ENUMERABLE)
};
static const JSCFunctionListEntry functions[]={
    JS_CFUNC_MAGIC_DEF("deleteContents",0,method,DELETE_CONTENTS),JS_CFUNC_MAGIC_DEF("extractContents",0,method,EXTRACT_CONTENTS),
    JS_CFUNC_DEF("createContextualFragment",1,contextual_fragment),
    JS_CFUNC_MAGIC_DEF("cloneContents",0,method,COPY_CONTENTS),
    JS_CGETSET_MAGIC_DEF("commonAncestorContainer",get,NULL,COMMON),
    JS_CFUNC_MAGIC_DEF("setStart",2,method,START),JS_CFUNC_MAGIC_DEF("setEnd",2,method,END),
    JS_CFUNC_MAGIC_DEF("setStartBefore",1,method,START_BEFORE),JS_CFUNC_MAGIC_DEF("setStartAfter",1,method,START_AFTER),
    JS_CFUNC_MAGIC_DEF("setEndBefore",1,method,END_BEFORE),JS_CFUNC_MAGIC_DEF("setEndAfter",1,method,END_AFTER),
    JS_CFUNC_MAGIC_DEF("selectNode",1,method,SELECT_NODE),JS_CFUNC_MAGIC_DEF("selectNodeContents",1,method,SELECT_CONTENTS),
    JS_CFUNC_MAGIC_DEF("collapse",0,method,COLLAPSE),JS_CFUNC_MAGIC_DEF("cloneRange",0,method,CLONE),
    JS_CFUNC_MAGIC_DEF("toString",0,method,STRINGIFY),JS_CFUNC_MAGIC_DEF("compareBoundaryPoints",2,method,COMPARE),
    JS_CFUNC_MAGIC_DEF("comparePoint",2,method,POINT),JS_CFUNC_MAGIC_DEF("isPointInRange",2,method,IN_RANGE),
    JS_CFUNC_MAGIC_DEF("intersectsNode",1,method,INTERSECTS),JS_CFUNC_MAGIC_DEF("detach",0,method,DETACH)
};
static JSClassID selection_class;
static JSValue wrap_range(AsterScript *s,DomLiveRange *r)
{
    if(!JS_IsUndefined(s->selection_range))return JS_DupValue(s->context,s->selection_range);
    JSValue object=JS_NewObjectClass(s->context,range_class);
    if(!JS_IsException(object)){
        ++r->references;JS_SetOpaque(object,r);s->selection_range=JS_DupValue(s->context,object);
    }
    return object;
}
void script_selection_changed(AsterDocument *d)
{
    AsterScript *s=d->script;
    if(!s)return;
    if(!JS_IsUndefined(s->selection_range) && JS_GetOpaque(s->selection_range,range_class)!=d->selection){
        JSValue old=s->selection_range;s->selection_range=JS_UNDEFINED;JS_FreeValue(s->context,old);
    }
    script_control_selection(d->root,false);
}
void script_selection_close(AsterScript *s)
{
    s->document->selection_changed=NULL;
    JS_FreeValue(s->context,s->selection_range);s->selection_range=JS_UNDEFINED;
    JS_FreeValue(s->context,s->selection_object);s->selection_object=JS_UNDEFINED;
}
static JSValue get_selection(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int doc)
{
    (void)argc;(void)argv;AsterScript *s=script_context(ctx);
    if(doc){
        AsterNode *node=script_node(ctx,self);if(!node)return JS_EXCEPTION;
        if(node->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
        if(node->document!=s->document)return JS_NULL;
    }
    if(JS_IsUndefined(s->selection_object)){
        JSValue object=JS_NewObjectClass(ctx,selection_class);
        if(JS_IsException(object))return object;
        JS_SetOpaque(object,s->document);s->selection_object=object;
    }
    return JS_DupValue(ctx,s->selection_object);
}
enum { ANCHOR_NODE, ANCHOR_OFFSET, FOCUS_NODE, FOCUS_OFFSET, IS_COLLAPSED, COUNT, TYPE, DIRECTION };
static JSValue selection_get(JSContext *ctx,JSValueConst self,int field)
{
    AsterDocument *d=JS_GetOpaque2(ctx,self,selection_class);if(!d)return JS_EXCEPTION;
    DomLiveRange *r=d->selection;
    bool collapsed=!r || (r->start.node==r->end.node && r->start.offset==r->end.offset);
    if(field==IS_COLLAPSED)return JS_NewBool(ctx,collapsed);
    if(field==COUNT)return JS_NewUint32(ctx,r?1:0);
    if(field==TYPE)return JS_NewString(ctx,!r?"None":collapsed?"Caret":"Range");
    if(field==DIRECTION)return JS_NewString(ctx,collapsed?"none":d->selection_backward?"backward":"forward");
    bool anchor=field==ANCHOR_NODE || field==ANCHOR_OFFSET;
    DomPoint p=!r?(DomPoint){0}:anchor!=d->selection_backward?r->start:r->end;
    return field==ANCHOR_NODE || field==FOCUS_NODE?script_wrap(script_context(ctx),p.node):JS_NewUint32(ctx,p.offset);
}
enum { GET_RANGE, ADD_RANGE, REMOVE_RANGE, EMPTY, SET_POSITION, EXTEND, BASE_EXTENT,
       COLLAPSE_START, COLLAPSE_END, SELECT_ALL, CONTAINS, SEL_STRING };
static JSValue selection_method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    AsterDocument *d=JS_GetOpaque2(ctx,self,selection_class);if(!d)return JS_EXCEPTION;
    AsterScript *s=script_context(ctx);DomLiveRange *r=d->selection;
    if(op==EMPTY){dom_selection_use(d,NULL,false);return JS_UNDEFINED;}
    if(op==SEL_STRING){
        HtmlBuffer out={0};AsterStatus st=r?dom_range_text(r,&out):ASTER_OK;
        JSValue value=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&out),out.length):script_status(ctx,st);
        html_buffer_free(d->owner,&out);return value;
    }
    if(op==COLLAPSE_START || op==COLLAPSE_END){
        if(!r)return script_dom_error(ctx,"InvalidStateError","Empty selection");
        DomPoint p=op==COLLAPSE_START?r->start:r->end;
        return script_status(ctx,dom_selection_points(d,p,p));
    }
    if(argc<(op==BASE_EXTENT?4:1))return JS_ThrowTypeError(ctx,"Missing selection argument");
    if(op==GET_RANGE){
        uint32_t i;if(JS_ToUint32(ctx,&i,argv[0])<0)return JS_EXCEPTION;
        return !i && r?wrap_range(s,r):script_dom_error(ctx,"IndexSizeError","No range at this index");
    }
    if(op==ADD_RANGE || op==REMOVE_RANGE){
        DomLiveRange *arg=JS_GetOpaque2(ctx,argv[0],range_class);if(!arg)return JS_EXCEPTION;
        if(op==REMOVE_RANGE){
            if(arg!=r)return script_dom_error(ctx,"NotFoundError","Range is not associated with selection");
            dom_selection_use(d,NULL,false);
        }else if(!r && dom_point_root(arg->start.node)==d->root){
            dom_selection_use(d,arg,false);s->selection_range=JS_DupValue(ctx,argv[0]);
        }
        return JS_UNDEFINED;
    }
    DomPoint p={0},q={0};
    bool nullable=op==SET_POSITION;
    if(!nullable || (!JS_IsNull(argv[0]) && !JS_IsUndefined(argv[0]))){
        p.node=script_node(ctx,argv[0]);if(!p.node)return JS_EXCEPTION;
    }
    if(op==SELECT_ALL){
        if(p.node->type==ASTER_NODE_DOCTYPE)return script_dom_error(ctx,"InvalidNodeTypeError","DocumentType boundary");
        if(dom_point_root(p.node)!=d->root)return JS_UNDEFINED;
        return script_status(ctx,dom_selection_points(d,p,(DomPoint){p.node,dom_point_length(p.node)}));
    }
    if(op==CONTAINS){
        if(!r || dom_point_root(p.node)!=d->root)return JS_FALSE;
        q=(DomPoint){p.node,dom_point_length(p.node)};
        bool partial=argc>1 && JS_ToBool(ctx,argv[1]);
        return JS_NewBool(ctx,partial?dom_point_order(p,r->end)<=0 && dom_point_order(q,r->start)>=0:
            dom_point_order(p,r->start)>=0 && dom_point_order(q,r->end)<=0);
    }
    if(argc>=2 && JS_ToUint32(ctx,&p.offset,argv[1])<0)return JS_EXCEPTION;
    if(op==BASE_EXTENT){
        q.node=script_node(ctx,argv[2]);if(!q.node || JS_ToUint32(ctx,&q.offset,argv[3])<0)return JS_EXCEPTION;
    }
    if(!p.node){dom_selection_use(d,NULL,false);return JS_UNDEFINED;}
    if(op==EXTEND && dom_point_root(p.node)!=d->root)return JS_UNDEFINED;
    if(op==EXTEND && !r)return script_dom_error(ctx,"InvalidStateError","Empty selection");
    if(!valid_point(ctx,p) || (op==BASE_EXTENT && !valid_point(ctx,q)))return JS_EXCEPTION;
    if(dom_point_root(p.node)!=d->root || (q.node && dom_point_root(q.node)!=d->root))return JS_UNDEFINED;
    if(op==EXTEND)q=d->selection_backward?r->end:r->start;
    return script_status(ctx,op==EXTEND?dom_selection_points(d,q,p):dom_selection_points(d,p,q.node?q:p));
}
static int selection_init(AsterScript *s,JSValueConst global)
{
    JSContext *ctx=s->context;JS_NewClassID(&selection_class);
    JSClassDef cls={.class_name="Selection"};
    if(script_ensure_class(s->runtime,selection_class,&cls)<0)return -1;
    static const JSCFunctionListEntry funcs[]={
        JS_CGETSET_MAGIC_DEF("anchorNode",selection_get,NULL,ANCHOR_NODE),JS_CGETSET_MAGIC_DEF("anchorOffset",selection_get,NULL,ANCHOR_OFFSET),
        JS_CGETSET_MAGIC_DEF("focusNode",selection_get,NULL,FOCUS_NODE),JS_CGETSET_MAGIC_DEF("focusOffset",selection_get,NULL,FOCUS_OFFSET),
        JS_CGETSET_MAGIC_DEF("isCollapsed",selection_get,NULL,IS_COLLAPSED),JS_CGETSET_MAGIC_DEF("rangeCount",selection_get,NULL,COUNT),
        JS_CGETSET_MAGIC_DEF("type",selection_get,NULL,TYPE),JS_CGETSET_MAGIC_DEF("direction",selection_get,NULL,DIRECTION),
        JS_CFUNC_MAGIC_DEF("getRangeAt",1,selection_method,GET_RANGE),JS_CFUNC_MAGIC_DEF("addRange",1,selection_method,ADD_RANGE),
        JS_CFUNC_MAGIC_DEF("removeRange",1,selection_method,REMOVE_RANGE),JS_CFUNC_MAGIC_DEF("removeAllRanges",0,selection_method,EMPTY),
        JS_CFUNC_MAGIC_DEF("empty",0,selection_method,EMPTY),JS_CFUNC_MAGIC_DEF("collapse",1,selection_method,SET_POSITION),
        JS_CFUNC_MAGIC_DEF("setPosition",1,selection_method,SET_POSITION),JS_CFUNC_MAGIC_DEF("extend",1,selection_method,EXTEND),
        JS_CFUNC_MAGIC_DEF("setBaseAndExtent",4,selection_method,BASE_EXTENT),JS_CFUNC_MAGIC_DEF("collapseToStart",0,selection_method,COLLAPSE_START),
        JS_CFUNC_MAGIC_DEF("collapseToEnd",0,selection_method,COLLAPSE_END),JS_CFUNC_MAGIC_DEF("selectAllChildren",1,selection_method,SELECT_ALL),
        JS_CFUNC_MAGIC_DEF("containsNode",1,selection_method,CONTAINS),JS_CFUNC_MAGIC_DEF("toString",0,selection_method,SEL_STRING)
    };
    static const JSCFunctionListEntry doc[]={JS_CFUNC_MAGIC_DEF("getSelection",0,get_selection,1)};
    static const JSCFunctionListEntry win[]={JS_CFUNC_MAGIC_DEF("getSelection",0,get_selection,0)};
    JSValue proto=JS_NewObject(ctx);
    if(JS_IsException(proto))return -1;
    JSValue ctor=JS_NewCFunction2(ctx,illegal,"Selection",0,JS_CFUNC_constructor,0);
    bool ok=!JS_IsException(ctor) && JS_SetConstructor(ctx,ctor,proto)>=0 &&
        JS_SetPropertyFunctionList(ctx,proto,funcs,sizeof(funcs)/sizeof(*funcs))>=0 &&
        JS_SetPropertyFunctionList(ctx,s->prototypes[1],doc,1)>=0 && JS_SetPropertyFunctionList(ctx,global,win,1)>=0;
    if(ok){
        JS_SetClassProto(ctx,selection_class,JS_DupValue(ctx,proto));
        ok=JS_DefinePropertyValueStr(ctx,global,"Selection",JS_DupValue(ctx,ctor),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE)>=0;
    }
    JS_FreeValue(ctx,ctor);JS_FreeValue(ctx,proto);return ok?0:-1;
}

int script_live_ranges_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    JS_NewClassID(&range_class);
    JSClassDef cls={.class_name="Range",.finalizer=finalize};
    if(script_ensure_class(s->runtime,range_class,&cls)<0)return -1;
    JSValue global=JS_GetGlobalObject(ctx),base=JS_NewObject(ctx),proto=JS_UNDEFINED;
    JSValue abstract=JS_UNDEFINED,ctor=JS_UNDEFINED;
    bool ok=!JS_IsException(base);
    if(ok){abstract=JS_NewCFunction2(ctx,illegal,"AbstractRange",0,JS_CFUNC_constructor,0);ok=!JS_IsException(abstract);}
    if(ok)ok=JS_SetConstructor(ctx,abstract,base)>=0 && JS_SetPropertyFunctionList(ctx,base,bounds,sizeof(bounds)/sizeof(*bounds))>=0;
    if(ok){proto=JS_NewObjectProto(ctx,base);ok=!JS_IsException(proto);}
    if(ok){ctor=JS_NewCFunction2(ctx,construct,"Range",0,JS_CFUNC_constructor,0);ok=!JS_IsException(ctor);}
    if(ok)ok=JS_SetPrototype(ctx,ctor,abstract)>=0 && JS_SetConstructor(ctx,ctor,proto)>=0 &&
        JS_SetPropertyFunctionList(ctx,proto,functions,sizeof(functions)/sizeof(*functions))>=0 &&
        JS_SetPropertyFunctionList(ctx,proto,constants,sizeof(constants)/sizeof(*constants))>=0 &&
        JS_SetPropertyFunctionList(ctx,ctor,constants,sizeof(constants)/sizeof(*constants))>=0;
    if(ok){
        JS_SetClassProto(ctx,range_class,JS_DupValue(ctx,proto));
        static const JSCFunctionListEntry docs[]={JS_CFUNC_DEF("createRange",0,document_range)};
        int flags=JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE;
        ok=JS_SetPropertyFunctionList(ctx,s->prototypes[1],docs,1)>=0 &&
           JS_DefinePropertyValueStr(ctx,global,"AbstractRange",JS_DupValue(ctx,abstract),flags)>=0 &&
           JS_DefinePropertyValueStr(ctx,global,"Range",JS_DupValue(ctx,ctor),flags)>=0;
    }
    if(ok)ok=selection_init(s,global)>=0;
    JS_FreeValue(ctx,global);JS_FreeValue(ctx,base);JS_FreeValue(ctx,proto);JS_FreeValue(ctx,abstract);JS_FreeValue(ctx,ctor);
    return ok?0:-1;
}
