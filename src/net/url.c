/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
static bool equal(const char *a,const char *b,size_t n)
{for(size_t i=0;i<n;++i){unsigned char c=(unsigned char)a[i];if(c>='A'&&c<='Z')c+=32;if(c!=(unsigned char)b[i])return false;}return true;}
AsterStatus net_url_parse(Aster *a,const char *input,NetURL *u)
{
    *u=(NetURL){0};if(!input)return ASTER_INVALID;
    size_t n=strlen(input);if(n>16384)return ASTER_LIMIT;
    for(size_t i=0;i<n;++i)if((unsigned char)input[i]<=32 || (unsigned char)input[i]>=127 || input[i]=='\\')return ASTER_INVALID;
    const char *rest=NULL;
    if(n>=7 && equal(input,"http://",7)){rest=input+7;u->port=80;}
    else if(n>=8 && equal(input,"https://",8)){rest=input+8;u->port=443;u->tls=true;}
    else if(n>=5 && equal(input,"ws://",5)){rest=input+5;u->port=80;u->websocket=true;}
    else if(n>=6 && equal(input,"wss://",6)){rest=input+6;u->port=443;u->tls=u->websocket=true;}
    else return ASTER_UNSUPPORTED;
    size_t authority=strcspn(rest,"/?#");if(!authority || memchr(rest,'@',authority))return ASTER_INVALID;
    size_t host_start=0,host_end=authority,port_start=authority;
    if(rest[0]=='['){
        const char *end=memchr(rest,']',authority);if(!end || end==rest+1)return ASTER_INVALID;
        host_start=1;host_end=(size_t)(end-rest);
        if(host_end+1<authority){if(rest[host_end+1]!=':')return ASTER_INVALID;port_start=host_end+2;}
    }else{
        const char *colon=memchr(rest,':',authority);if(colon){host_end=(size_t)(colon-rest);port_start=host_end+1;}
    }
    if(host_end==host_start || host_end-host_start>253)return ASTER_INVALID;
    for(size_t i=host_start;i<host_end;++i){unsigned char c=(unsigned char)rest[i];
        if(!(c=='.'||c=='-'||c==':'||(c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z')))return ASTER_INVALID;}
    if(port_start<authority){unsigned port=0;for(size_t i=port_start;i<authority;++i){if(rest[i]<'0'||rest[i]>'9')return ASTER_INVALID;port=port*10+(unsigned)(rest[i]-'0');if(port>65535)return ASTER_INVALID;}if(!port)return ASTER_INVALID;u->port=(uint16_t)port;}
    else if(rest[authority-1]==':')return ASTER_INVALID;
    const char *path=rest+authority;size_t path_length=strcspn(path,"#");
    bool slash=!path_length || path[0]=='?';
    char *memory=aster_allocate(a,n+1+authority+1+(host_end-host_start)+1+path_length+2);if(!memory)return ASTER_NOMEM;
    u->storage=u->original=memory;memcpy(memory,input,n+1);memory+=n+1;
    u->authority=memory;memcpy(memory,rest,authority);memory[authority]=0;memory+=authority+1;
    u->host=memory;memcpy(memory,rest+host_start,host_end-host_start);memory[host_end-host_start]=0;memory+=host_end-host_start+1;
    for(char *p=u->host;*p;++p)if(*p>='A'&&*p<='Z')*p+=32;
    u->target=memory;if(slash)*memory++='/';memcpy(memory,path,path_length);memory[path_length]=0;return ASTER_OK;
}
void net_url_free(Aster *a,NetURL *u){aster_free(a,u->storage);*u=(NetURL){0};}
bool net_buffer_reserve(Aster *a,NetBuffer *b,size_t needed,size_t limit,AsterStatus *status)
{
    if(needed>limit){*status=ASTER_LIMIT;return false;}
    if(needed<=b->capacity)return true;
    size_t capacity=b->capacity?b->capacity:256;
    while(capacity<needed){if(capacity>limit/2){capacity=limit;break;}capacity*=2;}
    if(capacity>limit)capacity=limit;
    char *next=aster_reallocate(a,b->data,capacity);
    if(!next){*status=ASTER_NOMEM;return false;}
    b->data=next;b->capacity=capacity;return true;
}
bool net_buffer_append(Aster *a,NetBuffer *b,const void *data,size_t length,size_t limit,AsterStatus *status)
{
    if(length>limit || b->length>limit-length){*status=ASTER_LIMIT;return false;}
    if(!net_buffer_reserve(a,b,b->length+length,limit,status))return false;
    if(length)memcpy(b->data+b->length,data,length);
    b->length+=length;return true;
}
void net_buffer_free(Aster *a,NetBuffer *b){aster_free(a,b->data);*b=(NetBuffer){0};}
