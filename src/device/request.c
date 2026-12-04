/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "device_internal.h"
static DeviceRequest *find(Aster *a,uint64_t id)
{
    DeviceSystem *s=a?a->devices:NULL;
    for(DeviceRequest *r=s?s->requests:NULL;r;r=r->next)if(r->id==id)return r;
    return NULL;
}
static void unlink_request(DeviceRequest *r)
{
    DeviceSystem *s=r->system;DeviceRequest **slot=&s->requests;
    while(*slot!=r)slot=&(*slot)->next;
    *slot=r->next;--s->stats.requests;
}
static void deliver(Aster *a,void *opaque)
{
    DeviceRequest *r=opaque;unlink_request(r);
    AsterDeviceResult result={r->id,r->call.operation,r->status,r->value,r->payload+r->call.length,r->length};
    r->completion(a,&result,r->context);aster_free(a,r);
}
static void stop_timer(DeviceRequest *r)
{ if(r->timer){aster_timer_cancel(r->system->owner,r->timer);r->timer=0;} }
static void stop_provider(DeviceRequest *r)
{
    if(r->device && r->device->provider){
        DeviceSystem *s=r->system;AsterDevice *d=r->device;DeviceProvider *p=d->provider;
        device_enter(s);p->ops.cancel(p->context,d->handle,r->id);device_leave(s);
    }
}
void device_request_discard(DeviceRequest *r)
{
    bool waiting=!r->ready;r->ready=true;
    if(waiting)stop_provider(r);
    Aster *a=r->system->owner;stop_timer(r);aster_deferred_cancel(a,&r->delivery);
    unlink_request(r);aster_free(a,r);
}
void device_request_forget(Aster *a,uint64_t id)
{ DeviceRequest *r=find(a,id);if(r)device_request_discard(r); }
void device_request_cancel(DeviceRequest *r,AsterStatus reason)
{
    bool waiting=!r->ready;r->ready=true;r->status=reason;r->length=0;r->value=0;
    if(waiting)stop_provider(r);
    stop_timer(r);
    if(!r->delivery.queued_in)(void)aster_defer(r->system->owner,&r->delivery,deliver,r);
}
static void timeout(Aster *a,void *opaque)
{ (void)a;DeviceRequest *r=opaque;r->timer=0;device_request_cancel(r,ASTER_TIMEOUT); }
AsterStatus aster_device_call(AsterDevice *d,const AsterDeviceCall *call,AsterDeviceCompletion cb,void *context,uint64_t *id)
{
    if(id)*id=0;
    if(!d || !call || !cb || !id || (call->length && !call->data))return ASTER_INVALID;
    DeviceSystem *s=d->system;Aster *a=s->owner;
    if(a->closed || !d->provider)return ASTER_CLOSED;
    if(s->provider_depth)return ASTER_BUSY;
    if(!device_method_supported(d,call->operation,false))return ASTER_UNSUPPORTED;
    if(!s->next_id || s->stats.requests>=s->limits.requests || call->length>s->limits.payload_bytes ||
       call->result_capacity>s->limits.payload_bytes)return ASTER_LIMIT;
    AsterStatus valid=device_validate(call);if(valid!=ASTER_OK)return valid;
    if(call->length>SIZE_MAX-sizeof(DeviceRequest) || call->result_capacity>SIZE_MAX-sizeof(DeviceRequest)-call->length)return ASTER_LIMIT;
    DeviceRequest *r=aster_allocate(a,sizeof(*r)+call->length+call->result_capacity);if(!r)return ASTER_NOMEM;
    *r=(DeviceRequest){.system=s,.device=d,.call=*call,.completion=cb,.context=context,.id=s->next_id++};
    if(call->length)memcpy(r->payload,call->data,call->length);
    r->call.data=call->length?r->payload:NULL;
    uint64_t delay=call->timeout_ns?call->timeout_ns:s->limits.timeout_ns;
    r->call.timeout_ns=delay;
    AsterStatus st=delay?aster_timer_start(a,delay,0,timeout,r,&r->timer):ASTER_OK;
    if(st!=ASTER_OK){aster_free(a,r);return st;}
    r->next=s->requests;s->requests=r;++s->stats.requests;
    DeviceProvider *p=d->provider;device_enter(s);st=device_submit(p,d->handle,r->id,&r->call);device_leave(s);
    if(st!=ASTER_OK || a->closed){
        /* A rejected submit owns no work; an accepted submit closed by its hook
         * still needs cancellation before releasing the borrowed input. */
        if(st!=ASTER_OK)r->ready=true;
        device_request_discard(r);return a->closed?ASTER_CLOSED:st;
    }
    *id=r->id;return ASTER_OK;
}
bool aster_device_cancel(Aster *a,uint64_t id)
{
    DeviceRequest *r=find(a,id);if(!r || a->closed || r->system->provider_depth)return false;
    device_request_cancel(r,ASTER_CANCELLED);return true;
}
AsterStatus aster_device_complete(Aster *a,uint64_t id,AsterStatus status,uint32_t value,const void *data,size_t length)
{
    if(!a || (length && !data) || (unsigned)status>ASTER_TIMEOUT)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    DeviceRequest *r=find(a,id);if(!r)return ASTER_NOT_FOUND;
    if(r->ready)return ASTER_BUSY;
    if(status==ASTER_OK)status=device_result_check(&r->call,value,length);
    if(status!=ASTER_OK){value=0;length=0;}
    r->ready=true;stop_timer(r);r->status=status;r->value=value;
    if(length>r->call.result_capacity){r->status=ASTER_LIMIT;r->value=0;length=0;}
    if(length)memmove(r->payload+r->call.length,data,length);
    r->length=length;return aster_defer(a,&r->delivery,deliver,r);
}
