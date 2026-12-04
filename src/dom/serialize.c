/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
static bool bytes(Aster *a,HtmlBuffer *out,const char *text)
{ return html_buffer_append(a,out,text,strlen(text)); }
static bool escaped(Aster *a,HtmlBuffer *out,const HtmlBuffer *value,bool attribute)
{
    const char *text=html_string(value); size_t start=0;
    for (size_t i=0;i<value->length;++i) {
        const char *replacement=NULL; size_t consumed=1;
        if (text[i]=='&') replacement="&amp;";
        else if (text[i]=='<') replacement="&lt;";
        else if (text[i]=='>') replacement="&gt;";
        else if (attribute && text[i]=='"') replacement="&quot;";
        else if ((unsigned char)text[i]==0xc2 && i+1<value->length && (unsigned char)text[i+1]==0xa0) { replacement="&nbsp;"; consumed=2; }
        if (replacement) {
            if (!html_buffer_append(a,out,text+start,i-start) || !bytes(a,out,replacement)) return false;
            i+=consumed-1; start=i+1;
        }
    }
    return html_buffer_append(a,out,text+start,value->length-start);
}
static bool is_void(AsterNode *n)
{ return dom_name_in(n,"area base basefont bgsound br col embed frame hr img input keygen link meta param source track wbr"); }
static bool tag(AsterNode *n,HtmlBuffer *out)
{
    Aster *a=n->document->owner;
    if (n->prefix && n->ns!=ASTER_NS_HTML && n->ns!=ASTER_NS_SVG && n->ns!=ASTER_NS_MATHML &&
        (!bytes(a,out,n->prefix) || !bytes(a,out,":"))) return false;
    return bytes(a,out,html_string(&n->name));
}
static bool begin(AsterNode *n,HtmlBuffer *out)
{
    Aster *a=n->document->owner;
    switch (n->type) {
    case ASTER_NODE_ELEMENT:
        if (!bytes(a,out,"<") || !tag(n,out)) return false;
        if (n->style_attr_dirty) dom_sync_style_attr(n);
        for (size_t i=0;i<n->attribute_count;++i) {
            DomAttribute *v=&n->attributes[i]; const char *prefix=NULL;
            if (v->ns==ASTER_NS_XML) prefix="xml";
            else if (v->ns==ASTER_NS_XLINK) prefix="xlink";
            else if (v->ns==ASTER_NS_XMLNS && strcmp(html_string(&v->name),"xmlns")) prefix="xmlns";
            else if (v->prefix.length) prefix=v->prefix.data;
            if (!bytes(a,out," ") || (prefix && (!bytes(a,out,prefix) || !bytes(a,out,":"))) ||
                !bytes(a,out,html_string(&v->name)) || !bytes(a,out,"=\"") || !escaped(a,out,&v->value,true) || !bytes(a,out,"\"")) return false;
        }
        return bytes(a,out,">");
    case ASTER_NODE_TEXT: case ASTER_NODE_CDATA:
        if (dom_name_in(n->parent,"style script xmp iframe noembed noframes plaintext") ||
            (dom_is(n->parent,"noscript") && n->document->script)) return html_buffer_append(a,out,html_string(&n->data),n->data.length);
        return escaped(a,out,&n->data,false);
    case ASTER_NODE_COMMENT:
        return bytes(a,out,"<!--") && html_buffer_append(a,out,html_string(&n->data),n->data.length) && bytes(a,out,"-->");
    case ASTER_NODE_PI:
        return bytes(a,out,"<?") && bytes(a,out,html_string(&n->name)) && bytes(a,out," ") &&
            html_buffer_append(a,out,html_string(&n->data),n->data.length) && bytes(a,out,"?>");
    case ASTER_NODE_DOCTYPE:
        return bytes(a,out,"<!DOCTYPE ") && bytes(a,out,html_string(&n->name)) && bytes(a,out,">");
    default: return true;
    }
}
static bool end(AsterNode *n,HtmlBuffer *out)
{
    if (n->type!=ASTER_NODE_ELEMENT || is_void(n)) return true;
    Aster *a=n->document->owner;
    return bytes(a,out,"</") && tag(n,out) && bytes(a,out,">");
}
AsterStatus dom_serialize(AsterNode *root,bool include_self,HtmlBuffer *out)
{
    if (!root || !out) return ASTER_INVALID;
#if XML_ENABLE
    if (root->document->xml_kind) return dom_xml_serialize(root,include_self,true,out);
#endif
    if (!include_self && is_void(root)) return ASTER_OK;
    if (!include_self && root->template_content) root=root->template_content;
    AsterNode *n=include_self ? root : root->first;
    while (n) {
        if (!begin(n,out)) return ASTER_NOMEM;
        AsterNode *child=is_void(n) ? NULL : n->template_content ? n->template_content->first : n->first;
        if (child) { n=child; continue; }
        for (;;) {
            if (!end(n,out)) return ASTER_NOMEM;
            if (n==root) return ASTER_OK;
            if (n->next) { n=n->next; break; }
            n=n->parent;
            if (!n || (n==root && !include_self)) return ASTER_OK;
            if (n->template_host) n=n->template_host;
            if (n==root && !include_self) return ASTER_OK;
        }
    }
    return ASTER_OK;
}
AsterStatus aster_node_serialize(AsterNode *root,bool include_self,char **out,size_t *length)
{
    if (!root || !out || !length) return ASTER_INVALID;
    *out=NULL; *length=0;
    if (root->document->owner->closed) return ASTER_CLOSED;
    HtmlBuffer buffer={0}; AsterStatus status=dom_serialize(root,include_self,&buffer);
    if (status!=ASTER_OK) { html_buffer_free(root->document->owner,&buffer); return status; }
    *out=buffer.data; *length=buffer.length; return ASTER_OK;
}
