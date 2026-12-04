/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "device_internal.h"
static DeviceSubscription *find(Aster *a,uint64_t id)
{
    DeviceSystem *s=a?a->devices:NULL;
    for(DeviceSubscription *r=s?s->subscriptions:NULL;r;r=r->next)if(r->id==id)return r;
    return NULL;
}
static void deliver(Aster *a,void *opaque)
{
    DeviceEventSlot *slot=opaque;DeviceSubscription *r=slot->subscription;
    --r->system->stats.queued_events;++r->dispatching;
    AsterDeviceEvent e={r->id,slot->timestamp,r->kind,r->type,slot->value,slot->payload,slot->length};
    /* State carries no borrowed payload. Release its one slot before dispatch,
     * so a listener may publish again without losing the next invalidation. */
    if(r->type==ASTER_DEVICE_STATE_CHANGED)slot->occupied=false;
    r->listener(a,&e,r->context);
    if(r->type!=ASTER_DEVICE_STATE_CHANGED)slot->occupied=false;
    --r->dispatching;
    if(r->closed && !r->dispatching)aster_free(a,r);
}
void device_subscription_close(DeviceSubscription *r)
{
    if(r->closed)return;
    DeviceSystem *s=r->system;Aster *a=s->owner;r->closed=true;
    DeviceSubscription **p=&s->subscriptions;while(*p!=r)p=&(*p)->next;
    *p=r->next;--s->stats.subscriptions;
    for(size_t i=0;i<r->count;++i){
        DeviceEventSlot *slot=&r->slots[i];
        /* Instance shutdown cleared the deferred links first. Occupied slots
         * still represent queued events unless currently being dispatched. */
        if(slot->delivery.queued_in){aster_deferred_cancel(a,&slot->delivery);slot->occupied=false;--s->stats.queued_events;}
        else if(a->closed && slot->occupied && !r->dispatching){slot->occupied=false;--s->stats.queued_events;}
    }
    if(r->type!=ASTER_DEVICE_STATE_CHANGED && r->device && r->device->provider){
        DeviceProvider *p=r->device->provider;
        device_enter(s);p->ops.unwatch(p->context,r->device->handle,r->id);device_leave(s);
    }
    r->device=NULL;
    if(!r->dispatching)aster_free(a,r);
}
AsterStatus aster_device_subscribe(AsterDevice *d,AsterDeviceEventType type,size_t capacity,size_t count,
                                  AsterDeviceListener cb,void *context,uint64_t *id)
{
    if(id)*id=0;
    if(!d || !cb || !id || !count)return ASTER_INVALID;
    DeviceSystem *s=d->system;Aster *a=s->owner;
    if(a->closed || !d->provider)return ASTER_CLOSED;
    if(s->provider_depth)return ASTER_BUSY;
    if(!device_event(d->kind,type) || (type!=ASTER_DEVICE_STATE_CHANGED && !d->provider->ops.watch))return ASTER_UNSUPPORTED;
    if(type==ASTER_DEVICE_STATE_CHANGED){capacity=0;count=1;}
    if(!s->next_id || s->stats.subscriptions>=s->limits.subscriptions || count>s->limits.event_slots || capacity>s->limits.payload_bytes)return ASTER_LIMIT;
    if(capacity>SIZE_MAX-sizeof(DeviceEventSlot) || count>(SIZE_MAX-sizeof(DeviceSubscription))/(sizeof(DeviceEventSlot)+capacity))return ASTER_LIMIT;
    size_t bytes=sizeof(DeviceSubscription)+count*(sizeof(DeviceEventSlot)+capacity);
    DeviceSubscription *r=aster_allocate(a,bytes);if(!r)return ASTER_NOMEM;
    memset(r,0,bytes);r->system=s;r->device=d;r->id=s->next_id++;r->listener=cb;r->context=context;
    r->type=type;r->kind=d->kind;r->capacity=capacity;r->count=count;
    unsigned char *payload=(unsigned char *)(r->slots+count);
    for(size_t i=0;i<count;++i){r->slots[i].subscription=r;r->slots[i].payload=payload+i*capacity;}
    r->next=s->subscriptions;s->subscriptions=r;++s->stats.subscriptions;
    DeviceProvider *p=d->provider;AsterStatus st=ASTER_OK;
    if(type!=ASTER_DEVICE_STATE_CHANGED){device_enter(s);st=p->ops.watch(p->context,d->handle,type,r->id);device_leave(s);}
    if(st!=ASTER_OK || a->closed){
        /* unwatch is idempotent, including a rejected watch. */
        device_subscription_close(r);return a->closed?ASTER_CLOSED:st;
    }
    *id=r->id;return ASTER_OK;
}
bool aster_device_unsubscribe(Aster *a,uint64_t id)
{
    DeviceSubscription *r=find(a,id);if(!r || r->system->provider_depth)return false;
    device_subscription_close(r);return true;
}
static AsterStatus emit_at(Aster *a,uint64_t id,uint32_t value,const void *data,size_t length,uint64_t timestamp)
{
    if(!a || (length && !data))return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    DeviceSubscription *r=find(a,id);if(!r)return ASTER_NOT_FOUND;
    DeviceSystem *s=r->system;DeviceEventSlot *slot=NULL;
    if(length<=r->capacity)for(size_t i=0;i<r->count;++i)if(!r->slots[i].occupied){slot=&r->slots[i];break;}
    if(!slot){if(s->stats.rejected_events!=UINT64_MAX)++s->stats.rejected_events;return ASTER_LIMIT;}
    slot->occupied=true;slot->timestamp=timestamp;slot->value=value;slot->length=length;
    if(length)memmove(slot->payload,data,length);
    ++s->stats.queued_events;return aster_defer(a,&slot->delivery,deliver,slot);
}
AsterStatus aster_device_emit(Aster *a,uint64_t id,uint32_t value,const void *data,size_t length)
{
    DeviceSubscription *r=find(a,id);
    if(r && r->type==ASTER_DEVICE_STATE_CHANGED)return ASTER_UNSUPPORTED;
    return emit_at(a,id,value,data,length,aster_now_ns(a));
}
void device_state_changed(DeviceSystem *s,DeviceProvider *p)
{
    for(DeviceSubscription *r=s->subscriptions;r;r=r->next){
        if(r->type!=ASTER_DEVICE_STATE_CHANGED || r->device->provider!=p)continue;
        if(r->slots[0].occupied)r->slots[0].timestamp=p->timestamp;
        else (void)emit_at(s->owner,r->id,0,NULL,0,p->timestamp);
    }
}
AsterStatus aster_device_replay(Aster *a,uint64_t id,const AsterDeviceEvent *event)
{
    if(!a || !event)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    DeviceSubscription *r=find(a,id);if(!r)return ASTER_NOT_FOUND;
    if(r->kind!=event->kind || r->type!=event->type)return ASTER_INVALID;
    if(r->type==ASTER_DEVICE_STATE_CHANGED)return ASTER_UNSUPPORTED;
    if(r->system->provider_depth)return ASTER_BUSY;
    return emit_at(a,id,event->value,event->data,event->length,event->timestamp_ns);
}
