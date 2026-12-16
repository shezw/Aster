/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "resource_internal.h"
#include <stdio.h>
static bool alpha(unsigned c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
static unsigned lower(unsigned c){return c>='A'&&c<='Z'?c+32:c;}
static int hex(unsigned c){c=lower(c);return c>='0'&&c<='9'?(int)c-'0':c>='a'&&c<='f'?(int)c-'a'+10:-1;}
bool resource_loopback_host(const char *host,size_t length)
{
    if(!host || !length)return false;
    if(host[length-1]=='.')--length;
    if(length==5 && !memcmp(host,"[::1]",5))return true;
    if(length>=9 && !memcmp(host+length-9,"localhost",9) &&
       (length==9 || host[length-10]=='.'))return true;
    if(length<7 || memcmp(host,"127.",4))return false;
    size_t at=4;
    for(unsigned part=0;part<3;++part){
        size_t begin=at;unsigned octet=0;
        while(at<length && host[at]>='0' && host[at]<='9'){
            octet=octet*10+(unsigned)(host[at++]-'0');
            if(at-begin>3 || octet>255)return false;
        }
        if(at==begin || (part<2 && (at==length || host[at++]!='.')))return false;
    }
    return at==length;
}
static bool scheme(const char *s)
{
    if(!alpha((unsigned char)*s))return false;
    for(++s;*s;++s){if(*s==':')return true;if(!alpha((unsigned char)*s) && !(*s>='0'&&*s<='9') && !strchr("+.-",*s))break;}
    return false;
}
static char *clean(Aster *a,const char *s)
{
    size_t n=strlen(s);char *r=aster_allocate(a,n+1);if(!r)return NULL;
    while(n && (unsigned char)*s<=32){++s;--n;}
    while(n && (unsigned char)s[n-1]<=32)--n;
    size_t used=0;for(size_t i=0;i<n;++i)if(s[i]!='\t'&&s[i]!='\r'&&s[i]!='\n')r[used++]=s[i];
    r[used]=0;return r;
}
static bool append(char *out,size_t *used,const char *text,size_t n)
{
    if(n>RESOURCE_URL_LIMIT-*used)return false;
    memcpy(out+*used,text,n);*used+=n;out[*used]=0;return true;
}
static bool encoded(char *out,size_t *used,const char *s,size_t n,bool query)
{
    static const char digits[]="0123456789ABCDEF";
    for(size_t i=0;i<n;++i){unsigned char c=(unsigned char)s[i];
        if(c<=32 || c>=127 || c=='"' || c=='<' || c=='>' || c=='`' || (!query && (c=='{' || c=='}')) || (query && c=='\'')){
            char bytes[3]={'%',digits[c>>4],digits[c&15]};if(!append(out,used,bytes,3))return false;
        }else if(!append(out,used,(const char *)&c,1))return false;
    }
    return true;
}
static int dots(const char *s,size_t n)
{
    unsigned count=0;
    for(size_t i=0;i<n;){
        if(s[i]=='.')++i;
        else if(n-i>=3 && s[i]=='%' && s[i+1]=='2' && lower((unsigned char)s[i+2])=='e')i+=3;
        else return 0;
        if(++count>2)return 0;
    }
    return (int)count;
}
static AsterStatus absolute(Aster *a,char *input,char **out,bool *remote)
{
    char *colon=strchr(input,':');if(!colon || colon[1]!='/' || colon[2]!='/')return ASTER_UNSUPPORTED;
    size_t scheme_size=(size_t)(colon-input);for(size_t i=0;i<scheme_size;++i)input[i]=(char)lower((unsigned char)input[i]);
    bool local=scheme_size==4 && !memcmp(input,"file",4);
    bool http=scheme_size==4 && !memcmp(input,"http",4),https=scheme_size==5 && !memcmp(input,"https",5);
    if(!local && !http && !https)return ASTER_UNSUPPORTED;
    char *host=colon+3;size_t authority=strcspn(host,"/?#");
    for(size_t i=0;i<authority;++i)host[i]=(char)lower((unsigned char)host[i]);
    if(local){if(authority && !(authority==9 && !memcmp(host,"localhost",9)))return ASTER_DENIED;}
    else if(!authority)return ASTER_INVALID;
    size_t hostname=authority,port_start=authority;
    if(!local){
        if(host[0]=='['){char *end=memchr(host,']',authority);if(!end || end==host+1)return ASTER_INVALID;
            hostname=(size_t)(end-host)+1;
            for(size_t i=1;i+1<hostname;++i)if(hex((unsigned char)host[i])<0 && host[i]!=':' && host[i]!='.')return ASTER_INVALID;
            if(hostname<authority){if(host[hostname]!=':')return ASTER_INVALID;port_start=hostname+1;}
        }else{
            for(size_t i=0;i<authority;++i)if(host[i]==':'){hostname=i;port_start=i+1;break;}
            if(!hostname || hostname>253)return ASTER_INVALID;
            for(size_t i=0;i<hostname;++i)if(!alpha((unsigned char)host[i]) && !(host[i]>='0'&&host[i]<='9') && host[i]!='.' && host[i]!='-')return ASTER_INVALID;
        }
        /* WHATWG URL Standard permits an empty port (e.g. https://host:/path)
         * and normalizes it by omitting the colon and default port. */
    }
    unsigned port=0;
    if(port_start<authority)for(size_t i=port_start;i<authority;++i){
        if(host[i]<'0'||host[i]>'9')return ASTER_INVALID;
        port=port*10+(unsigned)(host[i]-'0');if(port>65535)return ASTER_INVALID;
    }
    if(port_start<authority && !port)return ASTER_INVALID;
    size_t capacity=strlen(input)*3+32;if(capacity>RESOURCE_URL_LIMIT+1)capacity=RESOURCE_URL_LIMIT+1;
    char *result=aster_allocate(a,capacity);if(!result)return ASTER_NOMEM;
    size_t used=0;result[0]=0;AsterStatus status=ASTER_OK;
    if(!append(result,&used,input,scheme_size) || !append(result,&used,"://",3))status=ASTER_LIMIT;
    if(!local && status==ASTER_OK){
        if(!append(result,&used,host,hostname))status=ASTER_LIMIT;
        if(port && !((http && port==80)||(https && port==443))){char buffer[8];int n=snprintf(buffer,sizeof(buffer),":%u",port);if(!append(result,&used,buffer,(size_t)n))status=ASTER_LIMIT;}
    }
    if(status==ASTER_OK && !append(result,&used,"/",1))status=ASTER_LIMIT;
    size_t root=used;char *path=host+authority;size_t end=strcspn(path,"?#");
    for(size_t i=0;i<end;++i)if(path[i]=='\\')path[i]='/';
    bool any=false;
    for(size_t at=end && path[0]=='/'?1:0;status==ASTER_OK && at<end;){
        size_t next=at;while(next<end && path[next]!='/')++next;
        int dot=dots(path+at,next-at);
        if(dot==2){
            if(used==root){if(local){status=ASTER_DENIED;break;}}
            else {while(used>root && result[used-1]!='/')--used;if(used>root)--used;result[used]=0;}
            any=used>root;
        }else if(!dot){
            if(any && !append(result,&used,"/",1)){status=ASTER_LIMIT;break;}
            if(!encoded(result,&used,path+at,next-at,false)){status=ASTER_LIMIT;break;}any=true;
        }
        if((next==end && dot) || next+1==end){if(used>root && result[used-1]!='/' && !append(result,&used,"/",1))status=ASTER_LIMIT;}
        at=next+1;
    }
    /* A final empty path segment is significant, including repeated slashes. */
    if(status==ASTER_OK && end>1 && path[end-1]=='/' && path[end-2]=='/' && !append(result,&used,"/",1))status=ASTER_LIMIT;
    if(status==ASTER_OK && path[end]=='?'){
        size_t n=strcspn(path+end,"#");if(!encoded(result,&used,path+end,n,true))status=ASTER_LIMIT;
    }
    if(status!=ASTER_OK){aster_free(a,result);return status;}
    *out=result;*remote=!local;return ASTER_OK;
}
AsterStatus aster_resource_resolve(Aster *a,const char *base,const char *reference,char **out,bool *remote)
{
    if(out)*out=NULL;if(remote)*remote=false;
    if(!a || !reference || !out || !remote)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    if(strlen(reference)>RESOURCE_URL_LIMIT || (base && strlen(base)>RESOURCE_URL_LIMIT))return ASTER_LIMIT;
    char *text=clean(a,reference);if(!text)return ASTER_NOMEM;
    if(scheme(text)){AsterStatus st=absolute(a,text,out,remote);aster_free(a,text);return st;}
    const char *input=base?base:"index.html";char *raw=clean(a,input),*canonical=NULL;bool base_remote=false;
    if(!raw){aster_free(a,text);return ASTER_NOMEM;}
    AsterStatus status=ASTER_OK;
    if(!scheme(raw)){
        size_t n=strlen(raw);char *prefixed=aster_allocate(a,n+9);
        if(!prefixed)status=ASTER_NOMEM;
        else {memcpy(prefixed,"file:///",8);strcpy(prefixed+8,raw[0]=='/'?raw+1:raw);aster_free(a,raw);raw=prefixed;}
    }
    if(status==ASTER_OK)status=absolute(a,raw,&canonical,&base_remote);
    aster_free(a,raw);
    if(status==ASTER_OK){
        char *authority=strstr(canonical,"://");size_t start=(size_t)(authority-canonical)+3;
        size_t root=start+strcspn(canonical+start,"/?#"),path_end=strcspn(canonical,"?#");
        size_t prefix;
        if(text[0]=='/' && text[1]=='/')prefix=(size_t)(authority-canonical)+1;
        else if(text[0]=='/')prefix=root;
        else if(text[0]=='?')prefix=path_end;
        else if(!text[0] || text[0]=='#')prefix=strcspn(canonical,"#");
        else {prefix=path_end;while(prefix>root && canonical[prefix-1]!='/')--prefix;}
        size_t n=strlen(text);
        if(prefix+n>RESOURCE_URL_LIMIT)status=ASTER_LIMIT;
        else {char *joined=aster_allocate(a,prefix+n+1);if(!joined)status=ASTER_NOMEM;
            else {memcpy(joined,canonical,prefix);memcpy(joined+prefix,text,n+1);status=absolute(a,joined,out,remote);aster_free(a,joined);}}
    }
    aster_free(a,canonical);aster_free(a,text);return status;
}
AsterStatus resource_local_path(Aster *a,const char *url,char **out)
{
    *out=NULL;if(strncmp(url,"file:///",8))return ASTER_INVALID;
    const char *input=url+8;size_t n=strcspn(input,"?#");char *path=aster_allocate(a,n+1);if(!path)return ASTER_NOMEM;
    size_t used=0;AsterStatus status=ASTER_OK;
    for(size_t i=0;i<n;++i){unsigned char c=(unsigned char)input[i];
        if(c=='%'){
            int hi=i+2<n?hex((unsigned char)input[i+1]):-1,lo=i+2<n?hex((unsigned char)input[i+2]):-1;
            if(hi<0 || lo<0){status=ASTER_INVALID;break;}c=(unsigned char)(hi*16+lo);i+=2;
            if(c=='/' || c=='\\'){status=ASTER_DENIED;break;}
        }
        if(!c || c=='\\'){status=ASTER_DENIED;break;}path[used++]=(char)c;
    }
    path[used]=0;if(!used && status==ASTER_OK)status=ASTER_INVALID;
    if(status!=ASTER_OK)aster_free(a,path);else *out=path;return status;
}
