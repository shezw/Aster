/* Aster | Logical Web request admission on bounded HTTP transports | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"

/* Waiters are owned by the logical load. Neither the FIFO nor a waiting
 * request reserves a socket, TLS session, parser or response buffer. */
AsterStatus web_http_submit(Aster *a,WebHttpWait *w,uint64_t deadline,void *context,
                           AsterStatus (*admit)(void *),void (*rejected)(void *,AsterStatus))
{
    a=net_owner(a);
    NetSystem *s=a?a->network:NULL;
    if (!a->http_wait_head || (s && s->stats.requests<s->limits.requests)) {
        AsterStatus st=admit(context);
        if (st!=ASTER_BUSY) return st;
    }
    AsterStatus st=net_start_timer(a->network);
    if (st!=ASTER_OK) return st;
    if (!a->http_wait_head || deadline<a->http_wait_deadline) a->http_wait_deadline=deadline;
    *w=(WebHttpWait){.previous=a->http_wait_tail,.context=context,.admit=admit,
                     .rejected=rejected,.deadline=deadline,.queued=true};
    if (w->previous) w->previous->next=w;
    else a->http_wait_head=w;
    a->http_wait_tail=w;
    return ASTER_OK;
}

void web_http_unqueue(Aster *a,WebHttpWait *w)
{
    if (!w->queued) return;
    a=net_owner(a);
    if (!a) return;
    if (w->previous) w->previous->next=w->next;
    else a->http_wait_head=w->next;
    if (w->next) w->next->previous=w->previous;
    else a->http_wait_tail=w->previous;
    w->next=w->previous=NULL;
    w->queued=false;
    if (!a->closed && !a->http_wait_head) net_stop_if_idle(a->network);
}

void web_http_admit_waiters(Aster *a,size_t available)
{
    uint64_t now=aster_now_ns(a);
    if (now>=a->http_wait_deadline) {
        a->http_wait_deadline=UINT64_MAX;
        for (WebHttpWait *w=a->http_wait_head,*next;w;w=next) {
            next=w->next;
            if (now>=w->deadline) {
                web_http_unqueue(a,w);
                w->rejected(w->context,ASTER_TIMEOUT);
            } else if (w->deadline<a->http_wait_deadline) a->http_wait_deadline=w->deadline;
        }
    }
    NetSystem *s=a->network;
    for (WebHttpWait *w=a->http_wait_head,*next;available && w && !a->closed;w=next) {
        next=w->next;
        if (s && s->stats.requests>=s->limits.requests) break;
        AsterStatus st=w->admit(w->context);
        if (st==ASTER_BUSY) continue;
        web_http_unqueue(a,w);
        if (st==ASTER_OK) --available;
        else w->rejected(w->context,st);
    }
}
