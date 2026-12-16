/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
enum { NS_CREATE,NS_SET,NS_GET,NS_HAS,NS_REMOVE,NS_ATTRIBUTE };
static JSValue namespace_method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int magic)
{
    AsterScript *s=script_context(ctx); AsterNode *n=script_node(ctx,self); if (!n) return JS_EXCEPTION;
    if (argc<(magic==NS_SET ? 3 : 2)) return JS_ThrowTypeError(ctx,"Namespace and name arguments are required");
    if (n->type!=((magic==NS_CREATE || magic==NS_ATTRIBUTE) ? ASTER_NODE_DOCUMENT : ASTER_NODE_ELEMENT)) return JS_ThrowTypeError(ctx,"Invalid namespace method receiver");
    size_t uri_length=0,name_length=0; const char *uri=NULL,*name=NULL; JSValue result=JS_UNDEFINED;
    if (!JS_IsNull(argv[0]) && !JS_IsUndefined(argv[0])) { uri=JS_ToCStringLen(ctx,&uri_length,argv[0]); if (!uri) return JS_EXCEPTION; }
    name=JS_ToCStringLen(ctx,&name_length,argv[1]);
    if (!name) { JS_FreeCString(ctx,uri); return JS_EXCEPTION; }
    bool creates=magic==NS_CREATE || magic==NS_SET || magic==NS_ATTRIBUTE; size_t prefix_length=0;
    if (creates && !dom_api_qname(name,name_length,magic!=NS_CREATE,&prefix_length)) { result=script_dom_error(ctx,"InvalidCharacterError","Invalid qualified name"); goto done; }
    bool xml=prefix_length==3 && !memcmp(name,"xml",3);
    bool xmlns=(prefix_length==5 && !memcmp(name,"xmlns",5)) || (name_length==5 && !memcmp(name,"xmlns",5));
    bool xml_uri=uri_length==36 && !memcmp(uri,"http://www.w3.org/XML/1998/namespace",36);
    bool xmlns_uri=uri_length==29 && !memcmp(uri,"http://www.w3.org/2000/xmlns/",29);
    if (creates && ((prefix_length && !uri_length) || (xml && !xml_uri) || (xmlns && !xmlns_uri) || (xmlns_uri && !xmlns))) {
        result=script_dom_error(ctx,"NamespaceError","Qualified name does not match its namespace"); goto done;
    }
    AsterNamespace ns; AsterStatus status=dom_namespace(n->document,uri,uri_length,creates,&ns);
    if (status==ASTER_NOT_FOUND) { result=magic==NS_GET ? JS_NULL : magic==NS_HAS ? JS_FALSE : JS_UNDEFINED; goto done; }
    if (status!=ASTER_OK) { result=script_status(ctx,status); goto done; }
    if (magic==NS_CREATE || magic==NS_ATTRIBUTE) {
        if(magic==NS_CREATE && ns==ASTER_NS_HTML && n->document==s->document && s->definitions){
            char *prefix=NULL;
            if(prefix_length){prefix=aster_allocate(s->owner,prefix_length+1);if(!prefix){result=JS_ThrowOutOfMemory(ctx);goto done;}
                memcpy(prefix,name,prefix_length);prefix[prefix_length]=0;}
            result=script_custom_create(s,n->document,name+(prefix_length?prefix_length+1:0),prefix);
            aster_free(s->owner,prefix);
            if(!JS_IsUndefined(result))goto done;
        }
        AsterNode *created=dom_new(n->document,magic==NS_CREATE ? ASTER_NODE_ELEMENT : ASTER_NODE_ATTRIBUTE,ns,name+(prefix_length ? prefix_length+1 : 0),NULL,0);
        if (!created) { result=JS_ThrowOutOfMemory(ctx); goto done; }
        if (prefix_length) {
            created->prefix=aster_allocate(s->owner,prefix_length+1);
            if (!created->prefix) { dom_discard(created); result=JS_ThrowOutOfMemory(ctx); goto done; }
            memcpy(created->prefix,name,prefix_length); created->prefix[prefix_length]=0;
        }
        result=script_wrap(s,created);
    } else if (magic==NS_SET) {
        size_t length; const char *value=JS_ToCStringLen(ctx,&length,argv[2]);
        if (!value) { result=JS_EXCEPTION; goto done; }
        HtmlBuffer prefix={0};
        if (prefix_length && !html_buffer_append(s->owner,&prefix,name,prefix_length)) status=ASTER_NOMEM;
        else status=dom_attribute(n,ns,html_string(&prefix),name+(prefix_length ? prefix_length+1 : 0),value,length);
        html_buffer_free(s->owner,&prefix); JS_FreeCString(ctx,value);
        result=script_status(ctx,status);
    } else {
        result=magic==NS_GET ? JS_NULL : magic==NS_HAS ? JS_FALSE : JS_UNDEFINED;
        for (size_t i=0;i<n->attribute_count;++i) {
            DomAttribute *attr=&n->attributes[i];
            if (attr->ns!=ns || attr->name.length!=name_length || memcmp(html_string(&attr->name),name,name_length)) continue;
            if (magic==NS_GET) result=JS_NewStringLen(ctx,html_string(&attr->value),attr->value.length);
            else if (magic==NS_HAS) result=JS_TRUE;
            else {
                result=script_status(ctx,dom_remove_attribute_at(n,i));
            }
            break;
        }
    }
    if (!JS_IsException(result) && (creates || magic==NS_REMOVE)) {
        status=script_sync(s);
        if (status!=ASTER_OK) { JS_FreeValue(ctx,result); result=script_status(ctx,status); }
    }
done:
    if(s->custom_head)script_custom_flush(s);
    JS_FreeCString(ctx,uri); JS_FreeCString(ctx,name); return result;
}
#define NS_CFUNC_MAGIC_DEF(name, length, func1, magic) { name, JS_PROP_C_W_E, JS_DEF_CFUNC, magic, .u = { .func = { length, JS_CFUNC_generic_magic, { .generic_magic = func1 } } } }
AsterStatus script_namespace_init(AsterScript *s)
{
    static const JSCFunctionListEntry document[]={NS_CFUNC_MAGIC_DEF("createElementNS",2,namespace_method,NS_CREATE),NS_CFUNC_MAGIC_DEF("createAttributeNS",2,namespace_method,NS_ATTRIBUTE)};
    static const JSCFunctionListEntry element[]={
        NS_CFUNC_MAGIC_DEF("setAttributeNS",3,namespace_method,NS_SET),NS_CFUNC_MAGIC_DEF("getAttributeNS",2,namespace_method,NS_GET),
        NS_CFUNC_MAGIC_DEF("hasAttributeNS",2,namespace_method,NS_HAS),NS_CFUNC_MAGIC_DEF("removeAttributeNS",2,namespace_method,NS_REMOVE)};
    if (JS_SetPropertyFunctionList(s->context,s->prototypes[1],document,2)<0 ||
        JS_SetPropertyFunctionList(s->context,s->prototypes[3],element,sizeof(element)/sizeof(*element))<0) return ASTER_NOMEM;
    return ASTER_OK;
}
