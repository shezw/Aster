/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_WS_INTERNAL_H
#define ASTER_WS_INTERNAL_H
#include "net_internal.h"
#include "aster/websocket.h"
typedef struct {uint32_t value,minimum;unsigned remaining;} WSUTF8;
typedef struct WSOutput {
    struct WSOutput *next;unsigned char *bytes;size_t length,sent,header,payload;unsigned opcode;
} WSOutput;
struct WSConnection {
    WSConnection *next;NetSystem *system;uint64_t id,deadline,close_timeout;
    void *connection;NetTLSConnection *tls;AsterTlsError tls_error;
    AsterWebSocketListener listener;void *context;AsterDeferred delivery;
    AsterWebSocketState state;AsterWebSocketEventType event;AsterStatus status;
    unsigned phase;bool event_pending,dispatching,forgotten,terminal,peer_close,close_sent,failed;
    NetURL url;NetBuffer request,field,value,protocols,selected,message;
    llhttp_t parser;size_t upgrade_bytes,header_count;bool upgrade,connection_upgrade,accept_seen,protocol_seen;
    char accept[29];size_t request_sent,message_limit,send_limit,queue_limit,buffered,queued;
    WSOutput *head,*tail,*active;WSOutput pong,close;unsigned char pong_wire[131],close_wire[131];
    bool pong_pending,close_pending;
    unsigned char input[4096];size_t input_pos,input_length;
    unsigned char frame_header[10],control[125];size_t header_read,header_need,control_length;
    uint64_t frame_remaining;unsigned opcode,message_opcode;bool fin,fragmented,frame_started;
    WSUTF8 utf8;uint16_t peer_code,fail_code;char peer_reason[124];size_t peer_reason_length;
};
enum {WS_CONNECT,WS_TLS,WS_REQUEST,WS_UPGRADE,WS_FRAMES};
void ws_base64(const unsigned char *,size_t,char *);
void ws_accept_key(const char key[24],char out[29]);
bool ws_utf8(WSUTF8 *,const void *,size_t,bool);
bool ws_token(const char *);
AsterStatus ws_random(WSConnection *,void *,size_t);
AsterStatus ws_build(WSConnection *,const AsterWebSocketConfig *);
AsterStatus ws_upgrade(WSConnection *,const unsigned char *,size_t,size_t *);
void ws_queue_event(WSConnection *,AsterWebSocketEventType);
void ws_fail(WSConnection *,AsterStatus);
void ws_terminal(WSConnection *,AsterStatus);
AsterStatus ws_output(WSConnection *,WSOutput *,unsigned,const void *,size_t,unsigned char *);
AsterStatus ws_frames(WSConnection *);
void ws_discard_sends(WSConnection *,bool keep_active);
#endif
