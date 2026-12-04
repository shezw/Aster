/* Aster | Document URL and Location components | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "../resource/web_url.h"

typedef struct {
    const char *url,*colon,*host,*port,*path,*query,*end;
    const char *hash;
    bool authority;
} Address;

static Address address_parts(const char *url,const char *fragment)
{
    const char *colon=strchr(url,':'),*end=url+strlen(url);
    bool authority=colon[1]=='/' && colon[2]=='/';
    const char *host=colon+(authority?3:1),*path=host;
    if(authority)path+=strcspn(host,"/?");
    const char *port=path;
    const char *close=*host=='['?memchr(host,']',(size_t)(path-host)):NULL;
    const char *separator=memchr(close?close+1:host,':',(size_t)(path-(close?close+1:host)));
    if(separator)port=separator;
    return (Address){url,colon,host,port,path,path+strcspn(path,"?"),end,fragment,authority};
}
static Address address(const AsterDocument *d)
{
    return address_parts(d->address?d->address:"about:blank",dom_address_fragment(d));
}
static bool span(Aster *a,HtmlBuffer *out,const char *start,const char *end)
{ return html_buffer_append(a,out,start,(size_t)(end-start)); }
static bool literal(Aster *a,HtmlBuffer *out,const char *value)
{ return html_buffer_append(a,out,value,strlen(value)); }
static bool hash_suffix(Aster *a,HtmlBuffer *out,const char *hash)
{ return !hash || (literal(a,out,"#") && literal(a,out,hash)); }

/* Only HTTP(S) supplies a tuple origin for a navigable Aster resource. The
 * caller passes a resolved resource URL with no credentials. Local apps and
 * creator-less blank documents keep an opaque origin and need no allocation. */
AsterStatus dom_origin_from_url(Aster *owner,const char *url,char **host)
{
    *host=NULL;
    if(!url || (strncmp(url,"http://",7) && strncmp(url,"https://",8)))return ASTER_OK;
    Address u=address_parts(url,NULL);
    HtmlBuffer canonical={0};
    AsterStatus st=web_url_host(owner,u.host,(size_t)(u.port-u.host),true,&canonical);
    if(st==ASTER_OK)*host=canonical.data;
    else html_buffer_free(owner,&canonical);
    return st;
}

AsterStatus aster_document_current_url(AsterDocument *d,char **out)
{
    if(!out)return ASTER_INVALID;
    *out=NULL;
    if(!d)return ASTER_INVALID;
    HtmlBuffer url={0};
    AsterStatus status=dom_location_read(d,LOC_HREF,&url);
    if(status==ASTER_OK)*out=url.data;
    else html_buffer_free(d->owner,&url);
    return status;
}

AsterStatus dom_location_read(AsterDocument *d,DomLocationPart part,HtmlBuffer *out)
{
    Address u=address(d);Aster *a=d->owner;
    const char *begin=u.url,*end=u.end;
    switch(part){
    case LOC_HREF:
        return span(a,out,begin,end) && hash_suffix(a,out,u.hash)?ASTER_OK:ASTER_NOMEM;
    case LOC_ORIGIN:
        if(!u.authority || !strncmp(u.url,"file:",5))return literal(a,out,"null")?ASTER_OK:ASTER_NOMEM;
        end=u.path;break;
    case LOC_PROTOCOL:end=u.colon+1;break;
    case LOC_HOST:begin=u.host;end=u.path;break;
    case LOC_HOSTNAME:begin=u.host;end=u.port;break;
    case LOC_PORT:begin=u.port<u.path?u.port+1:u.path;end=u.path;break;
    case LOC_PATH:begin=u.path;end=u.query;break;
    case LOC_SEARCH:begin=u.query;if(end-begin==1)begin=end;break;
    case LOC_HASH:return hash_suffix(a,out,u.hash && *u.hash?u.hash:NULL)?ASTER_OK:ASTER_NOMEM;
    default:return ASTER_INVALID;
    }
    return span(a,out,begin,end)?ASTER_OK:ASTER_NOMEM;
}
/* '?' and '#' in a component setter are data, even though they delimit
 * components when parsing a complete URL. Delegate the remaining encoding
 * and dot-segment normalization to the same parser used for resources. */
static bool component(Aster *a,HtmlBuffer *out,const char *text,const char *reserved)
{
    while(*text){
        size_t n=strcspn(text,reserved);
        if(!html_buffer_append(a,out,text,n))return false;
        text+=n;if(!*text)break;
        if(!literal(a,out,*text++=='?'?"%3F":"%23"))return false;
    }
    return true;
}
static AsterStatus change(AsterDocument *d,Address u,DomLocationPart part,const char *value,HtmlBuffer *out,bool *apply)
{
    Aster *a=d->owner;*apply=true;
    if(part==LOC_HASH){
        if(*value=='#')++value;
        return span(a,out,u.url,u.end) && hash_suffix(a,out,value)?ASTER_OK:ASTER_NOMEM;
    }
    if(part==LOC_PROTOCOL){
        size_t count=0;bool http=true;
        for(const unsigned char *p=(const unsigned char *)value;*p && *p!=':';++p){
            unsigned char c=*p;
            if(c=='\t' || c=='\n' || c=='\r')continue;
            if(!html_alpha(c) && (!count || (!html_digit(c) && c!='+' && c!='-' && c!='.')))return ASTER_INVALID;
            if(count>=5 || html_lower(c)!=(unsigned char)"https"[count])http=false;
            ++count;
        }
        if(!count)return ASTER_INVALID;
        if(!u.authority || !http || (count!=4 && count!=5)){*apply=false;return ASTER_OK;}
        return html_buffer_append(a,out,"https",count) && span(a,out,u.colon,u.end) && hash_suffix(a,out,u.hash)?ASTER_OK:ASTER_NOMEM;
    }
    if(!u.authority){*apply=false;return ASTER_OK;}
    bool ok=true;
    switch(part){
    case LOC_PATH:
        ok=span(a,out,u.url,u.path) && ((*value=='/' || *value=='\\') || literal(a,out,"/")) &&
           component(a,out,value,"?#") && span(a,out,u.query,u.end);
        break;
    case LOC_SEARCH:
        ok=span(a,out,u.url,u.query) && (!*value || (literal(a,out,"?") && component(a,out,*value=='?'?value+1:value,"#")));
        break;
    case LOC_PORT:{
        if(u.host==u.path){*apply=false;return ASTER_OK;}
        size_t digits=strspn(value,"0123456789");
        if(*value && !digits){*apply=false;return ASTER_OK;}
        ok=span(a,out,u.url,u.port) && (!digits || (literal(a,out,":") && html_buffer_append(a,out,value,digits))) &&
           span(a,out,u.path,u.end);break;
    }
    case LOC_HOST:case LOC_HOSTNAME:{
        size_t size=strcspn(value,"/?#\\");
        const char *port=memchr(value,':',size);
        if(value[0]=='['){const char *close=memchr(value,']',size);port=close && close+1<value+size && close[1]==':'?close+1:NULL;}
        if((!size && u.host!=u.path) || (part==LOC_HOSTNAME && port) || memchr(value,'@',size)){
            *apply=false;return ASTER_OK;
        }
        ok=span(a,out,u.url,u.host) && html_buffer_append(a,out,value,size) &&
           span(a,out,port?u.path:u.port,u.end);break;
    }
    default:return ASTER_INVALID;
    }
    return ok && hash_suffix(a,out,u.hash)?ASTER_OK:ASTER_NOMEM;
}
AsterStatus dom_location_write(AsterDocument *d,DomLocationPart part,const char *value)
{
    if(d->owner->closed)return ASTER_CLOSED;
    Address u=address(d);Aster *a=d->owner;HtmlBuffer base={0},changed={0},destination={0};
    bool whole=part==LOC_HREF || part==LOC_ASSIGN || part==LOC_REPLACE;
    bool apply=true;AsterStatus st=ASTER_OK;
    if(part==LOC_RELOAD){
        st=dom_location_read(d,LOC_HREF,&destination);
    }else if(whole){
        st=dom_address_base(d,&base);
        if(st==ASTER_OK)st=dom_address_resolve(d,html_string(&base),value,true,&destination);
    }else{
        st=change(d,u,part,value,&changed,&apply);
        if(st==ASTER_OK && apply){
            st=dom_address_resolve(d,u.url,html_string(&changed),false,&destination);
            if(st==ASTER_INVALID){apply=false;st=ASTER_OK;}
        }
        if(st==ASTER_OK && apply && part==LOC_HASH){
            const char *hash=strchr(html_string(&destination),'#');
            if(hash && !strcmp(hash+1,u.hash?u.hash:""))apply=false;
        }
    }
    if(st==ASTER_OK && apply)st=dom_address_navigate(d,html_string(&destination),part==LOC_REPLACE,part==LOC_RELOAD,false);
    html_buffer_free(a,&destination);html_buffer_free(a,&base);html_buffer_free(a,&changed);
    return st;
}
