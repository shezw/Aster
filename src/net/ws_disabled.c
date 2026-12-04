/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/websocket.h"
AsterStatus aster_websocket_connect(Aster *a,const AsterWebSocketConfig *c,AsterWebSocketListener f,void *ctx,uint64_t *id)
{(void)a;(void)c;(void)f;(void)ctx;if(id)*id=0;return ASTER_UNSUPPORTED;}
AsterStatus aster_websocket_send(Aster *a,uint64_t id,bool binary,const void *p,size_t n)
{(void)a;(void)id;(void)binary;(void)p;(void)n;return ASTER_UNSUPPORTED;}
AsterStatus aster_websocket_close(Aster *a,uint64_t id,uint16_t code,const char *p,size_t n)
{(void)a;(void)id;(void)code;(void)p;(void)n;return ASTER_UNSUPPORTED;}
bool aster_websocket_abort(Aster *a,uint64_t id){(void)a;(void)id;return false;}
AsterWebSocketState aster_websocket_state(const Aster *a,uint64_t id){(void)a;(void)id;return ASTER_WS_CLOSED;}
size_t aster_websocket_buffered_amount(const Aster *a,uint64_t id){(void)a;(void)id;return 0;}
