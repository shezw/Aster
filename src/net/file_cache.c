/* Aster | HTTP file cache policy and budgeted response replay | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "miniz.h"

void net_http_cache_attach(Aster *a,const HttpCacheStore *store)
{((NetSystem *)a->network)->cache=store;}

static int64_t wall_seconds(Aster *a)
{
    AsterPlatform *p=&a->config.platform;
    return p->wall_time_ms?p->wall_time_ms(p->context)/1000:0;
}

static bool token_is(const char *s,size_t n,const char *literal)
{
    if(strlen(literal)!=n)return false;
    for(size_t i=0;i<n;++i){
        unsigned char c=(unsigned char)s[i];
        if(c>='A' && c<='Z')c+=32;
        if(c!=(unsigned char)literal[i])return false;
    }
    return true;
}

static int64_t delta(const char *s,size_t n)
{
    if(!n)return -1;
    int64_t v=0;
    for(size_t i=0;i<n;++i){
        if(s[i]<'0' || s[i]>'9')return -1;
        /* RFC 9111 delta-seconds overflow representation. */
        if(v<INT32_MAX)v=v*10+s[i]-'0';
    }
    return v>INT32_MAX?INT32_MAX:v;
}

/* Parse each directive as a whole, respecting commas and escapes in quoted
 * values. Unsupported Vary fields make a representation ineligible. */
static bool directives(const char *p,bool vary,int64_t *max_age,bool *revalidate)
{
    while(*p){
        while(*p==' ' || *p=='\t' || *p==',')++p;
        if(!*p)break;
        const char *name=p;
        while(net_http_token_char((unsigned char)*p))++p;
        size_t length=(size_t)(p-name);
        if(!length)return false;
        while(*p==' ' || *p=='\t')++p;
        const char *value=NULL;size_t size=0;
        if(*p=='='){
            ++p;while(*p==' ' || *p=='\t')++p;
            if(*p=='"'){
                value=++p;
                while(*p && *p!='"'){if(*p=='\\' && p[1])++p;++p;}
                if(!*p)return false;
                size=(size_t)(p-value);++p;
            }else{
                value=p;while(net_http_token_char((unsigned char)*p))++p;size=(size_t)(p-value);
            }
            while(*p==' ' || *p=='\t')++p;
        }
        if(*p && *p!=',')return false;
        if(vary){
            if(value || !(token_is(name,length,"accept-encoding") || token_is(name,length,"accept") ||
               token_is(name,length,"accept-language") || token_is(name,length,"user-agent") ||
               token_is(name,length,"origin") || token_is(name,length,"access-control-request-method") ||
               token_is(name,length,"access-control-request-headers")))return false;
        }else{
            if(token_is(name,length,"no-store") || token_is(name,length,"private"))return false;
            if(token_is(name,length,"no-cache"))*revalidate=true;
            if(token_is(name,length,"max-age")){
                if(*max_age>=0 || !value || (*max_age=delta(value,size))<0)return false;
            }
        }
    }
    return true;
}

static bool entity_tag(const char *s)
{
    if(!strncmp(s,"W/",2))s+=2;
    if(*s++!='"')return false;
    while(*s && *s!='"'){
        unsigned char c=(unsigned char)*s++;
        if(c<0x21 || c==0x7f)return false;
    }
    return *s=='"' && !s[1];
}
static bool http_date_value(const char *s)
{
    int64_t ignored;
    for(const unsigned char *c=(const unsigned char *)s;*c;++c)
        if(*c<32 || *c>=127)return false;
    return net_http_date(s,&ignored);
}

static bool has_pragma_no_cache(const char *p)
{
    while(*p){
        while(*p==' ' || *p=='\t' || *p==',')++p;
        if(!*p)break;
        const char *name=p;
        while(net_http_token_char((unsigned char)*p))++p;
        size_t length=(size_t)(p-name);
        if(length && token_is(name,length,"no-cache"))return true;
        while(*p && *p!=',')++p;
    }
    return false;
}

/* -1 is ineligible. Zero retains a validator but requires a network check. */
static int64_t expires_at(HttpRequest *r,int64_t now)
{
    int64_t age=0,date=0,expires=0,max_age=-1;
    bool have_date=false,revalidate=false,validator=false,have_cc=false,pragma_no_cache=false;
    for(size_t i=0;i<r->response_fields;++i){
        const char *name=r->fields[i].name,*v=r->fields[i].value;
        if(!strcmp(name,"set-cookie") || !strcmp(name,"set-cookie2") || !strcmp(name,"content-range") ||
           !strcmp(name,"www-authenticate"))return -1;
        if(!strcmp(name,"pragma")){if(has_pragma_no_cache(v))pragma_no_cache=true;continue;}
        if(!strcmp(name,"cache-control")){have_cc=true;if(!directives(v,false,&max_age,&revalidate))return -1;}
        if(!strcmp(name,"vary") && !directives(v,true,&max_age,&revalidate))return -1;
        if(!strcmp(name,"age")){int64_t x=delta(v,strlen(v));if(x<0)return -1;if(x>age)age=x;}
        if(!strcmp(name,"etag") && entity_tag(v))validator=true;
        if(!strcmp(name,"last-modified") && http_date_value(v))validator=true;
        if(!strcmp(name,"date")){
            if(have_date || !net_http_date(v,&date))return -1;
            have_date=true;
        }
        if(!strcmp(name,"expires") && !net_http_date(v,&expires))expires=0;
    }
    if(!have_cc && pragma_no_cache)revalidate=true;
    if(now<r->cache_request_time || r->cache_request_time<=0)return -1;
    age+=now-r->cache_request_time;
    if(have_date && now-date>age)age=now-date;
    int64_t lifetime=max_age>=0?max_age:expires-(have_date?date:now);
    if(!revalidate && lifetime>age)return now+(lifetime-age);
    return validator?0:-1;
}

static uint32_t checksum(const HttpCacheRecord *v,const void *body)
{
    mz_ulong crc=mz_crc32(0,(const unsigned char *)v->reason,v->reason_size);
    crc=mz_crc32(crc,(const unsigned char *)v->headers,v->headers_size);
    return v->body_size?(uint32_t)mz_crc32(crc,body,v->body_size):(uint32_t)crc;
}

typedef struct {HttpRequest *request;bool force,validating;} Lookup;
typedef struct {const char *etag,*modified;} Validators;

static bool read_metadata(const HttpCacheRecord *v,size_t limit,Validators *validators,size_t *count)
{
    const char *p=v->headers,*end=p+v->headers_size;
    while(p<end){
        const char *name=p,*separator=memchr(p,0,(size_t)(end-p));
        if(!separator || name==separator || ++*count>limit)return false;
        p=separator+1;
        const char *value=p;separator=memchr(p,0,(size_t)(end-p));
        if(!separator)return false;
        if(!strcmp(name,"etag")){
            if(validators->etag || !entity_tag(value))return false;
            validators->etag=value;
        }else if(!strcmp(name,"last-modified") && http_date_value(value)){
            if(validators->modified)return false;
            validators->modified=value;
        }
        p=separator+1;
    }
    return true;
}

static bool request_line(HttpRequest *r,const char *prefix,const char *value,AsterStatus *status)
{
    if(!value)return true;
    Aster *a=r->system->owner;size_t limit=r->system->limits.header_bytes;
    return net_buffer_append(a,&r->output,prefix,strlen(prefix),limit,status) &&
        net_buffer_append(a,&r->output,value,strlen(value),limit,status) &&
        net_buffer_append(a,&r->output,"\r\n",2,limit,status);
}

static void add_validators(HttpRequest *r,const Validators *v,uint32_t checksum)
{
    if(!v->etag && !v->modified)return;
    size_t end=r->output.length;
    r->output.length-=2; /* Replace the terminal blank line of this GET. */
    AsterStatus st=ASTER_OK;
    if(request_line(r,"If-None-Match: ",v->etag,&st) &&
       request_line(r,"If-Modified-Since: ",v->modified,&st) && request_line(r,"","",&st)){
        r->conditional_offset=end-2;
        r->validating_checksum=checksum;
    }else{
        r->output.length=end;
        memcpy(r->output.data+end-2,"\r\n",2);
    }
}

static bool replaceable(const char *name)
{
    static const char *const skip[]={"connection","keep-alive","proxy-authenticate","proxy-authorization","te",
        "trailer","transfer-encoding","upgrade","content-length","content-encoding"};
    for(size_t i=0;i<sizeof(skip)/sizeof(*skip);++i)if(!strcmp(name,skip[i]))return false;
    return true;
}

static bool named_by_connection(HttpRequest *r,const char *name)
{
    for(size_t i=0;i<r->response_fields;++i){
        if(strcmp(r->headers.data+r->offsets[i].name,"connection"))continue;
        const char *p=r->headers.data+r->offsets[i].value;
        while(*p){
            while(*p==',' || *p==' ' || *p=='\t')++p;
            const char *begin=p;
            while(net_http_token_char((unsigned char)*p))++p;
            if(token_is(begin,(size_t)(p-begin),name))return true;
            while(*p && *p!=',')++p;
        }
    }
    return false;
}

/* Merge whole field groups, retaining repeated values from the 304. Keep
 * original content coding and length for the already decoded representation. */
static bool merged_headers(HttpRequest *r,const HttpCacheRecord *v,NetBuffer *out,size_t *count)
{
    Aster *a=r->system->owner;size_t limit=r->system->limits.header_bytes;
    AsterStatus st=ASTER_OK;
    const char *p=v->headers,*end=p+v->headers_size;
    while(p<end){
        const char *name=p,*value=p+strlen(p)+1;p=value+strlen(value)+1;
        bool replaced=false;
        if(replaceable(name) && !named_by_connection(r,name))
            for(size_t i=0;i<r->response_fields;++i)
                if(!strcmp(r->headers.data+r->offsets[i].name,name)){replaced=true;break;}
        if(!replaced){++*count;if(!net_buffer_append(a,out,name,(size_t)(p-name),limit,&st))return false;}
    }
    for(size_t i=0;i<r->response_fields;++i){
        const char *name=r->headers.data+r->offsets[i].name,*value=r->headers.data+r->offsets[i].value;
        if(!replaceable(name) || named_by_connection(r,name))continue;
        ++*count;
        if(!net_buffer_append(a,out,name,(size_t)(value-name)+strlen(value)+1,limit,&st))return false;
    }
    return *count<=r->system->limits.header_count;
}

static bool compatible(HttpRequest *r,const Validators *v)
{
    for(size_t i=0;i<r->response_fields;++i){
        const char *name=r->headers.data+r->offsets[i].name,*value=r->headers.data+r->offsets[i].value;
        if(!strcmp(name,"etag")){
            if(!v->etag || !entity_tag(value))return false;
            const char *expected=v->etag;
            if(!strncmp(value,"W/",2)){value+=2;if(!strncmp(expected,"W/",2))expected+=2;}
            if(strcmp(expected,value))return false;
        }else if(!strcmp(name,"last-modified") && !v->etag && v->modified && strcmp(value,v->modified))return false;
    }
    return true;
}

static bool restore(void *context,const HttpCacheRecord *v,HttpCacheReadBody read,void *source)
{
    Lookup *lookup=context;HttpRequest *r=lookup->request;NetSystem *s=r->system;Aster *a=s->owner;
    if(!v->headers || !v->headers_size || v->headers_size>s->limits.header_bytes ||
       !v->reason || !v->reason_size || v->reason_size>256 || v->reason[v->reason_size-1] ||
       v->body_size>r->response_limit || v->encoded_size>r->response_limit)return false;
    Validators validators={0};size_t count=0;
    if(!read_metadata(v,s->limits.header_count,&validators,&count))return false;
    if(lookup->validating){
        if(v->checksum!=r->validating_checksum || !compatible(r,&validators))return false;
    }else if(!v->fresh || lookup->force){
        add_validators(r,&validators,v->checksum);
        return false;
    }
    NetBuffer headers={0},reason={0},body={0};AsterStatus st=ASTER_OK;
    AsterHttpHeader *fields=NULL;HeaderOffset *offsets=NULL;
    if(lookup->validating){
        count=0;
        if(!merged_headers(r,v,&headers,&count))goto miss;
    }else if(!net_buffer_append(a,&headers,v->headers,v->headers_size,s->limits.header_bytes,&st))goto miss;
    fields=aster_allocate(a,count*sizeof(*fields));offsets=aster_allocate(a,count*sizeof(*offsets));
    if(!fields || !offsets || !net_buffer_append(a,&reason,v->reason,v->reason_size,256,&st))goto miss;
    if(v->body_size){
        body.data=aster_allocate(a,v->body_size);
        if(!body.data || !read(source,body.data,v->body_size))goto miss;
        body.capacity=body.length=v->body_size;
    }
    if(checksum(v,body.data)!=v->checksum)goto miss;
    size_t pos=0;
    for(size_t i=0;i<count;++i){
        offsets[i].name=pos;pos+=strlen(headers.data+pos)+1;
        offsets[i].value=pos;pos+=strlen(headers.data+pos)+1;
    }
    net_buffer_free(a,&r->headers);net_buffer_free(a,&r->reason);net_buffer_free(a,&r->body);
    aster_free(a,r->fields);aster_free(a,r->offsets);
    r->headers=headers;r->reason=reason;r->body=body;r->fields=fields;r->offsets=offsets;
    r->response_fields=count;r->code=200;r->timing.cached=!lookup->validating;r->timing.validated=lookup->validating;
    r->timing.encoded=v->encoded_size;
    return true;
miss:
    aster_free(a,fields);aster_free(a,offsets);
    net_buffer_free(a,&headers);net_buffer_free(a,&reason);net_buffer_free(a,&body);
    return false;
}

bool http_cache_prepare(HttpRequest *r,const AsterHttpRequest *q,const WebCookieRequest *cookies,const char *method)
{
    NetSystem *s=r->system;Aster *a=s->owner;const char *dir=a->config.network_cache_directory;
    if(!s->cache || !dir || !*dir)return false;
    if(strcmp(method,"GET")){
        r->invalidates_cache=strcmp(method,"HEAD") && strcmp(method,"OPTIONS") && strcmp(method,"TRACE");
        return false;
    }
    if(!cookies || cookies->cache_bypass_write || r->sent_cookie)return false;
    r->cache_request_time=wall_seconds(a);
    if(r->cache_request_time<=0)return false;
    const char *origin=NULL,*accept=NULL;
    for(size_t i=0;i<q->header_count;++i){
        const char *name=q->headers[i].name;size_t n=strlen(name);
        if(token_is(name,n,"origin") && !origin)origin=q->headers[i].value;
        else if(token_is(name,n,"accept") && !accept)accept=q->headers[i].value;
        else if(!token_is(name,n,"referer"))return false;
    }
    /* Navigation uses its destination origin. Subresources are partitioned by
     * the initiating document's origin. Never persist credentials or referrers. */
    const char *site=cookies->navigation?r->url.original:cookies->document_url;
    if(!site)site="";
    const char *authority=strstr(site,"://");
    size_t site_len=authority?(size_t)(authority+3-site)+strcspn(authority+3,"/?#"):0;
    const char *parts[]={aster_user_agent(a),a->config.preferred_language,origin,accept};
    NetBuffer key={0};AsterStatus st=ASTER_OK;
    if(!net_buffer_append(a,&key,site,site_len,16384,&st))goto discard;
    for(size_t i=0;i<sizeof(parts)/sizeof(*parts);++i){
        /* Distinguish a missing header from a present, empty field. All values
         * passed http_build's control-character checks before key construction. */
        const char *prefix=parts[i]?"\n+":"\n-";
        if(!net_buffer_append(a,&key,prefix,2,16384,&st) ||
           (parts[i] && !net_buffer_append(a,&key,parts[i],strlen(parts[i]),16384,&st)))goto discard;
    }
    if(!net_buffer_append(a,&key,"",1,16384,&st))goto discard;
    r->cache_variant=key.data;
    Lookup lookup={.request=r,.force=cookies->cache_revalidate};
    return !cookies->cache_bypass_read && s->cache->get(s->transport.context,dir,r->url.original,key.data,
                                                        r->cache_request_time,restore,&lookup);
discard:
    net_buffer_free(a,&key);return false;
}

/* Called before scheduling observers. If a stale representation disappeared
 * during validation, retry the original GET once, within its old deadline. */
AsterStatus http_cache_validate(HttpRequest *r)
{
    Aster *a=r->system->owner;
    Lookup lookup={.request=r,.validating=true};
    size_t offset=r->conditional_offset;
    r->conditional_offset=0;
    if(r->system->cache->get(r->system->transport.context,a->config.network_cache_directory,
        r->url.original,r->cache_variant,wall_seconds(a),restore,&lookup))return ASTER_OK;
    http_disconnect(r);
    r->output.length=offset;
    /* A concurrent request or the 304 itself may have set a cookie. */
    if(r->cookie_enabled){
        AsterStatus st=cookie_request_header(r);if(st!=ASTER_OK)return st;
        if(r->sent_cookie){aster_free(a,r->cache_variant);r->cache_variant=NULL;}
    }
    AsterStatus st=ASTER_OK;
    if(!request_line(r,"","",&st))return st;
    aster_free(a,r->fields);r->fields=NULL;
    r->response_fields=r->field_count=r->reason.length=r->headers.length=0;
    r->complete=r->final_headers=r->persistent_response=false;
    r->code=0;
    http_parser_init(r);
    return http_connect(r,false);
}

void http_cache_invalidate(HttpRequest *r)
{
    NetSystem *s=r->system;
    s->cache->remove(s->transport.context,s->owner->config.network_cache_directory,r->url.original);
}

void http_cache_save(HttpRequest *r)
{
    NetSystem *s=r->system;Aster *a=s->owner;
    int64_t now=wall_seconds(a);
    int64_t expires=r->code==200?expires_at(r,now):0;
    if(r->code!=200 || expires<0){
        if(r->timing.validated){
            s->cache->refresh(s->transport.context,a->config.network_cache_directory,r->url.original,r->cache_variant,
                              r->validating_checksum,now,0,NULL);return;
        }
        /* A new authoritative response can withdraw a previously reusable file. */
        if(r->code==200 || r->code==404 || r->code==410)http_cache_invalidate(r);
        return;
    }
    if(!r->response_fields)return;
    const HeaderOffset last=r->offsets[r->response_fields-1];
    size_t size=last.value+strlen(r->headers.data+last.value)+1;
    const char *reason=r->reason.data?r->reason.data:"";
    HttpCacheRecord entry={.reason=reason,.reason_size=strlen(reason)+1,.headers=r->headers.data,.headers_size=size,
        .body_size=r->body.length,.encoded_size=r->timing.encoded};
    entry.checksum=checksum(&entry,r->body.data);
    if(r->timing.validated){
        s->cache->refresh(s->transport.context,a->config.network_cache_directory,r->url.original,r->cache_variant,
                          r->validating_checksum,now,expires,&entry);
        return;
    }
    s->cache->put(s->transport.context,a->config.network_cache_directory,r->url.original,r->cache_variant,
                  now,expires,&entry,r->body.data);
}
