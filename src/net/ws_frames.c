/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ws_internal.h"
AsterStatus ws_output(WSConnection *w,WSOutput *out,unsigned opcode,const void *data,size_t length,unsigned char *wire)
{
    unsigned char key[4];AsterStatus st=ws_random(w,key,4);if(st!=ASTER_OK)return st;
    size_t n=2;wire[0]=(unsigned char)(0x80|opcode);
    if(length<126)wire[1]=(unsigned char)(0x80|length);
    else if(length<=65535){wire[1]=0xfe;wire[n++]=(unsigned char)(length>>8);wire[n++]=(unsigned char)length;}
    else{wire[1]=0xff;for(unsigned i=0;i<8;++i)wire[n++]=(unsigned char)((uint64_t)length>>(56-i*8));}
    memcpy(wire+n,key,4);n+=4;const unsigned char *input=data;
    for(size_t i=0;i<length;++i)wire[n+i]=input[i]^key[i%4];
    *out=(WSOutput){.bytes=wire,.length=n+length,.header=n,.payload=length,.opcode=opcode};return ASTER_OK;
}
static bool close_code(uint16_t code)
{return (code>=1000 && code<=1014 && code!=1004 && code!=1005 && code!=1006) || (code>=3000 && code<=4999);}
static AsterStatus begin_frame(WSConnection *w)
{
    const unsigned char *p=w->frame_header;w->fin=(p[0]&0x80)!=0;w->opcode=p[0]&15;
    if((p[0]&0x70) || (p[1]&0x80) || (w->opcode!=0 && w->opcode!=1 && w->opcode!=2 && w->opcode!=8 && w->opcode!=9 && w->opcode!=10))return ASTER_CORRUPT;
    unsigned encoded=p[1]&127;uint64_t length=encoded;
    if(encoded>=126){length=0;for(size_t i=2;i<w->header_need;++i)length=(length<<8)|p[i];
        if((encoded==126 && length<126) || (encoded==127 && (length<65536 || (p[2]&128))))return ASTER_CORRUPT;}
    if(w->opcode>=8){if(!w->fin || length>125)return ASTER_CORRUPT;w->control_length=0;}
    else{
        if((!w->opcode && !w->fragmented) || (w->opcode && w->fragmented))return ASTER_CORRUPT;
        if(w->opcode){w->message_opcode=w->opcode;w->message.length=0;w->utf8=(WSUTF8){0};}
        if(length>w->message_limit || w->message.length>w->message_limit-(size_t)length)return ASTER_LIMIT;
    }
    w->frame_remaining=length;w->frame_started=true;return ASTER_OK;
}
static AsterStatus finish_frame(WSConnection *w)
{
    if(w->opcode==9){
        AsterStatus st=ws_output(w,&w->pong,10,w->control,w->control_length,w->pong_wire);if(st!=ASTER_OK)return st;w->pong_pending=true;
    }else if(w->opcode==8){
        size_t n=w->control_length;if(n==1)return ASTER_CORRUPT;
        uint16_t code=n?((uint16_t)w->control[0]<<8)|w->control[1]:1005;
        if(n && !close_code(code))return ASTER_CORRUPT;
        WSUTF8 utf8={0};if(!ws_utf8(&utf8,n?w->control+2:NULL,n?n-2:0,true)){w->fail_code=1007;return ASTER_CORRUPT;}
        w->peer_close=true;w->peer_code=code;w->peer_reason_length=n?n-2:0;
        if(w->peer_reason_length)memcpy(w->peer_reason,w->control+2,w->peer_reason_length);w->peer_reason[w->peer_reason_length]=0;
        ws_discard_sends(w,true);
        if(!w->close_sent && !w->close_pending){AsterStatus st=ws_output(w,&w->close,8,w->control,n,w->close_wire);if(st!=ASTER_OK)return st;w->close_pending=true;}
        w->state=ASTER_WS_CLOSING;uint64_t now=aster_now_ns(w->system->owner);w->deadline=UINT64_MAX-now<w->close_timeout?UINT64_MAX:now+w->close_timeout;
        if(w->close_sent)ws_terminal(w,ASTER_OK);
    }else if(w->opcode<8){
        if(w->fin){
            if(w->message_opcode==1 && !ws_utf8(&w->utf8,NULL,0,true)){w->fail_code=1007;return ASTER_CORRUPT;}
            w->fragmented=false;if(w->state==ASTER_WS_OPEN)ws_queue_event(w,ASTER_WS_EVENT_MESSAGE);else w->message.length=0;
        }else w->fragmented=true;
    }
    w->header_read=0;w->header_need=2;w->frame_started=false;return ASTER_OK;
}
AsterStatus ws_frames(WSConnection *w)
{
    while(w->input_pos<w->input_length && !w->event_pending && !w->peer_close && !w->pong_pending){
        if(!w->frame_started){
            if(!w->header_need)w->header_need=2;
            while(w->header_read<w->header_need && w->input_pos<w->input_length){
                w->frame_header[w->header_read++]=w->input[w->input_pos++];
                if(w->header_read==2){unsigned length=w->frame_header[1]&127;w->header_need=length==127?10:length==126?4:2;}
            }
            if(w->header_read<w->header_need)break;
            AsterStatus st=begin_frame(w);if(st!=ASTER_OK)return st;
        }
        size_t count=w->input_length-w->input_pos;if((uint64_t)count>w->frame_remaining)count=(size_t)w->frame_remaining;
        const unsigned char *p=w->input+w->input_pos;
        if(w->opcode>=8){if(count)memcpy(w->control+w->control_length,p,count);w->control_length+=count;}
        else{
            if(w->message_opcode==1 && !ws_utf8(&w->utf8,p,count,false)){w->fail_code=1007;return ASTER_CORRUPT;}
            AsterStatus st=ASTER_OK;if(!net_buffer_append(w->system->owner,&w->message,p,count,w->message_limit,&st))return st;
        }
        w->input_pos+=count;w->frame_remaining-=count;
        if(!w->frame_remaining){AsterStatus st=finish_frame(w);if(st!=ASTER_OK)return st;}
    }
    return ASTER_OK;
}
