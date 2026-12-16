/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "prof_internal.h"
#include <stdio.h>
static bool case_equal(const char *a,const char *b)
{
    while(*a && *b){unsigned char x=(unsigned char)*a++,y=(unsigned char)*b++;if(x>='A'&&x<='Z')x+=32;if(x!=y)return false;}
    return !*a && !*b;
}
bool net_http_token_char(unsigned char c)
{
    return (c>='0'&&c<='9') || (c>='a'&&c<='z') || (c>='A'&&c<='Z') ||
           (c && strchr("!#$%&'*+-.^_`|~",c)!=NULL);
}
static bool token(const char *s)
{
    if(!s || !*s)return false;
    for(;*s;++s)if(!net_http_token_char((unsigned char)*s))return false;
    return true;
}
static bool append(HttpRequest *r,const char *text)
{return net_buffer_append(r->system->owner,&r->output,text,strlen(text),r->system->limits.header_bytes,&r->status);}
AsterStatus http_build(HttpRequest *r,const AsterHttpRequest *request,const char *method)
{
    NetSystem *s=r->system;
#if ASTER_INSPECTOR_ENABLE
    r->prof_start_ns=aster_now_ns(s->owner);
    aster_prof_copy_str(r->prof_method,sizeof(r->prof_method),method);
#endif
    if(!token(method) || (request->body_length && !request->body) ||
       (request->header_count && !request->headers) || ((!strcmp(method,"GET") || r->head_only) && request->body_length))return ASTER_INVALID;
    if(request->body_length>s->limits.request_bytes || request->header_count>s->limits.header_count)return ASTER_LIMIT;
    if(r->web_request && (case_equal(method,"CONNECT") || case_equal(method,"TRACE") || case_equal(method,"TRACK")))return ASTER_INVALID;
    bool negotiate=r->web_request;
    for(size_t i=0;i<request->header_count && negotiate;++i)
        if(request->headers[i].name && case_equal(request->headers[i].name,"range"))negotiate=false;
    if(!append(r,method) || !append(r," ") || !append(r,r->url.target) || !append(r," HTTP/1.1\r\nHost: ") || !append(r,r->url.authority) ||
       (!r->keep_alive && !append(r,"\r\nConnection: close")) ||
#if defined(ASTER_HTTP_BROTLI) && ASTER_HTTP_BROTLI
       !append(r,negotiate?"\r\nAccept-Encoding: gzip, deflate, br\r\n":"\r\nAccept-Encoding: identity\r\n")
#else
       !append(r,negotiate?"\r\nAccept-Encoding: gzip, deflate\r\n":"\r\nAccept-Encoding: identity\r\n")
#endif
       )return r->status;
    bool agent=false,language=false;
    for(size_t i=0;i<request->header_count;++i){
        const AsterHttpHeader *h=&request->headers[i];if(!token(h->name) || !h->value)return ASTER_INVALID;
        const char *reserved[]={"host","content-length","transfer-encoding","connection","upgrade","accept-encoding"};
        for(size_t j=0;j<sizeof(reserved)/sizeof(*reserved);++j)if(case_equal(h->name,reserved[j]))return ASTER_INVALID;
        for(const unsigned char *p=(const unsigned char *)h->value;*p;++p)if((*p<32 && *p!='\t') || *p==127)return ASTER_INVALID;
        if(!append(r,h->name)||!append(r,": ")||!append(r,h->value)||!append(r,"\r\n"))return r->status;
        agent|=case_equal(h->name,"user-agent");language|=case_equal(h->name,"accept-language");
    }
    if(r->web_request && !agent && (!append(r,"User-Agent: ") ||
       !append(r,aster_user_agent(s->owner)) || !append(r,"\r\n")))return r->status;
    if(r->web_request && !language && (!append(r,"Accept-Language: ") ||
       !append(r,s->owner->config.preferred_language) || !append(r,"\r\n")))return r->status;
    if(r->cookie_enabled){
        AsterStatus status=cookie_request_header(r);if(status!=ASTER_OK)return status;
    }
    if(request->body_length || !strcmp(method,"POST") || !strcmp(method,"PUT")){char count[32];int n=snprintf(count,sizeof(count),"%zu",request->body_length);
        if(n<0 || (size_t)n>=sizeof(count))return ASTER_LIMIT;
        if(!append(r,"Content-Length: ")||!append(r,count)||!append(r,"\r\n"))return r->status;}
    if(!append(r,"\r\n"))return r->status;
    if(!net_buffer_append(s->owner,&r->output,request->body,request->body_length,s->limits.header_bytes+s->limits.request_bytes,&r->status))return r->status;
    return ASTER_OK;
}
