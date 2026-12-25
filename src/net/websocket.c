/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ws_internal.h"
static uint64_t after(Aster *a,uint64_t delay)
{uint64_t now=aster_now_ns(a);return UINT64_MAX-now<delay?UINT64_MAX:now+delay;}
static WSConnection *find(const Aster *a,uint64_t id)
{a=net_owner_const(a);NetSystem *s=a?a->network:NULL;for(WSConnection *w=s?s->websockets:NULL;w;w=w->next)if(w->id==id)return w;return NULL;}
AsterStatus ws_random(WSConnection *w,void *data,size_t size)
{
    NetSystem *s=w->system;AsterPlatform *p=&s->owner->config.platform;
    if(!p->random_bytes)return ASTER_UNSUPPORTED;
    net_enter(s);AsterStatus st=p->random_bytes(p->context,data,size);net_leave(s);
    return s->owner->closed?ASTER_CLOSED:st;
}
static void disconnect(WSConnection *w)
{
    NetSystem *s=w->system;net_enter(s);
#if TLS_ENABLE
    net_tls_close(w->tls);w->tls=NULL;
#endif
    if(w->connection){void *c=w->connection;w->connection=NULL;--s->stats.connections;s->transport.close(s->transport.context,c);}
    net_leave(s);
}
void ws_discard_sends(WSConnection *w,bool keep_active)
{
    WSOutput *keep=NULL;
    for(WSOutput *p=w->head;p;){WSOutput *next=p->next;
        if(keep_active && p==w->active)keep=p;else aster_free(w->system->owner,p);p=next;}
    w->head=w->tail=keep;w->queued=keep?1:0;w->buffered=0;
    if(keep){keep->next=NULL;w->buffered=keep->payload-(keep->sent>keep->header?keep->sent-keep->header:0);}
    else if(w->active && w->active!=&w->pong && w->active!=&w->close)w->active=NULL;
}
static void release(WSConnection *w)
{
    Aster *a=w->system->owner;disconnect(w);ws_discard_sends(w,false);net_url_free(a,&w->url);
    net_buffer_free(a,&w->request);net_buffer_free(a,&w->field);net_buffer_free(a,&w->value);
    net_buffer_free(a,&w->protocols);net_buffer_free(a,&w->selected);net_buffer_free(a,&w->message);aster_free(a,w);
}
static void dispose(WSConnection *w)
{
    Aster *a=w->system->owner;aster_deferred_cancel(a,&w->delivery);
    if(w->dispatching){w->forgotten=true;disconnect(w);return;}
    NetSystem *s=w->system;WSConnection **slot=&s->websockets;while(*slot!=w)slot=&(*slot)->next;
    *slot=w->next;--s->stats.requests;release(w);net_stop_if_idle(s);
}
static void deliver(Aster *a,void *context)
{
    WSConnection *w=context;AsterWebSocketEventType type=w->event;w->event_pending=false;w->dispatching=true;
    AsterWebSocketEvent e={.id=w->id,.type=type,.status=w->status,.tls_error=w->tls_error,
        .protocol=w->selected.data?w->selected.data:"",.binary=w->message_opcode==2};
    if(type==ASTER_WS_EVENT_MESSAGE){e.data=w->message.data;e.length=w->message.length;}
    if(type==ASTER_WS_EVENT_CLOSE){e.close_code=w->peer_close?w->peer_code:1006;e.was_clean=w->peer_close && w->close_sent && w->status==ASTER_OK;
        e.data=w->peer_reason;e.length=w->peer_reason_length;}
    w->listener(a,&e,w->context);w->dispatching=false;
    if(w->forgotten || type==ASTER_WS_EVENT_CLOSE){dispose(w);return;}
    if(type==ASTER_WS_EVENT_MESSAGE)w->message.length=0;
    if(type==ASTER_WS_EVENT_ERROR && !a->closed)ws_queue_event(w,ASTER_WS_EVENT_CLOSE);
}
void ws_queue_event(WSConnection *w,AsterWebSocketEventType type)
{
    w->event=type;w->event_pending=true;
    if(!w->delivery.queued_in)(void)aster_defer(w->system->owner,&w->delivery,deliver,w);
}
void ws_terminal(WSConnection *w,AsterStatus status)
{
    if(w->terminal)return;
    w->terminal=true;w->state=ASTER_WS_CLOSED;w->status=status;disconnect(w);ws_discard_sends(w,false);
    net_buffer_free(w->system->owner,&w->request);
    ws_queue_event(w,status==ASTER_OK?ASTER_WS_EVENT_CLOSE:ASTER_WS_EVENT_ERROR);net_stop_if_idle(w->system);
}
void ws_fail(WSConnection *w,AsterStatus status)
{
    if(w->terminal)return;
    /* When an application/TLS write is already in flight, abort rather than
     * changing its borrowed buffer or inserting Close in the middle of a frame. */
    if(w->phase!=WS_FRAMES || w->active || w->close_sent || w->failed){ws_terminal(w,status);return;}
    w->failed=true;w->status=status;ws_discard_sends(w,false);w->pong_pending=false;
    uint16_t code=w->fail_code?w->fail_code:status==ASTER_LIMIT?1009:status==ASTER_CORRUPT?1002:1011;
    unsigned char body[2]={(unsigned char)(code>>8),(unsigned char)code};
    AsterStatus st=ws_output(w,&w->close,8,body,2,w->close_wire);
    if(st!=ASTER_OK){ws_terminal(w,status);return;}
    w->close_pending=true;w->state=ASTER_WS_CLOSING;w->deadline=after(w->system->owner,w->close_timeout);
}
static AsterStatus write_bytes(WSConnection *w,const void *p,size_t n,size_t *count)
{
    NetSystem *s=w->system;
#if TLS_ENABLE
    if(w->tls)return net_tls_write(w->tls,p,n,count,&w->tls_error);
#endif
    return s->transport.write(s->transport.context,w->connection,p,n,count);
}
static AsterStatus read_bytes(WSConnection *w,void *p,size_t n,size_t *count)
{
    NetSystem *s=w->system;
#if TLS_ENABLE
    if(w->tls)return net_tls_read(w->tls,p,n,count,&w->tls_error);
#endif
    return s->transport.read(s->transport.context,w->connection,p,n,count);
}
static AsterStatus transmit(WSConnection *w)
{
    WSOutput *o=w->active;
    if(!o){o=w->pong_pending?&w->pong:w->head?w->head:w->close_pending?&w->close:NULL;w->active=o;}
    if(!o)return ASTER_OK;
    size_t count=0,n=o->length-o->sent;if(n>4096)n=4096;
    AsterStatus st=write_bytes(w,o->bytes+o->sent,n,&count);if(st!=ASTER_OK)return st;
    if(!count || count>n)return ASTER_IO;
    size_t before=o->sent>o->header?o->sent-o->header:0;o->sent+=count;w->system->stats.sent_bytes+=count;
    if(o->opcode<8){size_t sent=o->sent>o->header?o->sent-o->header:0;w->buffered-=sent-before;}
    if(o->sent==o->length){
        w->active=NULL;
        if(o==&w->pong)w->pong_pending=false;
        else if(o==&w->close){w->close_pending=false;w->close_sent=true;if(w->peer_close || w->failed)ws_terminal(w,w->status);}
        else{w->head=o->next;if(!w->head)w->tail=NULL;--w->queued;aster_free(w->system->owner,o);}
    }
    return ASTER_OK;
}
static AsterStatus advance(WSConnection *w)
{
    NetSystem *s=w->system;AsterStatus st=ASTER_OK;
    if(w->phase==WS_CONNECT){
        st=s->transport.poll(s->transport.context,w->connection);
        if(st==ASTER_OK){w->phase=WS_REQUEST;
#if TLS_ENABLE
            if(w->url.tls){st=net_tls_connect(s,w->connection,w->url.host,&w->tls,&w->tls_error);w->phase=WS_TLS;}
#endif
        }
#if TLS_ENABLE
    }else if(w->phase==WS_TLS){st=net_tls_handshake(w->tls,&w->tls_error);if(st==ASTER_OK)w->phase=WS_REQUEST;
#endif
    }else if(w->phase==WS_REQUEST){
        size_t count=0,n=w->request.length-w->request_sent;if(n>4096)n=4096;
        st=write_bytes(w,w->request.data+w->request_sent,n,&count);
        if(st==ASTER_OK){if(!count || count>n)return ASTER_IO;w->request_sent+=count;s->stats.sent_bytes+=count;
            if(w->request_sent==w->request.length){net_buffer_free(s->owner,&w->request);w->phase=WS_UPGRADE;}}
    }else{
        if(w->phase==WS_FRAMES){st=transmit(w);if(st!=ASTER_OK && st!=ASTER_BUSY)return st;
            if(w->terminal || w->failed || w->peer_close || w->event_pending || w->pong_pending)return ASTER_OK;}
        if(w->input_pos==w->input_length){
            size_t count=0;st=read_bytes(w,w->input,sizeof(w->input),&count);
            if(st==ASTER_EOF)return ASTER_IO;if(st!=ASTER_OK)return st;
            if(!count || count>sizeof(w->input))return ASTER_IO;
            w->input_pos=0;w->input_length=count;s->stats.received_bytes+=count;
        }
        if(w->phase==WS_UPGRADE){size_t used=0;st=ws_upgrade(w,w->input+w->input_pos,w->input_length-w->input_pos,&used);w->input_pos+=used;}
        else st=ws_frames(w);
    }
    return st;
}
void ws_tick(NetSystem *s)
{
    for(WSConnection *w=s->websockets;w && !s->owner->closed;w=w->next){
        if(w->terminal || w->forgotten)continue;
        if(w->state!=ASTER_WS_OPEN && aster_now_ns(s->owner)>=w->deadline){ws_terminal(w,w->failed?w->status:ASTER_TIMEOUT);continue;}
        net_enter(s);
        AsterStatus st=ASTER_OK;
        /* Drain multiple buffered TLS/TCP chunks per tick (up to 16) so large realtime
         * audio frames (e.g. 20 KB PCM deltas) don't stall across 10ms MCU timer ticks. */
        for(unsigned iter=0;iter<16 && !s->owner->closed && !w->terminal && !w->forgotten;++iter){
            st=advance(w);
            if(st!=ASTER_OK || w->event_pending || w->phase!=WS_FRAMES)break;
        }
        net_leave(s);
        if(!s->owner->closed && st!=ASTER_OK && st!=ASTER_BUSY)ws_fail(w,st);
    }
}
bool ws_active(NetSystem *s)
{for(WSConnection *w=s->websockets;w;w=w->next)if(!w->terminal && !w->forgotten)return true;return false;}
void ws_shutdown(NetSystem *s){while(s->websockets)dispose(s->websockets);}
void net_websocket_forget(Aster *a,uint64_t id){WSConnection *w=find(a,id);if(w)dispose(w);}
AsterStatus aster_websocket_connect(Aster *a,const AsterWebSocketConfig *c,AsterWebSocketListener listener,void *context,uint64_t *id)
{
    if(id)*id=0;if(!a || !c || !c->url || !listener || !id)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;if(!a->config.policy.network)return ASTER_DENIED;
    a=net_owner(a);
    if(a->closed)return ASTER_CLOSED;
    NetSystem *s=a->network;if(!s)return ASTER_UNSUPPORTED;if(s->in_hook)return ASTER_BUSY;
    if(!a->config.platform.random_bytes)return ASTER_UNSUPPORTED;
    if(!s->next_id || s->stats.requests>=s->limits.requests)return ASTER_LIMIT;
    if(strchr(c->url,'#'))return ASTER_INVALID;
    size_t message=c->message_limit?c->message_limit:s->limits.response_bytes,send=c->send_limit?c->send_limit:s->limits.request_bytes;
    if(message>s->limits.response_bytes || send>s->limits.request_bytes || send>SIZE_MAX-sizeof(WSOutput)-14)return ASTER_LIMIT;
    WSConnection *w=aster_allocate(a,sizeof(*w));if(!w)return ASTER_NOMEM;
    *w=(WSConnection){.system=s,.id=s->next_id++,.listener=listener,.context=context,.message_limit=message,.send_limit=send,
        .queue_limit=c->queued_messages?c->queued_messages:16,.close_timeout=c->close_timeout_ns?c->close_timeout_ns:UINT64_C(5000000000),
        .deadline=after(a,c->timeout_ns?c->timeout_ns:s->limits.timeout_ns)};
    AsterStatus st=net_url_parse(a,c->url,&w->url);if(st==ASTER_OK && !w->url.websocket)st=ASTER_INVALID;
    if(st==ASTER_OK && w->url.tls){
#if TLS_ENABLE
        if(!s->tls)st=ASTER_DENIED;
#else
        st=ASTER_UNSUPPORTED;
#endif
    }
    if(st==ASTER_OK)st=ws_build(w,c);
    if(st==ASTER_OK)st=net_start_timer(s);
    if(st==ASTER_OK && a->closed)st=ASTER_CLOSED;
#if HTTP_ENABLE
    if(st==ASTER_OK)http_connection_make_room(s);
    if(a->closed)st=ASTER_CLOSED;
#endif
    if(st==ASTER_OK){net_enter(s);st=s->transport.start(s->transport.context,a,w->url.host,w->url.port,&w->connection);net_leave(s);
        if(w->connection)++s->stats.connections;else if(st==ASTER_OK)st=ASTER_IO;if(a->closed)st=ASTER_CLOSED;}
    if(st!=ASTER_OK){release(w);net_stop_if_idle(s);return st;}
    w->next=s->websockets;s->websockets=w;++s->stats.requests;*id=w->id;return ASTER_OK;
}
AsterStatus aster_websocket_send(Aster *a,uint64_t id,bool binary,const void *data,size_t length)
{
    if(!a || (length && !data))return ASTER_INVALID;if(a->closed)return ASTER_CLOSED;
    WSConnection *w=find(a,id);if(!w)return ASTER_NOT_FOUND;if(w->system->in_hook)return ASTER_BUSY;
    if(w->state!=ASTER_WS_OPEN)return w->state==ASTER_WS_CONNECTING?ASTER_BUSY:ASTER_CLOSED;
    if(length>w->send_limit || w->buffered>w->send_limit-length || w->queued>=w->queue_limit)return ASTER_LIMIT;
    WSUTF8 utf8={0};if(!binary && !ws_utf8(&utf8,data,length,true))return ASTER_INVALID;
    WSOutput *out=aster_allocate(a,sizeof(*out)+length+14);if(!out)return ASTER_NOMEM;
    AsterStatus st=ws_output(w,out,binary?2:1,data,length,(unsigned char *)(out+1));
    if(st!=ASTER_OK){aster_free(a,out);return st;}
    if(w->tail)w->tail->next=out;else w->head=out;w->tail=out;w->buffered+=length;++w->queued;return ASTER_OK;
}
AsterStatus aster_websocket_close(Aster *a,uint64_t id,uint16_t code,const char *reason,size_t length)
{
    if(!a || (length && !reason) || length>123 || (!code && length) || (code && code!=1000 && (code<3000 || code>4999)))return ASTER_INVALID;
    WSUTF8 utf8={0};if(!ws_utf8(&utf8,reason,length,true))return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;WSConnection *w=find(a,id);if(!w)return ASTER_NOT_FOUND;if(w->system->in_hook)return ASTER_BUSY;
    if(w->state>=ASTER_WS_CLOSING)return ASTER_OK;
    if(w->state==ASTER_WS_CONNECTING){ws_terminal(w,ASTER_CANCELLED);return ASTER_OK;}
    unsigned char bytes[125]={(unsigned char)(code>>8),(unsigned char)code};if(length)memcpy(bytes+2,reason,length);
    AsterStatus st=ws_output(w,&w->close,8,bytes,code?length+2:0,w->close_wire);if(st!=ASTER_OK)return st;
    w->close_pending=true;w->state=ASTER_WS_CLOSING;w->deadline=after(a,w->close_timeout);return ASTER_OK;
}
bool aster_websocket_abort(Aster *a,uint64_t id)
{WSConnection *w=find(a,id);if(!w || a->closed || w->terminal || w->system->in_hook)return false;ws_terminal(w,ASTER_CANCELLED);return true;}
AsterWebSocketState aster_websocket_state(const Aster *a,uint64_t id)
{WSConnection *w=find(a,id);return w?w->state:ASTER_WS_CLOSED;}
size_t aster_websocket_buffered_amount(const Aster *a,uint64_t id)
{WSConnection *w=find(a,id);return w?w->buffered:0;}
