/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "transport_context.h"
void net_enter(NetSystem *s){++s->in_hook;++s->owner->callback_depth;}
void net_leave(NetSystem *s){--s->owner->callback_depth;--s->in_hook;}
void aster_net_limits_init(AsterNetLimits *l)
{if(l)*l=(AsterNetLimits){.requests=4,.header_bytes=8192,.header_count=32,.request_bytes=262144,.response_bytes=262144,
    .timeout_ns=UINT64_C(15000000000),.poll_interval_ns=UINT64_C(1000000)};}

static void tick(Aster *a,void *context)
{
    NetSystem *s=context;
#if HTTP_ENABLE
    http_tick(s);
    if(!a->closed && a->http_wait_head)
        web_http_admit_waiters(a,s->limits.requests-s->stats.requests);
#endif
#if WEBSOCKET_ENABLE
    if(!a->closed)ws_tick(s);
#else
    (void)a;
#endif
    net_stop_if_idle(s);
}
AsterStatus net_start_timer(NetSystem *s)
{return s->timer?ASTER_OK:aster_timer_start(s->owner,0,s->limits.poll_interval_ns,tick,s,&s->timer);}
void net_stop_if_idle(NetSystem *s)
{
    if(!s->timer)return;
#if HTTP_ENABLE
    if(s->owner->http_wait_head || http_active(s))return;
#endif
#if WEBSOCKET_ENABLE
    if(ws_active(s))return;
#endif
    aster_timer_cancel(s->owner,s->timer);s->timer=0;
}
static void shutdown(void *context)
{
    NetSystem *s=context;Aster *a=s->owner;if(s->timer){aster_timer_cancel(a,s->timer);s->timer=0;}
#if HTTP_ENABLE
    http_shutdown(s);cookie_jar_clear(s);
#endif
#if WEBSOCKET_ENABLE
    ws_shutdown(s);
#endif
#if TLS_ENABLE
    net_tls_destroy(s->tls);
#endif
    if(s->transport.destroy){net_enter(s);s->transport.destroy(s->transport.context);net_leave(s);}
    a->network=NULL;a->network_close=NULL;aster_free(a,s);
}
AsterStatus aster_network_configure(Aster *a,const AsterNetTransport *transport,const AsterNetLimits *limits)
{
    if(!a || !transport || !transport->start || !transport->poll || !transport->read || !transport->write || !transport->close)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    if(!a->config.policy.network)return ASTER_DENIED;
    if(a->network)return ASTER_BUSY;
    AsterNetLimits l;if(limits)l=*limits;else aster_net_limits_init(&l);
    if(!l.requests || !l.header_bytes || !l.header_count || !l.request_bytes || !l.response_bytes || !l.timeout_ns || !l.poll_interval_ns ||
       l.header_bytes>SIZE_MAX-l.request_bytes || l.header_count>SIZE_MAX/sizeof(AsterHttpHeader) || l.header_count>SIZE_MAX/sizeof(HeaderOffset))return ASTER_INVALID;
    NetSystem *s=aster_allocate(a,sizeof(*s));if(!s)return ASTER_NOMEM;
    *s=(NetSystem){.owner=a,.transport=*transport,.limits=l,.next_id=1};a->network=s;a->network_close=shutdown;return ASTER_OK;
}
uint64_t aster_network_validated_cache_hits(const Aster *a)
{return a && a->network?((NetSystem *)a->network)->validated_cache_hits:0;}
AsterNetStats aster_network_stats(const Aster *a)
{return a && a->network?((NetSystem *)a->network)->stats:(AsterNetStats){0};}

void *net_transport_context(const Aster *a,void (*destroy)(void *))
{
    const NetSystem *s=a?a->network:NULL;
    return s && s->transport.destroy==destroy?s->transport.context:NULL;
}
