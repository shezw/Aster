/* Aster | Bounded HTTP/1.1 persistent connections | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"

struct HttpIdle {
    HttpIdle *next;
    NetSystem *system;
    void *connection;
    NetTLSConnection *tls;
    uint64_t timer, expires;
    uint16_t port;
    bool web, credentials, top_tls;
    char host[];
};

static void close_transport(NetSystem *s, void *connection, NetTLSConnection *tls)
{
    net_enter(s);
#if TLS_ENABLE
    net_tls_close(tls);
#else
    (void)tls;
#endif
    --s->stats.connections;
    s->transport.close(s->transport.context,connection);
    net_leave(s);
}

void http_disconnect(HttpRequest *r)
{
    if (r->connection) close_transport(r->system,r->connection,r->tls);
    r->connection=NULL;
    r->tls=NULL;
}

static void remove_idle(HttpIdle **slot,bool close_connection)
{
    HttpIdle *idle=*slot;
    NetSystem *s=idle->system;
    *slot=idle->next;
    aster_timer_cancel(s->owner,idle->timer);
    if (close_connection) close_transport(s,idle->connection,idle->tls);
    aster_free(s->owner,idle);
}

static void expire_idle(Aster *a,void *context)
{
    (void)a;
    HttpIdle *idle=context;
    HttpIdle **slot=&idle->system->idle;
    while (*slot!=idle) slot=&(*slot)->next;
    remove_idle(slot,true);
}

void http_idle_clear(NetSystem *s)
{
    while (s->idle) remove_idle(&s->idle,true);
}

void http_connection_make_room(NetSystem *s)
{
    if (s->stats.connections<s->limits.requests || !s->idle) return;
    HttpIdle **oldest=&s->idle;
    while ((*oldest)->next) oldest=&(*oldest)->next;
    remove_idle(oldest,true);
}

AsterStatus aster_http_set_idle_timeout(Aster *a,uint64_t duration_ns)
{
    if (!a) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    NetSystem *s=a->network;
    if (!s) return ASTER_UNSUPPORTED;
    if (s->in_hook || s->stats.requests) return ASTER_BUSY;
    http_idle_clear(s);
    s->idle_timeout=duration_ns;
    return ASTER_OK;
}

static void offer_to_connecting_request(NetSystem *,HttpIdle *);

void http_park(HttpRequest *r)
{
    NetSystem *s=r->system;
    size_t length=strlen(r->url.host)+1;
    const char *site=r->cookie_top_host?r->cookie_top_host:"";
    size_t site_length=strlen(site)+1;
    HttpIdle *idle=aster_allocate(s->owner,sizeof(*idle)+length+site_length);
    if (!idle) return;
    uint64_t now=aster_now_ns(s->owner);
    *idle=(HttpIdle){.system=s,.connection=r->connection,.tls=r->tls,.port=r->url.port,
                     .web=r->web_request,.credentials=r->cookie_enabled,.top_tls=r->cookie_top_tls,
                     .expires=UINT64_MAX-now<s->idle_timeout?UINT64_MAX:now+s->idle_timeout};
    memcpy(idle->host,r->url.host,length);
    memcpy(idle->host+length,site,site_length);
    if (aster_timer_start(s->owner,s->idle_timeout,0,expire_idle,idle,&idle->timer)!=ASTER_OK) {
        aster_free(s->owner,idle);
        return;
    }
    idle->next=s->idle;
    s->idle=idle;
    r->connection=NULL;
    r->tls=NULL;
    if (s->stats.requests>1) offer_to_connecting_request(s,idle);
}

/* Any application bytes already on an idle connection precede this request.
 * EOF, unsolicited bytes and read errors all disqualify that connection. */
static bool quiet(HttpIdle *idle)
{
    NetSystem *s=idle->system;
    unsigned char byte;
    size_t count=0;
    AsterStatus st;
    net_enter(s);
#if TLS_ENABLE
    if (idle->tls) {
        AsterTlsError ignored;
        st=net_tls_read(idle->tls,&byte,1,&count,&ignored);
    } else
#endif
    st=s->transport.read(s->transport.context,idle->connection,&byte,1,&count);
    net_leave(s);
    return st==ASTER_BUSY && count==0 && !s->owner->closed;
}

static bool matches(const HttpIdle *idle,const HttpRequest *r)
{
    return idle->port==r->url.port && (idle->tls!=NULL)==r->url.tls &&
           idle->web==r->web_request && idle->credentials==r->cookie_enabled &&
           idle->top_tls==r->cookie_top_tls && !strcmp(idle->host,r->url.host) &&
           !strcmp(idle->host+strlen(idle->host)+1,r->cookie_top_host?r->cookie_top_host:"");
}

static void checkout(HttpIdle **slot,HttpRequest *r)
{
    http_disconnect(r); /* Releases any unfinished setup owned by this request. */
    r->timing=(ResourceWireTiming){0};
    r->connection=(*slot)->connection;
    r->tls=(*slot)->tls;
    r->phase=NET_HTTP_SEND;
    r->pool_check_at=0;
    r->can_rebind=false;
    r->reused=true;
    remove_idle(slot,false);
}

/* An established connection can become available after the first lookup.
 * Transfer it before the oldest matching request writes application bytes.
 * Check at return to the pool, without polling the pool on every TLS tick. */
static void offer_to_connecting_request(NetSystem *s,HttpIdle *idle)
{
    HttpRequest *oldest=NULL;
    uint64_t now=aster_now_ns(s->owner);
    for (HttpRequest *r=s->requests;r;r=r->next) {
        if (r->can_rebind && !r->ready && !r->forgotten && now>=r->pool_check_at && now<r->deadline &&
            (r->phase==NET_HTTP_CONNECT || r->phase==NET_HTTP_TLS) && matches(idle,r))
            oldest=r; /* The active list is newest first. */
    }
    if (!oldest) return;
    if (!quiet(idle)) {
        remove_idle(&s->idle,true);
        return;
    }
    checkout(&s->idle,oldest);
}

static bool take_idle(HttpRequest *r)
{
    NetSystem *s=r->system;
    for (HttpIdle **slot=&s->idle;*slot;) {
        HttpIdle *idle=*slot;
        if (aster_now_ns(s->owner)>=idle->expires) {
            remove_idle(slot,true);
        } else if (!matches(idle,r)) {
            slot=&idle->next;
        } else if (!quiet(idle)) {
            remove_idle(slot,true);
        } else {
            checkout(slot,r);
            return true;
        }
    }
    return false;
}

/* The pool may already hold a socket when the grace period ends. Check once
 * at this point; subsequent opportunities arrive directly from http_park. */
void http_check_returned_connection(HttpRequest *r)
{
    r->pool_check_at=0;
    if (r->system->idle) (void)take_idle(r);
}

AsterStatus http_connect(HttpRequest *r,bool allow_reuse)
{
    NetSystem *s=r->system;
    r->can_rebind=allow_reuse && r->keep_alive;
    r->pool_check_at=0;
    if (r->can_rebind) {
        if (take_idle(r)) return ASTER_OK;
        /* Let parallel connects develop without replacing a healthy setup
         * on every short response. Leave at least half a short deadline. */
        uint64_t now=aster_now_ns(s->owner);
        if (now>=r->deadline) return ASTER_TIMEOUT;
        uint64_t grace=(r->deadline-now)/2;
        if (grace>UINT64_C(1000000000)) grace=UINT64_C(1000000000);
        r->pool_check_at=now+grace;
    }
    http_connection_make_room(s);
    if (s->owner->closed) return ASTER_CLOSED;
    r->timing=(ResourceWireTiming){.connect_start=aster_now_ns(s->owner)};
    r->phase=NET_HTTP_CONNECT;
    r->tls_error=ASTER_TLS_ERROR_NONE;
    r->reused=false;
    r->sent=0;
    net_enter(s);
    AsterStatus st=s->transport.start(s->transport.context,s->owner,r->url.host,r->url.port,&r->connection);
    net_leave(s);
    if (r->connection) ++s->stats.connections;
    else if (st==ASTER_OK) st=ASTER_IO;
    return st;
}
