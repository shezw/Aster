/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#ifdef ASTER_EXTERNAL_EXPAT
#include <expat.h>
#include "../graphics/vendor_memory.h"
#else
#include "expat.h"
#endif
typedef struct {
    AsterDocument *document;
    AsterNode *result,*parent;
    XML_Parser parser;
    AsterStatus status;
    HtmlBuffer namespaces;
    size_t depth;
    bool fragment,cdata,memory_failed;
} XmlBuild;
#ifdef ASTER_EXTERNAL_EXPAT
static void *ext_allocate(size_t n) { return aster_vendor_malloc(n); }
static void *ext_reallocate(void *p,size_t n) { return aster_vendor_realloc(p,n); }
static void ext_release(void *p) { aster_vendor_free(p); }
#else
static void *allocate(void *context,size_t n)
{ XmlBuild *b=context; void *p=aster_allocate(b->document->owner,n); if (!p && n) b->memory_failed=true; return p; }
static void *reallocate(void *context,void *p,size_t n)
{ XmlBuild *b=context; void *next=aster_reallocate(b->document->owner,p,n); if (!next && n) b->memory_failed=true; return next; }
static void release(void *context,void *p) { XmlBuild *b=context; aster_free(b->document->owner,p); }
#endif
static void fail(XmlBuild *b,AsterStatus status)
{ if (status!=ASTER_OK && b->status==ASTER_OK) { b->status=status; XML_StopParser(b->parser,XML_FALSE); } }
static bool append(XmlBuild *b,HtmlBuffer *out,const char *s,size_t n)
{ if (html_buffer_append(b->document->owner,out,s,n)) return true; fail(b,ASTER_NOMEM); return false; }
static bool qualified(XmlBuild *b,AsterDocument *document,const char *expanded,AsterNamespace *ns,HtmlBuffer *local,HtmlBuffer *prefix)
{
    const char *split=strchr(expanded,'\x1f'),*name=split ? split+1 : expanded;
    const char *end=strchr(name,'\x1f');
    AsterStatus status=dom_namespace(document,expanded,split ? (size_t)(split-expanded) : 0,true,ns);
    if (status!=ASTER_OK) { fail(b,status); return false; }
    return append(b,local,name,end ? (size_t)(end-name) : strlen(name)) &&
        (!end || append(b,prefix,end+1,strlen(end+1)));
}
static void XMLCALL namespace_start(void *context,const XML_Char *prefix,const XML_Char *uri)
{
    XmlBuild *b=context; if (b->status!=ASTER_OK) return;
    append(b,&b->namespaces,prefix ? prefix : "",prefix ? strlen(prefix)+1 : 1);
    append(b,&b->namespaces,uri ? uri : "",uri ? strlen(uri)+1 : 1);
}
static AsterNode *parent(XmlBuild *b) { return b->parent->template_content ? b->parent->template_content : b->parent; }
static void XMLCALL start(void *context,const XML_Char *name,const XML_Char **attributes)
{
    XmlBuild *b=context; if (b->status!=ASTER_OK) return;
    if (b->fragment && b->depth++==0) { b->namespaces.length=0; return; }
    Aster *a=b->document->owner; AsterNamespace ns; HtmlBuffer local={0},prefix={0};
    AsterNode *n=NULL;
    AsterDocument *document=parent(b)->document;
    if (!qualified(b,document,name,&ns,&local,&prefix)) goto done;
    n=dom_new(document,ASTER_NODE_ELEMENT,ns,html_string(&local),NULL,0);
    if (!n) { fail(b,ASTER_NOMEM); goto done; }
    if (prefix.length) { n->prefix=prefix.data; prefix=(HtmlBuffer){0}; }
    dom_insert(parent(b),n,NULL); b->parent=n;n->attributes_initializing=true;
    for (size_t i=0;i<b->namespaces.length && b->status==ASTER_OK;) {
        const char *p=b->namespaces.data+i,*uri=p+strlen(p)+1;
        fail(b,dom_attribute(n,ASTER_NS_XMLNS,*p ? "xmlns" : NULL,*p ? p : "xmlns",uri,strlen(uri)));
        i=(size_t)(uri-b->namespaces.data)+strlen(uri)+1;
    }
    b->namespaces.length=0;
    for (size_t i=0;attributes[i] && b->status==ASTER_OK;i+=2) {
        html_buffer_clear(&local); html_buffer_clear(&prefix);
        if (!qualified(b,n->document,attributes[i],&ns,&local,&prefix)) break;
        fail(b,dom_attribute(n,ns,html_string(&prefix),html_string(&local),attributes[i+1],strlen(attributes[i+1])));
    }
done:
    if(n)n->attributes_initializing=false;
    html_buffer_free(a,&local); html_buffer_free(a,&prefix);
}
static void XMLCALL end(void *context,const XML_Char *name)
{
    (void)name; XmlBuild *b=context; if (b->status!=ASTER_OK) return;
    if (b->fragment && --b->depth==0) return;
    b->parent=b->parent->parent;
    if (b->parent && b->parent->template_host) b->parent=b->parent->template_host;
}
static void XMLCALL characters(void *context,const XML_Char *text,int length)
{
    XmlBuild *b=context; if (b->status!=ASTER_OK || (!b->fragment && b->parent==b->result)) return;
    AsterNodeType type=b->cdata ? ASTER_NODE_CDATA : ASTER_NODE_TEXT;
    AsterNode *n=parent(b)->last;
    if (!n || n->type!=type) {
        n=dom_new(parent(b)->document,type,ASTER_NS_NONE,NULL,NULL,0);
        if (!n) { fail(b,ASTER_NOMEM); return; }
        dom_insert(parent(b),n,NULL);
    }
    append(b,&n->data,text,(size_t)length);
}
static void node(XmlBuild *b,AsterNodeType type,const char *name,const char *text)
{
    if (b->status!=ASTER_OK) return;
    AsterNode *n=dom_new(parent(b)->document,type,ASTER_NS_NONE,name,text,text ? strlen(text) : 0);
    if (!n) { fail(b,ASTER_NOMEM); return; }
    dom_insert(parent(b),n,NULL);
}
static void XMLCALL comment(void *context,const XML_Char *text) { node(context,ASTER_NODE_COMMENT,NULL,text); }
static void XMLCALL instruction(void *context,const XML_Char *target,const XML_Char *text) { node(context,ASTER_NODE_PI,target,text); }
static void XMLCALL cdata_start(void *context)
{ XmlBuild *b=context; b->cdata=true; node(b,ASTER_NODE_CDATA,NULL,NULL); }
static void XMLCALL cdata_end(void *context) { ((XmlBuild *)context)->cdata=false; }
static void XMLCALL doctype(void *context,const XML_Char *name,const XML_Char *system,const XML_Char *public_id,int internal)
{
    (void)internal; XmlBuild *b=context; node(b,ASTER_NODE_DOCTYPE,name,NULL);
    if (b->status!=ASTER_OK) return;
    AsterNode *n=parent(b)->last;
    DomDocumentType *type=(DomDocumentType *)n;
    if (system) append(b,&type->system_id,system,strlen(system));
    if (public_id) append(b,&type->public_id,public_id,strlen(public_id));
}
static int XMLCALL external(XML_Parser parser,const XML_Char *context,const XML_Char *base,const XML_Char *system,const XML_Char *public_id)
{ (void)parser; (void)context; (void)base; (void)system; (void)public_id; return XML_STATUS_ERROR; }
static AsterStatus feed(XmlBuild *b,const char *text,size_t length,bool final)
{
    do {
        size_t take=length>2048 ? 2048 : length;
        enum XML_Status result=XML_Parse(b->parser,text,(int)take,final && take==length);
        /* Preserve allocator failure even if Expat subsequently reports a
         * secondary error, e.g. an unbound prefix after namespace-table OOM. */
        if (b->memory_failed) return ASTER_NOMEM;
        if (b->status!=ASTER_OK) return b->status;
        if (result!=XML_STATUS_OK) return XML_GetErrorCode(b->parser)==XML_ERROR_NO_MEMORY ? ASTER_NOMEM : ASTER_CORRUPT;
        text+=take; length-=take;
    } while (length);
    return ASTER_OK;
}
/* Fragment context declarations are inherited nearest-first. The synthetic
 * root is streamed separately and never enters the Aster tree. */
static bool declaration(Aster *a,HtmlBuffer *out,HtmlBuffer *seen,const char *prefix,const char *uri,size_t length)
{
    for (size_t i=0;i<seen->length;i+=strlen(seen->data+i)+1) if (!strcmp(seen->data+i,prefix)) return true;
    if (!html_buffer_append(a,seen,prefix,strlen(prefix)+1) || !html_buffer_append(a,out," xmlns",6) ||
        (*prefix && (!html_buffer_cp(a,out,':') || !html_buffer_append(a,out,prefix,strlen(prefix)))) || !html_buffer_append(a,out,"=\"",2)) return false;
    for (size_t i=0;i<length;++i) {
        const char *escape=uri[i]=='&' ? "&amp;" : uri[i]=='"' ? "&quot;" : uri[i]=='<' ? "&lt;" : uri[i]=='\t' ? "&#9;" : uri[i]=='\n' ? "&#10;" : uri[i]=='\r' ? "&#13;" : NULL;
        if (!(escape ? html_buffer_append(a,out,escape,strlen(escape)) : html_buffer_append(a,out,uri+i,1))) return false;
    }
    return html_buffer_cp(a,out,'"');
}
AsterStatus dom_xml_parse(AsterDocument *d,AsterNode *context,const char *text,size_t length,AsterNode **out)
{
    *out=NULL; Aster *a=d->owner; unsigned char salt[16];
    if (!a->config.platform.random_bytes) return ASTER_UNSUPPORTED;
    AsterStatus status=a->config.platform.random_bytes(a->config.platform.context,salt,sizeof(salt));
    if (status!=ASTER_OK) return status;
    XmlBuild b={.document=d,.fragment=context!=NULL,.status=ASTER_OK};
#ifdef ASTER_EXTERNAL_EXPAT
    AsterVendorScope scope={.owner=a,.tag=&b};
    AsterVendorScope *saved_scope=aster_vendor_enter(&scope);
    XML_Memory_Handling_Suite memory={ext_allocate,ext_reallocate,ext_release};
#else
    XML_Memory_Handling_Suite memory={&b,allocate,reallocate,release};
#endif
    DomNamespace *original=d->namespaces;
    AsterDocument *inert=d->template_document;
    DomNamespace *inert_original=inert ? inert->namespaces : NULL;
    b.parser=XML_ParserCreate_MM("UTF-8",&memory,"\x1f");
    if (!b.parser) {
#ifdef ASTER_EXTERNAL_EXPAT
        aster_vendor_leave(saved_scope);
#endif
        return ASTER_NOMEM;
    }
#ifdef ASTER_EXTERNAL_EXPAT
    if (scope.failed) { XML_ParserFree(b.parser); aster_vendor_leave(saved_scope); return ASTER_NOMEM; }
    unsigned long salt_word=0;
    memcpy(&salt_word,salt,sizeof(salt_word) < sizeof(salt) ? sizeof(salt_word) : sizeof(salt));
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
    XML_SetHashSalt(b.parser,salt_word ? salt_word : 1UL);
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
#else
    if (b.memory_failed) { XML_ParserFree(b.parser); return ASTER_NOMEM; }
    XML_SetHashSalt16Bytes(b.parser,salt);
#endif
    XML_SetReturnNSTriplet(b.parser,1); XML_SetUserData(b.parser,&b);
    XML_SetElementHandler(b.parser,start,end); XML_SetCharacterDataHandler(b.parser,characters);
    XML_SetNamespaceDeclHandler(b.parser,namespace_start,NULL);
    XML_SetCommentHandler(b.parser,comment); XML_SetProcessingInstructionHandler(b.parser,instruction);
    XML_SetCdataSectionHandler(b.parser,cdata_start,cdata_end);
    XML_SetStartDoctypeDeclHandler(b.parser,doctype); XML_SetExternalEntityRefHandler(b.parser,external);
    b.result=b.parent=dom_new(d,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
    if (!b.result) { status=ASTER_NOMEM; goto done; }
    if (context) {
        HtmlBuffer opening={0},seen={0};
        if (!html_buffer_append(a,&opening,"<aster-fragment",15)) status=ASTER_NOMEM;
        for (AsterNode *n=context;n && status==ASTER_OK;n=n->parent) if (n->type==ASTER_NODE_ELEMENT) {
            if (n->ns!=ASTER_NS_NONE && n->ns!=ASTER_NS_XML) {
                AsterStringView uri=aster_node_namespace_uri(n);
                if (!declaration(a,&opening,&seen,n->prefix ? n->prefix : "",uri.data,uri.length)) status=ASTER_NOMEM;
            }
            for (size_t i=0;i<n->attribute_count && status==ASTER_OK;++i) {
                DomAttribute *attr=&n->attributes[i]; if (attr->ns!=ASTER_NS_XMLNS) continue;
                const char *prefix=attr->prefix.length ? html_string(&attr->name) : "";
                if (!declaration(a,&opening,&seen,prefix,html_string(&attr->value),attr->value.length)) status=ASTER_NOMEM;
            }
        }
        if (status==ASTER_OK && !html_buffer_cp(a,&opening,'>')) status=ASTER_NOMEM;
        if (status==ASTER_OK) status=feed(&b,opening.data,opening.length,false);
        html_buffer_free(a,&opening); html_buffer_free(a,&seen);
    }
    if (status==ASTER_OK) status=feed(&b,text ? text : "",length,!context);
    if (status==ASTER_OK && context) status=feed(&b,"</aster-fragment>",17,true);
done:
    XML_ParserFree(b.parser); html_buffer_free(a,&b.namespaces);
#ifdef ASTER_EXTERNAL_EXPAT
    aster_vendor_leave(saved_scope);
    if (scope.failed && status==ASTER_OK) status=ASTER_NOMEM;
#endif
    if (status==ASTER_OK) *out=b.result;
    else {
        dom_discard(b.result);
        while (d->namespaces!=original) { DomNamespace *entry=d->namespaces; d->namespaces=entry->next; aster_free(a,entry); }
        if (!inert && d->template_document) dom_document_destroy(d->template_document);
        else if (inert) while (inert->namespaces!=inert_original) {
            DomNamespace *entry=inert->namespaces; inert->namespaces=entry->next; aster_free(a,entry);
        }
    }
    return status;
}
