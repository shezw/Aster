/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_WEBSOCKET_H
#define ASTER_WEBSOCKET_H
#include "net.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {ASTER_WS_CONNECTING,ASTER_WS_OPEN,ASTER_WS_CLOSING,ASTER_WS_CLOSED} AsterWebSocketState;
typedef enum {ASTER_WS_EVENT_OPEN,ASTER_WS_EVENT_MESSAGE,ASTER_WS_EVENT_ERROR,ASTER_WS_EVENT_CLOSE} AsterWebSocketEventType;
typedef struct {
    const char *url; /* Absolute ws/wss URL, no fragment. */
    const char *origin; /* NULL sends opaque local origin "null". */
    const char *const *protocols;size_t protocol_count;
    size_t message_limit,send_limit,queued_messages; /* Zero selects network body limits / 16 messages. */
    uint64_t timeout_ns,close_timeout_ns; /* Zero selects network timeout / 5 seconds. */
    const AsterHttpHeader *headers;size_t header_count; /* Optional custom handshake headers (e.g. Authorization). */
} AsterWebSocketConfig;
typedef struct {
    uint64_t id;AsterWebSocketEventType type;AsterStatus status;AsterTlsError tls_error;
    const void *data;size_t length; /* Borrowed UTF-8/binary message or close reason. */
    const char *protocol;bool binary,was_clean;uint16_t close_code;
} AsterWebSocketEvent;
typedef void (*AsterWebSocketListener)(Aster *,const AsterWebSocketEvent *,void *);
/* Owner-thread API. Inputs copied before return; events always deferred.
 * A failed connect entry returns no ID/event. After CLOSE callback the ID is
 * retired, native connection state is freed; IDs never repeat in an instance. */
AsterStatus aster_websocket_connect(Aster *,const AsterWebSocketConfig *,AsterWebSocketListener,void *,uint64_t *id);
AsterStatus aster_websocket_send(Aster *,uint64_t id,bool binary,const void *,size_t);
/* Flushes accepted sends before Close, with bounded timeout. Code 0 sends an
 * empty Close; otherwise use 1000 or an application code 3000..4999. */
AsterStatus aster_websocket_close(Aster *,uint64_t id,uint16_t code,const char *reason,size_t length);
bool aster_websocket_abort(Aster *,uint64_t id);
AsterWebSocketState aster_websocket_state(const Aster *,uint64_t id);
size_t aster_websocket_buffered_amount(const Aster *,uint64_t id);
#ifdef __cplusplus
}
#endif
#endif
