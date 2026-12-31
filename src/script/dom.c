/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "../dom/named.h"
#include "live_range.h"
#include "select.h"
#include "edit.h"
#include "document_style.h"
#include "tree_internal.h"
#include "selector_internal.h"
#include "validation.h"
enum { P_TYPE,P_NAME,P_LOCAL,P_NS,P_OWNER,P_PARENT,P_FIRST,P_LAST,P_NEXT,P_PREV,
       P_PARENT_ELEMENT,P_FIRST_ELEMENT,P_LAST_ELEMENT,P_CHILD_ELEMENT_COUNT,P_NEXT_ELEMENT,P_PREV_ELEMENT,
       P_DOCUMENT_ELEMENT,P_BODY,P_HEAD,P_CHILDREN,P_ELEMENTS,P_TEXT,P_VALUE,P_CONTENT,
       P_ID,P_CLASS,P_SIZE,P_CONNECTED,P_READY,P_CURRENT_SCRIPT,P_INNER,P_OUTER,P_PREFIX,P_VIEW,P_TARGET,P_FRAME_WINDOW,P_FRAME_DOCUMENT,P_TITLE,P_INNER_TEXT,P_OUTER_TEXT,P_HIDDEN,P_VISIBILITY_STATE };
enum { M_APPEND,M_INSERT,M_REMOVE_CHILD,M_REPLACE,M_CREATE_ELEMENT,M_CREATE_TEXT,
       M_CREATE_COMMENT,M_CREATE_FRAGMENT,M_GET_ID,M_GET_TAG,M_SET_ATTR,M_GET_ATTR,M_HAS_ATTR,
       M_REMOVE_ATTR,M_CONTAINS,M_HAS_CHILDREN,M_CLONE,M_WRITE,M_WRITELN,M_QUERY,M_QUERY_ALL,M_MATCHES,M_CLOSEST,M_EQUAL_NODE,M_SAME_NODE,M_COMPARE_POSITION };
static AsterNode *walk_next(AsterNode *n,AsterNode *root)
{
    if (n->first) return n->first;
    while (n && n!=root) { if (n->next) return n->next; n=n->parent; }
    return NULL;
}
static AsterNode *element_child(AsterNode *n,const char *name)
{
    for (AsterNode *c=n ? n->first : NULL;c;c=c->next)
        if (c->type==ASTER_NODE_ELEMENT && (!name || dom_is(c,name))) return c;
    return NULL;
}
static bool text_content(AsterNode *n,HtmlBuffer *out)
{
    if ((n->type==ASTER_NODE_ATTRIBUTE || n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA) || n->type==ASTER_NODE_COMMENT || n->type==ASTER_NODE_PI)
        return html_buffer_append(n->document->owner,out,html_string(&n->data),n->data.length);
    for (AsterNode *c=n->first;c;c=walk_next(c,n))
        if ((c->type==ASTER_NODE_TEXT || c->type==ASTER_NODE_CDATA) && !html_buffer_append(n->document->owner,out,html_string(&c->data),c->data.length)) return false;
    return true;
}
static const char *attribute_name(int magic) { return magic==P_ID ? "id" : magic==P_CLASS ? "class" : magic==P_TITLE ? "title" : "size"; }
static AsterStatus parse_fragment_impl(AsterNode *context,const char *text,size_t length,
                                       bool runnable_scripts,bool allow_declarative_shadow,AsterNode **out)
{
    *out=NULL;
#if XML_ENABLE
    if(context->document->xml_kind){
        AsterStatus status=dom_xml_parse(context->document,context,text,length,out);
        if(status==ASTER_OK)aster_node_retain(*out);
        return status;
    }
#endif
    AsterHTMLParser *parser=NULL;
    AsterHTMLOptions options={.scripting=true};
    AsterStatus status=aster_html_parser_create(context->document,context,&options,&parser);
    if(status!=ASTER_OK)return status;
    parser->runnable_fragment_scripts=runnable_scripts;
    parser->allow_declarative_shadow=allow_declarative_shadow;
    /* QuickJS exports DOMString as WTF-8. Unlike a byte resource, unpaired
     * surrogates must survive this boundary. Decode in bounded chunks. */
    uint32_t points[128]; size_t count=0;
    for (size_t i=0;i<length && status==ASTER_OK;) {
        uint32_t c=(unsigned char)text[i++]; unsigned extra=0;
        if (c>=0xf0) { c&=7; extra=3; }
        else if (c>=0xe0) { c&=15; extra=2; }
        else if (c>=0xc0) { c&=31; extra=1; }
        while (extra-- && i<length) c=(c<<6)|((unsigned char)text[i++]&63);
        points[count++]=c;
        if (count==128) { status=html_tokenizer_codepoints(&parser->tokenizer,points,count,false); count=0; }
    }
    if (status==ASTER_OK) status=html_tokenizer_codepoints(&parser->tokenizer,points,count,true);
    if(status==ASTER_OK){
        *out=aster_html_parser_result(parser);
        aster_node_retain(*out);
    }
    aster_html_parser_destroy(parser);
    return status;
}
/* Return a retained, detached fragment. Both Range and the markup setters use
 * the same contextual tree builder. Script eligibility is fixed at creation. */
AsterStatus script_parse_fragment(AsterNode *context,const char *text,size_t length,
                                  bool runnable_scripts,AsterNode **out)
{ return parse_fragment_impl(context,text,length,runnable_scripts,false,out); }
static AsterStatus markup_opts(AsterScript *s,AsterNode *context,AsterNode *parent,AsterNode *replace,
                               AsterNode *before,const char *text,size_t length,bool clear,bool allow_declarative_shadow)
{
    AsterNode *fragment=NULL;
    AsterStatus status=parse_fragment_impl(context,text,length,false,allow_declarative_shadow,&fragment);
    if(status!=ASTER_OK)return status;
#if XML_ENABLE
    bool xml=context->document->xml_kind!=0;
    if(xml)status=dom_adopt(parent->document,fragment);
#endif
    if(status==ASTER_OK){
        if(clear)status=dom_replace_all(parent,fragment);
        else if(replace)status=aster_node_replace(parent,fragment,replace);
        else status=aster_node_insert(parent,fragment,before);
    }
    aster_node_release(fragment);
#if XML_ENABLE
    if(xml)dom_discard(fragment);
#endif
    return status==ASTER_OK ? script_sync(s) : status;
}
static AsterStatus markup(AsterScript *s,AsterNode *context,AsterNode *parent,AsterNode *replace,
                           AsterNode *before,const char *text,size_t length,bool clear)
{ return markup_opts(s,context,parent,replace,before,text,length,clear,false); }
typedef enum { BEFORE_BEGIN, AFTER_BEGIN, BEFORE_END, AFTER_END, INVALID_POSITION } AdjacentPosition;
static AdjacentPosition adjacent_position(const char *position,size_t length)
{
    static const char *const names[]={"beforebegin","afterbegin","beforeend","afterend"};
    for(size_t i=0;i<sizeof(names)/sizeof(*names);++i){
        if(strlen(names[i])!=length)continue;
        size_t j=0;
        while(j<length){
            char c=position[j];
            if(c>='A' && c<='Z')c=(char)(c-'A'+'a');
            if(c!=names[i][j])break;
            ++j;
        }
        if(j==length)return (AdjacentPosition)i;
    }
    return INVALID_POSITION;
}
static JSValue insert_adjacent_html(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *node=script_node(ctx,self);
    if(!node)return JS_EXCEPTION;
    if(node->type!=ASTER_NODE_ELEMENT || argc<2)return JS_ThrowTypeError(ctx,"Expected Element, position and markup");
    size_t length;
    const char *name=JS_ToCStringLen(ctx,&length,argv[0]);
    if(!name)return JS_EXCEPTION;
    AdjacentPosition position=adjacent_position(name,length);
    JS_FreeCString(ctx,name);
    const char *text=JS_ToCStringLen(ctx,&length,argv[1]);
    if(!text)return JS_EXCEPTION;
    AsterScript *s=script_context(ctx);
    bool outside=position==BEFORE_BEGIN || position==AFTER_END;
    AsterNode *parent=outside?node->parent:node;
    JSValue result;
    if(position==INVALID_POSITION)result=script_dom_error(ctx,"SyntaxError","Unknown insertion position");
    else if(!parent || parent->type==ASTER_NODE_DOCUMENT)
        result=script_dom_error(ctx,"NoModificationAllowedError","Cannot insert beside this element");
    else{
        AsterNode *before=NULL,*context=parent;
        if(position==BEFORE_BEGIN)before=node;
        else if(position==AFTER_BEGIN)before=node->first;
        else if(position==AFTER_END)before=node->next;
        if(context->type!=ASTER_NODE_ELEMENT || (!context->document->xml_kind && dom_is(context,"html")))
            context=dom_new(node->document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"body",NULL,0);
        AsterStatus status=context?markup(s,context,parent,NULL,before,text,length,false):ASTER_NOMEM;
        if(s->custom_head)script_custom_flush(s);
        result=status==ASTER_CORRUPT?script_dom_error(ctx,"SyntaxError","Malformed XML fragment"):script_status(ctx,status);
    }
    JS_FreeCString(ctx,text);
    return result;
}
static JSValue insert_adjacent_element(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *node=script_node(ctx,self);
    if(!node)return JS_EXCEPTION;
    if(node->type!=ASTER_NODE_ELEMENT || argc<2)return JS_ThrowTypeError(ctx,"Expected Element, position and element");
    size_t length=0;
    const char *name=JS_ToCStringLen(ctx,&length,argv[0]);
    if(!name)return JS_EXCEPTION;
    AdjacentPosition position=adjacent_position(name,length);
    JS_FreeCString(ctx,name);
    AsterNode *target=script_node(ctx,argv[1]);
    if(!target)return JS_EXCEPTION;
    if(target->type!=ASTER_NODE_ELEMENT)return JS_ThrowTypeError(ctx,"Element required");
    if(position==INVALID_POSITION)return script_dom_error(ctx,"SyntaxError","Unknown insertion position");
    bool outside=position==BEFORE_BEGIN || position==AFTER_END;
    AsterNode *parent=outside?node->parent:node;
    if(!parent)return JS_NULL;
    AsterNode *before=NULL;
    if(position==BEFORE_BEGIN)before=node;
    else if(position==AFTER_BEGIN)before=node->first;
    else if(position==AFTER_END)before=node->next;
    AsterScript *s=script_context(ctx);
    AsterStatus status=aster_node_insert(parent,target,before);
    if(status==ASTER_INVALID)return script_dom_error(ctx,"HierarchyRequestError","Invalid tree insertion");
    if(status!=ASTER_OK)return script_status(ctx,status);
    if(s->custom_head)script_custom_flush(s);
    if(script_sync(s)!=ASTER_OK)return JS_EXCEPTION;
    return script_wrap(s,target);
}
static JSValue insert_adjacent_text(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *node=script_node(ctx,self);
    if(!node)return JS_EXCEPTION;
    if(node->type!=ASTER_NODE_ELEMENT || argc<2)return JS_ThrowTypeError(ctx,"Expected Element, position and text");
    size_t pos_len=0,text_len=0;
    const char *name=JS_ToCStringLen(ctx,&pos_len,argv[0]);
    if(!name)return JS_EXCEPTION;
    AdjacentPosition position=adjacent_position(name,pos_len);
    JS_FreeCString(ctx,name);
    const char *text=JS_ToCStringLen(ctx,&text_len,argv[1]);
    if(!text)return JS_EXCEPTION;
    if(position==INVALID_POSITION){
        JS_FreeCString(ctx,text);
        return script_dom_error(ctx,"SyntaxError","Unknown insertion position");
    }
    bool outside=position==BEFORE_BEGIN || position==AFTER_END;
    AsterNode *parent=outside?node->parent:node;
    if(!parent){JS_FreeCString(ctx,text);return JS_UNDEFINED;}
    AsterNode *text_node=dom_new(node->document,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text,text_len);
    JS_FreeCString(ctx,text);
    if(!text_node)return JS_ThrowOutOfMemory(ctx);
    AsterNode *before=NULL;
    if(position==BEFORE_BEGIN)before=node;
    else if(position==AFTER_BEGIN)before=node->first;
    else if(position==AFTER_END)before=node->next;
    AsterScript *s=script_context(ctx);
    AsterStatus status=aster_node_insert(parent,text_node,before);
    if(status!=ASTER_OK){
        dom_discard(text_node);
        if(status==ASTER_INVALID)return script_dom_error(ctx,"HierarchyRequestError","Invalid tree insertion");
        return script_status(ctx,status);
    }
    if(s->custom_head)script_custom_flush(s);
    return script_status(ctx,script_sync(s));
}
static JSValue get(JSContext *ctx,JSValueConst self,int magic)
{
    AsterScript *s=script_context(ctx); AsterNode *n=script_node(ctx,self); if (!n) return JS_EXCEPTION;
    AsterNode *result=NULL;
    switch (magic) {
    case P_TYPE: return JS_NewInt32(ctx,n->type);
    case P_TARGET:
        if (n->type!=ASTER_NODE_PI) return JS_ThrowTypeError(ctx,"ProcessingInstruction required");
        return JS_NewStringLen(ctx,html_string(&n->name),n->name.length);
    case P_VIEW: return n->document==s->document ? JS_GetGlobalObject(ctx) : JS_NULL;
    case P_PREFIX: return n->prefix ? JS_NewString(ctx,n->prefix) : JS_NULL;
    case P_LOCAL: return (n->type==ASTER_NODE_ELEMENT || n->type==ASTER_NODE_ATTRIBUTE) ? JS_NewStringLen(ctx,html_string(&n->name),n->name.length) : JS_NULL;
    case P_NAME: {
        if (n->type==ASTER_NODE_DOCUMENT) return JS_NewString(ctx,"#document");
        if (n->type==ASTER_NODE_FRAGMENT) return JS_NewString(ctx,"#document-fragment");
        if (n->type==ASTER_NODE_CDATA) return JS_NewString(ctx,"#cdata-section");
        if (n->type==ASTER_NODE_TEXT) return JS_NewString(ctx,"#text");
        if (n->type==ASTER_NODE_COMMENT) return JS_NewString(ctx,"#comment");
        if ((n->type!=ASTER_NODE_ELEMENT && n->type!=ASTER_NODE_ATTRIBUTE) || (n->type==ASTER_NODE_ATTRIBUTE && !n->prefix) || (n->ns!=ASTER_NS_HTML && !n->prefix)) return JS_NewStringLen(ctx,html_string(&n->name),n->name.length);
        HtmlBuffer name={0};
        if ((n->prefix && (!html_buffer_append(s->owner,&name,n->prefix,strlen(n->prefix)) || !html_buffer_cp(s->owner,&name,':'))) ||
            !html_buffer_append(s->owner,&name,html_string(&n->name),n->name.length)) { html_buffer_free(s->owner,&name); return JS_ThrowOutOfMemory(ctx); }
        if (n->type==ASTER_NODE_ELEMENT && dom_html_element(n)) for (size_t i=0;i<name.length;++i) if (name.data[i]>='a' && name.data[i]<='z') name.data[i]-=32;
        JSValue v=JS_NewStringLen(ctx,name.data,name.length); html_buffer_free(s->owner,&name); return v;
    }
    case P_NS: {
        AsterStringView uri=aster_node_namespace_uri(n);
        return uri.length ? JS_NewStringLen(ctx,uri.data,uri.length) : JS_NULL;
    }
    case P_OWNER: result=n->type==ASTER_NODE_DOCUMENT ? NULL : n->document->root; break;
    case P_PARENT: result=n->parent; break;
    case P_FIRST: result=n->first; break;
    case P_LAST: result=n->last; break;
    case P_NEXT: result=n->next; break;
    case P_PREV: result=n->prev; break;
    case P_PARENT_ELEMENT: result=(n->parent && n->parent->type==ASTER_NODE_ELEMENT) ? n->parent : NULL; break;
    case P_FIRST_ELEMENT:
        for (AsterNode *c=n->first;c;c=c->next) if (c->type==ASTER_NODE_ELEMENT) { result=c; break; }
        break;
    case P_LAST_ELEMENT:
        for (AsterNode *c=n->last;c;c=c->prev) if (c->type==ASTER_NODE_ELEMENT) { result=c; break; }
        break;
    case P_CHILD_ELEMENT_COUNT: {
        uint32_t count=0;
        for (AsterNode *c=n->first;c;c=c->next) if (c->type==ASTER_NODE_ELEMENT) ++count;
        return JS_NewUint32(ctx,count);
    }
    case P_NEXT_ELEMENT:
        for (AsterNode *c=n->next;c;c=c->next) if (c->type==ASTER_NODE_ELEMENT) { result=c; break; }
        break;
    case P_PREV_ELEMENT:
        for (AsterNode *c=n->prev;c;c=c->prev) if (c->type==ASTER_NODE_ELEMENT) { result=c; break; }
        break;
    case P_FRAME_WINDOW:
        if (!dom_is(n,"iframe")) return JS_ThrowTypeError(ctx,"HTMLIFrameElement required");
#if ENABLE_IFRAME
        return script_iframe_content_window(s, n);
#else
        return JS_NULL; /* Single-window hosts have no child browsing context. */
#endif
    case P_FRAME_DOCUMENT:
        if (!dom_is(n,"iframe")) return JS_ThrowTypeError(ctx,"HTMLIFrameElement required");
#if ENABLE_IFRAME
        return script_iframe_content_document(s, n);
#else
        return JS_NULL;
#endif
    case P_CONTENT: result=n->template_content; break;
    case P_CURRENT_SCRIPT: result=n->document->current_script; break;
    case P_HIDDEN: case P_VISIBILITY_STATE:
        if(n->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document required");
        if(magic==P_HIDDEN)return JS_NewBool(ctx,!aster_document_visible(n->document));
        return JS_NewString(ctx,aster_document_visible(n->document)?"visible":"hidden");
    case P_READY: return JS_NewString(ctx,n->document->ready_state==0 ? "loading" : n->document->ready_state==1 ? "interactive" : "complete");
    case P_DOCUMENT_ELEMENT: result=element_child(n->document->root,NULL); break;
    case P_BODY: case P_HEAD:
        result=element_child(element_child(n->document->root,"html"),magic==P_BODY ? "body" : "head");
        if (!result && magic==P_BODY) result=element_child(element_child(n->document->root,"html"),"frameset"); break;
    case P_CHILDREN: case P_ELEMENTS: {
        JSValue list=JS_NewArray(ctx); uint32_t i=0;
        for (AsterNode *c=n->first;c;c=c->next) if (magic==P_CHILDREN || c->type==ASTER_NODE_ELEMENT) {
            JSValue v=script_wrap(s,c);
            if (JS_IsException(v) || JS_SetPropertyUint32(ctx,list,i++,v)<0) { JS_FreeValue(ctx,list); return JS_EXCEPTION; }
        }
        return list;
    }
    case P_INNER_TEXT: case P_OUTER_TEXT: {
        if(n->type!=ASTER_NODE_ELEMENT || n->ns!=ASTER_NS_HTML)return JS_ThrowTypeError(ctx,"HTMLElement required");
        HtmlBuffer text={0};
        AsterStatus status=n->document==s->document?css_rendered_text(n,&text):ASTER_NOT_FOUND;
        if(status==ASTER_NOT_FOUND)status=text_content(n,&text)?ASTER_OK:ASTER_NOMEM;
        JSValue v=status==ASTER_OK?JS_NewStringLen(ctx,html_string(&text),text.length):script_status(ctx,status);
        html_buffer_free(s->owner,&text);
        return v;
    }
    case P_TEXT: case P_VALUE: {
        if (n->type==ASTER_NODE_DOCUMENT || n->type==ASTER_NODE_DOCTYPE ||
            (magic==P_VALUE && n->type!=ASTER_NODE_ATTRIBUTE && n->type!=ASTER_NODE_TEXT && n->type!=ASTER_NODE_CDATA && n->type!=ASTER_NODE_COMMENT && n->type!=ASTER_NODE_PI)) return JS_NULL;
        HtmlBuffer text={0}; bool ok=text_content(n,&text);
        JSValue v=ok ? JS_NewStringLen(ctx,html_string(&text),text.length) : JS_ThrowOutOfMemory(ctx);
        html_buffer_free(s->owner,&text); return v;
    }
    case P_ID: case P_CLASS: case P_TITLE: case P_SIZE: {
        AsterStringView value=aster_node_attribute(n,attribute_name(magic),NULL);
        return JS_NewStringLen(ctx,value.data,value.length);
    }
    case P_INNER: case P_OUTER: {
        HtmlBuffer html={0}; AsterStatus status=dom_serialize(n,magic==P_OUTER,&html);
        JSValue value=status==ASTER_OK ? JS_NewStringLen(ctx,html_string(&html),html.length) : status==ASTER_CORRUPT ? script_dom_error(ctx,"InvalidStateError","Cannot serialize XML") : script_status(ctx,status);
        html_buffer_free(s->owner,&html); return value;
    }
    case P_CONNECTED:
        n=dom_tree_root(n,true);
        return JS_NewBool(ctx,n==n->document->root);
    default: return JS_UNDEFINED;
    }
    return script_wrap(s,result);
}
static JSValue set_property(JSContext *ctx,JSValueConst self,JSValueConst value,int magic)
{
    AsterScript *s=script_context(ctx); AsterNode *n=script_node(ctx,self); if (!n) return JS_EXCEPTION;
    uint64_t hp0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    if (magic==P_VALUE && n->type!=ASTER_NODE_ATTRIBUTE && n->type!=ASTER_NODE_TEXT && n->type!=ASTER_NODE_CDATA && n->type!=ASTER_NODE_COMMENT && n->type!=ASTER_NODE_PI) return JS_UNDEFINED;
    if (magic==P_TEXT && (n->type==ASTER_NODE_DOCUMENT || n->type==ASTER_NODE_DOCTYPE)) return JS_UNDEFINED;
    if (magic==P_OUTER && !n->parent) return JS_UNDEFINED;
    bool rendered=magic==P_INNER_TEXT || magic==P_OUTER_TEXT;
    if(rendered && (n->type!=ASTER_NODE_ELEMENT || n->ns!=ASTER_NS_HTML))return JS_ThrowTypeError(ctx,"HTMLElement required");
    bool null_empty=JS_IsNull(value) && (rendered || magic==P_TEXT || magic==P_VALUE || magic==P_INNER || magic==P_OUTER);
    size_t length=0; const char *text=""; bool free_text=false;
    if (!null_empty) {
        if (!aster_qjs_ascii_view(value,&text,&length)) {
            text=JS_ToCStringLen(ctx,&length,value);
            if (!text) return JS_EXCEPTION;
            free_text=true;
        }
    }
    AsterStatus status=ASTER_OK;
    if(rendered){
        if(magic==P_OUTER_TEXT && !n->parent){
            if(free_text)JS_FreeCString(ctx,text);
            return script_dom_error(ctx,"NoModificationAllowedError","Element has no parent");
        }
        status=dom_set_rendered_text(n,(AsterStringView){text,length},magic==P_OUTER_TEXT);
    }
    else if (magic==P_INNER) status=markup(s,dom_shadow_host(n)?dom_shadow_host(n):n,n->template_content ? n->template_content : n,NULL,NULL,text,length,true);
    else if (magic==P_OUTER) {
        if (n->parent->type==ASTER_NODE_DOCUMENT) {
            if (free_text) JS_FreeCString(ctx,text);
    if(s->custom_head)script_custom_flush(s);
            return script_dom_error(ctx,"NoModificationAllowedError","Cannot replace a document child through outerHTML");
        }
        else {
            AsterNode *context=n->parent;
            if (context->type!=ASTER_NODE_ELEMENT) context=dom_new(n->document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"body",NULL,0);
            if (!context) status=ASTER_NOMEM;
            else status=markup(s,context,n->parent,n,n,text,length,false);
        }
    }
    else if (magic==P_ID || magic==P_CLASS || magic==P_TITLE || magic==P_SIZE) status=aster_node_set_attribute(n,attribute_name(magic),text,length);
    else if ((n->type==ASTER_NODE_ATTRIBUTE || n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA) || n->type==ASTER_NODE_COMMENT || n->type==ASTER_NODE_PI) status=aster_node_set_data(n,text,length);
    else {
        if (length && n->first && n->first==n->last && n->first->type==ASTER_NODE_TEXT &&
            !n->first->binding && !s->owner->observe_mutation && !s->owner->live_ranges &&
            !s->owner->node_iterators && !n->document->custom_tree && !dom_shadow_root(n) &&
            !(n->dom_flags & (DOM_TAG_STYLE_LINK|DOM_TAG_SELECT|DOM_TAG_OPTION|DOM_TAG_OPTGROUP)) &&
            !(n->script_flags & DOM_SCRIPT_ELEMENT) &&
            !(n->ns==ASTER_NS_HTML && dom_name_in(n,"textarea title slot"))) {
            if (n->first->data.length==length && !memcmp(html_string(&n->first->data),text,length))
                status=ASTER_OK;
            else
                status=aster_node_set_data(n->first,text,length);
        } else {
            AsterNode *child=length ? dom_new(n->document,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text,length) : NULL;
            if (length && !child) status=ASTER_NOMEM;
            else status=dom_replace_all(n,child);
        }
    }
    if (free_text) JS_FreeCString(ctx,text);
    if(s->custom_head)script_custom_flush(s);
    if (status==ASTER_OK) status=script_sync(s);
    if (hp0) {
        uint64_t dt=aster_now_ns(s->owner)-hp0;
        s->hotpath.str_bytes_in+=length;
        if (magic==P_CLASS) { ++s->hotpath.set_class_cnt; s->hotpath.set_class_ns+=dt; }
        else if (magic==P_INNER || magic==P_OUTER) { ++s->hotpath.inner_html_cnt; s->hotpath.inner_html_ns+=dt; }
        else if (magic==P_TEXT || magic==P_VALUE || magic==P_INNER_TEXT || magic==P_OUTER_TEXT) { ++s->hotpath.set_text_cnt; s->hotpath.set_text_ns+=dt; }
        else { ++s->hotpath.set_attr_cnt; s->hotpath.set_attr_ns+=dt; }
    }
    if (rendered && status==ASTER_INVALID)return script_dom_error(ctx,"HierarchyRequestError","Invalid tree insertion");
    if (status==ASTER_CORRUPT) return script_dom_error(ctx,"SyntaxError","Malformed XML fragment");
    return script_status(ctx,status);
}
static JSValue set(JSContext *ctx,JSValueConst self,JSValueConst value,int magic)
{
    AsterScript *s=script_context(ctx);
    if (!s) return JS_ThrowTypeError(ctx,"Context has been detached");
    Aster *a=s->owner;
    if (!a->binding_time_ns) return set_property(ctx,self,value,magic);
    uint64_t start=aster_now_ns(a);
    JSValue result=set_property(ctx,self,value,magic);
    *a->binding_time_ns+=aster_now_ns(a)-start;
    return result;
}
static JSValue method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int magic)
{
    AsterScript *s=script_context(ctx); AsterNode *n=script_node(ctx,self); if (!n) return JS_EXCEPTION;
    JSValueConst first=argc ? argv[0] : JS_UNDEFINED;
    AsterStatus status=ASTER_OK; AsterNode *child=NULL,*result=NULL;
    if (magic!=M_CREATE_FRAGMENT && magic!=M_HAS_CHILDREN && magic!=M_CLONE && magic!=M_WRITE && magic!=M_WRITELN && argc<1)
        return JS_ThrowTypeError(ctx,"An argument is required");
    if (magic>=M_CREATE_ELEMENT && magic<=M_CREATE_FRAGMENT && n->type!=ASTER_NODE_DOCUMENT)
        return JS_ThrowTypeError(ctx,"Document receiver required");
    if (magic>=M_SET_ATTR && magic<=M_REMOVE_ATTR && n->type!=ASTER_NODE_ELEMENT)
        return JS_ThrowTypeError(ctx,"Element receiver required");
    switch (magic) {
    case M_APPEND: case M_INSERT: case M_REMOVE_CHILD: case M_REPLACE: {
        child=script_node(ctx,first); if (!child) return JS_EXCEPTION;
        AsterNode *before=NULL;
        if (magic==M_INSERT || magic==M_REPLACE) {
            if (argc<2) return JS_ThrowTypeError(ctx,"Two arguments required");
            if (!JS_IsNull(argv[1])) { before=script_node(ctx,argv[1]); if (!before) return JS_EXCEPTION; }
        }
        if (magic==M_REMOVE_CHILD) {
            if (child->parent!=n) return script_dom_error(ctx,"NotFoundError","Node is not a child");
            status=aster_node_remove(child); result=child;
        } else if (magic==M_REPLACE) {
            if (!before || before->parent!=n) return script_dom_error(ctx,"NotFoundError","Node is not a child");
            result=before;
            status=aster_node_replace(n,child,before);
        } else {
            if (before && before->parent!=n) return script_dom_error(ctx,"NotFoundError","Reference is not a child");
            status=aster_node_insert(n,child,before); result=child;
        }
        if (status==ASTER_INVALID) return script_dom_error(ctx,"HierarchyRequestError","Invalid tree insertion");
        break;
    }
    case M_CREATE_FRAGMENT: result=dom_new(n->document,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0); if (!result) status=ASTER_NOMEM; break;
    case M_CREATE_ELEMENT: case M_CREATE_TEXT: case M_CREATE_COMMENT: {
        size_t length=0; const char *text=NULL; bool free_text=false;
        if (!aster_qjs_ascii_view(first,&text,&length)) {
            text=JS_ToCStringLen(ctx,&length,first); if (!text) return JS_EXCEPTION;
            free_text=true;
        }
        if (magic==M_CREATE_ELEMENT) {
            bool fast_tag=length>0 && length<64 && text[0]>='a' && text[0]<='z';
            if (fast_tag) {
                for (size_t i=1;i<length;++i) {
                    unsigned char c=(unsigned char)text[i];
                    if (!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='-')) { fast_tag=false; break; }
                }
            }
            if (!fast_tag && !dom_local_name(text,length,false)) status=ASTER_INVALID;
            else {
                char stack_name[64];
                HtmlBuffer name={0};
                const char *tag_ptr=NULL;
                if (fast_tag) {
                    memcpy(stack_name,text,length);
                    stack_name[length]='\0';
                    tag_ptr=stack_name;
                } else if (length<sizeof(stack_name)) {
                    if (!n->document->xml_kind)
                        for (size_t i=0;i<length;++i) stack_name[i]=(char)html_lower((unsigned char)text[i]);
                    else
                        memcpy(stack_name,text,length);
                    stack_name[length]='\0';
                    tag_ptr=stack_name;
                } else if (!html_buffer_append(s->owner,&name,text,length)) status=ASTER_NOMEM;
                else {
                    if (!n->document->xml_kind) for (size_t i=0;i<length;++i) name.data[i]=(char)html_lower((unsigned char)name.data[i]);
                    tag_ptr=name.data;
                }
                if (status==ASTER_OK && n->document==s->document && s->definitions && (!n->document->xml_kind || n->document->xml_kind==3)){
                    JSValue custom=script_custom_create(s,n->document,tag_ptr,NULL);
                    if(!JS_IsUndefined(custom)){html_buffer_free(s->owner,&name);if(free_text)JS_FreeCString(ctx,text);return custom;}
                }
                if (status==ASTER_OK) result=dom_new(n->document,ASTER_NODE_ELEMENT,(!n->document->xml_kind || n->document->xml_kind==3) ? ASTER_NS_HTML : ASTER_NS_NONE,tag_ptr,NULL,0);
                html_buffer_free(s->owner,&name);
            }
        } else result=dom_new(n->document,magic==M_CREATE_TEXT ? ASTER_NODE_TEXT : ASTER_NODE_COMMENT,ASTER_NS_NONE,NULL,text,length);
        if (free_text) JS_FreeCString(ctx,text);
        if (status==ASTER_INVALID) return script_dom_error(ctx,"InvalidCharacterError","Invalid element name");
        if (status==ASTER_OK && !result) status=ASTER_NOMEM; break;
    }
    case M_SET_ATTR: case M_GET_ATTR: case M_HAS_ATTR: case M_REMOVE_ATTR: {
        size_t name_length=0; const char *name_raw=NULL; char name_stack[64]; const char *name=NULL; bool free_name=false;
        if (aster_qjs_ascii_view(first,&name_raw,&name_length) && name_length<sizeof(name_stack)) {
            if (name_length) memcpy(name_stack,name_raw,name_length);
            name_stack[name_length]='\0';
            name=name_stack;
        } else {
            name=JS_ToCStringLen(ctx,&name_length,first); if (!name) return JS_EXCEPTION;
            free_name=true;
        }
        if (magic==M_SET_ATTR) {
            if (argc<2) { if (free_name) JS_FreeCString(ctx,name); return JS_ThrowTypeError(ctx,"Two arguments required"); }
            bool fast_attr=name_length>0 && name_length<64 && name[0]>='a' && name[0]<='z';
            if (fast_attr) {
                for (size_t i=1;i<name_length;++i) {
                    unsigned char c=(unsigned char)name[i];
                    if (!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='-' || c=='_')) { fast_attr=false; break; }
                }
            }
            if (!fast_attr && !dom_local_name(name,name_length,true)) { if (free_name) JS_FreeCString(ctx,name); return script_dom_error(ctx,"InvalidCharacterError","Invalid attribute name"); }
            size_t length=0; const char *value=NULL; bool free_val=false;
            JSValueConst varg=argc>1 ? argv[1] : JS_UNDEFINED;
            if (!aster_qjs_ascii_view(varg,&value,&length)) {
                value=JS_ToCStringLen(ctx,&length,varg);
                if (!value) { if (free_name) JS_FreeCString(ctx,name); return JS_EXCEPTION; }
                free_val=true;
            }
            status=aster_node_set_attribute(n,name,value,length);
            if (free_val) JS_FreeCString(ctx,value);
        } else if (magic==M_REMOVE_ATTR) status=memchr(name,0,name_length) ? ASTER_OK : aster_node_remove_attribute(n,name);
        else {
            bool present=false; AsterStringView v={0};
            if (!memchr(name,0,name_length)) v=aster_node_attribute(n,name,&present);
            JSValue value=magic==M_HAS_ATTR ? JS_NewBool(ctx,present) : present ? JS_NewStringLen(ctx,v.data,v.length) : JS_NULL;
            if (free_name) JS_FreeCString(ctx,name); return value;
        }
        if (free_name) JS_FreeCString(ctx,name); break;
    }
    case M_QUERY: case M_QUERY_ALL: case M_MATCHES: case M_CLOSEST: {
        if (magic==M_QUERY_ALL && !argc) return JS_ThrowTypeError(ctx,"Selector required");
        size_t length; const char *name=JS_ToCStringLen(ctx,&length,first); if (!name) return JS_EXCEPTION;
        AsterSelector *selector=NULL; status=aster_selector_compile(s->owner,name,length,&selector); JS_FreeCString(ctx,name);
        if (status==ASTER_INVALID) return script_dom_error(ctx,"SyntaxError","Invalid selector");
        if (status!=ASTER_OK) break;
        AsterSelectorContext match_context={.scope=n};
        if (magic==M_MATCHES) {
            bool match;status=aster_selector_test(selector,n,&match_context,&match);
            aster_selector_destroy(selector);return status==ASTER_OK?JS_NewBool(ctx,match):script_status(ctx,status);
        }
        DomValidityMemo validity={0};
        if (magic==M_QUERY_ALL) {
            JSValue *items=NULL; uint32_t count=0, cap=0;
            for (AsterNode *c=n->first;c;c=walk_next(c,n)) {
                bool match;
                status=css_selector_test(selector,c,&match_context,&validity,&match);
                if(status!=ASTER_OK){
                    aster_selector_destroy(selector);
                    for(uint32_t j=0;j<count;++j)JS_FreeValue(ctx,items[j]);
                    js_free(ctx,items);
                    return script_status(ctx,status);
                }
                if(!match)continue;
                if(count==cap){
                    uint32_t ncap=cap?cap*2:8;
                    JSValue *nitems=js_realloc(ctx,items,(size_t)ncap*sizeof(*nitems));
                    if(!nitems){
                        aster_selector_destroy(selector);
                        for(uint32_t j=0;j<count;++j)JS_FreeValue(ctx,items[j]);
                        js_free(ctx,items);
                        return JS_EXCEPTION;
                    }
                    items=nitems; cap=ncap;
                }
                JSValue w=script_wrap_pending(s,c);
                if(JS_IsException(w)){
                    aster_selector_destroy(selector);
                    for(uint32_t j=0;j<count;++j)JS_FreeValue(ctx,items[j]);
                    js_free(ctx,items);
                    return JS_EXCEPTION;
                }
                items[count++]=w;
            }
            aster_selector_destroy(selector);
            if(count && script_sync(s)!=ASTER_OK){
                for(uint32_t j=0;j<count;++j)JS_FreeValue(ctx,items[j]);
                js_free(ctx,items);
                return JS_EXCEPTION;
            }
            return script_nodelist_snapshot(ctx,items,count);
        }
        for (AsterNode *c=magic==M_CLOSEST ? n : n->first;c;c=magic==M_CLOSEST ? c->parent : walk_next(c,n)) {
            bool match;
            status=css_selector_test(selector,c,&match_context,&validity,&match);
            if(status!=ASTER_OK){aster_selector_destroy(selector);return script_status(ctx,status);}
            if(!match)continue;
            result=c; break;
        }
        aster_selector_destroy(selector); return script_wrap(s,result);
    }
    case M_GET_ID: case M_GET_TAG: {
        size_t length; const char *name=JS_ToCStringLen(ctx,&length,first); if (!name) return JS_EXCEPTION;
        bool array=magic==M_GET_TAG;
        bool by_id=magic==M_GET_ID;
        const char *key=name; size_t key_length=length;
        JSValue list=array ? JS_NewArray(ctx) : JS_NULL; uint32_t index=0;
        for (AsterNode *c=n->first;c;c=walk_next(c,n)) if (c->type==ASTER_NODE_ELEMENT) {
            AsterStringView value=by_id ? aster_node_attribute(c,"id",NULL) : (AsterStringView){html_string(&c->name),c->name.length};
            bool match=!by_id && key_length==1 && key[0]=='*';
            if (!match) match=key_length==value.length && (!by_id || key_length) && !memcmp(key,value.data,key_length);
            if (match && !array) { result=c; break; }
            if (match && JS_SetPropertyUint32(ctx,list,index++,script_wrap(s,c))<0) { JS_FreeValue(ctx,list); JS_FreeCString(ctx,name); return JS_EXCEPTION; }
        }
        JS_FreeCString(ctx,name); if (array) return list;
        return script_wrap(s,result);
    }
    case M_COMPARE_POSITION:
        child=script_node(ctx,first);if(!child)return JS_EXCEPTION;
        return JS_NewInt32(ctx,(int)dom_compare_position(n,child));
    case M_EQUAL_NODE:case M_SAME_NODE:
        if(JS_IsNull(first) || JS_IsUndefined(first))return JS_FALSE;
        child=script_node(ctx,first);if(!child)return JS_EXCEPTION;
        return JS_NewBool(ctx,magic==M_SAME_NODE ? n==child : dom_equal_node(n,child));
    case M_CONTAINS: {
        if (JS_IsNull(first)) return JS_FALSE;
        child=script_node(ctx,first); if (!child) return JS_EXCEPTION;
        for (;child;child=child->parent) if (child==n) return JS_TRUE;
        return JS_FALSE;
    }
    case M_HAS_CHILDREN: return JS_NewBool(ctx,n->first!=NULL);
    case M_CLONE:
        if(dom_shadow_host(n))return script_dom_error(ctx,"NotSupportedError","Cannot clone a shadow root");
        if(n->type==ASTER_NODE_DOCUMENT){
            AsterDocument *copy=NULL;
            status=dom_clone_document(n->document,argc && JS_ToBool(ctx,argv[0]),&copy);
            if(status==ASTER_OK){copy->script_created=true;copy->binding_owner=s;result=copy->root;}
            break;
        }
        result=argc && JS_ToBool(ctx,argv[0]) ? dom_clone_tree(n) : dom_clone(n);
        if (!result) status=ASTER_NOMEM;
        else if(s->definitions)script_custom_candidates(s,result);
        break;
    case M_WRITE: case M_WRITELN: {
        if(s->custom_parser_depth && n->document==s->document)
            return script_dom_error(ctx,"InvalidStateError","Markup insertion during custom element parsing");
        if (!s->parser || n->document!=s->document) return JS_ThrowTypeError(ctx,"document.write requires this document's active parser");
        HtmlBuffer text={0};
        for (int i=0;i<argc && status==ASTER_OK;++i) {
            size_t length; const char *part=JS_ToCStringLen(ctx,&length,argv[i]);
            if (!part) { html_buffer_free(s->owner,&text); return JS_EXCEPTION; }
            if (!html_buffer_append(s->owner,&text,part,length)) status=ASTER_NOMEM;
            JS_FreeCString(ctx,part);
        }
        if (magic==M_WRITELN && !html_buffer_cp(s->owner,&text,10)) status=ASTER_NOMEM;
        if (status==ASTER_OK) status=html_parser_write(s->parser,html_string(&text),text.length);
        html_buffer_free(s->owner,&text); break;
    }
    default: return JS_ThrowTypeError(ctx,"Unsupported DOM operation");
    }
    if (status!=ASTER_OK) return script_status(ctx,status);
    if(s->custom_head)script_custom_flush(s);
    if (result) return script_wrap(s,result);
    if (script_sync(s)!=ASTER_OK) return JS_EXCEPTION;
    return JS_UNDEFINED;
}
enum { CHAR_SUBSTRING, CHAR_APPEND, CHAR_INSERT, CHAR_DELETE, CHAR_REPLACE };
static AsterNode *character_node(JSContext *ctx,JSValueConst self)
{
    AsterNode *n=script_node(ctx,self);
    if(!n)return NULL;
    if(n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA || n->type==ASTER_NODE_COMMENT || n->type==ASTER_NODE_PI)return n;
    JS_ThrowTypeError(ctx,"CharacterData receiver required");return NULL;
}
static JSValue character_length(JSContext *ctx,JSValueConst self)
{
    AsterNode *n=character_node(ctx,self);
    return n?JS_NewUint32(ctx,dom_string_units(html_string(&n->data),n->data.length)):JS_EXCEPTION;
}
static JSValue character_method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    AsterNode *n=character_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    int required=op==CHAR_APPEND?1:op==CHAR_REPLACE?3:2;
    if(argc<required)return JS_ThrowTypeError(ctx,"Missing CharacterData argument");
    uint32_t offset=0,count=0;
    if(op!=CHAR_APPEND && JS_ToUint32(ctx,&offset,argv[0])<0)return JS_EXCEPTION;
    if((op==CHAR_DELETE || op==CHAR_REPLACE || op==CHAR_SUBSTRING) && JS_ToUint32(ctx,&count,argv[1])<0)return JS_EXCEPTION;
    size_t size=0;const char *replacement=NULL;
    if(op==CHAR_APPEND || op==CHAR_INSERT || op==CHAR_REPLACE){
        replacement=JS_ToCStringLen(ctx,&size,argv[required-1]);
        if(!replacement)return JS_EXCEPTION;
    }
    const char *data=html_string(&n->data);
    size_t length=n->data.length;
    uint32_t units=dom_string_units(data,length);
    if(op==CHAR_APPEND)offset=units;
    if(offset>units){
        if(replacement)JS_FreeCString(ctx,replacement);
        return script_dom_error(ctx,"IndexSizeError","Offset exceeds CharacterData length");
    }
    uint32_t end=count>units-offset?units:offset+count;
    Aster *a=n->document->owner;
    HtmlBuffer buf={0};
    bool ok;
    if(op==CHAR_SUBSTRING)ok=dom_string_slice(a,&buf,data,length,offset,end);
    else ok=dom_string_slice(a,&buf,data,length,0,offset) &&
            (!size || html_buffer_append(a,&buf,replacement,size)) &&
            dom_string_slice(a,&buf,data,length,end,units);
    uint32_t added=n->document->owner->live_ranges && replacement?dom_string_units(replacement,size):0;
    if(replacement)JS_FreeCString(ctx,replacement);
    JSValue result=JS_UNDEFINED;
    if(!ok)result=JS_ThrowOutOfMemory(ctx);
    else if(op==CHAR_SUBSTRING)result=JS_NewStringLen(ctx,html_string(&buf),buf.length);
    else{
        dom_join_surrogates(&buf);
        dom_commit_data(n,&buf,offset,end-offset,added);
        result=script_status(ctx,dom_script_changed(n->parent));
    }
    html_buffer_free(a,&buf);return result;
}
static JSValue split_text(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    if(n->type!=ASTER_NODE_TEXT && n->type!=ASTER_NODE_CDATA)return JS_ThrowTypeError(ctx,"Text receiver required");
    if(!argc)return JS_ThrowTypeError(ctx,"Missing offset");
    uint32_t offset;
    if(JS_ToUint32(ctx,&offset,argv[0])<0)return JS_EXCEPTION;
    uint32_t length=dom_point_length(n);
    if(offset>length)return script_dom_error(ctx,"IndexSizeError","Offset exceeds Text length");
    Aster *a=n->document->owner;
    HtmlBuffer head={0},tail={0};
    bool ok=dom_string_slice(a,&head,html_string(&n->data),n->data.length,0,offset) &&
            dom_string_slice(a,&tail,html_string(&n->data),n->data.length,offset,length);
    AsterNode *new_node=ok?dom_new(n->document,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,html_string(&tail),tail.length):NULL;
    html_buffer_free(a,&tail);
    if(!new_node){html_buffer_free(a,&head);return JS_ThrowOutOfMemory(ctx);}
    JSValue wrapped=script_wrap(script_context(ctx),new_node);
    if(!JS_IsException(wrapped)){
        if(n->parent){
            dom_insert(n->parent,new_node,n->next);
            if(a->live_ranges)dom_ranges_split(n,new_node,offset);
        }
        dom_commit_data(n,&head,offset,length-offset,0);
    }
    html_buffer_free(a,&head);return wrapped;
}
static JSValue normalize(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    AsterNode *root=script_node(ctx,self);if(!root)return JS_EXCEPTION;
    Aster *a=root->document->owner;
    for(AsterNode *n=root->first;n;){
        if(n->type!=ASTER_NODE_TEXT){n=walk_next(n,root);continue;}
        if(!n->data.length){
            AsterNode *next=walk_next(n,root);dom_unlink(n);n=next;continue;
        }
        if(!n->next || n->next->type!=ASTER_NODE_TEXT){n=walk_next(n,root);continue;}
        uint32_t units=a->live_ranges?dom_point_length(n):0;
        HtmlBuffer data={0};bool ok=true;
        for(AsterNode *t=n;t && t->type==ASTER_NODE_TEXT && ok;t=t->next)
            ok=html_buffer_append(a,&data,html_string(&t->data),t->data.length);
        dom_join_surrogates(&data);
        if(!ok){html_buffer_free(a,&data);return JS_ThrowOutOfMemory(ctx);}
        dom_commit_data(n,&data,units,0,0);
        while(n->next && n->next->type==ASTER_NODE_TEXT){
            AsterNode *sibling=n->next;
            if(a->live_ranges){dom_ranges_merge(n,sibling,units);units+=dom_point_length(sibling);}
            dom_unlink(sibling);
        }
        n=walk_next(n,root);
    }
    AsterStatus status=script_sync(script_context(ctx));
    return status==ASTER_OK?JS_UNDEFINED:script_status(ctx,status);
}
#define DOM_CFUNC_DEF(name, length, func1) { name, JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u = { .func = { length, JS_CFUNC_generic, { .generic = func1 } } } }
#define DOM_CFUNC_MAGIC_DEF(name, length, func1, magic) { name, JS_PROP_C_W_E, JS_DEF_CFUNC, magic, .u = { .func = { length, JS_CFUNC_generic_magic, { .generic_magic = func1 } } } }
#define DOM_CGETSET_DEF(name, fgetter, fsetter) { name, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u = { .getset = { .get = { .getter = fgetter }, .set = { .setter = fsetter } } } }
#define DOM_CGETSET_MAGIC_DEF(name, fgetter, fsetter, magic) { name, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, magic, .u = { .getset = { .get = { .getter_magic = fgetter }, .set = { .setter_magic = fsetter } } } }
static const JSCFunctionListEntry character_functions[]={
    DOM_CGETSET_DEF("length",character_length,NULL),
    DOM_CFUNC_MAGIC_DEF("substringData",2,character_method,CHAR_SUBSTRING),
    DOM_CFUNC_MAGIC_DEF("appendData",1,character_method,CHAR_APPEND),
    DOM_CFUNC_MAGIC_DEF("insertData",2,character_method,CHAR_INSERT),
    DOM_CFUNC_MAGIC_DEF("deleteData",2,character_method,CHAR_DELETE),
    DOM_CFUNC_MAGIC_DEF("replaceData",3,character_method,CHAR_REPLACE)
};
static inline AsterNode *fast_node_elem(AsterScript *s,JSContext *ctx,JSValueConst v)
{
    if(!s){JS_ThrowTypeError(ctx,"Context has been detached");return NULL;}
    ScriptNode *b=JS_GetOpaque(v,s->node_class);
    if(!b)b=JS_GetOpaque2(ctx,v,s->exotic_node_class);
    return b?b->node:NULL;
}
static inline AsterNode *fast_node_doc(AsterScript *s,JSContext *ctx,JSValueConst v)
{
    if(!s){JS_ThrowTypeError(ctx,"Context has been detached");return NULL;}
    ScriptNode *b=JS_GetOpaque(v,s->exotic_node_class);
    if(!b)b=JS_GetOpaque2(ctx,v,s->node_class);
    return b?b->node:NULL;
}
static inline JSValue fast_wrap_node(AsterScript *s,AsterNode *target)
{
    if(!target)return JS_NULL;
    if(target->binding && !s->pending)return JS_DupValue(s->context,((ScriptNode *)target->binding)->weak);
    return script_wrap(s,target);
}
static JSValue dom_get_node_type_fn(JSContext *ctx,JSValueConst self)
{
    AsterScript *s=script_context(ctx);
    AsterNode *n=fast_node_elem(s,ctx,self);
    return n?JS_NewInt32(ctx,n->type):JS_EXCEPTION;
}
static JSValue dom_get_parent_node_fn(JSContext *ctx,JSValueConst self)
{
    AsterScript *s=script_context(ctx);
    AsterNode *n=fast_node_elem(s,ctx,self);
    return n?fast_wrap_node(s,n->parent):JS_EXCEPTION;
}
static JSValue dom_get_first_child_fn(JSContext *ctx,JSValueConst self)
{
    AsterScript *s=script_context(ctx);
    AsterNode *n=fast_node_elem(s,ctx,self);
    return n?fast_wrap_node(s,n->first):JS_EXCEPTION;
}
static JSValue dom_get_next_sibling_fn(JSContext *ctx,JSValueConst self)
{
    AsterScript *s=script_context(ctx);
    AsterNode *n=fast_node_elem(s,ctx,self);
    return n?fast_wrap_node(s,n->next):JS_EXCEPTION;
}
static JSValue dom_get_class_name_fn(JSContext *ctx,JSValueConst self)
{
    AsterScript *s=script_context(ctx);
    AsterNode *n=fast_node_elem(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    AsterStringView v=aster_node_attribute(n,"class",NULL);
    return JS_NewStringLen(ctx,v.data,v.length);
}
static JSValue dom_set_class_name_fn(JSContext *ctx,JSValueConst self,JSValueConst value)
{
    AsterScript *s=script_context(ctx);
    if(!s)return JS_ThrowTypeError(ctx,"Context has been detached");
    if(s->owner->binding_time_ns)return set(ctx,self,value,P_CLASS);
    uint64_t hp0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    AsterNode *n=fast_node_elem(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    size_t length=0;const char *text="";bool free_text=false;
    if(!aster_qjs_ascii_view(value,&text,&length)){
        text=JS_ToCStringLen(ctx,&length,value);
        if(!text)return JS_EXCEPTION;
        free_text=true;
    }
    AsterStatus status=aster_node_set_attribute(n,"class",text,length);
    if(free_text)JS_FreeCString(ctx,text);
    if(s->custom_head)script_custom_flush(s);
    if(status==ASTER_OK && s->pending)status=script_sync(s);
    if(hp0){++s->hotpath.set_class_cnt;s->hotpath.set_class_ns+=aster_now_ns(s->owner)-hp0;s->hotpath.str_bytes_in+=length;}
    return script_status(ctx,status);
}
static JSValue dom_append_child_fn(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);
    if(!s)return JS_ThrowTypeError(ctx,"Context has been detached");
    uint64_t hp0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    AsterNode *n=fast_node_elem(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    if(argc<1)return JS_ThrowTypeError(ctx,"An argument is required");
    AsterNode *child=fast_node_elem(s,ctx,argv[0]);
    if(!child)return JS_EXCEPTION;
    AsterStatus status=aster_node_insert(n,child,NULL);
    if(status==ASTER_INVALID)return script_dom_error(ctx,"HierarchyRequestError","Invalid tree insertion");
    if(status!=ASTER_OK)return script_status(ctx,status);
    if(s->custom_head)script_custom_flush(s);
    if(s->pending && script_sync(s)!=ASTER_OK)return JS_EXCEPTION;
    if(hp0){++s->hotpath.tree_mut_cnt;s->hotpath.tree_mut_ns+=aster_now_ns(s->owner)-hp0;}
    return JS_DupValue(ctx,argv[0]);
}
static JSValue dom_insert_before_fn(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);
    if(!s)return JS_ThrowTypeError(ctx,"Context has been detached");
    uint64_t hp0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    AsterNode *n=fast_node_elem(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    if(argc<2)return JS_ThrowTypeError(ctx,argc<1?"An argument is required":"Two arguments required");
    AsterNode *child=fast_node_elem(s,ctx,argv[0]);
    if(!child)return JS_EXCEPTION;
    AsterNode *before=NULL;
    if(!JS_IsNull(argv[1])){before=fast_node_elem(s,ctx,argv[1]);if(!before)return JS_EXCEPTION;}
    if(before && before->parent!=n)return script_dom_error(ctx,"NotFoundError","Reference is not a child");
    AsterStatus status=aster_node_insert(n,child,before);
    if(status==ASTER_INVALID)return script_dom_error(ctx,"HierarchyRequestError","Invalid tree insertion");
    if(status!=ASTER_OK)return script_status(ctx,status);
    if(s->custom_head)script_custom_flush(s);
    if(s->pending && script_sync(s)!=ASTER_OK)return JS_EXCEPTION;
    if(hp0){++s->hotpath.tree_mut_cnt;s->hotpath.tree_mut_ns+=aster_now_ns(s->owner)-hp0;}
    return JS_DupValue(ctx,argv[0]);
}
static JSValue dom_remove_child_fn(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);
    if(!s)return JS_ThrowTypeError(ctx,"Context has been detached");
    uint64_t hp0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    AsterNode *n=fast_node_elem(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    if(argc<1)return JS_ThrowTypeError(ctx,"An argument is required");
    AsterNode *child=fast_node_elem(s,ctx,argv[0]);
    if(!child)return JS_EXCEPTION;
    if(child->parent!=n)return script_dom_error(ctx,"NotFoundError","Node is not a child");
    AsterStatus status=aster_node_remove(child);
    if(status!=ASTER_OK)return script_status(ctx,status);
    if(s->custom_head)script_custom_flush(s);
    if(s->pending && script_sync(s)!=ASTER_OK)return JS_EXCEPTION;
    if(hp0){++s->hotpath.tree_mut_cnt;s->hotpath.tree_mut_ns+=aster_now_ns(s->owner)-hp0;}
    return JS_DupValue(ctx,argv[0]);
}
static JSValue dom_create_element_fn(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);
    if(!s)return JS_ThrowTypeError(ctx,"Context has been detached");
    uint64_t hp0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    AsterNode *n=fast_node_doc(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    if(argc<1)return JS_ThrowTypeError(ctx,"An argument is required");
    if(n->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
    size_t length=0;const char *text=NULL;bool free_text=false;
    if(!aster_qjs_ascii_view(argv[0],&text,&length)){
        text=JS_ToCStringLen(ctx,&length,argv[0]);
        if(!text)return JS_EXCEPTION;
        free_text=true;
    }
    bool fast_tag=length>0 && length<64 && text[0]>='a' && text[0]<='z';
    if(fast_tag){
        for(size_t i=1;i<length;++i){
            unsigned char c=(unsigned char)text[i];
            if(!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='-')){fast_tag=false;break;}
        }
    }
    AsterStatus status=ASTER_OK;
    AsterNode *result=NULL;
    if(!fast_tag && !dom_local_name(text,length,false))status=ASTER_INVALID;
    else{
        char stack_name[64];
        HtmlBuffer name={0};
        const char *tag_ptr=NULL;
        if(fast_tag){
            memcpy(stack_name,text,length);
            stack_name[length]='\0';
            tag_ptr=stack_name;
        }else if(length<sizeof(stack_name)){
            if(!n->document->xml_kind)
                for(size_t i=0;i<length;++i)stack_name[i]=(char)html_lower((unsigned char)text[i]);
            else
                memcpy(stack_name,text,length);
            stack_name[length]='\0';
            tag_ptr=stack_name;
        }else if(!html_buffer_append(s->owner,&name,text,length))status=ASTER_NOMEM;
        else{
            if(!n->document->xml_kind)for(size_t i=0;i<length;++i)name.data[i]=(char)html_lower((unsigned char)name.data[i]);
            tag_ptr=name.data;
        }
        if(status==ASTER_OK && n->document==s->document && s->definitions && (!n->document->xml_kind || n->document->xml_kind==3)){
            JSValue custom=script_custom_create(s,n->document,tag_ptr,NULL);
            if(!JS_IsUndefined(custom)){html_buffer_free(s->owner,&name);if(free_text)JS_FreeCString(ctx,text);return custom;}
        }
        if(status==ASTER_OK)result=dom_new(n->document,ASTER_NODE_ELEMENT,(!n->document->xml_kind || n->document->xml_kind==3)?ASTER_NS_HTML:ASTER_NS_NONE,tag_ptr,NULL,0);
        html_buffer_free(s->owner,&name);
    }
    if(free_text)JS_FreeCString(ctx,text);
    if(status==ASTER_INVALID)return script_dom_error(ctx,"InvalidCharacterError","Invalid element name");
    if(status==ASTER_OK && !result)status=ASTER_NOMEM;
    if(status!=ASTER_OK)return script_status(ctx,status);
    if(s->custom_head)script_custom_flush(s);
    JSValue out=script_wrap_pending(s,result);
    if(!JS_IsException(out) && s->pending && script_sync(s)!=ASTER_OK){JS_FreeValue(ctx,out);return JS_EXCEPTION;}
    if(hp0){++s->hotpath.create_el_cnt;s->hotpath.create_el_ns+=aster_now_ns(s->owner)-hp0;s->hotpath.str_bytes_in+=length;}
    return out;
}
static JSValue dom_create_text_fn(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);
    if(!s)return JS_ThrowTypeError(ctx,"Context has been detached");
    uint64_t hp0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    AsterNode *n=fast_node_doc(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    if(argc<1)return JS_ThrowTypeError(ctx,"An argument is required");
    if(n->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
    size_t length=0;const char *text=NULL;bool free_text=false;
    if(!aster_qjs_ascii_view(argv[0],&text,&length)){
        text=JS_ToCStringLen(ctx,&length,argv[0]);
        if(!text)return JS_EXCEPTION;
        free_text=true;
    }
    AsterNode *result=dom_new(n->document,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text,length);
    if(free_text)JS_FreeCString(ctx,text);
    if(!result)return script_status(ctx,ASTER_NOMEM);
    if(s->custom_head)script_custom_flush(s);
    JSValue out=script_wrap_pending(s,result);
    if(!JS_IsException(out) && s->pending && script_sync(s)!=ASTER_OK){JS_FreeValue(ctx,out);return JS_EXCEPTION;}
    if(hp0){++s->hotpath.create_txt_cnt;s->hotpath.create_txt_ns+=aster_now_ns(s->owner)-hp0;s->hotpath.str_bytes_in+=length;}
    return out;
}
static JSValue dom_set_attribute_fn(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);
    if(!s)return JS_ThrowTypeError(ctx,"Context has been detached");
    uint64_t hp0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    AsterNode *n=fast_node_elem(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    if(argc<2)return JS_ThrowTypeError(ctx,argc<1?"An argument is required":"Two arguments required");
    if(n->type!=ASTER_NODE_ELEMENT)return JS_ThrowTypeError(ctx,"Element receiver required");
    size_t name_length=0;const char *name_raw=NULL;char name_stack[64];const char *name=NULL;bool free_name=false;
    if(aster_qjs_ascii_view(argv[0],&name_raw,&name_length) && name_length<sizeof(name_stack)){
        if(name_length)memcpy(name_stack,name_raw,name_length);
        name_stack[name_length]='\0';
        name=name_stack;
    }else{
        name=JS_ToCStringLen(ctx,&name_length,argv[0]);
        if(!name)return JS_EXCEPTION;
        free_name=true;
    }
    bool fast_attr=name_length>0 && name_length<64 && name[0]>='a' && name[0]<='z';
    if(fast_attr){
        for(size_t i=1;i<name_length;++i){
            unsigned char c=(unsigned char)name[i];
            if(!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='-' || c=='_')){fast_attr=false;break;}
        }
    }
    if(!fast_attr && !dom_local_name(name,name_length,true)){
        if(free_name)JS_FreeCString(ctx,name);
        return script_dom_error(ctx,"InvalidCharacterError","Invalid attribute name");
    }
    size_t length=0;const char *value=NULL;bool free_val=false;
    if(!aster_qjs_ascii_view(argv[1],&value,&length)){
        value=JS_ToCStringLen(ctx,&length,argv[1]);
        if(!value){if(free_name)JS_FreeCString(ctx,name);return JS_EXCEPTION;}
        free_val=true;
    }
    AsterStatus status=aster_node_set_attribute(n,name,value,length);
    if(free_val)JS_FreeCString(ctx,value);
    if(free_name)JS_FreeCString(ctx,name);
    if(status!=ASTER_OK)return script_status(ctx,status);
    if(s->custom_head)script_custom_flush(s);
    if(s->pending && script_sync(s)!=ASTER_OK)return JS_EXCEPTION;
    if(hp0){++s->hotpath.set_attr_cnt;s->hotpath.set_attr_ns+=aster_now_ns(s->owner)-hp0;s->hotpath.str_bytes_in+=name_length+length;}
    return JS_UNDEFINED;
}
static JSValue dom_get_attribute_fn(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);
    AsterNode *n=fast_node_elem(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    if(argc<1)return JS_ThrowTypeError(ctx,"An argument is required");
    if(n->type!=ASTER_NODE_ELEMENT)return JS_ThrowTypeError(ctx,"Element receiver required");
    size_t name_length=0;const char *name_raw=NULL;char name_stack[64];const char *name=NULL;bool free_name=false;
    if(aster_qjs_ascii_view(argv[0],&name_raw,&name_length) && name_length<sizeof(name_stack)){
        if(name_length)memcpy(name_stack,name_raw,name_length);
        name_stack[name_length]='\0';
        name=name_stack;
    }else{
        name=JS_ToCStringLen(ctx,&name_length,argv[0]);
        if(!name)return JS_EXCEPTION;
        free_name=true;
    }
    bool present=false;AsterStringView v={0};
    if(!memchr(name,0,name_length))v=aster_node_attribute(n,name,&present);
    JSValue out=present?JS_NewStringLen(ctx,v.data,v.length):JS_NULL;
    if(free_name)JS_FreeCString(ctx,name);
    return out;
}
static JSValue dom_remove_attribute_fn(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);
    if(!s)return JS_ThrowTypeError(ctx,"Context has been detached");
    uint64_t hp0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    AsterNode *n=fast_node_elem(s,ctx,self);
    if(!n)return JS_EXCEPTION;
    if(argc<1)return JS_ThrowTypeError(ctx,"An argument is required");
    if(n->type!=ASTER_NODE_ELEMENT)return JS_ThrowTypeError(ctx,"Element receiver required");
    size_t name_length=0;const char *name_raw=NULL;char name_stack[64];const char *name=NULL;bool free_name=false;
    if(aster_qjs_ascii_view(argv[0],&name_raw,&name_length) && name_length<sizeof(name_stack)){
        if(name_length)memcpy(name_stack,name_raw,name_length);
        name_stack[name_length]='\0';
        name=name_stack;
    }else{
        name=JS_ToCStringLen(ctx,&name_length,argv[0]);
        if(!name)return JS_EXCEPTION;
        free_name=true;
    }
    AsterStatus status=memchr(name,0,name_length)?ASTER_OK:aster_node_remove_attribute(n,name);
    if(free_name)JS_FreeCString(ctx,name);
    if(status!=ASTER_OK)return script_status(ctx,status);
    if(s->custom_head)script_custom_flush(s);
    if(s->pending && script_sync(s)!=ASTER_OK)return JS_EXCEPTION;
    if(hp0){++s->hotpath.set_attr_cnt;s->hotpath.set_attr_ns+=aster_now_ns(s->owner)-hp0;s->hotpath.str_bytes_in+=name_length;}
    return JS_UNDEFINED;
}
static const JSCFunctionListEntry properties[]={
    DOM_CFUNC_DEF("normalize",0,normalize),
    DOM_CGETSET_MAGIC_DEF("prefix",get,NULL,P_PREFIX), DOM_CGETSET_MAGIC_DEF("defaultView",get,NULL,P_VIEW),
    DOM_CGETSET_MAGIC_DEF("target",get,NULL,P_TARGET),
    DOM_CGETSET_DEF("nodeType",dom_get_node_type_fn,NULL), DOM_CGETSET_MAGIC_DEF("nodeName",get,NULL,P_NAME),
    DOM_CGETSET_MAGIC_DEF("tagName",get,NULL,P_NAME), DOM_CGETSET_MAGIC_DEF("localName",get,NULL,P_LOCAL),
    DOM_CGETSET_MAGIC_DEF("namespaceURI",get,NULL,P_NS), DOM_CGETSET_MAGIC_DEF("ownerDocument",get,NULL,P_OWNER),
    DOM_CGETSET_DEF("parentNode",dom_get_parent_node_fn,NULL), DOM_CGETSET_DEF("firstChild",dom_get_first_child_fn,NULL),
    DOM_CGETSET_MAGIC_DEF("lastChild",get,NULL,P_LAST), DOM_CGETSET_DEF("nextSibling",dom_get_next_sibling_fn,NULL),
    DOM_CGETSET_MAGIC_DEF("previousSibling",get,NULL,P_PREV),
    {"parentElement",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,P_PARENT_ELEMENT,.u.getset={.get.getter_magic=get}},
    {"firstElementChild",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,P_FIRST_ELEMENT,.u.getset={.get.getter_magic=get}},
    {"lastElementChild",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,P_LAST_ELEMENT,.u.getset={.get.getter_magic=get}},
    {"childElementCount",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,P_CHILD_ELEMENT_COUNT,.u.getset={.get.getter_magic=get}},
    {"nextElementSibling",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,P_NEXT_ELEMENT,.u.getset={.get.getter_magic=get}},
    {"previousElementSibling",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,P_PREV_ELEMENT,.u.getset={.get.getter_magic=get}},
    DOM_CGETSET_MAGIC_DEF("documentElement",get,NULL,P_DOCUMENT_ELEMENT),
    DOM_CGETSET_MAGIC_DEF("body",get,NULL,P_BODY), DOM_CGETSET_MAGIC_DEF("head",get,NULL,P_HEAD),
    DOM_CGETSET_MAGIC_DEF("textContent",get,set,P_TEXT), DOM_CGETSET_MAGIC_DEF("nodeValue",get,set,P_VALUE),
    DOM_CGETSET_MAGIC_DEF("contentWindow",get,NULL,P_FRAME_WINDOW), DOM_CGETSET_MAGIC_DEF("contentDocument",get,NULL,P_FRAME_DOCUMENT),
    DOM_CGETSET_MAGIC_DEF("data",get,set,P_VALUE), DOM_CGETSET_MAGIC_DEF("content",get,NULL,P_CONTENT),
    DOM_CGETSET_MAGIC_DEF("title",get,set,P_TITLE), DOM_CGETSET_MAGIC_DEF("id",get,set,P_ID), DOM_CGETSET_DEF("className",dom_get_class_name_fn,dom_set_class_name_fn),
    DOM_CGETSET_MAGIC_DEF("size",get,set,P_SIZE), DOM_CGETSET_MAGIC_DEF("isConnected",get,NULL,P_CONNECTED),
    DOM_CGETSET_MAGIC_DEF("hidden",get,NULL,P_HIDDEN), DOM_CGETSET_MAGIC_DEF("visibilityState",get,NULL,P_VISIBILITY_STATE),
    DOM_CGETSET_MAGIC_DEF("readyState",get,NULL,P_READY), DOM_CGETSET_MAGIC_DEF("currentScript",get,NULL,P_CURRENT_SCRIPT),
    {"innerText",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,P_INNER_TEXT,
     .u.getset={.get.getter_magic=get,.set.setter_magic=set}},
    {"outerText",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,P_OUTER_TEXT,
     .u.getset={.get.getter_magic=get,.set.setter_magic=set}},
    DOM_CGETSET_MAGIC_DEF("innerHTML",get,set,P_INNER), DOM_CGETSET_MAGIC_DEF("outerHTML",get,set,P_OUTER),
    DOM_CFUNC_DEF("appendChild",1,dom_append_child_fn), DOM_CFUNC_DEF("insertBefore",2,dom_insert_before_fn),
    DOM_CFUNC_DEF("removeChild",1,dom_remove_child_fn),
    DOM_CFUNC_MAGIC_DEF("replaceChild",2,method,M_REPLACE), DOM_CFUNC_DEF("createElement",1,dom_create_element_fn),
    DOM_CFUNC_DEF("createTextNode",1,dom_create_text_fn), DOM_CFUNC_MAGIC_DEF("createComment",1,method,M_CREATE_COMMENT),
    DOM_CFUNC_MAGIC_DEF("createDocumentFragment",0,method,M_CREATE_FRAGMENT), DOM_CFUNC_MAGIC_DEF("getElementById",1,method,M_GET_ID),
    DOM_CFUNC_MAGIC_DEF("querySelector",1,method,M_QUERY), DOM_CFUNC_MAGIC_DEF("querySelectorAll",1,method,M_QUERY_ALL),
    DOM_CFUNC_MAGIC_DEF("matches",1,method,M_MATCHES), DOM_CFUNC_MAGIC_DEF("closest",1,method,M_CLOSEST),
    DOM_CFUNC_DEF("setAttribute",2,dom_set_attribute_fn),
    DOM_CFUNC_DEF("getAttribute",1,dom_get_attribute_fn), DOM_CFUNC_MAGIC_DEF("hasAttribute",1,method,M_HAS_ATTR),
    DOM_CFUNC_DEF("removeAttribute",1,dom_remove_attribute_fn), DOM_CFUNC_MAGIC_DEF("contains",1,method,M_CONTAINS),
    DOM_CFUNC_MAGIC_DEF("hasChildNodes",0,method,M_HAS_CHILDREN),
    DOM_CFUNC_MAGIC_DEF("cloneNode",0,method,M_CLONE),
    DOM_CFUNC_MAGIC_DEF("isEqualNode",1,method,M_EQUAL_NODE), DOM_CFUNC_MAGIC_DEF("isSameNode",1,method,M_SAME_NODE),
    DOM_CFUNC_MAGIC_DEF("write",1,method,M_WRITE), DOM_CFUNC_MAGIC_DEF("writeln",1,method,M_WRITELN)
};
static JSValue log_message(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int error)
{
    (void)self; AsterScript *s=script_context(ctx); if (!s) return JS_UNDEFINED;
    if (argc<=1) {
        if (!argc) { script_log(s,error!=0,"",0); return JS_UNDEFINED; }
        size_t length=0; const char *part=JS_ToCStringLen(ctx,&length,argv[0]);
        if (!part) return JS_EXCEPTION;
        script_log(s,error!=0,part,length);
        JS_FreeCString(ctx,part);
        return JS_UNDEFINED;
    }
    HtmlBuffer text={0};
    for (int i=0;i<argc;++i) {
        size_t length; const char *part=JS_ToCStringLen(ctx,&length,argv[i]); if (!part) { html_buffer_free(s->owner,&text); return JS_EXCEPTION; }
        bool ok=(!i || html_buffer_cp(s->owner,&text,' ')) && html_buffer_append(s->owner,&text,part,length);
        JS_FreeCString(ctx,part); if (!ok) { html_buffer_free(s->owner,&text); return JS_ThrowOutOfMemory(ctx); }
    }
    script_log(s,error!=0,html_string(&text),text.length);
    html_buffer_free(s->owner,&text); return JS_UNDEFINED;
}
static JSValue illegal_constructor(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{ (void)self; (void)argc; (void)argv; return JS_ThrowTypeError(ctx,"Illegal constructor"); }
static JSValue text_constructor(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{
    AsterScript *script=script_context(ctx);
    size_t length=0;
    const char *data=argc && !JS_IsUndefined(argv[0])?JS_ToCStringLen(ctx,&length,argv[0]):NULL;
    if(argc && !JS_IsUndefined(argv[0]) && !data)return JS_EXCEPTION;
    JSValue proto=JS_GetPropertyStr(ctx,target,"prototype");
    if(JS_IsException(proto)){JS_FreeCString(ctx,data);return JS_EXCEPTION;}
    AsterNode *text=dom_new(script->document,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,data?data:"",length);
    JS_FreeCString(ctx,data);
    JSValue result=text?script_wrap(script,text):JS_ThrowOutOfMemory(ctx);
    if(!JS_IsException(result) && JS_IsObject(proto) && JS_SetPrototype(ctx,result,proto)<0){
        JS_FreeValue(ctx,result);result=JS_EXCEPTION;
    }
    JS_FreeValue(ctx,proto);
    return result;
}
static JSValue document_constructor(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{
#if XML_ENABLE
    (void)argc;(void)argv;AsterScript *s=script_context(ctx);AsterDocument *d=NULL;
    JSValue prototype=JS_GetPropertyStr(ctx,target,"prototype");if(JS_IsException(prototype))return JS_EXCEPTION;
    if(!JS_IsObject(prototype)){JS_FreeValue(ctx,prototype);prototype=JS_DupValue(ctx,s->prototypes[1]);}
    AsterStatus status=dom_derived_document(s->document,&d);if(status!=ASTER_OK){JS_FreeValue(ctx,prototype);return script_status(ctx,status);}
    d->xml_kind=1;d->ready_state=2;d->script_created=true;d->binding_owner=s;
    JSValue result=script_wrap(s,d->root);
    if(!JS_IsException(result)&&JS_SetPrototype(ctx,result,prototype)<0){JS_FreeValue(ctx,result);result=JS_EXCEPTION;}
    JS_FreeValue(ctx,prototype);return result;
#else
    return illegal_constructor(ctx,target,argc,argv);
#endif
}
static bool property_in(const char *name,const char *list)
{
    size_t length=strlen(name);
    for (const char *p=list;*p;) {
        const char *end=strchr(p,' '); if (!end) end=p+strlen(p);
        if ((size_t)(end-p)==length && !memcmp(p,name,length)) return true;
        p=*end ? end+1 : end;
    }
    return false;
}
JSValue script_dom_error(JSContext *ctx,const char *name,const char *message)
{
    bool quota=!strcmp(name,"QuotaExceededError");
    AsterScript *s=script_context(ctx);
    if (!s) return JS_ThrowTypeError(ctx,"%s",message);
    JSValue ctor=JS_GetPropertyStr(ctx,s->helpers,quota?"QuotaExceededError":"DOMException");
    JSValue args[]={JS_NewString(ctx,message),quota?JS_UNDEFINED:JS_NewString(ctx,name)};
    JSValue error=JS_EXCEPTION;
    if (!JS_IsException(ctor) && !JS_IsException(args[0]) && !JS_IsException(args[1]))
        error=JS_CallConstructor(ctx,ctor,quota?1:2,args);
    JS_FreeValue(ctx,ctor); JS_FreeValue(ctx,args[0]); JS_FreeValue(ctx,args[1]);
    return JS_IsException(error) ? error : JS_Throw(ctx,error);
}
enum { LIST_LENGTH=-1, LIST_NAMED=-2, RADIO_VALUE=-3, RADIO_SET_VALUE=-4, LIST_FIRST_NAMED=-5 };

static bool same_text(AsterStringView value,const char *key,size_t length)
{return value.length==length && (!length || !memcmp(value.data,key,length));}

/* Index, length and radio-group reads use the form owner, including controls
 * outside the form and detached forms. No list of DOM wrappers is copied. */
static JSValue form_controls_read(AsterScript *s,AsterNode *form,int kind,int64_t index,
                                  JSValueConst group,JSValueConst argument)
{
    JSContext *ctx=s->context;
    if(!dom_is(form,"form"))return JS_ThrowTypeError(ctx,"HTMLFormElement required");
    DomNamedIndex *controls;AsterStatus status=dom_named_index(form,&controls);
    if(status!=ASTER_OK)return script_status(ctx,status);
    if(kind==COLLECTION_CONTROLS && index==LIST_LENGTH)return JS_NewInt64(ctx,controls->listed);
    bool named=kind==COLLECTION_GROUP || index==LIST_NAMED || index==LIST_FIRST_NAMED;
    size_t length=0,value_length=0;
    const char *key=named?JS_ToCStringLen(ctx,&length,kind==COLLECTION_GROUP?group:argument):NULL;
    if(named && !key)return JS_EXCEPTION;
    const char *value=index==RADIO_SET_VALUE?JS_ToCStringLen(ctx,&value_length,argument):NULL;
    if(index==RADIO_SET_VALUE && !value){JS_FreeCString(ctx,key);return JS_EXCEPTION;}
    int64_t count=0;
    AsterNode *match=NULL;
    JSValue result=JS_UNDEFINED;
    for(size_t i=0;i<controls->count;++i){
        AsterNode *n=controls->items[i];if(dom_is(n,"img"))continue;
        bool input=dom_is(n,"input");
        if(named && (!length || (!same_text(dom_control_attr(n,"id",NULL),key,length) &&
                                 !same_text(dom_control_attr(n,"name",NULL),key,length))))continue;
        if(index==RADIO_VALUE || index==RADIO_SET_VALUE){
            if(!input || dom_input_type(n)!=DOM_INPUT_RADIO)continue;
            bool present;
            AsterStringView v=dom_control_attr(n,"value",&present);
            if(!present)v=(AsterStringView){"on",2};
            if(index==RADIO_VALUE && n->checked){result=JS_NewStringLen(ctx,v.data,v.length);break;}
            if(index==RADIO_SET_VALUE && same_text(v,value,value_length)){dom_checked_set(n,true,true);break;}
        }else if(index==LIST_FIRST_NAMED){match=n;break;}
        else if(index==LIST_NAMED){
            if(match){result=JS_TRUE;break;} /* Multiple matches require a live RadioNodeList. */
            match=n;
        }else if(count++==index){match=n;break;}
    }
    JS_FreeCString(ctx,value);JS_FreeCString(ctx,key);
    if(index==LIST_LENGTH)return JS_NewInt64(ctx,count);
    if(index==RADIO_VALUE && JS_IsUndefined(result))return JS_NewString(ctx,"");
    if(index==RADIO_SET_VALUE || !JS_IsUndefined(result))return result;
    return script_wrap(s,match);
}
JSValue script_collection(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; AsterScript *s=script_context(ctx);
    if (argc<4) return JS_ThrowTypeError(ctx,"Collection arguments required");
    AsterNode *root=script_node(ctx,argv[0]); if (!root) return JS_EXCEPTION;
    int32_t kind=0; int64_t index;
    if (JS_ToInt32(ctx,&kind,argv[1])<0 || JS_ToInt64(ctx,&index,argv[3])<0) return JS_EXCEPTION;
    if((kind==COLLECTION_BY_NS && argc<6) || (index==LIST_NAMED && argc<5))
        return JS_ThrowTypeError(ctx,"Missing collection lookup key");
    if(kind==COLLECTION_FORM_IMAGES || kind==COLLECTION_DOCUMENT_NAMES)return script_named_list(s,root,kind,argv[2],index,argc>4?argv[4]:JS_UNDEFINED);
    if(kind==COLLECTION_CONTROLS || kind==COLLECTION_GROUP)
        return form_controls_read(s,root,kind,index,argv[2],argc>4?argv[4]:JS_UNDEFINED);
    if(kind==COLLECTION_FORMS || (kind>=COLLECTION_IMAGES && kind<=COLLECTION_SCRIPTS)){
        if(root->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document required");
        DomListKind filter=kind==COLLECTION_FORMS?DOM_LIST_FORMS:(DomListKind)(DOM_LIST_IMAGES+kind-COLLECTION_IMAGES);
        AsterStringView name={0};
        if(index==LIST_NAMED){
            name.data=JS_ToCStringLen(ctx,&name.length,argv[4]);
            if(!name.data)return JS_EXCEPTION;
        }
        size_t count=0;AsterNode *element=NULL;
        AsterStatus status=dom_list_lookup(root->document,filter,index,name.data?&name:NULL,&count,&element);
        JS_FreeCString(ctx,name.data);
        if(status!=ASTER_OK)return script_status(ctx,status);
        return index==LIST_LENGTH?JS_NewInt64(ctx,count):script_wrap(s,element);
    }
    bool descendants=kind==2 || kind==5 || kind==COLLECTION_BY_NAME || kind==COLLECTION_BY_NS;
    bool options=kind==3 || kind==4;
    bool keyed=kind==2 || kind==5 || kind==COLLECTION_BY_NAME || kind==COLLECTION_BY_NS;
    size_t length=0; const char *key=keyed ? JS_ToCStringLen(ctx,&length,argv[2]) : NULL;
    if (keyed && !key) return JS_EXCEPTION;
    size_t named_length=0; const char *named=index==-2 && argc>4 ? JS_ToCStringLen(ctx,&named_length,argv[4]) : NULL;
    if (index==-2 && !named) { JS_FreeCString(ctx,key); return JS_EXCEPTION; }
    size_t uri_length=0;const char *uri=NULL;
    if(kind==COLLECTION_BY_NS){
        uri=JS_ToCStringLen(ctx,&uri_length,argv[5]);
        if(!uri){JS_FreeCString(ctx,key);JS_FreeCString(ctx,named);return JS_EXCEPTION;}
    }
    int64_t count=0; AsterNode *match=NULL;
    for (AsterNode *n=options?dom_select_next(root,NULL):root->first;n;n=options?dom_select_next(root,n):descendants ? walk_next(n,root) : n->next) {
        bool equal=(kind==0 || n->type==ASTER_NODE_ELEMENT)&&(kind!=4||n->selected);
        if(equal && kind==COLLECTION_BY_NS){
            AsterStringView actual=aster_node_namespace_uri(n);
            equal=((uri_length==1 && *uri=='*') || same_text(actual,uri,uri_length)) &&
                  ((length==1 && *key=='*') || same_text((AsterStringView){html_string(&n->name),n->name.length},key,length));
        }
        if(equal && kind==COLLECTION_BY_NAME){
            bool present;AsterStringView name=dom_control_attr(n,"name",&present);
            equal=n->ns==ASTER_NS_HTML && present && same_text(name,key,length);
        }
        if (equal && kind==5) equal=dom_has_classes(n,(AsterStringView){key,length});
        if (equal && kind==2 && !(length==1 && key[0]=='*')) {
            size_t prefix=n->prefix ? strlen(n->prefix) : 0;
            equal=length==n->name.length+(prefix ? prefix+1 : 0);
            for (size_t i=0;equal && i<length;++i) {
                unsigned char c=prefix && i<prefix ? (unsigned char)n->prefix[i] : prefix && i==prefix ? ':' :
                    (unsigned char)n->name.data[i-(prefix ? prefix+1 : 0)];
                equal=c==(dom_html_element(n) ? html_lower((unsigned char)key[i]) : (unsigned char)key[i]);
            }
        }
        if (equal && named && named_length) {
            AsterStringView id=dom_control_attr(n,"id",NULL), name=dom_control_attr(n,"name",NULL);
            if ((id.length==named_length && !memcmp(id.data,named,named_length)) ||
                (n->ns==ASTER_NS_HTML && name.length==named_length && !memcmp(name.data,named,named_length))) { match=n; break; }
        } else if (equal && count++==index) { match=n; break; }
    }
    JS_FreeCString(ctx,key); JS_FreeCString(ctx,named); JS_FreeCString(ctx,uri);
    return index==-1 ? JS_NewInt64(ctx,count) : script_wrap(s,match);
}
static const char *named_tag(int prototype)
{
    switch(prototype){case 17:return "form";case 24:return "img";case SCRIPT_IFRAME:return "iframe";
        case SCRIPT_EMBED:return "embed";default:return "object";}
}
static JSValue reflected_name(JSContext *ctx,JSValueConst self,int prototype)
{
    AsterNode *n=script_node(ctx,self);if(!n)return JS_EXCEPTION;
    if(!dom_is(n,named_tag(prototype)))return JS_ThrowTypeError(ctx,"Illegal name receiver");
    AsterStringView v=dom_control_attr(n,"name",NULL);return JS_NewStringLen(ctx,v.data,v.length);
}
static JSValue set_reflected_name(JSContext *ctx,JSValueConst self,JSValueConst value,int prototype)
{
    AsterNode *n=script_node(ctx,self);if(!n)return JS_EXCEPTION;
    if(!dom_is(n,named_tag(prototype)))return JS_ThrowTypeError(ctx,"Illegal name receiver");
    size_t len;const char *name=JS_ToCStringLen(ctx,&len,value);if(!name)return JS_EXCEPTION;
    AsterStatus st=aster_node_set_attribute(n,"name",name,len);JS_FreeCString(ctx,name);
    return script_status(ctx,st==ASTER_OK?script_sync(script_context(ctx)):st);
}
enum { TEMPLATE_SHADOW_MODE, TEMPLATE_SHADOW_FOCUS, TEMPLATE_SHADOW_CLONABLE, TEMPLATE_SHADOW_SERIALIZABLE };
static const char *template_shadow_attr(int which)
{
    return which==TEMPLATE_SHADOW_MODE ? "shadowrootmode" :
           which==TEMPLATE_SHADOW_FOCUS ? "shadowrootdelegatesfocus" :
           which==TEMPLATE_SHADOW_CLONABLE ? "shadowrootclonable" : "shadowrootserializable";
}
static JSValue template_shadow_get(JSContext *ctx,JSValueConst self,int which)
{
    AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    if(!dom_is(n,"template"))return JS_ThrowTypeError(ctx,"HTMLTemplateElement required");
    if(which==TEMPLATE_SHADOW_MODE){
        AsterStringView v=aster_node_attribute(n,"shadowrootmode",NULL);
        if(v.length==4 && html_lower((unsigned char)v.data[0])=='o' && html_lower((unsigned char)v.data[1])=='p' &&
           html_lower((unsigned char)v.data[2])=='e' && html_lower((unsigned char)v.data[3])=='n')return JS_NewString(ctx,"open");
        if(v.length==6 && html_lower((unsigned char)v.data[0])=='c' && html_lower((unsigned char)v.data[1])=='l' &&
           html_lower((unsigned char)v.data[2])=='o' && html_lower((unsigned char)v.data[3])=='s' &&
           html_lower((unsigned char)v.data[4])=='e' && html_lower((unsigned char)v.data[5])=='d')return JS_NewString(ctx,"closed");
        return JS_NewString(ctx,"");
    }
    bool present=false;aster_node_attribute(n,template_shadow_attr(which),&present);
    return JS_NewBool(ctx,present);
}
static JSValue template_shadow_set(JSContext *ctx,JSValueConst self,JSValueConst value,int which)
{
    AsterScript *s=script_context(ctx);AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    if(!dom_is(n,"template"))return JS_ThrowTypeError(ctx,"HTMLTemplateElement required");
    AsterStatus status=ASTER_OK;
    if(which==TEMPLATE_SHADOW_MODE){
        size_t length=0;const char *text=JS_ToCStringLen(ctx,&length,value);
        if(!text)return JS_EXCEPTION;
        status=aster_node_set_attribute(n,"shadowrootmode",text,length);
        JS_FreeCString(ctx,text);
    }else if(JS_ToBool(ctx,value))status=aster_node_set_attribute(n,template_shadow_attr(which),"",0);
    else status=aster_node_remove_attribute(n,template_shadow_attr(which));
    if(s->custom_head)script_custom_flush(s);
    if(status==ASTER_OK)status=script_sync(s);
    return script_status(ctx,status);
}
static JSValue set_html_unsafe(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    if(n->type!=ASTER_NODE_ELEMENT && !dom_shadow_host(n))return JS_ThrowTypeError(ctx,"Element or ShadowRoot required");
    if(argc<1)return JS_ThrowTypeError(ctx,"HTML string required");
    size_t length=0;const char *text=JS_ToCStringLen(ctx,&length,argv[0]);
    if(!text)return JS_EXCEPTION;
    AsterNode *context=dom_shadow_host(n)?dom_shadow_host(n):n;
    AsterNode *parent=n->template_content?n->template_content:n;
    AsterStatus status=markup_opts(s,context,parent,NULL,NULL,text,length,true,true);
    JS_FreeCString(ctx,text);
    if(s->custom_head)script_custom_flush(s);
    return script_status(ctx,status);
}
static JSValue parse_html_unsafe(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(argc<1)return JS_ThrowTypeError(ctx,"HTML string required");
    AsterScript *s=script_context(ctx);
    size_t length=0;const char *text=JS_ToCStringLen(ctx,&length,argv[0]);
    if(!text)return JS_EXCEPTION;
    AsterDocument *d=NULL;AsterStatus status=aster_document_create(s->owner,&d);
    if(status!=ASTER_OK){JS_FreeCString(ctx,text);return script_status(ctx,status);}
    if(s->document->address)status=dom_address_install(d,s->document->address,dom_address_fragment(s->document));
    if(status==ASTER_OK)status=dom_inherit_origin(d,s->document);
    if(status==ASTER_OK){
        d->script_created=true;d->binding_owner=s;d->toggle_or_close_task=script_toggle_or_close_task;
        AsterHTMLParser *parser=NULL;AsterHTMLOptions options={.scripting=false};
        status=aster_html_parser_create(d,NULL,&options,&parser);
        if(parser)parser->allow_declarative_shadow=true;
        uint32_t points[128];size_t count=0;
        for(size_t i=0;i<length && status==ASTER_OK;){
            uint32_t c=(unsigned char)text[i++];unsigned extra=0;
            if(c>=0xf0){c&=7;extra=3;}else if(c>=0xe0){c&=15;extra=2;}else if(c>=0xc0){c&=31;extra=1;}
            while(extra-- && i<length)c=(c<<6)|((unsigned char)text[i++]&63);
            points[count++]=c;
            if(count==128){status=html_tokenizer_codepoints(&parser->tokenizer,points,count,false);count=0;}
        }
        if(status==ASTER_OK)status=html_tokenizer_codepoints(&parser->tokenizer,points,count,true);
        if(parser)aster_html_parser_destroy(parser);
    }
    JS_FreeCString(ctx,text);
    if(status!=ASTER_OK){if(!d->script_created)dom_document_destroy(d);return script_status(ctx,status);}
    d->ready_state=2;
    return script_wrap(s,d->root);
}
static JSValue object_document(JSContext *ctx,JSValueConst self)
{
    AsterNode *n=script_node(ctx,self);if(!n)return JS_EXCEPTION;
    return dom_is(n,"object")?JS_NULL:JS_ThrowTypeError(ctx,"HTMLObjectElement required");
}
int script_dom_init(AsterScript *s)
{
    static const char *names[]={"Node","Document","DocumentFragment","Element","HTMLElement","SVGElement",
        "MathMLElement","HTMLTemplateElement","CharacterData","Text","Comment","ProcessingInstruction","DocumentType","XMLDocument","CDATASection","HTMLInputElement","HTMLTextAreaElement","HTMLFormElement","HTMLButtonElement","HTMLLabelElement","HTMLSelectElement","HTMLOptionElement","HTMLOptGroupElement","Attr","HTMLImageElement"
#if SVG_ENABLE
        ,"SVGGraphicsElement","SVGGeometryElement","SVGSVGElement"
#endif
        ,"HTMLCanvasElement","HTMLProgressElement","HTMLIFrameElement","HTMLDialogElement","HTMLBodyElement","HTMLFrameSetElement","HTMLUnknownElement","HTMLLinkElement","HTMLAnchorElement","HTMLAreaElement","HTMLBaseElement","HTMLFieldSetElement","HTMLEmbedElement","HTMLObjectElement","ShadowRoot","HTMLSlotElement","HTMLScriptElement","HTMLMetaElement","HTMLStyleElement","HTMLHeadingElement","HTMLLIElement","HTMLOutputElement","HTMLBRElement","HTMLPictureElement","HTMLSourceElement","HTMLMediaElement","HTMLAudioElement","HTMLVideoElement","HTMLTrackElement","HTMLDetailsElement","HTMLDivElement"
        ,"HTMLHtmlElement","HTMLHeadElement","HTMLTitleElement","HTMLSpanElement","HTMLParagraphElement","HTMLPreElement","HTMLUListElement","HTMLOListElement","HTMLDListElement","HTMLHRElement","HTMLQuoteElement","HTMLTimeElement","HTMLDataElement","HTMLModElement","HTMLMeterElement","HTMLMenuElement","HTMLDataListElement","HTMLLegendElement","HTMLTableElement","HTMLTableSectionElement","HTMLTableRowElement","HTMLTableCellElement","HTMLTableCaptionElement","HTMLTableColElement","HTMLMapElement"
    };
    static const unsigned parents[]={0,0,0,0,3,3,3,4,0,8,8,8,0,1,9,4,4,4,4,4,4,4,4,0,4
#if SVG_ENABLE
        ,5,SCRIPT_SVG_GRAPHICS,SCRIPT_SVG_GRAPHICS
#endif
        ,4,4,4,4,4,4,4,4,4,4,4,4,4,4,2,4,4,4,4,4,4,4,4,4,4,4,SCRIPT_MEDIA,SCRIPT_MEDIA,4,4,4
        ,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4
    };
    _Static_assert(sizeof(parents)/sizeof(parents[0])==SCRIPT_PROTOTYPES,"DOM prototype parents");
    _Static_assert(sizeof(names)/sizeof(names[0])==SCRIPT_PROTOTYPES,"DOM prototype names");
    JSContext *ctx=s->context; JSValue global=JS_GetGlobalObject(ctx); int result=-1;
    for (size_t i=0;i<SCRIPT_PROTOTYPES;++i) {
        if (!XML_ENABLE && (i==13 || i==14)) continue;
        JSValue proto=i ? JS_NewObjectProto(ctx,s->prototypes[parents[i]]) : JS_NewObject(ctx);
        if (JS_IsException(proto)) goto done;
        s->prototypes[i]=proto;
        JSValue ctor=JS_NewCFunction2(ctx,i==1?document_constructor:i==4?script_html_constructor:i==9?text_constructor:illegal_constructor,names[i],0,JS_CFUNC_constructor,0);
        if (JS_IsException(ctor)) goto done;
        if(i==4)s->html_constructor=JS_DupValue(ctx,ctor);
        JS_SetConstructor(ctx,ctor,proto);
        if (i) {
            JSValue base=JS_GetPropertyStr(ctx,global,names[parents[i]]);
            int ok=JS_SetPrototype(ctx,ctor,base); JS_FreeValue(ctx,base);
            if (ok<0) { JS_FreeValue(ctx,ctor); goto done; }
        }
        if(i==1){
            JSValue parse_unsafe=JS_NewCFunction(ctx,parse_html_unsafe,"parseHTMLUnsafe",1);
            if(JS_IsException(parse_unsafe) ||
               JS_DefinePropertyValueStr(ctx,ctor,"parseHTMLUnsafe",parse_unsafe,JS_PROP_C_W_E)<0){JS_FreeValue(ctx,ctor);goto done;}
        }
        int installed=JS_DefinePropertyValueStr(ctx,global,names[i],ctor,JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
        if (installed<0 || JS_HasException(ctx)) goto done;
    }
    JS_SetClassProto(ctx,s->node_class,JS_DupValue(ctx,s->prototypes[0]));
    JS_SetClassProto(ctx,s->exotic_node_class,JS_DupValue(ctx,s->prototypes[0]));
    static const JSCFunctionListEntry text_methods[]={DOM_CFUNC_DEF("splitText",1,split_text)};
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[9],text_methods,1)<0)goto done;
    JSValue compare_position=JS_NewCFunctionMagic(ctx,method,"compareDocumentPosition",1,JS_CFUNC_generic_magic,M_COMPARE_POSITION);
    if(JS_IsException(compare_position) ||
       JS_DefinePropertyValueStr(ctx,s->prototypes[0],"compareDocumentPosition",compare_position,JS_PROP_C_W_E)<0)goto done;
    static const JSCFunctionListEntry adjacent_methods[]={
        DOM_CFUNC_DEF("insertAdjacentHTML",2,insert_adjacent_html),
        DOM_CFUNC_DEF("insertAdjacentElement",2,insert_adjacent_element),
        DOM_CFUNC_DEF("insertAdjacentText",2,insert_adjacent_text)
    };
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[3],adjacent_methods,sizeof(adjacent_methods)/sizeof(*adjacent_methods))<0)goto done;
    static const JSCFunctionListEntry unsafe_el[]={DOM_CFUNC_DEF("setHTMLUnsafe",1,set_html_unsafe)};
    static const JSCFunctionListEntry inner[]={DOM_CGETSET_MAGIC_DEF("innerHTML",get,set,P_INNER),DOM_CFUNC_DEF("setHTMLUnsafe",1,set_html_unsafe)};
    static const JSCFunctionListEntry template_shadow[]={
        DOM_CGETSET_MAGIC_DEF("shadowRootMode",template_shadow_get,template_shadow_set,TEMPLATE_SHADOW_MODE),
        DOM_CGETSET_MAGIC_DEF("shadowRootDelegatesFocus",template_shadow_get,template_shadow_set,TEMPLATE_SHADOW_FOCUS),
        DOM_CGETSET_MAGIC_DEF("shadowRootClonable",template_shadow_get,template_shadow_set,TEMPLATE_SHADOW_CLONABLE),
        DOM_CGETSET_MAGIC_DEF("shadowRootSerializable",template_shadow_get,template_shadow_set,TEMPLATE_SHADOW_SERIALIZABLE)
    };
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[3],unsafe_el,1)<0 ||
       JS_SetPropertyFunctionList(ctx,s->prototypes[7],template_shadow,sizeof(template_shadow)/sizeof(*template_shadow))<0 ||
       JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_SHADOW_ROOT],inner,2)<0 || script_shadow_init(s)<0)goto done;
    if (script_node_mutations_init(s)<0 || script_tree_walker_init(s,global)<0 || script_node_iterator_init(s,global)<0 || script_link_init(s,global)<0 || script_dialog_init(s)<0 || script_live_ranges_init(s)<0 || script_document_address_init(s)<0 || script_namespace_init(s)!=ASTER_OK) goto done;
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[8],character_functions,sizeof(character_functions)/sizeof(*character_functions))<0)goto done;
    for (size_t i=0;i<sizeof(properties)/sizeof(properties[0]);++i) {
        const char *name=properties[i].name; unsigned mask=1;
        if (property_in(name,"createElement createTextNode createComment createDocumentFragment documentElement body head hidden visibilityState readyState currentScript write writeln defaultView")) mask=1u<<1;
        else if (property_in(name,"getElementById")) mask=(1u<<1)|(1u<<2);
        else if (property_in(name,"querySelector querySelectorAll children firstElementChild lastElementChild childElementCount")) mask=(1u<<1)|(1u<<2)|(1u<<3);
        else if (property_in(name,"nextElementSibling previousElementSibling")) mask=(1u<<3)|(1u<<8);
        else if (property_in(name,"getElementsByTagName")) mask=(1u<<1)|(1u<<3);
        else if (property_in(name,"tagName localName namespaceURI prefix id className size innerHTML outerHTML setAttribute getAttribute hasAttribute removeAttribute matches closest")) mask=1u<<3;
        else if (!strcmp(name,"target")) mask=1u<<11;
        else if (!strcmp(name,"data")) mask=1u<<8;
        else if (property_in(name,"contentWindow contentDocument")) mask=1u<<SCRIPT_IFRAME;
        else if (property_in(name,"title innerText outerText")) mask=1u<<4;
        else if (!strcmp(name,"content")) mask=1u<<7;
        for (unsigned j=0;j<SCRIPT_PROTOTYPES;++j) if (j<32 && (mask&(1u<<j)) && JS_SetPropertyFunctionList(ctx,s->prototypes[j],&properties[i],1)<0) goto done;
    }
    const int named_prototypes[]={17,24,SCRIPT_IFRAME,SCRIPT_EMBED,SCRIPT_OBJECT};
    for(size_t i=0;i<sizeof(named_prototypes)/sizeof(named_prototypes[0]);++i){
        int proto=named_prototypes[i];
        const JSCFunctionListEntry prop[]={DOM_CGETSET_MAGIC_DEF("name",reflected_name,set_reflected_name,proto)};
        if(JS_SetPropertyFunctionList(ctx,s->prototypes[proto],prop,1)<0)goto done;
    }
    static const JSCFunctionListEntry object_props[]={DOM_CGETSET_DEF("contentDocument",object_document,NULL)};
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_OBJECT],object_props,1)<0)goto done;
#if ENABLE_IFRAME
    if(script_iframe_dom_init(s)<0)goto done;
#endif
    {
        JSValue document=script_wrap(s,s->document->root);
        if (JS_IsException(document) || JS_SetPropertyStr(ctx,global,"document",document)<0) goto done;
    }
    if (JS_SetPropertyStr(ctx,global,"window",JS_DupValue(ctx,global))<0 ||
        JS_SetPropertyStr(ctx,global,"self",JS_DupValue(ctx,global))<0) goto done;
    {
        JSValue console=JS_NewObject(ctx);
        if (JS_IsException(console)) goto done;
        /* The host currently exposes an error bit. Warnings and diagnostic
         * messages use the regular log channel and do not count as exceptions. */
        static const char *const levels[]={"log","info","debug","warn","error"};
        int ok=0;
        for (size_t i=0;ok>=0 && i<sizeof(levels)/sizeof(*levels);++i) {
            bool error=!strcmp(levels[i],"error");
            JSValue fn=JS_NewCFunctionMagic(ctx,log_message,levels[i],0,JS_CFUNC_generic_magic,error);
            ok=JS_IsException(fn)?-1:JS_DefinePropertyValueStr(ctx,console,levels[i],fn,JS_PROP_C_W_E);
        }
        if (ok<0) { JS_FreeValue(ctx,console); goto done; }
        if (JS_SetPropertyStr(ctx,global,"console",console)<0) goto done;
    }
    result=0;
done: JS_FreeValue(ctx,global); return JS_HasException(ctx) ? -1 : result;
}
