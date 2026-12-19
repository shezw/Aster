/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_NET_INTERNAL_H
#define ASTER_NET_INTERNAL_H
#include "aster/net.h"
#include "../resource/timing.h"
#include "cookies.h"
#include "cache_store.h"
#include "internal.h"
#include "llhttp.h"
typedef struct NetSystem NetSystem;
static inline Aster *net_owner(Aster *a)
{
#if ENABLE_IFRAME
    return a ? (a->network ? a : (a->presentation_owner ? a->presentation_owner : a)) : NULL;
#else
    return a;
#endif
}
static inline const Aster *net_owner_const(const Aster *a)
{
#if ENABLE_IFRAME
    return a ? (a->network ? a : (a->presentation_owner ? a->presentation_owner : a)) : NULL;
#else
    return a;
#endif
}
typedef struct HttpRequest HttpRequest;
typedef struct WSConnection WSConnection;
typedef struct HttpIdle HttpIdle;
typedef struct NetTLS NetTLS;
typedef struct NetTLSConnection NetTLSConnection;
typedef struct {char *storage,*original,*host,*authority,*target;uint16_t port;bool tls,websocket;} NetURL;
typedef struct {char *data;size_t length,capacity;} NetBuffer;
typedef struct {size_t name,value;} HeaderOffset;
struct NetSystem {
    Aster *owner;AsterNetTransport transport;AsterNetLimits limits;AsterNetStats stats;
    uint64_t validated_cache_hits;
    NetTLS *tls;
    WSConnection *websockets;
    HttpRequest *requests;uint64_t timer,next_id;unsigned in_hook;
#if HTTP_ENABLE
    const HttpCacheStore *cache;
    struct WebCookie *cookies;
    HttpIdle *idle;uint64_t idle_timeout;
#endif
};
struct HttpRequest {
    ResourceWireTiming timing;
    uint64_t message_start;
    HttpRequest *next;NetSystem *system;AsterDeferred delivery,headers_delivery,progress_delivery,upload_delivery;
    void (*upload)(Aster *,size_t,void *);
    size_t upload_offset,upload_size,upload_notified;uint64_t upload_ns;
    void (*progress)(Aster *,size_t,void *);
    size_t notified_bytes;uint64_t progress_ns;
    NetTLSConnection *tls;AsterTlsError tls_error;
    NetURL url;void *connection;NetBuffer output,headers,body,reason;
    HeaderOffset *offsets;AsterHttpHeader *fields;size_t field_count,offset_capacity,name_offset,value_offset;
    size_t sent,response_limit,response_fields;uint64_t id,deadline,pool_check_at;
    unsigned char **body_recipient; /* Internal navigation consumer, valid until completion/cancellation. */
    bool head_only;AsterHttpCompletion completion,headers_completion;void *context,*headers_context;
    llhttp_t parser;AsterStatus status;unsigned code,phase,messages;
    bool final_headers,interim,complete,ready,headers_sent,dispatching,forgotten;
    bool keep_alive,persistent_response,reused,can_rebind;
    bool web_request,cookie_enabled,cookie_same_site,cookie_navigation,cookie_top_tls;
    char *cookie_top_host;
    char *cache_variant;
    size_t conditional_offset; /* Length of the original GET before its final CRLF. */
    uint32_t validating_checksum;
    bool sent_cookie,invalidates_cache;
    int64_t cache_request_time;
#if ASTER_INSPECTOR_ENABLE
    uint64_t prof_start_ns;
    uint64_t prof_net_id;
    uint64_t prof_last_update_ns;
    size_t prof_last_bytes;
    uint32_t prof_last_code;
    uint8_t prof_last_phase;
    char prof_method[12];
#endif
};
AsterStatus http_connect(HttpRequest *,bool allow_reuse);
void http_disconnect(HttpRequest *);
void http_check_returned_connection(HttpRequest *);
void http_park(HttpRequest *);
void http_idle_clear(NetSystem *);
void http_connection_make_room(NetSystem *);
enum {NET_HTTP_CONNECT,NET_HTTP_TLS,NET_HTTP_SEND,NET_HTTP_RECEIVE,NET_HTTP_CACHED};
bool http_cache_prepare(HttpRequest *,const AsterHttpRequest *,const WebCookieRequest *,const char *);
AsterStatus http_cache_validate(HttpRequest *);
void http_cache_save(HttpRequest *);
void http_cache_invalidate(HttpRequest *);
bool net_http_date(const char *,int64_t *);
AsterStatus net_url_parse(Aster *,const char *,NetURL *);
void net_url_free(Aster *,NetURL *);
AsterStatus http_decode_content(HttpRequest *);
bool net_buffer_reserve(Aster *,NetBuffer *,size_t,size_t,AsterStatus *);
bool net_buffer_append(Aster *,NetBuffer *,const void *,size_t,size_t,AsterStatus *);
void net_buffer_free(Aster *,NetBuffer *);
void net_enter(NetSystem *);
void net_leave(NetSystem *);
AsterStatus net_start_timer(NetSystem *);
void net_stop_if_idle(NetSystem *);
bool http_active(NetSystem *);
void http_tick(NetSystem *);
void http_shutdown(NetSystem *);
bool ws_active(NetSystem *);
void ws_tick(NetSystem *);
void ws_shutdown(NetSystem *);
void net_websocket_forget(Aster *,uint64_t);
void http_dispose(HttpRequest *);
void http_finish(HttpRequest *,AsterStatus);
void http_parser_init(HttpRequest *);
AsterStatus http_parse(HttpRequest *,const void *,size_t,bool eof);
bool net_http_token_char(unsigned char);
AsterStatus http_build(HttpRequest *,const AsterHttpRequest *,const char *);
AsterStatus net_web_http_fetch(Aster *,const AsterHttpRequest *,const WebCookieRequest *,const char *,AsterHttpCompletion,void *,uint64_t *);
AsterStatus cookie_bind(HttpRequest *,const WebCookieRequest *);
AsterStatus cookie_request_header(HttpRequest *);
AsterStatus cookie_response_headers(HttpRequest *);
void cookie_jar_clear(NetSystem *);
void net_http_forget(Aster *,uint64_t);
/* Internal fetch hook: install once immediately after start, before pumping.
 * Delivers final response headers before the completion callback, with a NULL
 * body and OK status. The body can subsequently fail; completion reports that.
 * All values are borrowed for the callback. Cancel suppresses queued headers;
 * forget/instance close suppress both notifications. No allocation here. */
HttpRequest *net_http_lookup(Aster *,uint64_t);
AsterStatus net_http_watch_headers(Aster *,uint64_t,AsterHttpCompletion,void *);
#if TLS_ENABLE
void net_tls_destroy(NetTLS *);
AsterStatus net_tls_connect(NetSystem *,void *,const char *,NetTLSConnection **,AsterTlsError *);
AsterStatus net_tls_handshake(NetTLSConnection *,AsterTlsError *);
AsterStatus net_tls_read(NetTLSConnection *,void *,size_t,size_t *,AsterTlsError *);
AsterStatus net_tls_write(NetTLSConnection *,const void *,size_t,size_t *,AsterTlsError *);
void net_tls_close(NetTLSConnection *);
#endif
#endif
