/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "device_internal.h"
#include "internal.h"
#include "test_memory.h"
static uint64_t now;
static uint64_t clock_now(void *context){(void)context;return now;}
typedef struct {
    Aster *owner;size_t opened,closed,cancelled,destroyed,watches,unwatches;
    uint64_t last_id;const AsterDeviceCall *last_call;AsterDeviceCall saved_call;
    bool immediate,fail_submit,fail_watch,check_reentry;
} Driver;
typedef struct {Driver *driver;} Handle;
static AsterStatus open_device(void *context,Aster *a,void **out)
{
    Driver *d=context;d->owner=a;*out=aster_allocate(a,sizeof(Handle));
    if(!*out)return ASTER_NOMEM;
    *(Handle *)*out=(Handle){d};++d->opened;return ASTER_OK;
}
static AsterStatus submit(void *context,void *opaque,uint64_t id,const void *bytes,size_t length,uint64_t timeout_ns)
{
    AsterDeviceCall input={.operation=ASTER_UART_WRITE,.data=bytes,.length=length,.timeout_ns=timeout_ns};const AsterDeviceCall *call=&input;
    Driver *d=context;CHECK(((Handle *)opaque)->driver==d);d->last_id=id;d->saved_call=*call;d->last_call=&d->saved_call;
    if(d->check_reentry){
        CHECK(aster_pump(d->owner,1,NULL)==ASTER_BUSY);CHECK(aster_destroy(d->owner)==ASTER_BUSY);
        CHECK(aster_device_unregister(d->owner,"uart.a")==ASTER_BUSY);
    }
    if(d->fail_submit)return ASTER_IO;
    if(d->immediate)return aster_device_complete(d->owner,id,ASTER_OK,(uint32_t)call->length,call->data,call->length);
    return ASTER_OK;
}
static void cancel(void *context,void *opaque,uint64_t id)
{ Driver *d=context;CHECK(((Handle *)opaque)->driver==d);++d->cancelled;
  AsterStatus st=aster_device_complete(d->owner,id,ASTER_OK,0,NULL,0);CHECK(st==ASTER_BUSY || st==ASTER_CLOSED); }
static AsterStatus watch(void *context,void *opaque,AsterDeviceEventType type,uint64_t id)
{ (void)opaque;(void)type;(void)id;Driver *d=context;++d->watches;return d->fail_watch?ASTER_IO:ASTER_OK; }
static void unwatch(void *context,void *opaque,uint64_t id)
{ (void)opaque;(void)id;++((Driver *)context)->unwatches; }
static void close_device(void *context,void *opaque)
{Driver *d=context;++d->closed;aster_free(d->owner,opaque);}
static void destroy(void *context){++((Driver *)context)->destroyed;}
static const AsterDeviceOps ops={.abi_major=ASTER_DEVICE_ABI_MAJOR,.struct_size=sizeof(AsterDeviceOps),.open=open_device,.uart_write=submit,.cancel=cancel,.watch=watch,.unwatch=unwatch,.close=close_device,.destroy=destroy};
static void registration(Aster *a,Driver *d,const char *name)
{AsterDeviceDescriptor desc={.name=name,.name_len=(uint32_t)strlen(name),.kind=ASTER_DEVICE_UART,.abi_major=ASTER_DEVICE_ABI_MAJOR,.struct_size=sizeof(AsterDeviceDescriptor),.ops=&ops,.context=d};OK(aster_device_register(a,&desc));}
typedef struct {size_t calls;AsterStatus status;uint32_t value;char bytes[32];size_t length;} Result;
static void completed(Aster *a,const AsterDeviceResult *r,void *context)
{
    (void)a;Result *result=context;++result->calls;result->status=r->status;result->value=r->value;result->length=r->length;
    CHECK(r->length<=sizeof(result->bytes));if(r->length)memcpy(result->bytes,r->data,r->length);
}
static void pump(Aster *a){OK(aster_pump(a,100,NULL));}
static uint64_t call(AsterDevice *d,Result *r)
{
    char input[]="abc";AsterDeviceCall c={.operation=ASTER_UART_WRITE,.data=input,.length=3,.result_capacity=3};
    uint64_t id;OK(aster_device_call(d,&c,completed,r,&id));input[0]='X';return id;
}
typedef struct {size_t calls;AsterDevice *device;uint64_t id,timestamp;bool self_close,self_unsubscribe;char bytes[8];} Events;
static void notified(Aster *a,const AsterDeviceEvent *e,void *context)
{
    Events *v=context;++v->calls;v->timestamp=e->timestamp_ns;CHECK(e->kind==ASTER_DEVICE_UART && e->type==ASTER_UART_DATA);
    CHECK(e->length<=sizeof(v->bytes));if(e->length)memcpy(v->bytes,e->data,e->length);
    if(v->self_unsubscribe)CHECK(aster_device_unsubscribe(a,e->subscription_id));
    if(v->self_close){OK(aster_device_close(v->device));v->device=NULL;}
    /* The callback's borrowed payload remains alive after self-close. */
    if(e->length)CHECK(!memcmp(v->bytes,e->data,e->length));
}
static void lifecycle(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);a->config.platform.now_ns=clock_now;
    Driver one={.check_reentry=true},two={0};registration(a,&one,"uart.a");registration(a,&two,"uart.b");
    size_t base=aster_memory_stats(a).live_bytes;
    AsterDeviceDescriptor duplicate={.name="uart.a",.name_len=6,.kind=ASTER_DEVICE_UART,.abi_major=ASTER_DEVICE_ABI_MAJOR,.struct_size=sizeof(AsterDeviceDescriptor),.ops=&ops,.context=&two};CHECK(aster_device_register(a,&duplicate)==ASTER_BUSY);
    CHECK(!two.destroyed);CHECK(aster_device_stats(a).devices==2);
    AsterDeviceInfo info;OK(aster_device_info(a,0,&info));CHECK(!strcmp(info.name,"uart.b"));
    CHECK(aster_device_info(a,2,&info)==ASTER_NOT_FOUND);
    AsterDevice *d,*other;OK(aster_device_open(a,"uart.a",&d));OK(aster_device_open(a,"uart.b",&other));
    AsterDeviceCall sync={.operation=ASTER_UART_WRITE};AsterDeviceSyncResult sr;
    CHECK(aster_device_call_sync(d,&sync,NULL,&sr)==ASTER_UNSUPPORTED);
    Result r={0},r2={0};uint64_t id=call(d,&r),id2=call(other,&r2);CHECK(id!=id2);
    CHECK(!memcmp(one.last_call->data,"abc",3));CHECK(!r.calls && !r2.calls);
    Events ev={.device=d};OK(aster_device_subscribe(d,ASTER_UART_DATA,8,2,notified,&ev,&ev.id));
    OK(aster_device_emit(a,ev.id,0,"hello",5));OK(aster_device_unregister(a,"uart.a"));
    CHECK(one.cancelled==1 && one.closed==1 && one.destroyed==1 && one.unwatches==1);
    CHECK(aster_device_emit(a,ev.id,0,NULL,0)==ASTER_NOT_FOUND);
    CHECK(aster_device_complete(a,id,ASTER_OK,0,NULL,0)==ASTER_BUSY);
    Result rejected={0};AsterDeviceCall c={.operation=ASTER_UART_WRITE};uint64_t ignored;
    CHECK(aster_device_call(d,&c,completed,&rejected,&ignored)==ASTER_CLOSED);
    Driver replacement={.immediate=true};registration(a,&replacement,"uart.a");
    CHECK(aster_device_call(d,&c,completed,&rejected,&ignored)==ASTER_CLOSED);
    AsterDevice *new_device;OK(aster_device_open(a,"uart.a",&new_device));uint64_t new_id=call(new_device,&rejected);CHECK(new_id!=id);
    OK(aster_device_complete(a,id2,ASTER_OK,3,"two",3));pump(a);
    CHECK(!ev.calls && r.calls==1 && r.status==ASTER_CLOSED && r2.calls==1 && r2.value==3);
    CHECK(rejected.calls==1 && rejected.status==ASTER_OK && !memcmp(rejected.bytes,"abc",3));
    CHECK(aster_device_complete(a,id,ASTER_OK,0,NULL,0)==ASTER_NOT_FOUND);
    OK(aster_device_close(d));OK(aster_device_close(other));OK(aster_device_close(new_device));
    CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    CHECK(two.destroyed==1 && replacement.destroyed==1);
}
static void completions(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);a->config.platform.now_ns=clock_now;Driver d={0};registration(a,&d,"uart.a");
    AsterDevice *h;OK(aster_device_open(a,"uart.a",&h));size_t base=aster_memory_stats(a).live_bytes;
    Result r={0};uint64_t id=call(h,&r);size_t calls=m.calls;m.fail_at=m.calls+1;
    OK(aster_device_complete(a,id,ASTER_OK,1,"abc",3));CHECK(aster_device_complete(a,id,ASTER_OK,1,NULL,0)==ASTER_BUSY);
    CHECK(aster_device_cancel(a,id));pump(a);CHECK(r.calls==1 && r.status==ASTER_CANCELLED && !r.length && m.calls==calls);m.fail_at=0;
    CHECK(!aster_device_cancel(a,id));CHECK(aster_memory_stats(a).live_bytes==base);
    id=call(h,&r);now+=UINT64_C(5000000001);pump(a);CHECK(r.calls==2 && r.status==ASTER_TIMEOUT && d.cancelled==1);
    CHECK(aster_device_complete(a,id,ASTER_OK,0,NULL,0)==ASTER_NOT_FOUND);
    id=call(h,&r);OK(aster_device_complete(a,id,ASTER_OK,1,"toolarge",8));pump(a);CHECK(r.status==ASTER_LIMIT && !r.length);
    id=call(h,&r);OK(aster_device_complete(a,id,ASTER_OK,4,NULL,0));pump(a);CHECK(r.status==ASTER_LIMIT && !r.length);
    d.fail_submit=true;AsterDeviceCall c={.operation=ASTER_UART_WRITE};CHECK(aster_device_call(h,&c,completed,&r,&id)==ASTER_IO);d.fail_submit=false;
    CHECK(aster_memory_stats(a).live_bytes==base);
    c.operation=ASTER_GPIO_WRITE;CHECK(aster_device_call(h,&c,completed,&r,&id)==ASTER_UNSUPPORTED);
    for(size_t i=0;i<100;++i){id=call(h,&r);CHECK(aster_device_cancel(a,id));pump(a);CHECK(aster_memory_stats(a).live_bytes==base);}
    call(h,&r);size_t delivered=r.calls;aster_close(a);CHECK(r.calls==delivered && d.destroyed==1);OK(aster_destroy(a));CHECK(!m.blocks);
}
static void notifications(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);Driver d={0};registration(a,&d,"uart.a");AsterDevice *h;OK(aster_device_open(a,"uart.a",&h));
    Events ev={.device=h};OK(aster_device_subscribe(h,ASTER_UART_DATA,8,2,notified,&ev,&ev.id));
    size_t allocations=m.calls;m.fail_at=allocations+1;
    OK(aster_device_emit(a,ev.id,0,"one",3));OK(aster_device_emit(a,ev.id,0,"two",3));
    CHECK(aster_device_emit(a,ev.id,0,"three",5)==ASTER_LIMIT);CHECK(aster_device_stats(a).rejected_events==1);
    pump(a);CHECK(ev.calls==2 && !memcmp(ev.bytes,"two",3) && m.calls==allocations);m.fail_at=0;
    CHECK(aster_device_stats(a).queued_events==0);
    ev.self_unsubscribe=true;OK(aster_device_emit(a,ev.id,0,"safe",4));OK(aster_device_emit(a,ev.id,0,"drop",4));pump(a);
    CHECK(ev.calls==3 && aster_device_stats(a).queued_events==0 && !aster_device_stats(a).subscriptions);
    ev.self_unsubscribe=false;ev.self_close=true;OK(aster_device_subscribe(h,ASTER_UART_DATA,8,2,notified,&ev,&ev.id));
    OK(aster_device_emit(a,ev.id,0,"safe",4));pump(a);CHECK(!ev.device && !aster_device_stats(a).handles);
    OK(aster_device_open(a,"uart.a",&h));d.fail_watch=true;
    CHECK(aster_device_subscribe(h,ASTER_UART_DATA,8,2,notified,&ev,&ev.id)==ASTER_IO);CHECK(!aster_device_stats(a).subscriptions);
    d.fail_watch=false;OK(aster_device_subscribe(h,ASTER_UART_DATA,8,2,notified,&ev,&ev.id));
    OK(aster_device_emit(a,ev.id,0,"drop",4));aster_close(a);OK(aster_destroy(a));CHECK(!m.blocks);
}
static void records(void)
{
    AsterDeviceEvent original={.subscription_id=999,.timestamp_ns=123456789,.kind=ASTER_DEVICE_UART,
        .type=ASTER_UART_DATA,.value=7,.data="abc",.length=3},decoded;
    unsigned char bytes[64];size_t length=0;
    CHECK(aster_device_event_encode(&original,NULL,0,&length)==ASTER_LIMIT && length==39);
    OK(aster_device_event_encode(&original,bytes,sizeof(bytes),&length));
    CHECK(!memcmp(bytes,"ADE1",4) && bytes[4]==2 && bytes[12]==7);
    OK(aster_device_event_decode(bytes,length,&decoded));
    CHECK(decoded.subscription_id==999 && decoded.timestamp_ns==123456789 && decoded.length==3 && !memcmp(decoded.data,"abc",3));
    CHECK(aster_device_event_decode(bytes,length-1,&decoded)==ASTER_CORRUPT);
    bytes[0]='X';CHECK(aster_device_event_decode(bytes,length,&decoded)==ASTER_CORRUPT);bytes[0]='A';
    OK(aster_device_event_decode(bytes,length,&decoded));
    TestMemory m={0};Aster *a=test_instance(&m);Driver d={0};registration(a,&d,"uart.a");AsterDevice *h;OK(aster_device_open(a,"uart.a",&h));
    Events event={0};OK(aster_device_subscribe(h,ASTER_UART_DATA,8,2,notified,&event,&event.id));
    size_t allocations=m.calls;m.fail_at=allocations+1;
    OK(aster_device_replay(a,event.id,&decoded));pump(a);CHECK(event.calls==1 && event.timestamp==original.timestamp_ns && !memcmp(event.bytes,"abc",3) && m.calls==allocations);
    decoded.kind=ASTER_DEVICE_GPIO;CHECK(aster_device_replay(a,event.id,&decoded)==ASTER_INVALID);
    CHECK(aster_device_replay(a,999,&original)==ASTER_NOT_FOUND);m.fail_at=0;
    OK(aster_destroy(a));CHECK(!m.blocks);
}
static void failures(void)
{
    for(size_t offset=1;offset<=12;++offset){
        TestMemory m={0};Aster *a=test_instance(&m);Driver d={0};m.fail_at=m.calls+offset;
        AsterDeviceDescriptor desc={.name="uart.a",.name_len=6,.kind=ASTER_DEVICE_UART,.abi_major=ASTER_DEVICE_ABI_MAJOR,.struct_size=sizeof(AsterDeviceDescriptor),.ops=&ops,.context=&d};
        AsterStatus registered=aster_device_register(a,&desc);AsterDevice *h=NULL;
        if(registered==ASTER_OK){
            AsterStatus st=aster_device_open(a,"uart.a",&h);CHECK(st==ASTER_OK || st==ASTER_NOMEM);
            if(st==ASTER_OK){Result r={0};uint64_t id;AsterDeviceCall c={.operation=ASTER_UART_WRITE};
                st=aster_device_call(h,&c,completed,&r,&id);CHECK(st==ASTER_OK || st==ASTER_NOMEM);
                Events ev={0};st=aster_device_subscribe(h,ASTER_UART_DATA,8,2,notified,&ev,&id);CHECK(st==ASTER_OK || st==ASTER_NOMEM);
                OK(aster_device_unregister(a,"uart.a"));OK(aster_device_close(h));pump(a);
            }
        }else CHECK(registered==ASTER_NOMEM);
        OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);CHECK(d.destroyed==(registered==ASTER_OK));
    }
    TestMemory m={0};Aster *a=test_instance(&m);AsterDeviceLimits l;aster_device_limits_init(&l);l.devices=l.handles=l.requests=l.subscriptions=l.event_slots=1;l.payload_bytes=3;OK(aster_device_configure(a,&l));
    Driver d={0};registration(a,&d,"uart.a");AsterDeviceDescriptor desc={.name="uart.b",.name_len=6,.kind=ASTER_DEVICE_UART,.abi_major=ASTER_DEVICE_ABI_MAJOR,.struct_size=sizeof(AsterDeviceDescriptor),.ops=&ops,.context=&d};CHECK(aster_device_register(a,&desc)==ASTER_LIMIT);
    AsterDevice *h,*extra;OK(aster_device_open(a,"uart.a",&h));CHECK(aster_device_open(a,"uart.a",&extra)==ASTER_LIMIT);
    Result r={0};uint64_t id=call(h,&r),other;AsterDeviceCall c={.operation=ASTER_UART_WRITE};CHECK(aster_device_call(h,&c,completed,&r,&other)==ASTER_LIMIT);
    CHECK(aster_device_cancel(a,id));pump(a);Events ev={0};CHECK(aster_device_subscribe(h,ASTER_UART_DATA,4,1,notified,&ev,&other)==ASTER_LIMIT);
    OK(aster_device_subscribe(h,ASTER_UART_DATA,3,1,notified,&ev,&other));CHECK(aster_device_emit(a,other,0,"long",4)==ASTER_LIMIT);
    OK(aster_destroy(a));CHECK(!m.blocks);
    a=test_instance(&m);a->config.policy.devices=false;CHECK(aster_device_register(a,&desc)==ASTER_DENIED);OK(aster_destroy(a));CHECK(!m.blocks);
}
int main(void)
{
    CHECK(aster_device_compiled() && (aster_network_compiled()==(NET_ENABLE!=0)));
    for(unsigned i=0;i<100;++i)lifecycle();
    completions();notifications();records();failures();
    puts("device: multi-registration, hot removal, cancellation, timeout, backpressure, reentrancy, OOM and 100 lifecycles passed");return 0;
}
