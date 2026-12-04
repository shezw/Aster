/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "internal.h"

AsterStatus aster_defer(Aster *a,AsterDeferred *entry,AsterTask task,void *context)
{
    if (!a || !entry || !task) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    if (entry->queued_in) return ASTER_BUSY;
    *entry=(AsterDeferred){.queued_in=a,.task=task,.context=context};
    if (a->deferred_tail) a->deferred_tail->next=entry;
    else a->deferred_head=entry;
    a->deferred_tail=entry;
    aster_wake(a);
    return ASTER_OK;
}

bool aster_deferred_cancel(Aster *a,AsterDeferred *entry)
{
    if (!a || !entry || entry->queued_in!=a) return false;
    AsterDeferred *previous=NULL,**slot=&a->deferred_head;
    while (*slot && *slot!=entry) { previous=*slot; slot=&(*slot)->next; }
    if (!*slot) return false;
    *slot=entry->next;
    if (a->deferred_tail==entry) a->deferred_tail=previous;
    *entry=(AsterDeferred){0};
    return true;
}

void aster_deferred_dispatch_one(Aster *a)
{
    AsterDeferred *entry=a->deferred_head;
    if (!entry) return;
    a->deferred_head=entry->next;
    if (!a->deferred_head) a->deferred_tail=NULL;
    AsterTask task=entry->task;
    void *context=entry->context;
    *entry=(AsterDeferred){0};
    task(a,context);
}

void aster_deferred_shutdown(Aster *a)
{
    while (a->deferred_head) {
        AsterDeferred *entry=a->deferred_head;
        a->deferred_head=entry->next;
        *entry=(AsterDeferred){0};
    }
    a->deferred_tail=NULL;
}
