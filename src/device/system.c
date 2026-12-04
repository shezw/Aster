/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "device_internal.h"

void device_enter(DeviceSystem *s) { ++s->provider_depth; ++s->owner->callback_depth; }
void device_leave(DeviceSystem *s) { --s->owner->callback_depth; --s->provider_depth; }
void aster_device_limits_init(AsterDeviceLimits *l)
{
    if(l)*l=(AsterDeviceLimits){.devices=32,.handles=32,.requests=32,.subscriptions=32,
        .event_slots=8,.fields=64,.metadata_bytes=4096,.payload_bytes=4096,.timeout_ns=UINT64_C(5000000000)};
}
static unsigned name_hash(const char *name)
{
    uint32_t hash=2166136261u;
    for(const unsigned char *p=(const unsigned char *)name;*p;++p)hash=(hash^*p)*16777619u;
    return hash%DEVICE_BUCKETS;
}
static bool valid_name(const char *name)
{
    if(!name || !*name)return false;
    for(size_t i=0;i<=ASTER_DEVICE_NAME_MAX;++i)if(!name[i])return true;
    return false;
}
static DeviceProvider *lookup(DeviceSystem *s,const char *name)
{
    for(DeviceProvider *p=s->buckets[name_hash(name)];p;p=p->hash_next)
        if(!strcmp(p->info.name,name))return p;
    return NULL;
}
static void detach(AsterDevice *d)
{
    DeviceSystem *s=d->system; DeviceProvider *p=d->provider;
    if(!p)return;
    for(DeviceSubscription *r=s->subscriptions,*next;r;r=next){next=r->next;if(r->device==d)device_subscription_close(r);}
    for(DeviceRequest *r=s->requests;r;r=r->next)if(r->device==d){device_request_cancel(r,ASTER_CLOSED);r->device=NULL;}
    device_enter(s);p->ops.close(p->context,d->handle);device_leave(s);
    d->provider=NULL;d->handle=NULL;
}
static void remove_provider(DeviceSystem *s,DeviceProvider *p)
{
    DeviceProvider **slot=&s->providers;
    while(*slot!=p)slot=&(*slot)->next;
    *slot=p->next;
    slot=&s->buckets[name_hash(p->info.name)];
    while(*slot!=p)slot=&(*slot)->hash_next;
    *slot=p->hash_next;--s->stats.devices;
    for(AsterDevice *d=s->handles;d;d=d->next)if(d->provider==p)detach(d);
    if(p->ops.destroy){device_enter(s);p->ops.destroy(p->context);device_leave(s);}
    device_fields_destroy(s->owner,&p->information);
    device_fields_destroy(s->owner,&p->state[0]);device_fields_destroy(s->owner,&p->state[1]);
    aster_free(s->owner,p);
}
static void shutdown(void *opaque)
{
    DeviceSystem *s=opaque;Aster *a=s->owner;
    while(s->requests)device_request_discard(s->requests);
    while(s->subscriptions)device_subscription_close(s->subscriptions);
    while(s->handles)(void)aster_device_close(s->handles);
    while(s->providers)remove_provider(s,s->providers);
    a->devices=NULL;a->devices_close=NULL;aster_free(a,s);
}
AsterStatus device_system(Aster *a,bool create,DeviceSystem **out)
{
    if(!out || !a)return ASTER_INVALID;
    *out=NULL;
    if(a->closed)return ASTER_CLOSED;
    if(!a->config.policy.devices)return ASTER_DENIED;
    DeviceSystem *s=a->devices;
    if(s && s->provider_depth)return ASTER_BUSY;
    if(!s && create){
        s=aster_allocate(a,sizeof(*s));if(!s)return ASTER_NOMEM;
        *s=(DeviceSystem){.owner=a,.next_id=1};aster_device_limits_init(&s->limits);
        a->devices=s;a->devices_close=shutdown;
    }
    *out=s;return ASTER_OK;
}
AsterStatus aster_device_configure(Aster *a,const AsterDeviceLimits *l)
{
    if(!l || !l->devices || !l->handles || !l->requests || !l->subscriptions || !l->event_slots || !l->payload_bytes || !l->fields || !l->metadata_bytes)return ASTER_INVALID;
    DeviceSystem *s;AsterStatus st=device_system(a,true,&s);if(st!=ASTER_OK)return st;
    if(s->stats.handles || s->stats.requests || s->stats.subscriptions || s->stats.devices>l->devices)return ASTER_BUSY;
    for(DeviceProvider *p=s->providers;p;p=p->next)
        if(p->information.capacity>l->fields || p->information.byte_capacity>l->metadata_bytes ||
           p->state[0].capacity>l->fields || p->state[0].byte_capacity>l->metadata_bytes)return ASTER_BUSY;
    s->limits=*l;return ASTER_OK;
}
AsterStatus aster_device_register(Aster *a,const AsterDeviceDescriptor *d)
{ uint64_t id;return aster_device_register_driver(a,d,&id); }
AsterStatus aster_device_register_driver(Aster *a,const AsterDeviceDescriptor *d,uint64_t *id)
{
    if(id)*id=0;
    if(!id || !d || d->abi_major!=ASTER_DEVICE_ABI_MAJOR || d->struct_size<sizeof(*d) ||
       !d->name || !d->name_len || d->name_len>ASTER_DEVICE_NAME_MAX || memchr(d->name,0,d->name_len) || !d->kind)return ASTER_INVALID;
    if(!aster_device_kind_compiled(d->kind))return ASTER_UNSUPPORTED;
    DeviceSystem *s;AsterStatus st=device_system(a,true,&s);if(st!=ASTER_OK)return st;
    if(d->information.count>s->limits.fields || d->state_capacity>s->limits.fields ||
       d->initial_state.count>d->state_capacity || d->state_bytes>s->limits.metadata_bytes)return ASTER_LIMIT;
    AsterDeviceOps ops;uint64_t sync=0,async=0;
    st=device_ops_copy(&ops,d->ops,d->kind,&sync,&async);if(st!=ASTER_OK)return st;
    size_t bytes,state_bytes;const AsterDeviceField *identity=NULL;
    st=device_fields_measure(d->information,s->limits.metadata_bytes,&bytes,&identity);if(st!=ASTER_OK)return st;
    st=device_fields_measure(d->initial_state,d->state_bytes,&state_bytes,NULL);if(st!=ASTER_OK)return st;
    if(bytes>s->limits.metadata_bytes || state_bytes>d->state_bytes)return ASTER_LIMIT;
    AsterDeviceField name_field={1,ASTER_DEVICE_BYTES,d->name_len,d->name,0,NULL};size_t name_bytes;
    st=device_fields_measure((AsterDeviceFields){&name_field,1,sizeof(name_field)},ASTER_DEVICE_NAME_MAX,&name_bytes,NULL);if(st!=ASTER_OK)return st;
    char name[ASTER_DEVICE_NAME_MAX+1];memcpy(name,d->name,d->name_len);name[d->name_len]=0;
    if(lookup(s,name))return ASTER_BUSY;
    const void *identity_data=identity?identity->data:d->name;size_t identity_size=identity?identity->data_len:d->name_len;
    for(DeviceProvider *other=s->providers;other;other=other->next){
        const void *data=other->info.name;size_t size=strlen(other->info.name);
        for(size_t i=0;i<other->information.count;++i)if(other->information.fields[i].id_e==ASTER_DEVICE_ID){
            data=other->information.fields[i].data;size=other->information.fields[i].data_len;break;}
        if(size==identity_size && !memcmp(data,identity_data,size))return ASTER_BUSY;
    }
    if(!s->next_id || s->stats.devices>=s->limits.devices)return ASTER_LIMIT;
    DeviceProvider *p=aster_allocate(a,sizeof(*p));if(!p)return ASTER_NOMEM;
    *p=(DeviceProvider){.ops=ops,.context=d->context,
        .info={.kind=d->kind,.sync_methods=sync,.async_methods=async},
        .revision=1,.timestamp=aster_now_ns(a)};
    st=device_fields_create(a,&p->information,d->information.count,bytes);
    if(st==ASTER_OK)st=device_fields_copy(&p->information,d->information);
    for(unsigned i=0;st==ASTER_OK && i<2;++i)st=device_fields_create(a,&p->state[i],d->state_capacity,d->state_bytes);
    if(st==ASTER_OK)st=device_fields_copy(&p->state[0],d->initial_state);
    if(st!=ASTER_OK){device_fields_destroy(a,&p->information);device_fields_destroy(a,&p->state[0]);device_fields_destroy(a,&p->state[1]);aster_free(a,p);return st;}
    strcpy(p->info.name,name);p->info.fields=p->information.fields;p->info.count=p->information.count;
    p->info.registration_id=s->next_id++;p->next=s->providers;unsigned bucket=name_hash(name);
    p->hash_next=s->buckets[bucket];s->buckets[bucket]=p;s->providers=p;++s->stats.devices;
    *id=p->info.registration_id;return ASTER_OK;
}

AsterStatus aster_device_unregister(Aster *a,const char *name)
{
    if(!valid_name(name))return ASTER_INVALID;
    DeviceSystem *s;AsterStatus st=device_system(a,false,&s);if(st!=ASTER_OK)return st;
    DeviceProvider *p=s?lookup(s,name):NULL;if(!p)return ASTER_NOT_FOUND;
    remove_provider(s,p);return ASTER_OK;
}
AsterStatus aster_device_info(Aster *a,size_t index,AsterDeviceInfo *out)
{
    if(!out)return ASTER_INVALID;
    *out=(AsterDeviceInfo){0};DeviceSystem *s;AsterStatus st=device_system(a,false,&s);if(st!=ASTER_OK)return st;
    DeviceProvider *p=s?s->providers:NULL;
    while(p && index){p=p->next;--index;}
    if(!p)return ASTER_NOT_FOUND;
    *out=p->info;return ASTER_OK;
}
AsterStatus aster_device_open(Aster *a,const char *name,AsterDevice **out)
{
    if(!out)return ASTER_INVALID;
    *out=NULL;if(!valid_name(name))return ASTER_INVALID;
    DeviceSystem *s;AsterStatus st=device_system(a,false,&s);if(st!=ASTER_OK)return st;
    DeviceProvider *p=s?lookup(s,name):NULL;if(!p)return ASTER_NOT_FOUND;
    if(s->stats.handles>=s->limits.handles)return ASTER_LIMIT;
    AsterDevice *d=aster_allocate(a,sizeof(*d));if(!d)return ASTER_NOMEM;
    *d=(AsterDevice){.system=s,.provider=p,.kind=p->info.kind};
    device_enter(s);st=p->ops.open(p->context,a,&d->handle);device_leave(s);
    if(st==ASTER_OK && a->closed){device_enter(s);p->ops.close(p->context,d->handle);device_leave(s);st=ASTER_CLOSED;}
    if(st!=ASTER_OK){aster_free(a,d);return st;}
    d->next=s->handles;s->handles=d;++s->stats.handles;*out=d;return ASTER_OK;
}
AsterStatus aster_device_close(AsterDevice *d)
{
    if(!d)return ASTER_OK;
    DeviceSystem *s=d->system;if(s->provider_depth)return ASTER_BUSY;
    detach(d);AsterDevice **slot=&s->handles;while(*slot!=d)slot=&(*slot)->next;
    *slot=d->next;--s->stats.handles;aster_free(s->owner,d);return ASTER_OK;
}
bool device_event(AsterDeviceKind kind,AsterDeviceEventType type)
{
    if(type==ASTER_DEVICE_STATE_CHANGED)return true;
    if((unsigned)type>=ASTER_DEVICE_EXTENSION)return true;
    (void)kind;
    switch (type) {
#include "device_events.inc"
    default: return false;
    }
}
AsterDeviceStats aster_device_stats(const Aster *a)
{ return a && a->devices?((DeviceSystem *)a->devices)->stats:(AsterDeviceStats){0}; }
