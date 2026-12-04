/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include <stdio.h>
typedef struct Binding { struct Binding *next,*newer; size_t prefix_length; char text[]; } Binding;
typedef struct Frame { struct Frame *parent; Binding *before; HtmlBuffer name; AsterNode *node; } Frame;
typedef struct { Aster *owner; HtmlBuffer *out; Binding *bindings; Frame *frame; unsigned serial; bool strict; AsterStatus status; } Writer;
static bool emit(Writer *w,const char *text,size_t length)
{
    if (w->status!=ASTER_OK) return false;
    if (!html_buffer_append(w->owner,w->out,text,length)) { w->status=ASTER_NOMEM; return false; }
    return true;
}
static bool literal(Writer *w,const char *s) { return emit(w,s,strlen(s)); }
static bool valid_characters(const char *s,size_t length)
{
    for (size_t i=0;i<length;) {
        uint32_t c=(unsigned char)s[i++],minimum=0; unsigned extra=0;
        if (c>=0xf0 && c<=0xf4) { c&=7; extra=3; minimum=0x10000; }
        else if (c>=0xe0 && c<=0xef) { c&=15; extra=2; minimum=0x800; }
        else if (c>=0xc2 && c<=0xdf) { c&=31; extra=1; minimum=0x80; }
        else if (c>=128) return false;
        if (extra>length-i) return false;
        while (extra--) { unsigned next=(unsigned char)s[i++]; if ((next&0xc0)!=0x80) return false; c=(c<<6)|(next&63); }
        if (c<minimum) return false;
        if (!(c==9 || c==10 || c==13 || (c>=32 && c<=0xd7ff) || (c>=0xe000 && c<=0xfffd) || (c>=0x10000 && c<=0x10ffff))) return false;
    }
    return true;
}
static bool escaped(Writer *w,const char *text,size_t length,bool attribute)
{
    if (w->strict && !valid_characters(text,length)) { w->status=ASTER_CORRUPT; return false; }
    size_t begin=0;
    for (size_t i=0;i<length;++i) {
        const char *replacement=text[i]=='&' ? "&amp;" : text[i]=='<' ? "&lt;" : text[i]=='>' ? "&gt;" :
            attribute && text[i]=='"' ? "&quot;" : attribute && text[i]=='\t' ? "&#9;" :
            attribute && text[i]=='\n' ? "&#10;" : attribute && text[i]=='\r' ? "&#13;" : NULL;
        if (replacement) { if (!emit(w,text+begin,i-begin) || !literal(w,replacement)) return false; begin=i+1; }
    }
    return emit(w,text+begin,length-begin);
}
static const char *uri(Binding *b) { return b->text+b->prefix_length+1; }
static Binding *lookup(Writer *w,const char *prefix)
{ for (Binding *b=w->bindings;b;b=b->next) if (!strcmp(b->text,prefix)) return b; return NULL; }
static bool bind(Writer *w,const char *prefix,const char *value)
{
    Binding *existing=lookup(w,prefix);
    if (existing && !strcmp(uri(existing),value)) return true;
    /* A declaration on this element may be corrected by its actual expanded
     * name, without emitting the same xmlns attribute twice. */
    if (w->frame) {
        Binding **at=&w->bindings;
        while (*at!=w->frame->before) {
            if (!strcmp((*at)->text,prefix)) { Binding *old=*at; *at=old->next;
                if (old->next) old->next->newer=old->newer;
                aster_free(w->owner,old); break; }
            at=&(*at)->next;
        }
    }
    existing=lookup(w,prefix);
    if ((existing && !strcmp(uri(existing),value)) || (!existing && !*prefix && !*value)) return true;
    size_t a=strlen(prefix),b=strlen(value);
    if (a>SIZE_MAX-b-sizeof(Binding)-2) { w->status=ASTER_LIMIT; return false; }
    Binding *next=aster_allocate(w->owner,sizeof(*next)+a+b+2);
    if (!next) { w->status=ASTER_NOMEM; return false; }
    *next=(Binding){.next=w->bindings,.prefix_length=a}; memcpy(next->text,prefix,a+1); memcpy(next->text+a+1,value,b+1);
    if (w->bindings) w->bindings->newer=next;
    w->bindings=next; return true;
}
static bool qname(Writer *w,HtmlBuffer *name,const char *prefix,const char *local)
{
    if ((*prefix && (!html_buffer_append(w->owner,name,prefix,strlen(prefix)) || !html_buffer_cp(w->owner,name,':'))) ||
        !html_buffer_append(w->owner,name,local,strlen(local))) { w->status=ASTER_NOMEM; return false; }
    size_t split;
    if (w->strict && (strchr(local,':') || !dom_qname(name->data,name->length,&split))) { w->status=ASTER_CORRUPT; return false; }
    return true;
}
static const char *attribute_prefix(Writer *w,AsterNode *n,DomAttribute *attr)
{
    if (attr->ns==ASTER_NS_NONE) return "";
    if (attr->ns==ASTER_NS_XML) return "xml";
    AsterStringView value=dom_namespace_uri(n->document,attr->ns);
    const char *prefix=html_string(&attr->prefix); Binding *current=*prefix ? lookup(w,prefix) : NULL;
    if (*prefix && (!current || !strcmp(uri(current),value.data))) {
        if (!bind(w,prefix,value.data)) return NULL; return prefix;
    }
    for (Binding *b=w->bindings;b;b=b->next)
        if (*b->text && !strcmp(uri(b),value.data) && lookup(w,b->text)==b) return b->text;
    char generated[32];
    do { snprintf(generated,sizeof(generated),"ns%u",++w->serial); } while (lookup(w,generated));
    if (!bind(w,generated,value.data)) return NULL;
    return w->bindings->text;
}
static bool start(Writer *w,AsterNode *n)
{
    Frame *f=aster_allocate(w->owner,sizeof(*f));
    if (!f) { w->status=ASTER_NOMEM; return false; }
    *f=(Frame){.parent=w->frame,.before=w->bindings,.node=n}; w->frame=f;
    for (size_t i=0;i<n->attribute_count;++i) {
        DomAttribute *attr=&n->attributes[i]; if (attr->ns!=ASTER_NS_XMLNS) continue;
        const char *prefix=attr->prefix.length ? html_string(&attr->name) : "";
        const char *value=html_string(&attr->value); size_t split;
        if (w->strict && ((!strcmp(prefix,"xml") && strcmp(value,"http://www.w3.org/XML/1998/namespace")) ||
            (strcmp(prefix,"xml") && !strcmp(value,"http://www.w3.org/XML/1998/namespace")) ||
            !strcmp(value,"http://www.w3.org/2000/xmlns/") || !strcmp(prefix,"xmlns") ||
            (*prefix && (!*value || strchr(prefix,':') || !dom_qname(prefix,strlen(prefix),&split))))) {
            w->status=ASTER_CORRUPT; return false;
        }
        if (!strcmp(prefix,"xml")) continue;
        if (!bind(w,prefix,html_string(&attr->value))) return false;
    }
    const char *prefix=n->prefix ? n->prefix : "";
    AsterStringView value=aster_node_namespace_uri(n);
    if (w->strict && n->ns==ASTER_NS_XMLNS) { w->status=ASTER_CORRUPT; return false; }
    if (n->ns==ASTER_NS_XML) prefix="xml";
    else if (n->ns==ASTER_NS_NONE) prefix="";
    Binding *existing=lookup(w,prefix);
    if (strcmp(prefix,"xml") && ((existing && strcmp(uri(existing),value.data)) || (!existing && value.length)))
        if (!bind(w,prefix,value.data)) return false;
    if (!qname(w,&f->name,prefix,html_string(&n->name))) return false;
    /* Resolve attribute prefixes before writing declarations. */
    HtmlBuffer attributes={0}; HtmlBuffer *output=w->out; w->out=&attributes;
    for (size_t i=0;i<n->attribute_count && w->status==ASTER_OK;++i) {
        DomAttribute *attr=&n->attributes[i]; if (attr->ns==ASTER_NS_XMLNS) continue;
        if (attr->ns==ASTER_NS_NONE && !strcmp(html_string(&attr->name),"xmlns")) {
            if (w->strict) { w->status=ASTER_CORRUPT; break; }
            continue;
        }
        const char *p=attribute_prefix(w,n,attr); if (!p) break;
        HtmlBuffer name={0};
        if (qname(w,&name,p,html_string(&attr->name))) {
            literal(w," "); emit(w,name.data,name.length); literal(w,"=\"");
            escaped(w,html_string(&attr->value),attr->value.length,true); literal(w,"\"");
        }
        html_buffer_free(w->owner,&name);
    }
    w->out=output;
    literal(w,"<"); emit(w,f->name.data,f->name.length);
    Binding *first=w->bindings;
    while (first && first!=f->before && first->next!=f->before) first=first->next;
    for (Binding *b=first;b && b!=f->before && w->status==ASTER_OK;b=b->newer) {
        literal(w," xmlns"); if (*b->text) { literal(w,":"); literal(w,b->text); }
        literal(w,"=\""); escaped(w,uri(b),strlen(uri(b)),true); literal(w,"\"");
    }
    emit(w,html_string(&attributes),attributes.length); html_buffer_free(w->owner,&attributes);
    return w->status==ASTER_OK;
}
static void pop(Writer *w)
{
    Frame *f=w->frame;
    while (w->bindings!=f->before) { Binding *b=w->bindings; w->bindings=b->next; aster_free(w->owner,b); }
    if (w->bindings) w->bindings->newer=NULL;
    w->frame=f->parent; html_buffer_free(w->owner,&f->name); aster_free(w->owner,f);
}
static void leaf(Writer *w,AsterNode *n)
{
    const char *data=html_string(&n->data);
    if (w->strict && !valid_characters(data,n->data.length)) { w->status=ASTER_CORRUPT; return; }
    switch (n->type) {
    case ASTER_NODE_ATTRIBUTE: escaped(w,data,n->data.length,true); break;
    case ASTER_NODE_TEXT: escaped(w,data,n->data.length,false); break;
    case ASTER_NODE_CDATA:
        if (w->strict && strstr(data,"]]>")) { w->status=ASTER_CORRUPT; break; }
        literal(w,"<![CDATA["); emit(w,data,n->data.length); literal(w,"]]>"); break;
    case ASTER_NODE_COMMENT:
        if (w->strict && (strstr(data,"--") || (n->data.length && data[n->data.length-1]=='-'))) { w->status=ASTER_CORRUPT; break; }
        literal(w,"<!--"); emit(w,data,n->data.length); literal(w,"-->"); break;
    case ASTER_NODE_PI:
        if (w->strict && (strstr(data,"?>") || strchr(html_string(&n->name),':') ||
            (n->name.length==3 && html_lower((unsigned char)n->name.data[0])=='x' && html_lower((unsigned char)n->name.data[1])=='m' && html_lower((unsigned char)n->name.data[2])=='l'))) { w->status=ASTER_CORRUPT; break; }
        literal(w,"<?"); emit(w,html_string(&n->name),n->name.length); literal(w," "); emit(w,data,n->data.length); literal(w,"?>"); break;
    case ASTER_NODE_DOCTYPE: {
        DomDocumentType *type=(DomDocumentType *)n;
        const char *public_id=html_string(&type->public_id),*system=html_string(&type->system_id);
        if (w->strict) {
            size_t prefix;
            if (!dom_qname(html_string(&n->name),n->name.length,&prefix) || !valid_characters(system,type->system_id.length) ||
                (strchr(system,'"') && strchr(system,'\''))) { w->status=ASTER_CORRUPT; break; }
            for (size_t i=0;i<type->public_id.length;++i) {
                unsigned char c=(unsigned char)public_id[i];
                if (!c || (!html_alpha(c) && !(c>='0' && c<='9') && !strchr(" \r\n-'()+,./:=?;!*#@$_%",c))) { w->status=ASTER_CORRUPT; break; }
            }
            if (w->status!=ASTER_OK) break;
        }
        char quote=strchr(system,'"') ? '\'' : '"';
        literal(w,"<!DOCTYPE "); literal(w,html_string(&n->name));
        if (type->public_id.length) { literal(w," PUBLIC \""); literal(w,html_string(&type->public_id)); literal(w,"\""); }
        if (type->system_id.length || type->public_id.length) {
            literal(w,type->public_id.length ? " " : " SYSTEM "); emit(w,&quote,1); literal(w,system); emit(w,&quote,1);
        }
        literal(w,">"); break;
    }
    default: break;
    }
}
static AsterNode *children(AsterNode *n) { return n->template_content ? n->template_content->first : n->first; }
AsterStatus dom_xml_serialize(AsterNode *root,bool include_self,bool strict,HtmlBuffer *out)
{
    Writer w={.owner=root->document->owner,.out=out,.strict=strict,.status=ASTER_OK};
    if (!include_self && root->template_content) root=root->template_content;
    AsterNode *n=include_self ? root : root->first;
    while (n && w.status==ASTER_OK) {
        bool empty=false;
        if (n->type==ASTER_NODE_ELEMENT) {
            if (!start(&w,n)) break;
            if (!children(n)) {
                if (n->ns==ASTER_NS_HTML && dom_name_in(n,"area base br col embed hr img input link meta param source track wbr")) literal(&w," />");
                else if (n->ns!=ASTER_NS_HTML) literal(&w,"/>");
                else { literal(&w,"></"); emit(&w,w.frame->name.data,w.frame->name.length); literal(&w,">"); }
                pop(&w); empty=true;
            } else literal(&w,">");
        } else leaf(&w,n);
        if (children(n)) { n=children(n); continue; }
        for (;;) {
            if (n->type==ASTER_NODE_ELEMENT && !empty) {
                literal(&w,"</"); emit(&w,w.frame->name.data,w.frame->name.length); literal(&w,">"); pop(&w);
            }
            empty=false;
            if (n==root) { n=NULL; break; }
            if (n->next) { n=n->next; break; }
            n=n->parent;
            if (n && n!=root && n->template_host) n=n->template_host;
            if (!n || (!include_self && n==root)) { n=NULL; break; }
        }
    }
    while (w.frame) pop(&w);
    return w.status;
}
