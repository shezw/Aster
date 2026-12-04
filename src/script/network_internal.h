/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SCRIPT_NETWORK_INTERNAL_H
#define ASTER_SCRIPT_NETWORK_INTERNAL_H
#include "script_internal.h"
typedef struct ScriptFetch ScriptFetch;
typedef struct ScriptSocket ScriptSocket;
typedef struct CorsGrant CorsGrant;
typedef struct {AsterScript *script;ScriptFetch *fetches;ScriptSocket *sockets;uint64_t next_id;JSClassID socket_class;
#if NET_ENABLE && HTTP_ENABLE
CorsGrant *cors_grants;
#endif
} ScriptNetwork;
JSValue script_fetch_access(JSContext *,JSValueConst,int,JSValueConst *);
void script_fetch_destroy(ScriptNetwork *);
#if NET_ENABLE && HTTP_ENABLE
int script_fetch_timing_init(AsterScript *);
int script_xhr_init(AsterScript *,JSValueConst);
#endif
JSValue script_network_latin1(JSContext *,const char *,size_t);
int script_form_data_native(AsterScript *,JSValueConst);
JSValue script_network_error(JSContext *,AsterStatus);
#if NET_ENABLE && WEBSOCKET_ENABLE
JSValue script_socket_access(JSContext *,JSValueConst,int,JSValueConst *);
int script_sockets_init(ScriptNetwork *);
void script_sockets_checkpoint(ScriptNetwork *);
void script_sockets_destroy(ScriptNetwork *);
#endif
#endif
