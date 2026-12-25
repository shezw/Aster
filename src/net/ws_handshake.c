/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ws_internal.h"
static bool append(WSConnection *w,NetBuffer *b,const void *p,size_t n)
{return net_buffer_append(w->system->owner,b,p,n,w->system->limits.header_bytes,&w->status);}
static bool text(WSConnection *w,const char *p){return append(w,&w->request,p,strlen(p));}
static bool equal(const char *a,size_t length,const char *b)
{
    if(length!=strlen(b))return false;
    for(size_t i=0;i<length;++i){unsigned char c=(unsigned char)a[i];if(c>='A'&&c<='Z')c+=32;if(c!=(unsigned char)b[i])return false;}return true;
}
static bool list_contains(const char *list,const char *wanted,bool fold)
{
    size_t n=strlen(wanted);
    while(*list){while(*list==' '||*list=='\t'||*list==',')++list;const char *end=strchr(list,',');if(!end)end=list+strlen(list);
        const char *trim=end;while(trim>list && (trim[-1]==' '||trim[-1]=='\t'))--trim;
        if((fold && equal(list,(size_t)(trim-list),wanted)) || (!fold && (size_t)(trim-list)==n && !memcmp(list,wanted,n)))return true;
        list=*end?end+1:end;
    }return false;
}
AsterStatus ws_build(WSConnection *w,const AsterWebSocketConfig *c)
{
    if(c->protocol_count>16 || (c->protocol_count && !c->protocols))return ASTER_INVALID;
    const char *origin=c->origin?c->origin:"null";if(!*origin)return ASTER_INVALID;
    for(const unsigned char *p=(const unsigned char *)origin;*p;++p)if(*p<33 || *p>126)return ASTER_INVALID;
    unsigned char random[16];char key[25];AsterStatus st=ws_random(w,random,sizeof(random));if(st!=ASTER_OK)return st;
    ws_base64(random,16,key);ws_accept_key(key,w->accept);
    if(!text(w,"GET ")||!text(w,w->url.target)||!text(w," HTTP/1.1\r\nHost: ")||!text(w,w->url.authority)||
       !text(w,"\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: ")||
       !text(w,key)||!text(w,"\r\nOrigin: ")||!text(w,origin)||!text(w,"\r\n"))return w->status;
    if(c->protocol_count){
        for(size_t i=0;i<c->protocol_count;++i){
            if(!ws_token(c->protocols[i]))return ASTER_INVALID;
            for(size_t j=0;j<i;++j)if(!strcmp(c->protocols[i],c->protocols[j]))return ASTER_INVALID;
            if(i && !append(w,&w->protocols,", ",2))return w->status;
            if(!append(w,&w->protocols,c->protocols[i],strlen(c->protocols[i])))return w->status;
        }
        if(!append(w,&w->protocols,"",1) || !text(w,"Sec-WebSocket-Protocol: ") || !text(w,w->protocols.data) || !text(w,"\r\n"))return w->status;
    }
    if(c->header_count){
        if(!c->headers || c->header_count>32)return ASTER_INVALID;
        for(size_t i=0;i<c->header_count;++i){
            const char *hn=c->headers[i].name,*hv=c->headers[i].value;
            if(!hn || !*hn || !hv)return ASTER_INVALID;
            for(const unsigned char *p=(const unsigned char *)hn;*p;++p)if(*p<=32||*p>=127||*p==':')return ASTER_INVALID;
            for(const unsigned char *p=(const unsigned char *)hv;*p;++p)if(*p=='\r'||*p=='\n'||*p==0)return ASTER_INVALID;
            size_t nlen=strlen(hn);
            if(equal(hn,nlen,"host")||equal(hn,nlen,"upgrade")||equal(hn,nlen,"connection")||
               equal(hn,nlen,"sec-websocket-key")||equal(hn,nlen,"sec-websocket-version"))continue;
            if(!text(w,hn)||!text(w,": ")||!text(w,hv)||!text(w,"\r\n"))return w->status;
        }
    }
    if(!text(w,"\r\n"))return w->status;return ASTER_OK;
}
static int field(llhttp_t *p,const char *s,size_t n){WSConnection *w=p->data;return append(w,&w->field,s,n)?0:-1;}
static int value(llhttp_t *p,const char *s,size_t n){WSConnection *w=p->data;return append(w,&w->value,s,n)?0:-1;}
static int field_done(llhttp_t *p)
{WSConnection *w=p->data;if(++w->header_count>w->system->limits.header_count){w->status=ASTER_LIMIT;return -1;}return append(w,&w->field,"",1)?0:-1;}
static int value_done(llhttp_t *p)
{
    WSConnection *w=p->data;if(!append(w,&w->value,"",1))return -1;
    char *v=w->value.data;size_t n=w->value.length-1;while(n && (v[n-1]==' '||v[n-1]=='\t'))v[--n]=0;
    const char *name=w->field.data;size_t name_length=w->field.length-1;bool valid=true;
    if(equal(name,name_length,"upgrade"))w->upgrade|=list_contains(v,"websocket",true);
    else if(equal(name,name_length,"connection"))w->connection_upgrade|=list_contains(v,"upgrade",true);
    else if(equal(name,name_length,"sec-websocket-accept")){valid=!w->accept_seen && !strcmp(v,w->accept);w->accept_seen=true;}
    else if(equal(name,name_length,"sec-websocket-protocol")){
        valid=!w->protocol_seen && ws_token(v) && w->protocols.data && list_contains(w->protocols.data,v,false);w->protocol_seen=true;
        if(valid && !append(w,&w->selected,v,n+1))return -1;
    }else if(equal(name,name_length,"sec-websocket-extensions"))valid=false;
    else if(equal(name,name_length,"content-length") || equal(name,name_length,"transfer-encoding"))valid=false;
    w->field.length=w->value.length=0;if(!valid){w->status=ASTER_CORRUPT;return -1;}return 0;
}
static int headers_done(llhttp_t *p)
{
    WSConnection *w=p->data;
    if(llhttp_get_status_code(p)!=101 || llhttp_get_http_major(p)!=1 || llhttp_get_http_minor(p)!=1 ||
       !w->upgrade || !w->connection_upgrade || !w->accept_seen || (w->protocols.data && !w->protocol_seen)){
        w->status=ASTER_CORRUPT;return -1;
    }
    return 2; /* llhttp: no HTTP body; pause at the upgrade boundary. */
}
static const llhttp_settings_t settings={.on_header_field=field,.on_header_field_complete=field_done,
    .on_header_value=value,.on_header_value_complete=value_done,.on_headers_complete=headers_done};
AsterStatus ws_upgrade(WSConnection *w,const unsigned char *data,size_t length,size_t *used)
{
    if(!w->parser.data){llhttp_init(&w->parser,HTTP_RESPONSE,&settings);w->parser.data=w;}
    llhttp_errno_t error=llhttp_execute(&w->parser,(const char *)data,length);*used=length;
    if(error==HPE_PAUSED_UPGRADE)*used=(size_t)(llhttp_get_error_pos(&w->parser)-(const char *)data);
    if(*used>w->system->limits.header_bytes || w->upgrade_bytes>w->system->limits.header_bytes-*used)return ASTER_LIMIT;
    w->upgrade_bytes+=*used;
    if(w->status!=ASTER_OK)return w->status;
    if(error==HPE_PAUSED_UPGRADE){
        w->phase=WS_FRAMES;w->state=ASTER_WS_OPEN;
        Aster *a=w->system->owner;net_buffer_free(a,&w->field);net_buffer_free(a,&w->value);net_buffer_free(a,&w->protocols);
        ws_queue_event(w,ASTER_WS_EVENT_OPEN);return ASTER_OK;
    }
    return error==HPE_OK?ASTER_OK:ASTER_CORRUPT;
}
