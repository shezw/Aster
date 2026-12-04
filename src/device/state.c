/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "device_internal.h"
#include <math.h>
AsterStatus aster_device_get_info(AsterDevice *d,AsterDeviceInfo *out)
{
    if(!d || !out)return ASTER_INVALID;
    *out=(AsterDeviceInfo){0};
    if(d->system->owner->closed || !d->provider)return ASTER_CLOSED;
    if(d->system->provider_depth)return ASTER_BUSY;
    *out=d->provider->info;return ASTER_OK;
}
AsterStatus aster_device_state(AsterDevice *d,AsterDeviceState *out)
{
    if(!d || !out)return ASTER_INVALID;
    *out=(AsterDeviceState){0};
    if(d->system->owner->closed || !d->provider)return ASTER_CLOSED;
    if(d->system->provider_depth)return ASTER_BUSY;
    DeviceProvider *p=d->provider;
    DeviceFields *v=&p->state[p->state_active];
    *out=(AsterDeviceState){p->revision,p->timestamp,v->fields,v->count};return ASTER_OK;
}
AsterStatus aster_device_publish(Aster *a,uint64_t id,AsterDeviceFields v)
{
    if(!a || !id)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    DeviceSystem *s=a->devices;DeviceProvider *p=s?s->providers:NULL;
    while(p && p->info.registration_id!=id)p=p->next;
    if(!p)return ASTER_NOT_FOUND;
    if(p->revision==UINT64_MAX)return ASTER_LIMIT;
    unsigned next=p->state_active^1u;
    AsterStatus st=device_fields_copy(&p->state[next],v);if(st!=ASTER_OK)return st;
    p->state_active=next;++p->revision;p->timestamp=aster_now_ns(a);
    device_state_changed(s,p);return ASTER_OK;
}
AsterStatus aster_device_call_sync(AsterDevice *d,const AsterDeviceCall *call,void *output,AsterDeviceSyncResult *result)
{
    if(result)*result=(AsterDeviceSyncResult){0};
    if(!d || !call || !result || (call->length && !call->data) || (call->result_capacity && !output))return ASTER_INVALID;
    DeviceSystem *s=d->system;Aster *a=s->owner;
    if(a->closed || !d->provider)return ASTER_CLOSED;
    if(s->provider_depth)return ASTER_BUSY;
    DeviceProvider *p=d->provider;
    if(!device_method_supported(d,call->operation,true))return ASTER_UNSUPPORTED;
    if(call->length>s->limits.payload_bytes || call->result_capacity>s->limits.payload_bytes)return ASTER_LIMIT;
    AsterStatus valid=device_validate(call);if(valid!=ASTER_OK)return valid;
    AsterDeviceCall resolved=*call;
    if(!resolved.timeout_ns)resolved.timeout_ns=s->limits.timeout_ns;
    device_enter(s);AsterStatus st=device_sync(p,d->handle,&resolved,output,result);device_leave(s);
    if(a->closed)st=ASTER_CLOSED;
    else if((unsigned)st>ASTER_TIMEOUT)st=ASTER_INVALID;
    else if(st==ASTER_OK)st=device_result_check(call,result->value,result->length);
    if(st!=ASTER_OK)*result=(AsterDeviceSyncResult){0};
    return st;
}
