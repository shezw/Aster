/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/device.h"
#include "test_memory.h"
#include <math.h>
#include <stddef.h>
typedef struct {Aster *owner;uint64_t id,timeout;size_t calls,closed,destroyed;AsterStatus error;bool oversized;} Driver;
static AsterDeviceFields one(const AsterDeviceField *v){return (AsterDeviceFields){v,1,sizeof(*v)};}
static AsterStatus opened(void *ctx,Aster *a,void **out){Driver *d=ctx;d->owner=a;*out=d;return ASTER_OK;}
static void closed(void *ctx,void *handle){CHECK(ctx==handle);++((Driver *)ctx)->closed;}
static void destroyed(void *ctx){++((Driver *)ctx)->destroyed;}
static AsterStatus write_sync(void *ctx,void *handle,const void *bytes,size_t length,uint64_t timeout,size_t *written)
{
    Driver *d=ctx;CHECK(ctx==handle);++d->calls;d->timeout=timeout;
    CHECK(aster_pump(d->owner,1,NULL)==ASTER_BUSY);CHECK(aster_device_unregister(d->owner,"uart.main")==ASTER_BUSY);
    if(d->error)return d->error;
    CHECK(length==3 && !memcmp(bytes,"abc",3));*written=length;
    if(d->oversized){*written=length+1;return ASTER_OK;}
    uint8_t up=1;AsterDeviceField value={1,ASTER_DEVICE_BOOL,9,"connected",1,&up};
    return aster_device_publish(d->owner,d->id,one(&value));
}
static const AsterDeviceOps ops={.abi_major=ASTER_DEVICE_ABI_MAJOR,.struct_size=sizeof(AsterDeviceOps),
    .open=opened,.close=closed,.destroy=destroyed,.uart_write_sync=write_sync};
typedef struct {Driver *driver;AsterDevice *handle;size_t calls;bool publish,close;} Watch;
static void changed(Aster *a,const AsterDeviceEvent *event,void *ctx)
{
    Watch *w=ctx;CHECK(event->type==ASTER_DEVICE_STATE_CHANGED && !event->length);++w->calls;
    AsterDeviceState state;OK(aster_device_state(w->handle,&state));CHECK(state.count==1);
    if(w->publish){w->publish=false;double n=-31;AsterDeviceField p={4,ASTER_DEVICE_NUMBER,4,"rssi",8,&n};
        OK(aster_device_publish(a,w->driver->id,one(&p)));}
    if(w->close){OK(aster_device_close(w->handle));w->handle=NULL;}
}
static void never(Aster *a,const AsterDeviceResult *r,void *ctx){(void)a;(void)r;(void)ctx;CHECK(false);}
static void lifecycle(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);Driver d={0};char driver[]="board.vendor.uart";
    AsterDeviceField identity[]={
        {ASTER_DEVICE_ID,ASTER_DEVICE_STRING,2,"id",12,"board.uart.0"},
        {ASTER_DEVICE_DRIVER,ASTER_DEVICE_STRING,6,"driver",sizeof(driver)-1,driver}};
    uint8_t up=0;AsterDeviceField initial={1,ASTER_DEVICE_BOOL,9,"connected",1,&up};
    AsterDeviceDescriptor desc=ASTER_DEVICE_DESCRIPTOR_INIT;
    desc.name="uart.main";desc.name_len=9;desc.kind=ASTER_DEVICE_UART;desc.ops=&ops;desc.context=&d;
    desc.information=ASTER_DEVICE_FIELDS(identity);desc.initial_state=one(&initial);desc.state_capacity=2;desc.state_bytes=128;
    OK(aster_device_register_driver(a,&desc,&d.id));uint64_t first=d.id;
    AsterDeviceInfo info;OK(aster_device_info(a,0,&info));
    CHECK(info.registration_id==first && info.sync_methods==(1u<<ASTER_METHOD_UART_WRITE) && !info.async_methods && info.count==2);
    driver[0]='X';up=1;AsterDevice *h;OK(aster_device_open(a,"uart.main",&h));OK(aster_device_get_info(h,&info));
    CHECK(!memcmp(info.fields[1].data,"board.vendor.uart",sizeof(driver)-1));
    AsterDeviceState state;OK(aster_device_state(h,&state));CHECK(!*(const uint8_t *)state.fields[0].data && state.revision==1);
    desc.name="uart.other";desc.name_len=10;uint64_t duplicate=99;CHECK(aster_device_register_driver(a,&desc,&duplicate)==ASTER_BUSY && !duplicate);
    desc.name="uart.main";desc.name_len=9;
    Watch watch={.driver=&d,.handle=h};uint64_t subscription;
    OK(aster_device_subscribe(h,ASTER_DEVICE_STATE_CHANGED,0,1,changed,&watch,&subscription));
    uint64_t request;CHECK(aster_uart_write(h,"abc",3,0,never,NULL,&request)==ASTER_UNSUPPORTED && !request);
    size_t written;size_t allocations=m.calls;m.fail_at=allocations+1;
    OK(aster_uart_write_sync(h,"abc",3,0,&written));CHECK(written==3 && d.calls==1 && !watch.calls && d.timeout==UINT64_C(5000000000));
    for(size_t n=0;n<1000;++n)OK(aster_device_publish(a,first,one(&initial)));
    CHECK(aster_device_stats(a).queued_events==1 && !aster_device_stats(a).requests && m.calls==allocations);
    watch.publish=true;OK(aster_pump(a,100,NULL));CHECK(watch.calls==2 && m.calls==allocations);m.fail_at=0;
    OK(aster_device_state(h,&state));double number;memcpy(&number,state.fields[0].data,8);CHECK(state.revision==1003 && number==-31);
    uint64_t revision=state.revision;AsterDeviceField invalid[2]={initial,initial};
    CHECK(aster_device_publish(a,first,ASTER_DEVICE_FIELDS(invalid))==ASTER_INVALID);
    number=NAN;invalid[0].type_e=ASTER_DEVICE_NUMBER;invalid[0].data=&number;invalid[0].data_len=8;
    CHECK(aster_device_publish(a,first,one(invalid))==ASTER_INVALID);
    CHECK(aster_device_publish(a,first,(AsterDeviceFields){NULL,3,sizeof(AsterDeviceField)})==ASTER_LIMIT);
    OK(aster_device_state(h,&state));memcpy(&number,state.fields[0].data,8);CHECK(state.revision==revision && number==-31);
    /* Republish a borrowed current snapshot without invalidating its source. */
    OK(aster_device_publish(a,first,(AsterDeviceFields){state.fields,(uint32_t)state.count,sizeof(AsterDeviceField)}));
    d.error=ASTER_TIMEOUT;CHECK(aster_uart_write_sync(h,"abc",3,23,&written)==ASTER_TIMEOUT && !written && d.timeout==23);d.error=ASTER_OK;
    d.oversized=true;CHECK(aster_uart_write_sync(h,"abc",3,0,&written)==ASTER_LIMIT && !written);d.oversized=false;
    CHECK(aster_device_emit(a,subscription,0,NULL,0)==ASTER_UNSUPPORTED);
    OK(aster_device_unregister(a,"uart.main"));CHECK(d.destroyed==1 && d.closed==1 && !aster_device_stats(a).queued_events);
    CHECK(aster_device_state(h,&state)==ASTER_CLOSED && aster_uart_write_sync(h,"abc",3,0,&written)==ASTER_CLOSED);
    OK(aster_device_register_driver(a,&desc,&d.id));CHECK(d.id!=first);
    CHECK(aster_device_publish(a,first,one(&initial))==ASTER_NOT_FOUND);
    OK(aster_device_close(h));OK(aster_device_open(a,"uart.main",&h));watch.handle=h;watch.close=true;
    OK(aster_device_subscribe(h,ASTER_DEVICE_STATE_CHANGED,0,1,changed,&watch,&subscription));
    OK(aster_device_publish(a,d.id,one(&initial)));OK(aster_pump(a,100,NULL));CHECK(!watch.handle);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks && d.destroyed==2 && d.closed==2);
}
static void extensions(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);Driver d={0};AsterDeviceOps future=ops;
    struct Entry {AsterDeviceField field;uint64_t future;} records[2]={
        {{100,999,5,"write",3,"abc"},0},{{101,ASTER_DEVICE_STRING,9,"__proto__",4,"safe"},0}};
    AsterDeviceDescriptor desc=ASTER_DEVICE_DESCRIPTOR_INIT;
    desc.name="uart.main";desc.name_len=9;desc.kind=ASTER_DEVICE_UART;desc.ops=&future;desc.context=&d;
    desc.information=(AsterDeviceFields){records,2,sizeof(records[0])};
    future.struct_size=offsetof(AsterDeviceOps,uart_write_sync); /* Older table lacks this method. */
    OK(aster_device_register_driver(a,&desc,&d.id));AsterDeviceInfo info;OK(aster_device_info(a,0,&info));
    CHECK(!info.sync_methods && !info.async_methods && info.count==2 && info.fields[0].type_e==999);
    OK(aster_device_unregister(a,desc.name));future=ops;future.abi_major++;CHECK(aster_device_register(a,&desc)==ASTER_INVALID);
    future=ops;desc.struct_size=sizeof(desc)-1;CHECK(aster_device_register(a,&desc)==ASTER_INVALID);desc.struct_size=sizeof(desc);
    records[1].field.id_e=100;CHECK(aster_device_register(a,&desc)==ASTER_INVALID);records[1].field.id_e=101;
    records[1].field.name="write";records[1].field.name_len=5;CHECK(aster_device_register(a,&desc)==ASTER_INVALID);
    records[1].field.name="bad\xff";records[1].field.name_len=4;CHECK(aster_device_register(a,&desc)==ASTER_INVALID);
    records[1].field.name="x";records[1].field.name_len=UINT32_MAX;CHECK(aster_device_register(a,&desc)==ASTER_LIMIT);
    records[1].field.name="valid";records[1].field.name_len=5;records[1].field.data=NULL;CHECK(aster_device_register(a,&desc)==ASTER_INVALID);
    CHECK(d.destroyed==1);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
}
static void failures(void)
{
    size_t required=0;
    for(size_t n=0;!n || n<=required;++n){
        TestMemory m={0};Aster *a=test_instance(&m);Driver d={0};
        AsterDeviceField field={ASTER_DEVICE_ID,ASTER_DEVICE_STRING,2,"id",6,"uart.0"};
        AsterDeviceDescriptor desc=ASTER_DEVICE_DESCRIPTOR_INIT;
        desc.name="uart.main";desc.name_len=9;desc.kind=ASTER_DEVICE_UART;desc.ops=&ops;desc.context=&d;
        desc.information=one(&field);desc.state_capacity=16;desc.state_bytes=512;
        size_t start=m.calls;if(n)m.fail_at=start+n;AsterStatus st=aster_device_register_driver(a,&desc,&d.id);
        CHECK(st==ASTER_OK || st==ASTER_NOMEM);if(!n)required=m.calls-start;
        if(st!=ASTER_OK)CHECK(!d.destroyed && !aster_device_stats(a).devices);
        m.fail_at=0;OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
    }printf("registration OOM positions: %zu\n",required);
}
int main(void)
{
    for(unsigned i=0;i<100;++i)lifecycle();extensions();failures();
    puts("device v3: typed sync I/O, extensible fields, old operation table, unknown records, ownership, generations, 1000 allocation-free coalesced publications, atomic failures; 100 lifecycles passed");return 0;
}
