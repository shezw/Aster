/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include <limits.h>
bool dom_local_name(const char *text,size_t length,bool attribute)
{
    if (!length) return false;
    bool alpha=html_alpha((unsigned char)text[0]);
    if (!attribute && !alpha && (unsigned char)text[0]<128 && text[0]!=':' && text[0]!='_') return false;
    for (size_t i=0;i<length;++i) {
        unsigned char c=(unsigned char)text[i];
        if (!c || html_space(c) || c=='/' || c=='>' || (attribute && c=='=')) return false;
        if (!attribute && !alpha && c<128 && !html_alpha(c) && !(c>='0' && c<='9') && c!='-' && c!='.' && c!=':' && c!='_') return false;
    }
    return true;
}
bool dom_api_qname(const char *text,size_t length,bool attribute,size_t *prefix)
{
    *prefix=0; const char *colon=memchr(text,':',length);
    if (colon) {
        size_t count=(size_t)(colon-text); if (!count) return false;
        for (size_t i=0;i<count;++i) if (!text[i] || html_space((unsigned char)text[i]) || text[i]=='/' || text[i]=='>') return false;
        *prefix=count; text=colon+1; length-=count+1;
    }
    return dom_local_name(text,length,attribute);
}
bool dom_custom_name(const char *name,size_t length)
{
    static const char *const reserved[]={"annotation-xml","color-profile","font-face","font-face-src",
        "font-face-uri","font-face-format","font-face-name","missing-glyph"};
    if(!length || name[0]<'a' || name[0]>'z' || !dom_local_name(name,length,false) || !strchr(name,'-'))return false;
    for(size_t i=1;i<length;++i)if(name[i]>='A' && name[i]<='Z')return false;
    for(size_t i=0;i<sizeof(reserved)/sizeof(*reserved);++i)if(!strcmp(name,reserved[i]))return false;
    return true;
}
static const char *const known[]={"","http://www.w3.org/1999/xhtml","http://www.w3.org/2000/svg",
    "http://www.w3.org/1998/Math/MathML","http://www.w3.org/XML/1998/namespace",
    "http://www.w3.org/2000/xmlns/","http://www.w3.org/1999/xlink"};
AsterStringView dom_namespace_uri(const AsterDocument *d,AsterNamespace ns)
{
    if ((unsigned)ns<sizeof(known)/sizeof(*known)) return (AsterStringView){known[ns],strlen(known[ns])};
    for (DomNamespace *entry=d->namespaces;entry;entry=entry->next) if (entry->id==ns) return (AsterStringView){entry->uri,entry->length};
    return (AsterStringView){"",0};
}
AsterStatus dom_namespace(AsterDocument *d,const char *uri,size_t length,bool create,AsterNamespace *out)
{
    for (size_t i=0;i<sizeof(known)/sizeof(*known);++i) if (strlen(known[i])==length && (!length || !memcmp(uri,known[i],length))) {
        *out=(AsterNamespace)i; return ASTER_OK;
    }
    for (DomNamespace *entry=d->namespaces;entry;entry=entry->next) if (entry->length==length && !memcmp(uri,entry->uri,length)) { *out=entry->id; return ASTER_OK; }
    if (!create) return ASTER_NOT_FOUND;
    if (length>SIZE_MAX-sizeof(DomNamespace)-1 || (d->namespaces && d->namespaces->id==INT_MAX)) return ASTER_LIMIT;
    DomNamespace *entry=aster_allocate(d->owner,sizeof(*entry)+length+1); if (!entry) return ASTER_NOMEM;
    *entry=(DomNamespace){.next=d->namespaces,.length=length,.id=d->namespaces ? d->namespaces->id+1 : ASTER_NS_CUSTOM_BASE};
    memcpy(entry->uri,uri,length); entry->uri[length]=0; d->namespaces=entry; *out=entry->id; return ASTER_OK;
}
#if XML_ENABLE
static bool name_start(uint32_t c)
{
    return html_alpha(c) || c=='_' || (c>=0xc0 && c<=0xd6) || (c>=0xd8 && c<=0xf6) ||
        (c>=0xf8 && c<=0x2ff) || (c>=0x370 && c<=0x37d) || (c>=0x37f && c<=0x1fff) ||
        (c>=0x200c && c<=0x200d) || (c>=0x2070 && c<=0x218f) || (c>=0x2c00 && c<=0x2fef) ||
        (c>=0x3001 && c<=0xd7ff) || (c>=0xf900 && c<=0xfdcf) || (c>=0xfdf0 && c<=0xfffd) || (c>=0x10000 && c<=0xeffff);
}
static bool xml_name(const char *text,size_t length,size_t *prefix,bool qualified)
{
    *prefix=0; bool first=true;
    for (size_t i=0;i<length;) {
        size_t begin=i; uint32_t cp=(unsigned char)text[i++],minimum=0; unsigned count=0;
        if (cp>=0xc2 && cp<=0xdf) { cp&=31; count=1; minimum=0x80; }
        else if (cp>=0xe0 && cp<=0xef) { cp&=15; count=2; minimum=0x800; }
        else if (cp>=0xf0 && cp<=0xf4) { cp&=7; count=3; minimum=0x10000; }
        else if (cp>=128) return false;
        if (count>length-i) return false;
        while (count--) { unsigned c=(unsigned char)text[i++]; if ((c&0xc0)!=0x80) return false; cp=(cp<<6)|(c&63); }
        if (cp<minimum || cp>0x10ffff) return false;
        if (cp==':' && !qualified) { first=false; continue; }
        if (cp==':') { if (first || *prefix) return false; *prefix=begin; first=true; continue; }
        if (!name_start(cp) && (first || !(cp=='-' || cp=='.' || (cp>='0' && cp<='9') || cp==0xb7 || (cp>=0x300 && cp<=0x36f) || (cp>=0x203f && cp<=0x2040)))) return false;
        first=false;
    }
    return !first;
}

bool dom_qname(const char *text,size_t length,size_t *prefix) { return xml_name(text,length,prefix,true); }
bool dom_xml_name(const char *text,size_t length) { size_t prefix; return xml_name(text,length,&prefix,false); }

#endif
