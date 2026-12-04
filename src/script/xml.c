/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "tree_internal.h"
#include "xml_bytecode.inc"
static JSValue finish(AsterScript *s,AsterDocument *d,AsterStatus status)
{
    if (status!=ASTER_OK) {
        if(!d->script_created)dom_document_destroy(d);
        return script_status(s->context,status);
    }
    d->script_created=true; d->ready_state=2; d->binding_owner=s;
    return script_wrap(s,d->root);
}
/* Expat sees UTF-8 exported from a JS string. An encoding declaration does not
 * reinterpret that already-decoded string (the parser encoding is explicit). */
static JSValue parse(AsterScript *s,JSValueConst input,unsigned kind)
{
    JSContext *ctx=s->context; size_t length; const char *text=JS_ToCStringLen(ctx,&length,input);
    if (!text) return JS_EXCEPTION;
    AsterDocument *d=NULL; AsterStatus status=aster_document_create(s->owner,&d);
    if (status!=ASTER_OK) { JS_FreeCString(ctx,text); return script_status(ctx,status); }
    if(s->document->address){
        status=dom_address_install(d,s->document->address,dom_address_fragment(s->document));
    }
    if(status==ASTER_OK)status=dom_inherit_origin(d,s->document);
    if(status!=ASTER_OK){JS_FreeCString(ctx,text);dom_document_destroy(d);return script_status(ctx,status);}
    d->xml_kind=kind;
    if (!kind) {
        d->script_created=true;d->binding_owner=s;d->toggle_or_close_task=script_toggle_or_close_task;
        AsterHTMLParser *parser=NULL; AsterHTMLOptions options={.scripting=false};
        status=aster_html_parser_create(d,NULL,&options,&parser);
        if (parser) parser->allow_declarative_shadow=false;
        /* Preserve DOMString's unpaired surrogates, as innerHTML does. */
        uint32_t points[128]; size_t count=0;
        for (size_t i=0;i<length && status==ASTER_OK;) {
            uint32_t c=(unsigned char)text[i++]; unsigned extra=0;
            if (c>=0xf0) { c&=7; extra=3; } else if (c>=0xe0) { c&=15; extra=2; } else if (c>=0xc0) { c&=31; extra=1; }
            while (extra-- && i<length) c=(c<<6)|((unsigned char)text[i++]&63);
            points[count++]=c;
            if (count==128) { status=html_tokenizer_codepoints(&parser->tokenizer,points,count,false); count=0; }
        }
        if (status==ASTER_OK) status=html_tokenizer_codepoints(&parser->tokenizer,points,count,true);
        if (parser) aster_html_parser_destroy(parser);
    } else {
        AsterNode *fragment=NULL;
        status=dom_xml_parse(d,NULL,text,length,&fragment);
        if (status==ASTER_OK) { status=aster_node_insert(d->root,fragment,NULL); dom_discard(fragment); }
        if (status==ASTER_CORRUPT) {
            /* DOMParser reports malformed XML as an error document. Error
             * text/markup is implementation-defined; no partial source tree. */
            while (d->root->first) dom_discard(d->root->first);
            AsterNamespace ns;
            const char *uri="http://www.mozilla.org/newlayout/xml/parsererror.xml";
            status=dom_namespace(d,uri,strlen(uri),true,&ns);
            AsterNode *error=NULL,*message=NULL;
            if (status==ASTER_OK) {
                error=dom_new(d,ASTER_NODE_ELEMENT,ns,"parsererror",NULL,0);
                message=dom_new(d,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,"Malformed XML",13);
                if (!error || !message) status=ASTER_NOMEM;
                else { dom_insert(d->root,error,NULL); dom_insert(error,message,NULL); }
            }
        }
    }
    JS_FreeCString(ctx,text); return finish(s,d,status);
}
JSValue script_xml_factory(AsterScript *s,AsterDocument *owner,int argc,JSValueConst *argv,bool doctype)
{
    JSContext *ctx=s->context;
    if (argc<3) return JS_ThrowTypeError(ctx,"Document factory arguments required");
    size_t al,bl,cl=0; const char *a=JS_ToCStringLen(ctx,&al,argv[0]),*b=NULL,*c=NULL;
    if (!a) return JS_EXCEPTION;
    b=JS_ToCStringLen(ctx,&bl,argv[1]); if (doctype && b) c=JS_ToCStringLen(ctx,&cl,argv[2]);
    JSValue result=JS_EXCEPTION; AsterDocument *d=NULL; AsterNode *type=NULL;
    if (!b || (doctype && !c)) goto done;
    if (doctype) {
        for (size_t i=0;i<al;++i) if (!a[i] || html_space((unsigned char)a[i]) || a[i]=='>') {
            result=script_dom_error(ctx,"InvalidCharacterError","Invalid doctype name"); goto done;
        }
        AsterNode *n=dom_new(owner,ASTER_NODE_DOCTYPE,ASTER_NS_NONE,a,NULL,0);
        if (!n) { result=JS_ThrowOutOfMemory(ctx); goto done; }
        DomDocumentType *type=(DomDocumentType *)n;
        if (!html_buffer_append(s->owner,&type->public_id,b,bl) || !html_buffer_append(s->owner,&type->system_id,c,cl)) {
            dom_discard(n); result=JS_ThrowOutOfMemory(ctx); goto done;
        }
        result=script_wrap(s,n); goto done;
    }
    if (!JS_IsNull(argv[2])) {
        type=script_node(ctx,argv[2]); if (!type) goto done;
        if (type->type!=ASTER_NODE_DOCTYPE) { result=JS_ThrowTypeError(ctx,"DocumentType required"); goto done; }
    }
    size_t prefix=0;
    if (bl && !dom_api_qname(b,bl,false,&prefix)) { result=script_dom_error(ctx,"InvalidCharacterError","Invalid qualified name"); goto done; }
    bool xml=prefix==3 && !memcmp(b,"xml",3),xmlns=(prefix==5 && !memcmp(b,"xmlns",5)) || (bl==5 && !memcmp(b,"xmlns",5));
    bool xml_uri=!strcmp(a,"http://www.w3.org/XML/1998/namespace"),xmlns_uri=!strcmp(a,"http://www.w3.org/2000/xmlns/");
    if (bl && ((prefix && !al) || (xml && !xml_uri) || (xmlns && !xmlns_uri) || (xmlns_uri && !xmlns))) {
        result=script_dom_error(ctx,"NamespaceError","Qualified name does not match namespace"); goto done;
    }
    AsterStatus status=dom_derived_document(owner,&d);
    if (status!=ASTER_OK) { result=script_status(ctx,status); goto done; }
    d->xml_interface=true;
    d->xml_kind=!strcmp(a,"http://www.w3.org/1999/xhtml") ? 3 : !strcmp(a,"http://www.w3.org/2000/svg") ? 4 : 1;
    AsterNode *element=NULL;
    if (bl) {
        AsterNamespace ns; status=dom_namespace(d,a,al,true,&ns);
        if (status==ASTER_OK) {
            element=dom_new(d,ASTER_NODE_ELEMENT,ns,b+(prefix ? prefix+1 : 0),NULL,0);
            if (!element) status=ASTER_NOMEM;
            else if (prefix) {
                element->prefix=aster_allocate(s->owner,prefix+1);
                if (!element->prefix) status=ASTER_NOMEM;
                else { memcpy(element->prefix,b,prefix); element->prefix[prefix]=0; }
            }
        }
    }
    if (status==ASTER_OK && type) status=aster_node_insert(d->root,type,NULL);
    if (status==ASTER_OK && element) dom_insert(d->root,element,NULL);
    result=finish(s,d,status);
done:
    JS_FreeCString(ctx,a); JS_FreeCString(ctx,b); JS_FreeCString(ctx,c); return result;
}
static JSValue access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; AsterScript *s=script_context(ctx); int op;
    if (argc<2 || JS_ToInt32(ctx,&op,argv[0])<0) return JS_EXCEPTION;
    if (op==0) { int kind; if (argc<4 || JS_ToInt32(ctx,&kind,argv[3])<0) return JS_EXCEPTION; return parse(s,argv[2],(unsigned)kind); }
    AsterNode *n=script_node(ctx,argv[1]); if (!n) return JS_EXCEPTION;
    if (op==1) {
        HtmlBuffer output={0}; AsterStatus status=dom_xml_serialize(n,true,false,&output);
        JSValue result=status==ASTER_OK ? JS_NewStringLen(ctx,html_string(&output),output.length) :
            status==ASTER_CORRUPT ? script_dom_error(ctx,"InvalidStateError","Cannot serialize XML") : script_status(ctx,status);
        html_buffer_free(s->owner,&output); return result;
    }
    if (n->type!=ASTER_NODE_DOCUMENT) return JS_ThrowTypeError(ctx,"Document required");
    if (op==4) return JS_UNDEFINED;
    if (op==2 && !n->document->xml_kind) return script_dom_error(ctx,"NotSupportedError","CDATA requires an XML document");
    size_t length=0,target_length=0; const char *target=NULL,*text=NULL; JSValue result=JS_EXCEPTION;
    if (op==3) { target=JS_ToCStringLen(ctx,&target_length,argv[2]); if (!target) return JS_EXCEPTION; }
    text=JS_ToCStringLen(ctx,&length,argv[op==3 ? 3 : 2]); if (!text) goto done;
    if ((op==3 && (!dom_xml_name(target,target_length) || strstr(text,"?>"))) || (op==2 && strstr(text,"]]>"))) {
        result=script_dom_error(ctx,"InvalidCharacterError","Invalid XML node data"); goto done;
    }
    AsterNode *created=dom_new(n->document,op==2 ? ASTER_NODE_CDATA : ASTER_NODE_PI,ASTER_NS_NONE,target,text,length);
    result=created ? script_wrap(s,created) : JS_ThrowOutOfMemory(ctx);
done: JS_FreeCString(ctx,target); JS_FreeCString(ctx,text); return result;
}
int script_xml_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    JSValue initializer=script_eval_builtin(ctx,xml_bytecode,sizeof(xml_bytecode));
    JSValue native=JS_NewCFunction(ctx,access,"xmlAccess",2);
    JSValue result=JS_IsException(initializer) || JS_IsException(native) ? JS_EXCEPTION : JS_Call(ctx,initializer,JS_UNDEFINED,1,&native);
    int status=JS_IsException(result) ? -1 : 0;
    JS_FreeValue(ctx,result); JS_FreeValue(ctx,native); JS_FreeValue(ctx,initializer); return status;
}
