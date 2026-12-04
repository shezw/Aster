/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "documents_bytecode.inc"
enum { DOC_VALIDATE,DOC_CREATE_HTML,DOC_ADOPT,DOC_IMPORT,DOC_INFO,DOC_TITLE,DOCTYPE_INFO,DOC_VALIDATE_NODE };
static AsterNode *child(AsterNode *parent,const char *name)
{ for (AsterNode *n=parent ? parent->first : NULL;n;n=n->next) if (dom_is(n,name)) return n; return NULL; }
static AsterNode *title_element(AsterDocument *d)
{
    for (AsterNode *n=d->root->first;n;) {
        if (dom_is(n,"title")) return n;
        if (n->first) { n=n->first; continue; }
        while (n!=d->root && !n->next) n=n->parent;
        n=n==d->root ? NULL : n->next;
    }
    return NULL;
}
static AsterNode *append_new(AsterDocument *d,AsterNode *parent,AsterNodeType type,const char *name,const char *text,size_t length)
{
    AsterNode *n=dom_new(d,type,type==ASTER_NODE_ELEMENT ? ASTER_NS_HTML : ASTER_NS_NONE,name,text,length);
    if (n) dom_insert(parent,n,NULL); return n;
}
static JSValue create_html(AsterScript *s,AsterDocument *creator,bool given,const char *title,size_t length)
{
    AsterDocument *d=NULL; AsterStatus status=dom_derived_document(creator,&d);
    if (status!=ASTER_OK) return script_status(s->context,status);
    d->ready_state=2; d->script_created=true; d->binding_owner=s;
    AsterNode *html=NULL,*head=NULL;
    if (!append_new(d,d->root,ASTER_NODE_DOCTYPE,"html",NULL,0) ||
        !(html=append_new(d,d->root,ASTER_NODE_ELEMENT,"html",NULL,0)) ||
        !(head=append_new(d,html,ASTER_NODE_ELEMENT,"head",NULL,0))) goto fail;
    if (given) {
        AsterNode *element=append_new(d,head,ASTER_NODE_ELEMENT,"title",NULL,0);
        if (!element || !append_new(d,element,ASTER_NODE_TEXT,NULL,title,length)) goto fail;
    }
    if (!append_new(d,html,ASTER_NODE_ELEMENT,"body",NULL,0)) goto fail;
    /* A failed wrapper graph may already own some nodes. Leave this managed
     * document for the next GC safe point instead of invalidating wrappers. */
    return script_wrap(s,d->root);
fail:
    dom_document_destroy(d); return JS_ThrowOutOfMemory(s->context);
}
static JSValue title_get(AsterScript *s,AsterDocument *d)
{
    AsterNode *title=title_element(d); HtmlBuffer text={0}; bool pending=false; AsterStatus status=ASTER_OK;
    for (AsterNode *n=title ? title->first : NULL;n && status==ASTER_OK;n=n->next) if ((n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA)) {
        for (size_t i=0;i<n->data.length;++i) {
            unsigned char c=(unsigned char)n->data.data[i];
            if (html_space(c)) { pending=text.length!=0; continue; }
            if ((pending && !html_buffer_cp(s->owner,&text,' ')) || !html_buffer_append(s->owner,&text,n->data.data+i,1)) { status=ASTER_NOMEM; break; }
            pending=false;
        }
    }
    JSValue result=status==ASTER_OK ? JS_NewStringLen(s->context,html_string(&text),text.length) : script_status(s->context,status);
    html_buffer_free(s->owner,&text); return result;
}
static AsterStatus title_set(AsterDocument *d,const char *text,size_t length)
{
    AsterNode *title=title_element(d),*head=child(child(d->root,"html"),"head");
    if (!title && !head) return ASTER_OK;
    AsterNode *replacement=length ? dom_new(d,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text,length) : NULL;
    if (length && !replacement) return ASTER_NOMEM;
    if (!title) {
        title=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"title",NULL,0);
        if (!title) { dom_discard(replacement); return ASTER_NOMEM; }
        dom_insert(head,title,NULL);
    }
    return dom_replace_all(title,replacement);
}
static JSValue document_access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; AsterScript *s=script_context(ctx);
    if (argc<2) return JS_ThrowTypeError(ctx,"Document operation required");
    AsterNode *n=script_node(ctx,argv[0]); if (!n) return JS_EXCEPTION;
    int32_t op; if (JS_ToInt32(ctx,&op,argv[1])<0) return JS_EXCEPTION;
    if (n->type!=(op==DOCTYPE_INFO ? ASTER_NODE_DOCTYPE : ASTER_NODE_DOCUMENT)) return JS_ThrowTypeError(ctx,"Invalid document receiver");
    if (op==DOC_VALIDATE) return JS_UNDEFINED;
    if (op==DOC_VALIDATE_NODE) return argc>2 && script_node(ctx,argv[2]) ? JS_UNDEFINED : JS_EXCEPTION;
    AsterDocument *d=n->document;
#if XML_ENABLE
    if (op==8 || op==9) return script_xml_factory(s,d,argc-2,argv+2,op==9);
#endif
    if (op==DOC_CREATE_HTML || op==DOC_TITLE) {
        bool given=argc>2 && !JS_IsUndefined(argv[2]); size_t length=0; const char *text=NULL;
        if (given) { text=JS_ToCStringLen(ctx,&length,argv[2]); if (!text) return JS_EXCEPTION; }
        JSValue result=op==DOC_CREATE_HTML ? create_html(s,d,given,text,length) : script_status(ctx,title_set(d,text,length));
        JS_FreeCString(ctx,text);
        if (op==DOC_TITLE && !JS_IsException(result) && script_sync(s)!=ASTER_OK) return JS_EXCEPTION;
        return result;
    }
    if (op==DOC_ADOPT || op==DOC_IMPORT) {
        if (argc<3) return JS_ThrowTypeError(ctx,"Node required");
        AsterNode *source=script_node(ctx,argv[2]); if (!source) return JS_EXCEPTION;
        if (source->type==ASTER_NODE_DOCUMENT) return script_dom_error(ctx,"NotSupportedError","A document cannot be adopted or imported");
        if(dom_shadow_host(source))return script_dom_error(ctx,op==DOC_ADOPT?"HierarchyRequestError":"NotSupportedError","Shadow root is attached to its host");
        AsterNode *result=source; AsterStatus status=op==DOC_ADOPT ? dom_adopt(d,source) : dom_copy(d,source,argc>3 && JS_ToBool(ctx,argv[3]),&result);
        if(status==ASTER_OK && s->definitions){if(op==DOC_IMPORT)script_custom_candidates(s,result);script_custom_flush(s);}
        return status==ASTER_OK ? script_wrap(s,result) : script_status(ctx,status);
    }
    int32_t field; if (argc<3 || JS_ToInt32(ctx,&field,argv[2])<0) return JS_EXCEPTION;
    if (op==DOCTYPE_INFO) {
        DomDocumentType *type=(DomDocumentType *)n;
        HtmlBuffer *text=field==0 ? &n->name : field==1 ? &type->public_id : &type->system_id;
        return JS_NewStringLen(ctx,html_string(text),text->length);
    }
    if (op==DOC_INFO) {
        if (field==0) {
            for (AsterNode *c=d->root->first;c;c=c->next) if (c->type==ASTER_NODE_DOCTYPE) return script_wrap(s,c);
            return JS_NULL;
        }
        if (field==1) return title_get(s,d);
        if (field==2) return JS_NewString(ctx,d->mode==ASTER_QUIRKS ? "BackCompat" : "CSS1Compat");
        if (field==3) { static const char *const types[]={"text/html","application/xml","text/xml","application/xhtml+xml","image/svg+xml"}; return JS_NewString(ctx,d->plain_text_document?"text/plain":types[d->xml_kind]); }
        if (field==4) return JS_NewString(ctx,"UTF-8");
    }
    return JS_ThrowTypeError(ctx,"Unknown document operation");
}
int script_documents_init(AsterScript *s,JSValueConst state)
{
    if(script_editor_commands_init(s)<0)return -1;
    JSContext *ctx=s->context; JSValue initializer=script_eval_builtin(ctx,documents_bytecode,sizeof(documents_bytecode));
    JSValue args[]={JS_DupValue(ctx,state),JS_NewCFunction(ctx,document_access,"documentAccess",2),JS_NewBool(ctx,XML_ENABLE)};
    JSValue result=JS_IsException(initializer) || JS_IsException(args[1]) ? JS_EXCEPTION : JS_Call(ctx,initializer,JS_UNDEFINED,3,args);
    int status=JS_IsException(result) ? -1 : 0;
    JS_FreeValue(ctx,result); JS_FreeValue(ctx,initializer); JS_FreeValue(ctx,args[0]); JS_FreeValue(ctx,args[1]); return status;
}
