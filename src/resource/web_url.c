/* Aster | Standalone URL parser, serializer and component setters | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "web_url.h"
#include <stdio.h>

typedef struct { const char *s; size_t n; } Slice;
static Slice slice(const char *s,size_t n){return (Slice){s,n};}
static Slice tail(Slice x,size_t i){return slice(x.s+i,x.n-i);}
static size_t first(Slice x,const char *chars)
{
    size_t i=0;
    while(i<x.n && (!x.s[i] || !strchr(chars,x.s[i])))++i;
    return i;
}
static bool append(Aster *a,HtmlBuffer *b,const char *s,size_t n)
{return !n || html_buffer_append(a,b,s,n);}
static bool lit(Aster *a,HtmlBuffer *b,const char *s){return append(a,b,s,strlen(s));}
static bool copy(Aster *a,HtmlBuffer *b,const HtmlBuffer *src){return append(a,b,html_string(src),src->length);}
static bool same(const HtmlBuffer *b,const char *s){return !strcmp(html_string(b),s);}
static int default_port(const HtmlBuffer *scheme)
{
    if(same(scheme,"http") || same(scheme,"ws"))return 80;
    if(same(scheme,"https") || same(scheme,"wss"))return 443;
    if(same(scheme,"ftp"))return 21;
    return -1;
}
static bool special(const WebUrl *u){return default_port(&u->scheme)>=0 || same(&u->scheme,"file");}
static bool drive(Slice x)
{return x.n==2 && html_alpha((unsigned char)*x.s) && (x.s[1]==':' || x.s[1]=='|');}
static bool starts_drive(Slice x)
{return x.n>=2 && drive(slice(x.s,2)) && (x.n==2 || x.s[2]=='/' || x.s[2]=='\\');}

void web_url_free(Aster *a,WebUrl *u)
{
    HtmlBuffer *parts[]={&u->scheme,&u->user,&u->password,&u->hostname,&u->path,&u->query,&u->fragment};
    for(size_t i=0;i<sizeof(parts)/sizeof(*parts);++i)html_buffer_free(a,parts[i]);
    *u=(WebUrl){.port=-1};
}

static AsterStatus clone(Aster *a,const WebUrl *u,WebUrl *out)
{
    *out=(WebUrl){.port=u->port,.authority=u->authority,.opaque=u->opaque,
        .has_query=u->has_query,.has_fragment=u->has_fragment};
    if(copy(a,&out->scheme,&u->scheme) && copy(a,&out->user,&u->user) &&
       copy(a,&out->password,&u->password) && copy(a,&out->hostname,&u->hostname) &&
       copy(a,&out->path,&u->path) && copy(a,&out->query,&u->query) &&
       copy(a,&out->fragment,&u->fragment))return ASTER_OK;
    web_url_free(a,out);return ASTER_NOMEM;
}

enum Encode { C0, FRAGMENT, QUERY, SPECIAL_QUERY, PATH, USERINFO };
static bool encode(Aster *a,HtmlBuffer *out,Slice x,enum Encode set)
{
    static const char hex[]="0123456789ABCDEF";
    for(size_t i=0,start=0;i<x.n;){
        unsigned c=(unsigned char)x.s[i];
        bool escape=c<=31 || c>=127;
        if(set!=C0)escape=escape || c==' ' || c=='"' || c=='<' || c=='>';
        if(set==FRAGMENT)escape=escape || c=='\x60';
        if(set>=QUERY)escape=escape || c=='#';
        if(set==SPECIAL_QUERY)escape=escape || c=='\'';
        if(set>=PATH)escape=escape || c=='?' || c=='\x60' || c=='{' || c=='}' || c=='^';
        if(set==USERINFO)escape=escape || strchr("/:;=@[\\]|",(int)c)!=NULL;
        if(escape){
            char bytes[]={'%',hex[c>>4],hex[c&15]};
            if(!append(a,out,x.s+start,i-start) || !append(a,out,bytes,3))return false;
            start=i+1;
        }
        if(++i==x.n && !append(a,out,x.s+start,i-start))return false;
    }
    return true;
}

/* JS supplies WTF-8 for a DOMString. Web IDL URL arguments are scalar value strings. */
static bool input(Aster *a,HtmlBuffer *b,Slice x,bool trim,bool strip_tabs)
{
    while(trim && x.n && (unsigned char)x.s[x.n-1]<=32)--x.n;
    while(trim && x.n && (unsigned char)*x.s<=32)x=tail(x,1);
    for(size_t i=0,start=0;i<x.n;){
        unsigned c=(unsigned char)x.s[i];
        bool surrogate=c==0xed && x.n-i>=3 && ((unsigned char)x.s[i+1]&0xe0)==0xa0;
        bool tab=strip_tabs && (c==9 || c==10 || c==13);
        if(surrogate || tab){
            if(!append(a,b,x.s+start,i-start))return false;
            if(surrogate && !html_buffer_cp(a,b,0xfffd))return false;
            i+=surrogate?3:1;start=i;
        }else ++i;
        if(i==x.n && !append(a,b,x.s+start,i-start))return false;
    }
    return true;
}
static bool scheme_char(unsigned c){return html_alpha(c) || html_digit(c) || c=='+' || c=='-' || c=='.';}
static size_t scheme_end(Slice x)
{
    if(!x.n || !html_alpha((unsigned char)x.s[0]))return 0;
    size_t i=1;
    while(i<x.n && scheme_char((unsigned char)x.s[i]))++i;
    return i<x.n && x.s[i]==':'?i:0;
}
static bool scheme_copy(Aster *a,HtmlBuffer *out,Slice x)
{
    if(!append(a,out,x.s,x.n))return false;
    for(size_t i=0;i<out->length;++i)out->data[i]=(char)html_lower((unsigned char)out->data[i]);
    return true;
}
static bool slash(char c,bool spec){return c=='/' || (spec && c=='\\');}
static void shorten(WebUrl *u)
{
    HtmlBuffer *p=&u->path;
    if(same(&u->scheme,"file") && p->length==3 && drive(slice(p->data+1,2)))return;
    while(p->length && p->data[p->length-1]!='/')--p->length;
    if(p->length)--p->length;
    if(p->data)p->data[p->length]=0;
}
static int dots(Slice x)
{
    int n=0;
    for(size_t i=0;i<x.n && n<3;++n){
        if(x.s[i]=='.')++i;
        else if(x.n-i>=3 && x.s[i]=='%' && x.s[i+1]=='2' && (x.s[i+2]=='e'||x.s[i+2]=='E'))i+=3;
        else return 0;
    }
    return n;
}
static AsterStatus path(Aster *a,WebUrl *u,Slice x)
{
    bool spec=special(u);
    if(x.n && slash(*x.s,spec))x=tail(x,1);
    for(;;){
        size_t i=0;
        while(i<x.n && !slash(x.s[i],spec))++i;
        Slice segment=slice(x.s,i);int dot=dots(segment);
        if(dot==2)shorten(u);
        if(dot!=1 && dot!=2){
            bool disk=same(&u->scheme,"file") && !u->path.length && drive(segment);
            if(!lit(a,&u->path,"/") || !encode(a,&u->path,segment,PATH))return ASTER_NOMEM;
            if(disk)u->path.data[u->path.length-1]=':';
        }else if(i==x.n && !lit(a,&u->path,"/"))return ASTER_NOMEM;
        if(i==x.n)return ASTER_OK;
        x=tail(x,i+1);
    }
}
static AsterStatus parse_port(WebUrl *u,Slice x,bool setter)
{
    if(!x.n)return ASTER_OK;
    int value=0;size_t i=0;
    while(i<x.n && html_digit((unsigned char)x.s[i])){
        value=value*10+x.s[i++]-'0';
        if(value>65535)return ASTER_INVALID;
    }
    if(!i || (!setter && i!=x.n))return ASTER_INVALID;
    u->port=value==default_port(&u->scheme)?-1:value;
    return ASTER_OK;
}
static AsterStatus authority(Aster *a,WebUrl *u,Slice x,bool setter,bool hostname_only)
{
    bool file=same(&u->scheme,"file");size_t last_at=SIZE_MAX;
    if(!setter){
        for(size_t i=0;i<x.n;++i)if(x.s[i]=='@')last_at=i;
        if(last_at!=SIZE_MAX){
            if(file || last_at+1==x.n)return ASTER_INVALID;
            Slice auth=slice(x.s,last_at);size_t colon=first(auth,":");
            if(!encode(a,&u->user,slice(auth.s,colon),USERINFO))return ASTER_NOMEM;
            if(colon<auth.n && !encode(a,&u->password,tail(auth,colon+1),USERINFO))return ASTER_NOMEM;
            x=tail(x,last_at+1);
        }
    }
    size_t colon=0;bool bracket=false;
    while(colon<x.n){
        char c=x.s[colon];
        if(c=='[')bracket=true;
        if(c==']')bracket=false;
        if(c==':' && !bracket)break;
        ++colon;
    }
    if((colon==0 && ((!file && special(u)) || colon<x.n || last_at!=SIZE_MAX ||
          (setter && (u->user.length || u->password.length || u->port>=0)))) ||
        (colon<x.n && (file || hostname_only)))return ASTER_INVALID;
    HtmlBuffer h={0};
    AsterStatus st=web_url_host(a,x.s,colon,special(u),&h);
    if(st!=ASTER_OK){html_buffer_free(a,&h);return st;}
    if(file && same(&h,"localhost"))html_buffer_clear(&h);
    html_buffer_free(a,&u->hostname);u->hostname=h;u->authority=true;
    if(colon<x.n){
        st=parse_port(u,tail(x,colon+1),setter);
        /* A host setter commits its hostname even when its port is invalid. */
        if(st==ASTER_INVALID && setter)st=ASTER_OK;
    }
    return st;
}
static AsterStatus suffix(Aster *a,WebUrl *u,Slice x)
{
    if(x.n && x.s[0]=='?'){
        x=tail(x,1);size_t i=first(x,"#");
        u->has_query=true;html_buffer_clear(&u->query);
        if(!encode(a,&u->query,slice(x.s,i),special(u)?SPECIAL_QUERY:QUERY))return ASTER_NOMEM;
        x=tail(x,i);
    }
    if(x.n){
        u->has_fragment=true;
        if(!encode(a,&u->fragment,tail(x,1),FRAGMENT))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
static AsterStatus parse(Aster *a,Slice x,const WebUrl *base,WebUrl *u)
{
    size_t colon=scheme_end(x);
    u->port=-1;
    if(colon){
        if(!scheme_copy(a,&u->scheme,slice(x.s,colon)))return ASTER_NOMEM;
        x=tail(x,colon+1);
    }
    bool file=colon && same(&u->scheme,"file");
    bool spec=colon?special(u):base && special(base);
    bool double_slash=x.n>=2 && slash(x.s[0],spec) && slash(x.s[1],spec);
    bool relative=!colon || (base && spec && same(&base->scheme,html_string(&u->scheme)) && !double_slash);
    if(relative){
        if(!base || (base->opaque && (!x.n || *x.s!='#')))return ASTER_INVALID;
        html_buffer_free(a,&u->scheme);
        AsterStatus st=clone(a,base,u);
        if(st!=ASTER_OK)return st;
        file=same(&u->scheme,"file");
        u->has_fragment=false;html_buffer_clear(&u->fragment);
        if(!x.n || *x.s=='?' || *x.s=='#')return suffix(a,u,x);
        u->has_query=false;html_buffer_clear(&u->query);
    }
    size_t cut=first(x,"?#");Slice body=slice(x.s,cut);
    if(double_slash || (!relative && spec && !file)){
        size_t consumed=double_slash?2:0;
        if(spec && !file)while(consumed<body.n && slash(body.s[consumed],true))++consumed;
        body=tail(body,consumed);
        size_t i=0;
        while(i<body.n && !slash(body.s[i],spec))++i;
        html_buffer_clear(&u->user);html_buffer_clear(&u->password);
        html_buffer_clear(&u->hostname);u->port=-1;html_buffer_clear(&u->path);
        u->authority=true;
        if(!(file && drive(slice(body.s,i)))){
            AsterStatus st=authority(a,u,slice(body.s,i),false,false);
            if(st!=ASTER_OK)return st;
            body=tail(body,i);
        }
        if(body.n || spec){
            AsterStatus st=path(a,u,body);if(st!=ASTER_OK)return st;
        }
    }else if(file || relative || (body.n && body.s[0]=='/')){
        if(file)u->authority=true;
        if(body.n && slash(body.s[0],spec)){
            bool keep_drive=file && base && u->path.length>=3 && drive(slice(u->path.data+1,2)) &&
                !starts_drive(tail(body,1));
            if(keep_drive){u->path.length=3;u->path.data[3]=0;}
            else html_buffer_clear(&u->path);
        }else if(file && starts_drive(body))html_buffer_clear(&u->path);
        else if(relative)shorten(u);
        AsterStatus st=path(a,u,body);if(st!=ASTER_OK)return st;
    }else{
        u->opaque=true;
        if(!encode(a,&u->path,body,C0))return ASTER_NOMEM;
        if(u->path.length && u->path.data[u->path.length-1]==' ' && cut<x.n){
            --u->path.length;if(!lit(a,&u->path,"%20"))return ASTER_NOMEM;
        }
    }
    return suffix(a,u,tail(x,cut));
}

AsterStatus web_url_parse(Aster *a,const char *s,size_t n,const WebUrl *base,WebUrl *out)
{
    HtmlBuffer normalized={0};WebUrl result={.port=-1};
    AsterStatus st=input(a,&normalized,slice(s,n),true,true)?
        parse(a,slice(html_string(&normalized),normalized.length),base,&result):ASTER_NOMEM;
    html_buffer_free(a,&normalized);
    if(st!=ASTER_OK)web_url_free(a,&result);
    else *out=result;
    return st;
}

static bool host_port(Aster *a,const WebUrl *u,HtmlBuffer *b,bool only_port)
{
    if(!only_port && !copy(a,b,&u->hostname))return false;
    if(u->port<0)return true;
    char digits[7];int n=snprintf(digits,sizeof(digits),":%d",u->port);
    return append(a,b,digits+(only_port?1:0),(size_t)n-(only_port?1:0));
}
static bool serialize(Aster *a,const WebUrl *u,HtmlBuffer *b)
{
    if(!copy(a,b,&u->scheme) || !lit(a,b,":"))return false;
    if(u->authority){
        if(!lit(a,b,"//"))return false;
        if(u->user.length || u->password.length){
            if(!copy(a,b,&u->user))return false;
            if(u->password.length && (!lit(a,b,":") || !copy(a,b,&u->password)))return false;
            if(!lit(a,b,"@"))return false;
        }
        if(!host_port(a,u,b,false))return false;
    }else if(!u->opaque && u->path.length>=2 && !memcmp(u->path.data,"//",2) && !lit(a,b,"/."))return false;
    return copy(a,b,&u->path) && (!u->has_query || (lit(a,b,"?") && copy(a,b,&u->query))) &&
        (!u->has_fragment || (lit(a,b,"#") && copy(a,b,&u->fragment)));
}
AsterStatus web_url_read(Aster *a,const WebUrl *u,WebUrlPart part,HtmlBuffer *out)
{
    bool ok=false;
    switch(part){
    case WEB_HREF:ok=serialize(a,u,out);break;
    case WEB_PROTOCOL:ok=copy(a,out,&u->scheme) && lit(a,out,":");break;
    case WEB_HOST:case WEB_PORT:ok=host_port(a,u,out,part==WEB_PORT);break;
    case WEB_HOSTNAME:ok=copy(a,out,&u->hostname);break;
    case WEB_USER:ok=copy(a,out,&u->user);break;
    case WEB_PASSWORD:ok=copy(a,out,&u->password);break;
    case WEB_PATH:ok=copy(a,out,&u->path);break;
    case WEB_SEARCH:ok=!u->query.length || (lit(a,out,"?") && copy(a,out,&u->query));break;
    case WEB_HASH:ok=!u->fragment.length || (lit(a,out,"#") && copy(a,out,&u->fragment));break;
    case WEB_ORIGIN:
        if(same(&u->scheme,"blob")){
            WebUrl inner={0};
            AsterStatus st=web_url_parse(a,html_string(&u->path),u->path.length,NULL,&inner);
            if(st==ASTER_NOMEM)return st;
            if(st==ASTER_OK && (same(&inner.scheme,"http") || same(&inner.scheme,"https")))
                st=web_url_read(a,&inner,WEB_ORIGIN,out);
            else st=lit(a,out,"null")?ASTER_OK:ASTER_NOMEM;
            web_url_free(a,&inner);return st;
        }
        ok=default_port(&u->scheme)<0?lit(a,out,"null"):
            copy(a,out,&u->scheme) && lit(a,out,"://") && host_port(a,u,out,false);break;
    }
    return ok?ASTER_OK:ASTER_NOMEM;
}
static AsterStatus modify(Aster *a,WebUrl *u,WebUrlPart part,Slice x,bool supplied)
{
    bool spec=special(u);
    switch(part){
    case WEB_PROTOCOL:{
        size_t n=first(x,":");
        if(!n || !html_alpha((unsigned char)*x.s))return ASTER_INVALID;
        for(size_t i=1;i<n;++i)if(!scheme_char((unsigned char)x.s[i]))return ASTER_INVALID;
        bool empty_file=same(&u->scheme,"file") && !u->hostname.length;
        html_buffer_clear(&u->scheme);
        if(!scheme_copy(a,&u->scheme,slice(x.s,n)))return ASTER_NOMEM;
        if(spec!=special(u) || empty_file || (same(&u->scheme,"file") &&
            (u->user.length || u->password.length || u->port>=0)))return ASTER_INVALID;
        if(u->port==default_port(&u->scheme))u->port=-1;
        return ASTER_OK;
    }
    case WEB_HOST:case WEB_HOSTNAME:
        if(u->opaque)return ASTER_INVALID;
        x.n=first(x,spec?"/\\?#":"/?#");
        return authority(a,u,x,true,part==WEB_HOSTNAME);
    case WEB_PORT:
        if(!u->hostname.length || same(&u->scheme,"file"))return ASTER_INVALID;
        if(!x.n){u->port=-1;return ASTER_OK;}
        return parse_port(u,x,true);
    case WEB_USER:case WEB_PASSWORD:{
        if(!u->hostname.length || same(&u->scheme,"file"))return ASTER_INVALID;
        HtmlBuffer *b=part==WEB_USER?&u->user:&u->password;
        html_buffer_clear(b);return encode(a,b,x,USERINFO)?ASTER_OK:ASTER_NOMEM;
    }
    case WEB_PATH:
        if(u->opaque)return ASTER_INVALID;
        html_buffer_clear(&u->path);
        if(!x.n && !spec && u->authority)return ASTER_OK;
        return path(a,u,x);
    case WEB_SEARCH:case WEB_HASH:{
        bool query=part==WEB_SEARCH;
        HtmlBuffer *b=query?&u->query:&u->fragment;
        if(query)u->has_query=supplied;else u->has_fragment=supplied;
        html_buffer_clear(b);
        if(!encode(a,b,x,query?(spec?SPECIAL_QUERY:QUERY):FRAGMENT))return ASTER_NOMEM;
        if(u->opaque && !u->has_fragment && !u->has_query)
            while(u->path.length && u->path.data[u->path.length-1]==' ')u->path.data[--u->path.length]=0;
        return ASTER_OK;
    }
    default:return ASTER_INVALID;
    }
}
AsterStatus web_url_set(Aster *a,WebUrl *u,WebUrlPart part,const char *s,size_t n)
{
    WebUrl next={.port=-1};AsterStatus st;
    if(part==WEB_HREF)st=web_url_parse(a,s,n,NULL,&next);
    else{
        st=clone(a,u,&next);
        HtmlBuffer normalized={0};
        if(st==ASTER_OK){
            bool strip=part!=WEB_USER && part!=WEB_PASSWORD;
            Slice value=slice(s,n);
            if(n && ((part==WEB_SEARCH && *s=='?') || (part==WEB_HASH && *s=='#')))value=tail(value,1);
            if(!input(a,&normalized,value,false,strip))st=ASTER_NOMEM;
            else if(part!=WEB_PORT || !n || normalized.length)
                st=modify(a,&next,part,slice(html_string(&normalized),normalized.length),n!=0);
        }
        html_buffer_free(a,&normalized);
    }
    if(st==ASTER_OK){web_url_free(a,u);*u=next;}
    else web_url_free(a,&next);
    return st==ASTER_INVALID && part!=WEB_HREF?ASTER_OK:st;
}
