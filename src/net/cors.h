/* Aster | CORS preflight response checks and per-client permissions | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_NET_CORS_H
#define ASTER_NET_CORS_H
#include "../resource/timing.h"
#include "aster/net.h"

typedef struct CorsGrant CorsGrant;
typedef struct {
    const char *url,*origin,*method,*unsafe_names;
    bool credentials;
} CorsRequest;

bool cors_origin_allowed(const AsterHttpResult *,const char *origin,bool credentials);
bool cors_requires_preflight(Aster *,CorsGrant **,const CorsRequest *);
bool cors_accept_preflight(Aster *,CorsGrant **,const CorsRequest *,const AsterHttpResult *);
void cors_clear_grants(Aster *,CorsGrant **,const char *origin,const char *url);
/* Only valid for borrowed results from the native HTTP completion callbacks. */
const ResourceWireTiming *web_http_result_timing(const AsterHttpResult *);
char *web_http_server_timing(Aster *,const AsterHttpResult *);
bool web_http_timing_allowed(const AsterHttpResult *,const char *origin,bool basic);
#endif
