/* Aster | CORS preflight permission checks and bounded grants | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "cors.h"

/* Each Web client owns its cache. Entries can be evicted early (Fetch §4.9).
 * Allocate on demand and cap both the number of entries and their size. */
enum { MAX_GRANTS=32, MAX_GRANT_BYTES=1024, MAX_AGE_SECONDS=7200 };
struct CorsGrant {
    CorsGrant *next;
    uint64_t until;
    bool credentials,header;
    const char *origin,*url;
    char token[];
};
typedef struct {const char *data;size_t length;} Token;
static bool same(Token a,Token b,bool fold)
{
    if(a.length!=b.length)return false;
    for(size_t i=0;i<a.length;++i){
        unsigned char x=a.data[i],y=b.data[i];
        if(fold){if(x>='A' && x<='Z')x+=32;if(y>='A' && y<='Z')y+=32;}
        if(x!=y)return false;
    }
    return true;
}
static Token string(const char *s){return (Token){s,strlen(s)};}
static bool wildcard(Token t){return t.length==1 && t.data[0]=='*';}
static bool grants(Token grant,Token wanted,bool header,bool credentials)
{
    if(same(grant,wanted,header))return true;
    return wildcard(grant) && !credentials && !(header && same(wanted,string("authorization"),true));
}
static const char *single(const AsterHttpResult *result,const char *name)
{
    const char *v=NULL;
    for(size_t i=0;i<result->header_count;++i)if(!strcmp(result->headers[i].name,name)){
        if(v)return NULL;
        v=result->headers[i].value;
    }
    return v;
}
bool cors_origin_allowed(const AsterHttpResult *result,const char *origin,bool credentials)
{
    const char *v=single(result,"access-control-allow-origin");
    if(!v)return false;
    if(!credentials && !strcmp(v,"*"))return true;
    if(strcmp(v,origin))return false;
    const char *allow=single(result,"access-control-allow-credentials");
    return !credentials || (allow && !strcmp(allow,"true"));
}
static bool safelisted(const char *method)
{return !strcmp(method,"GET") || !strcmp(method,"HEAD") || !strcmp(method,"POST");}

/* Empty members in HTTP #lists are ignored. Validate complete lists before
 * retaining any grants, even if the requested name appeared in the first field. */
static bool next_token(const char **cursor,Token *out)
{
    const char *p=*cursor;
    while(*p==',' || *p==' ' || *p=='\t')++p;
    if(!*p){*cursor=p;*out=(Token){p,0};return true;}
    const char *begin=p;
    while(net_http_token_char((unsigned char)*p))++p;
    *out=(Token){begin,(size_t)(p-begin)};
    while(*p==' ' || *p=='\t')++p;
    *cursor=p;
    return out->length && (!*p || *p==',');
}
static bool key(const CorsGrant *g,const char *origin,const char *url)
{return !strcmp(g->origin,origin) && !strcmp(g->url,url);}
void cors_clear_grants(Aster *a,CorsGrant **head,const char *origin,const char *url)
{
    while(*head){
        CorsGrant *g=*head;
        if(!origin || key(g,origin,url)){*head=g->next;aster_free(a,g);}
        else head=&g->next;
    }
}
static bool cached(CorsGrant *head,const CorsRequest *r,Token wanted,bool header)
{
    for(CorsGrant *g=head;g;g=g->next)
        if(g->header==header && (!r->credentials || g->credentials) && key(g,r->origin,r->url) &&
           grants(string(g->token),wanted,header,r->credentials))return true;
    return false;
}
bool cors_requires_preflight(Aster *a,CorsGrant **head,const CorsRequest *r)
{
    uint64_t now=aster_now_ns(a);
    for(CorsGrant **p=head;*p;){
        CorsGrant *g=*p;
        if(now>=g->until){*p=g->next;aster_free(a,g);}else p=&g->next;
    }
    if(!safelisted(r->method) && !cached(*head,r,string(r->method),false))return true;
    const char *p=r->unsafe_names;
    while(*p){
        Token t;if(!next_token(&p,&t))return true;
        if(t.length && !cached(*head,r,t,true))return true;
    }
    return false;
}
static uint64_t max_age(const AsterHttpResult *result)
{
    const char *p=single(result,"access-control-max-age");
    if(!p || !*p)return 5;
    uint64_t seconds=0;
    for(;*p;++p){
        if(*p<'0' || *p>'9')return 5;
        if(seconds<MAX_AGE_SECONDS)seconds=seconds*10+(unsigned)(*p-'0');
    }
    return seconds>MAX_AGE_SECONDS?MAX_AGE_SECONDS:seconds;
}
static void remember(Aster *a,CorsGrant **head,const CorsRequest *r,Token token,bool header,uint64_t until)
{
    size_t origin=strlen(r->origin)+1,url=strlen(r->url)+1;
    if(origin>MAX_GRANT_BYTES || url>MAX_GRANT_BYTES || token.length>MAX_GRANT_BYTES)return;
    size_t bytes=sizeof(CorsGrant)+token.length+1+origin+url;
    if(bytes>MAX_GRANT_BYTES)return;
    unsigned count=0;
    for(CorsGrant **p=head;*p;p=&(*p)->next){
        CorsGrant *g=*p;
        if(g->credentials==r->credentials && g->header==header && key(g,r->origin,r->url) &&
           same(string(g->token),token,header)){g->until=until;return;}
        if(++count==MAX_GRANTS){*p=NULL;aster_free(a,g);break;}
    }
    CorsGrant *g=aster_allocate(a,bytes);
    if(!g)return; /* Permission caching is optional under memory pressure. */
    char *o=g->token+token.length+1,*u=o+origin;
    *g=(CorsGrant){.next=*head,.until=until,.credentials=r->credentials,.header=header,.origin=o,.url=u};
    memcpy(g->token,token.data,token.length);g->token[token.length]=0;
    memcpy(o,r->origin,origin);memcpy(u,r->url,url);*head=g;
}
static const char *field(bool header)
{return header?"access-control-allow-headers":"access-control-allow-methods";}
static bool permitted(const AsterHttpResult *res,bool header,const CorsRequest *r,Token wanted)
{
    bool found=false;
    for(size_t i=0;i<res->header_count;++i){
        if(strcmp(res->headers[i].name,field(header)))continue;
        const char *p=res->headers[i].value;
        while(*p){
            Token t;if(!next_token(&p,&t))return false;
            if(t.length && grants(t,wanted,header,r->credentials))found=true;
        }
    }
    return !wanted.length || found;
}
bool cors_accept_preflight(Aster *a,CorsGrant **head,const CorsRequest *r,const AsterHttpResult *res)
{
    if(res->http_status<200 || res->http_status>=300 || !cors_origin_allowed(res,r->origin,r->credentials))return false;
    Token required=safelisted(r->method)?(Token){"",0}:string(r->method);
    if(!permitted(res,false,r,required) || !permitted(res,true,r,(Token){"",0}))return false;
    const char *p=r->unsafe_names;
    while(*p){
        Token t;if(!next_token(&p,&t) || (t.length && !permitted(res,true,r,t)))return false;
    }
    uint64_t now=aster_now_ns(a),age=max_age(res)*UINT64_C(1000000000);
    uint64_t until=UINT64_MAX-now<age?UINT64_MAX:now+age;
    for(size_t i=0;i<res->header_count;++i){
        bool header=!strcmp(res->headers[i].name,field(true));
        if(!header && strcmp(res->headers[i].name,field(false)))continue;
        p=res->headers[i].value;
        while(*p){Token t;if(!next_token(&p,&t))return false;if(t.length)remember(a,head,r,t,header,until);}
    }
    return true;
}

bool web_http_timing_allowed(const AsterHttpResult *response,const char *origin,bool basic)
{
    if(response->status!=ASTER_OK)return false;
    if(basic)return true;
    if(!origin || !*origin)origin="null";
    size_t length=strlen(origin);
    for(size_t i=0;i<response->header_count;++i){
        if(strcmp(response->headers[i].name,"timing-allow-origin"))continue;
        const char *p=response->headers[i].value;
        while(*p){
            const char *comma=p+strcspn(p,","),*end=comma;
            while(p<end && (*p==' ' || *p=='\t'))++p;
            while(end>p && (end[-1]==' ' || end[-1]=='\t'))--end;
            size_t n=(size_t)(end-p);
            if((n==1 && *p=='*') || (n==length && !memcmp(p,origin,n)))return true;
            p=*comma?comma+1:comma;
        }
    }
    return false;
}

/* HTTP field lines are combined in wire order. Parsing is deferred until
 * script reads the metric list. Ordinary resources allocate nothing here. */
char *web_http_server_timing(Aster *owner,const AsterHttpResult *response)
{
    size_t size=0;
    for(size_t i=0;i<response->header_count;++i){
        if(strcmp(response->headers[i].name,"server-timing"))continue;
        size_t n=strlen(response->headers[i].value);
        if(n>=SIZE_MAX-size)return NULL;
        size+=n+1;
    }
    if(!size)return NULL;
    char *fields=aster_allocate(owner,size);
    if(!fields)return NULL;
    char *pos=fields;
    for(size_t i=0;i<response->header_count;++i){
        if(strcmp(response->headers[i].name,"server-timing"))continue;
        if(pos!=fields)*pos++=',';
        const char *value=response->headers[i].value;
        size_t n=strlen(value);
        memcpy(pos,value,n);pos+=n;
    }
    *pos=0;return fields;
}
