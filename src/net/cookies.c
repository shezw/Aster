/* Aster | HTTP and non-HTTP cookie storage and retrieval | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "../resource/resource_internal.h"
#include "cookie_suffixes.inc"

typedef struct {const char *data;size_t size;} Span;
typedef struct {Span host,path;unsigned port;bool tls;} CookieURL;
typedef enum { SAME_DEFAULT, SAME_STRICT, SAME_LAX, SAME_NONE } SameSite;
typedef struct WebCookie {
    struct WebCookie *next;
    Span name,value,domain,path,partition;
    uint64_t expiry,touched;
    SameSite same_site;
    uint16_t site_length;
    bool host_only,secure,http_only,partition_tls;
    char data[];
} WebCookie;
typedef struct {
    CookieURL url;
    Span top_site;
    bool top_tls,same_site,navigation,http;
} Access;

static Span string(const char *s){return (Span){s,s?strlen(s):0};}
static unsigned lower(unsigned c){return c>='A' && c<='Z'?c+32:c;}
static int compare(Span a,Span b)
{
    size_t n=a.size<b.size?a.size:b.size;
    for(size_t i=0;i<n;++i){
        int d=(int)lower((unsigned char)a.data[i])-(int)lower((unsigned char)b.data[i]);
        if(d)return d;
    }
    return (a.size>b.size)-(a.size<b.size);
}
static bool exact(Span a,Span b){return a.size==b.size && (!a.size || !memcmp(a.data,b.data,a.size));}
static bool equal(Span a,const char *b){return !compare(a,string(b));}
static bool prefix(Span a,const char *b)
{size_t n=strlen(b);return a.size>=n && equal((Span){a.data,n},b);}
static Span trim(Span s)
{
    while(s.size && (*s.data==' ' || *s.data=='\t')){++s.data;--s.size;}
    while(s.size && (s.data[s.size-1]==' ' || s.data[s.size-1]=='\t'))--s.size;
    return s;
}
static Span take(Span *s,char separator)
{
    const char *end=s->size?memchr(s->data,separator,s->size):NULL;
    Span field={s->data,end?(size_t)(end-s->data):s->size};
    size_t used=field.size+(end?1:0);s->data+=used;s->size-=used;return field;
}
static bool url_parts(const char *url,CookieURL *out)
{
    if(!url)return false;
    bool tls=!strncmp(url,"https://",8);
    if(!tls && strncmp(url,"http://",7))return false;
    const char *host=url+(tls?8:7),*path=host+strcspn(host,"/?#"),*end=path;
    if(*host=='['){
        const char *close=memchr(host,']',(size_t)(path-host));
        if(!close)return false;
        end=close+1;
    }else{const char *colon=memchr(host,':',(size_t)(path-host));if(colon)end=colon;}
    if(host==end)return false;
    unsigned port=tls?443:80;
    if(end<path){
        if(*end!=':' || end+1==path)return false;
        port=0;
        for(const char *p=end+1;p<path;++p){
            if(*p<'0' || *p>'9')return false;
            port=port*10+(unsigned)(*p-'0');if(port>65535)return false;
        }
    }
    *out=(CookieURL){{host,(size_t)(end-host)},*path=='/'?(Span){path,strcspn(path,"?#")}:string("/"),port,tls};
    return true;
}
static bool ip(Span host)
{
    if(host.size && *host.data=='[')return true;
    bool dot=false;
    for(size_t i=0;i<host.size;++i){
        char c=host.data[i];if(c=='.')dot=true;else if(c<'0' || c>'9')return false;
    }
    return dot;
}
static bool suffix_rule(Span domain,const char *marker)
{
    size_t n=strlen(marker);
    char key[258];
    if(domain.size+n>=sizeof(key))return false;
    memcpy(key,marker,n);memcpy(key+n,domain.data,domain.size);
    Span wanted={key,n+domain.size};
    size_t lo=0,hi=sizeof(suffix_blocks)/sizeof(suffix_blocks[0]);
    while(lo<hi){
        size_t mid=lo+(hi-lo)/2;
        if(compare(string(suffix_blocks[mid]),wanted)<=0)lo=mid+1;else hi=mid;
    }
    if(!lo)return false;
    for(const char *p=suffix_blocks[lo-1];*p;p+=strlen(p)+1){
        int order=compare(string(p),wanted);if(!order)return true;if(order>0)break;
    }
    return false;
}
static Span parent(Span d)
{
    const char *dot=memchr(d.data,'.',d.size);
    return dot?(Span){dot+1,(size_t)(d.data+d.size-dot-1)}:(Span){d.data+d.size,0};
}
static Span public_suffix(Span host)
{
    Span suffix=host;
    while(suffix.size){
        Span next=parent(suffix);
        if(!next.size)return suffix;
        if(suffix_rule(suffix,"!"))return next;
        if(suffix_rule(suffix,"") || suffix_rule(next,"*."))return suffix;
        suffix=next;
    }
    return host;
}
static Span site(Span host)
{
    if(ip(host))return host;
    Span suffix=public_suffix(host);
    if(suffix.size==host.size)return host;
    const char *begin=suffix.data-1;
    while(begin>host.data && begin[-1]!='.')--begin;
    return (Span){begin,(size_t)(host.data+host.size-begin)};
}
bool cookie_urls_same_origin(const char *a,const char *b)
{
    CookieURL x,y;return url_parts(a,&x) && url_parts(b,&y) && x.tls==y.tls && x.port==y.port && !compare(x.host,y.host);
}
bool cookie_urls_same_site(const char *a,const char *b)
{
    CookieURL x,y;return url_parts(a,&x) && url_parts(b,&y) && x.tls==y.tls && !compare(site(x.host),site(y.host));
}
static bool domain_match(Span host,Span domain)
{
    if(!compare(host,domain))return true;
    if(host.size<=domain.size || ip(host))return false;
    size_t offset=host.size-domain.size;
    return host.data[offset-1]=='.' && !compare((Span){host.data+offset,domain.size},domain);
}
bool net_registrable_suffix(const char *host_name,const char *candidate_name)
{
    Span host=string(host_name),candidate=string(candidate_name);
    if(!host.size || !candidate.size)return false;
    if(exact(host,candidate))return true;
    if(ip(candidate) || !domain_match(host,candidate))return false;
    /* A final root dot is significant for suffix matching. The PSL's rules
     * do not carry it, so remove it only after both hosts have matched. */
    if(host.data[host.size-1]=='.'){--host.size;--candidate.size;}
    return candidate.size>public_suffix(host).size && candidate.size>public_suffix(candidate).size;
}
static bool trusted(CookieURL url)
{
    return url.tls || equal(url.host,"[::1]") || domain_match(url.host,string("localhost")) ||
           (ip(url.host) && prefix(url.host,"127."));
}
bool net_url_trustworthy(const char *value)
{
    CookieURL url;
    if(!url_parts(value,&url))return false;
    return url.tls || resource_loopback_host(url.host.data,url.host.size);
}
static bool path_match(Span path,Span prefix_path)
{
    return prefix_path.size && path.size>=prefix_path.size &&
      !memcmp(path.data,prefix_path.data,prefix_path.size) &&
      (path.size==prefix_path.size || prefix_path.data[prefix_path.size-1]=='/' || path.data[prefix_path.size]=='/');
}
static Span default_path(Span path)
{
    size_t i=path.size;
    while(i>1 && path.data[i-1]!='/')--i;
    return i>1?(Span){path.data,i-1}:string("/");
}
static NetSystem *session(Aster *a)
{
    if(a->presentation_owner)a=a->presentation_owner;
    return a->network;
}
void cookie_jar_clear(NetSystem *s)
{
    while(s->cookies){WebCookie *next=s->cookies->next;aster_free(s->owner,s->cookies);s->cookies=next;}
}
static void purge(NetSystem *s,uint64_t now)
{
    for(WebCookie **p=&s->cookies;*p;){
        WebCookie *c=*p;
        if(c->expiry!=UINT64_MAX && now>=c->expiry){*p=c->next;aster_free(s->owner,c);}else p=&c->next;
    }
}
static bool decimal(Span s,unsigned *value)
{
    unsigned n=0;if(!s.size || s.size>4)return false;
    for(size_t i=0;i<s.size;++i){if(s.data[i]<'0' || s.data[i]>'9')return false;n=n*10+(unsigned)(s.data[i]-'0');}
    *value=n;return true;
}
static bool date_delimiter(unsigned c)
{return c==9 || (c>=32 && c<=47) || (c>=59 && c<=64) || (c>=91 && c<=96) || (c>=123 && c<=126);}
static bool date_number(Span token,unsigned min,unsigned max,unsigned *number)
{
    size_t digits=0;
    while(digits<token.size && token.data[digits]>='0' && token.data[digits]<='9')++digits;
    return digits>=min && digits<=max && decimal((Span){token.data,digits},number);
}
static bool cookie_date(Span s,int64_t *seconds)
{
    unsigned day=0,month=0,year=0,hour=0,minute=0,second=0;
    bool got_day=false,got_year=false,got_time=false;
    const char *months[]={"jan","feb","mar","apr","may","jun","jul","aug","sep","oct","nov","dec"};
    size_t i=0;
    while(i<s.size){
        while(i<s.size && date_delimiter((unsigned char)s.data[i]))++i;
        size_t start=i;while(i<s.size && !date_delimiter((unsigned char)s.data[i]))++i;
        Span token={s.data+start,i-start};if(!token.size)break;
        if(!got_time){
            Span rest=token,h=take(&rest,':'),m=take(&rest,':');
            if(h.size<=2 && m.size<=2 && decimal(h,&hour) && decimal(m,&minute) && date_number(rest,1,2,&second)){got_time=true;continue;}
        }
        if(!got_day && date_number(token,1,2,&day)){got_day=true;continue;}
        if(!month && token.size>=3){
            for(unsigned j=0;j<12;++j)if(prefix(token,months[j])){month=j+1;break;}
            if(month)continue;
        }
        if(!got_year && date_number(token,2,4,&year))got_year=true;
    }
    if(!got_day || !month || !got_year || !got_time || !day || day>31 || hour>23 || minute>59 || second>59)return false;
    if(year<70)year+=2000;else if(year<100)year+=1900;
    if(year<1601)return false;
    /* Civil date to UTC days since 1970-01-01. No platform timezone or libc calendar. */
    int y=(int)year-(month<=2),era=y/400,yoe=y%400;
    int doy=(153*((int)month+(month>2?-3:9))+2)/5+(int)day-1;
    *seconds=((int64_t)era*146097+yoe*365+yoe/4-yoe/100+doy-719468)*86400+hour*3600+minute*60+second;
    return true;
}
bool net_http_date(const char *text,int64_t *seconds)
{return cookie_date(string(text),seconds);}
enum { MAX_AGE=400*86400, PER_SITE=180, TOTAL_COOKIES=1024 };
static bool max_age(Span s,int64_t *age)
{
    bool minus=s.size && *s.data=='-';size_t i=minus?1:0;
    if(i==s.size)return false;
    int64_t n=0;
    for(;i<s.size;++i){unsigned char c=(unsigned char)s.data[i];if(c<'0'||c>'9')return false;if(n<MAX_AGE)n=n*10+c-'0';}
    *age=minus?0:n;return true;
}
static Span copy_span(char **dst,Span src,bool fold)
{
    char *p=*dst;
    if(src.size)memcpy(p,src.data,src.size);
    if(fold)for(size_t i=0;i<src.size;++i)p[i]=(char)lower((unsigned char)p[i]);
    *dst+=src.size;return (Span){p,src.size};
}
static void evict(NetSystem *s,const WebCookie *fresh)
{
    size_t total=0,scoped=0;WebCookie **oldest=NULL,**in_site=NULL;
    Span scope={fresh->domain.data+fresh->domain.size-fresh->site_length,fresh->site_length};
    for(WebCookie **p=&s->cookies;*p;p=&(*p)->next){
        ++total;
        if(!oldest || (*p)->touched<(*oldest)->touched)oldest=p;
        Span domain=(*p)->domain;size_t length=(*p)->site_length;
        if(!compare((Span){domain.data+domain.size-length,length},scope)){
            ++scoped;if(!in_site || (*p)->touched<(*in_site)->touched)in_site=p;
        }
    }
    WebCookie **victim=scoped>=PER_SITE?in_site:total>=TOTAL_COOKIES?oldest:NULL;
    if(victim){WebCookie *dead=*victim;*victim=dead->next;aster_free(s->owner,dead);}
}
static bool same_partition(const WebCookie *a,const WebCookie *b)
{return !compare(a->partition,b->partition) && (!a->partition.size || a->partition_tls==b->partition_tls);}

static AsterStatus store(NetSystem *s,Access access,Span field)
{
    for(size_t i=0;i<field.size;++i){
        unsigned c=(unsigned char)field.data[i];if((c<32 && c!=9) || c==127)return ASTER_OK;
    }
    Span pair=take(&field,';'),value=pair,name=take(&value,'=');
    if(name.size==pair.size){value=name;name=(Span){0};}
    WebCookie c={.name=trim(name),.value=trim(value),.domain=access.url.host,.path=default_path(access.url.path),
                 .host_only=true,.expiry=UINT64_MAX};
    if((!c.name.size && !c.value.size) || c.name.size+c.value.size>4096)return ASTER_OK;
    bool has_age=false,has_date=false,explicit_root=false,partitioned=false;
    int64_t age=0,date=0;Span domain={0};
    while(field.size){
        Span rest=take(&field,';'),attr=trim(take(&rest,'='));rest=trim(rest);
        if(rest.size>1024)continue;
        if(equal(attr,"secure"))c.secure=true;
        else if(equal(attr,"httponly"))c.http_only=true;
        else if(equal(attr,"partitioned"))partitioned=true;
        else if(equal(attr,"domain") && rest.size){
            if(*rest.data=='.'){++rest.data;--rest.size;}domain=rest;
        }else if(equal(attr,"path")){
            c.path=rest.size && *rest.data=='/'?rest:default_path(access.url.path);explicit_root=exact(rest,string("/"));
        }else if(equal(attr,"max-age")){
            int64_t n;if(max_age(rest,&n)){has_age=true;age=n;}
        }else if(equal(attr,"expires")){
            int64_t n;if(cookie_date(rest,&n)){has_date=true;date=n;}
        }else if(equal(attr,"samesite"))
            c.same_site=equal(rest,"none")?SAME_NONE:equal(rest,"strict")?SAME_STRICT:equal(rest,"lax")?SAME_LAX:SAME_DEFAULT;
    }
    if(domain.size){
        if(!domain_match(access.url.host,domain))return ASTER_OK;
        if(ip(domain) || !compare(public_suffix(domain),domain)){
            if(compare(access.url.host,domain))return ASTER_OK;
        }else{c.domain=domain;c.host_only=false;}
    }
    if((c.secure && !trusted(access.url)) || (c.http_only && !access.http))return ASTER_OK;
    if(c.same_site==SAME_NONE && !c.secure)return ASTER_OK;
    if(!access.same_site && !access.navigation && c.same_site!=SAME_NONE)return ASTER_OK;
    if(partitioned){
        if(!c.secure || !access.top_site.size)return ASTER_OK;
        c.partition=access.top_site;c.partition_tls=access.top_tls;
    }
    if(!c.name.size && (prefix(c.value,"__Secure-") || prefix(c.value,"__Host-") || prefix(c.value,"__Http-")))return ASTER_OK;
    if(prefix(c.name,"__Secure-") && !c.secure)return ASTER_OK;
    if(prefix(c.name,"__Host-") && (!c.secure || !c.host_only || !explicit_root))return ASTER_OK;
    if((prefix(c.name,"__Http-") || prefix(c.name,"__Host-Http-")) && (!c.secure || !c.http_only))return ASTER_OK;
    uint64_t now=aster_now_ns(s->owner);
    if(!has_age && has_date && s->owner->config.platform.wall_time_ms){
        int64_t ms=s->owner->config.platform.wall_time_ms(s->owner->config.platform.context);
        if(ms>=0){age=date-ms/1000;has_age=true;}
    }
    if(has_age){
        uint64_t ns=age<=0?0:(uint64_t)(age>MAX_AGE?MAX_AGE:age)*1000000000;
        c.expiry=ns>=UINT64_MAX-now?UINT64_MAX-1:now+ns;
    }
    purge(s,now);
    WebCookie **match=NULL;
    for(WebCookie **p=&s->cookies;*p;p=&(*p)->next){
        WebCookie *old=*p;
        if(!exact(old->name,c.name) || !same_partition(old,&c))continue;
        if(!trusted(access.url) && !c.secure && old->secure && path_match(c.path,old->path) &&
           (domain_match(c.domain,old->domain)||domain_match(old->domain,c.domain)))return ASTER_OK;
        if(old->host_only==c.host_only && !compare(c.domain,old->domain) && exact(c.path,old->path)){
            if(old->http_only && !access.http)return ASTER_OK;
            match=p;
        }
    }
    if(has_age && age<=0){
        if(match){WebCookie *dead=*match;*match=dead->next;aster_free(s->owner,dead);}
        return ASTER_OK;
    }
    WebCookie *fresh=aster_allocate(s->owner,sizeof(c)+c.name.size+c.value.size+c.domain.size+c.path.size+c.partition.size);
    if(!fresh)return ASTER_NOMEM;
    *fresh=c;char *tail=fresh->data;
    fresh->name=copy_span(&tail,c.name,false);fresh->value=copy_span(&tail,c.value,false);
    fresh->domain=copy_span(&tail,c.domain,true);fresh->path=copy_span(&tail,c.path,false);
    fresh->partition=copy_span(&tail,c.partition,true);fresh->touched=now;
    fresh->site_length=(uint16_t)site(fresh->domain).size;
    if(match){WebCookie *old=*match;fresh->next=old->next;*match=fresh;aster_free(s->owner,old);}
    else{
        evict(s,fresh);
        WebCookie **p=&s->cookies;
        while(*p && (*p)->path.size>=fresh->path.size)p=&(*p)->next;
        fresh->next=*p;*p=fresh;
    }
    return ASTER_OK;
}
static bool matches(const WebCookie *c,Access access)
{
    if(c->http_only && !access.http)return false;
    if(c->secure && !trusted(access.url))return false;
    if(!domain_match(access.url.host,c->domain) || (c->host_only && compare(access.url.host,c->domain)))return false;
    if(!path_match(access.url.path,c->path))return false;
    if(c->partition.size && (compare(access.top_site,c->partition) || access.top_tls!=c->partition_tls))return false;
    return access.same_site || c->same_site==SAME_NONE || (access.navigation && c->same_site!=SAME_STRICT);
}
static AsterStatus read_cookies(Aster *a,NetSystem *s,Access access,char **output)
{
    *output=NULL;
    if(!s || !s->cookies)return ASTER_OK;
    uint64_t now=aster_now_ns(s->owner);purge(s,now);
    size_t size=0;
    for(WebCookie *c=s->cookies;c;c=c->next)if(matches(c,access))
        size+=(size?2:0)+c->name.size+(c->name.size?1:0)+c->value.size;
    if(!size)return ASTER_OK;
    char *p=aster_allocate(a,size+1);if(!p)return ASTER_NOMEM;
    *output=p;
    for(WebCookie *c=s->cookies;c;c=c->next)if(matches(c,access)){
        if(p!=*output){*p++=';';*p++=' ';}
        if(c->name.size){memcpy(p,c->name.data,c->name.size);p+=c->name.size;*p++='=';}
        memcpy(p,c->value.data,c->value.size);p+=c->value.size;c->touched=now;
    }
    *p=0;return ASTER_OK;
}
AsterStatus net_cookie_document_get(Aster *a,const char *url,char **out)
{
    Access access={.same_site=true};*out=NULL;
    if(!url_parts(url,&access.url))return ASTER_OK;
    access.top_site=site(access.url.host);access.top_tls=access.url.tls;
    return read_cookies(a,session(a),access,out);
}
AsterStatus net_cookie_document_set(Aster *a,const char *url,const char *input,size_t size)
{
    Access access={.same_site=true};NetSystem *s=session(a);
    if(!s || !url_parts(url,&access.url))return ASTER_OK;
    access.top_site=site(access.url.host);access.top_tls=access.url.tls;
    return store(s,access,(Span){input,size});
}
AsterStatus cookie_bind(HttpRequest *r,const WebCookieRequest *request)
{
    const char *url=r->url.original,*source=request->document_url;
    r->cookie_enabled=request->credentials!=COOKIE_OMIT && (request->credentials!=COOKIE_SAME_ORIGIN ||
        (!request->cross_origin_redirect && cookie_urls_same_origin(url,source)));
    if(!r->cookie_enabled && !r->keep_alive)return ASTER_OK;
    r->cookie_navigation=request->navigation;
    r->cookie_same_site=r->cookie_enabled && !request->cross_site_redirect && cookie_urls_same_site(url,source);
    CookieURL top;
    if(url_parts(request->navigation?url:source,&top)){
        Span domain=site(top.host);r->cookie_top_tls=top.tls;
        r->cookie_top_host=aster_allocate(r->system->owner,domain.size+1);if(!r->cookie_top_host)return ASTER_NOMEM;
        memcpy(r->cookie_top_host,domain.data,domain.size);r->cookie_top_host[domain.size]=0;
    }else r->keep_alive=false; /* An opaque site has no shareable connection partition. */
    return ASTER_OK;
}
static Access request_access(HttpRequest *r)
{
    Access access={.http=true,.navigation=r->cookie_navigation,.same_site=r->cookie_same_site,
                   .top_site=string(r->cookie_top_host),.top_tls=r->cookie_top_tls};
    (void)url_parts(r->url.original,&access.url);return access;
}
AsterStatus cookie_request_header(HttpRequest *r)
{
    Aster *a=r->system->owner;char *value=NULL;
    AsterStatus st=read_cookies(a,session(a),request_access(r),&value);
    if(st!=ASTER_OK || !value)return st;
    r->sent_cookie=true;
    size_t limit=r->system->limits.header_bytes;
    if(net_buffer_append(a,&r->output,"Cookie: ",8,limit,&st) &&
       net_buffer_append(a,&r->output,value,strlen(value),limit,&st))
        (void)net_buffer_append(a,&r->output,"\r\n",2,limit,&st);
    aster_free(a,value);return st;
}
AsterStatus cookie_response_headers(HttpRequest *r)
{
    NetSystem *s=session(r->system->owner);if(!s)return ASTER_OK;
    for(size_t i=0;i<r->response_fields;++i){
        HeaderOffset o=r->offsets[i];
        if(strcmp(r->headers.data+o.name,"set-cookie"))continue;
        size_t end=i+1<r->response_fields?r->offsets[i+1].name:r->headers.length;
        AsterStatus st=store(s,request_access(r),(Span){r->headers.data+o.value,end-o.value-1});
        if(st!=ASTER_OK)return st;
    }
    return ASTER_OK;
}
#if ASTER_INSPECTOR_ENABLE
static const char *same_site_str(SameSite ss)
{
    switch(ss){
    case SAME_STRICT:return "Strict";
    case SAME_LAX:return "Lax";
    case SAME_NONE:return "None";
    default:return "Lax";
    }
}
void net_cookie_inspect(Aster *a,void (*visitor)(void *,const NetCookieInfo *),void *ctx)
{
    if(!a || !visitor)return;
    NetSystem *s=session(a);
    if(!s || !s->cookies)return;
    uint64_t now=aster_now_ns(s->owner);
    purge(s,now);
    for(WebCookie *c=s->cookies;c;c=c->next){
        NetCookieInfo info={
            .name=c->name.data,.name_len=c->name.size,
            .value=c->value.data,.value_len=c->value.size,
            .domain=c->domain.data,.domain_len=c->domain.size,
            .path=c->path.data,.path_len=c->path.size,
            .expiry=c->expiry,
            .same_site=same_site_str(c->same_site),
            .host_only=c->host_only,.secure=c->secure,.http_only=c->http_only
        };
        visitor(ctx,&info);
    }
}
bool net_cookie_delete_one(Aster *a,const char *name,const char *domain,const char *path)
{
    if(!a || !name)return false;
    NetSystem *s=session(a);
    if(!s || !s->cookies)return false;
    Span sn=string(name),sd=string(domain),sp=string(path);
    for(WebCookie **p=&s->cookies;*p;p=&(*p)->next){
        WebCookie *c=*p;
        if(!exact(c->name,sn))continue;
        if(sd.size && compare(c->domain,sd)!=0)continue;
        if(sp.size && !exact(c->path,sp))continue;
        *p=c->next;
        aster_free(s->owner,c);
        return true;
    }
    return false;
}
uint32_t net_cookie_clear_all(Aster *a,const char *domain_filter)
{
    if(!a)return 0u;
    NetSystem *s=session(a);
    if(!s || !s->cookies)return 0u;
    Span sd=string(domain_filter);
    uint32_t removed=0u;
    for(WebCookie **p=&s->cookies;*p;){
        WebCookie *c=*p;
        if(sd.size && !domain_match(sd,c->domain) && compare(c->domain,sd)!=0){
            p=&c->next;continue;
        }
        *p=c->next;
        aster_free(s->owner,c);
        ++removed;
    }
    return removed;
}
#endif
