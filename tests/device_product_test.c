/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/device.h"
#include "aster/device_config.h"
#include "test_memory.h"

static AsterStatus open_session(void *ctx,Aster *owner,void **handle)
{
    (void)owner;
    *handle=ctx;
    return ASTER_OK;
}
static void close_session(void *ctx,void *handle)
{
    CHECK(ctx==handle);
}

#if DEVICE_I2C_TRANSFER_ENABLE
typedef struct {
    uint64_t request;
    const uint8_t *tx;
    size_t calls;
    AsterStatus status;
} Bus;
static AsterStatus transfer(void *ctx,void *h,uint64_t id,uint32_t address,
    const void *tx,size_t length,size_t capacity,uint64_t timeout)
{
    Bus *bus=ctx;
    CHECK(ctx==h && address==0x50 && length==1 && capacity==2 && timeout);
    bus->tx=tx;bus->request=id;
    return ASTER_OK;
}
static void cancel(void *ctx,void *h,uint64_t id)
{
    Bus *bus=ctx;
    CHECK(ctx==h && bus->request==id);
    bus->tx=NULL;
}
static void completed(Aster *a,const AsterDeviceResult *result,void *ctx)
{
    Bus *bus=ctx;
    (void)a;
    ++bus->calls;
    bus->status=result->status;
    if (result->status==ASTER_OK) {
        CHECK(result->length==2 && !memcmp(result->data,"ok",2));
    }
}
static void check_transfer(Aster *a)
{
    Bus bus={0};
    AsterDeviceOps ops=ASTER_DEVICE_OPS_INIT;
    ops.open=open_session;ops.close=close_session;ops.cancel=cancel;
    ops.extra.i2c.transfer=transfer;
    AsterDeviceDescriptor desc=ASTER_DEVICE_DESCRIPTOR_INIT;
    desc.name="wire";desc.name_len=4;desc.kind=ASTER_DEVICE_I2C;desc.ops=&ops;desc.context=&bus;
    OK(aster_device_register(a,&desc));
    AsterDevice *dev; OK(aster_device_open(a,"wire",&dev));
    uint8_t reg=12,output[2];size_t received=99;uint64_t id;
    CHECK(aster_i2c_transfer_sync(dev,0x50,&reg,1,output,2,0,&received)==ASTER_UNSUPPORTED && !received);
    CHECK(aster_i2c_transfer(dev,1024,&reg,1,2,0,completed,&bus,&id)==ASTER_INVALID);
    OK(aster_i2c_transfer(dev,0x50,&reg,1,2,0,completed,&bus,&id));
    reg=0;CHECK(*bus.tx==12 && bus.request==id);
    OK(aster_device_complete(a,id,ASTER_OK,0,"ok",2));
    CHECK(!bus.calls);OK(aster_pump(a,16,NULL));CHECK(bus.calls==1 && bus.status==ASTER_OK);
    OK(aster_i2c_transfer(dev,0x50,&reg,1,2,0,completed,&bus,&id));
    OK(aster_device_complete(a,id,ASTER_OK,0,"x",1));
    OK(aster_pump(a,16,NULL));CHECK(bus.calls==2 && bus.status==ASTER_IO);
    OK(aster_i2c_transfer(dev,0x50,&reg,1,2,0,completed,&bus,&id));
    OK(aster_device_unregister(a,"wire"));CHECK(!bus.tx);
    OK(aster_pump(a,16,NULL));CHECK(bus.calls==3 && bus.status==ASTER_CLOSED);
    OK(aster_device_close(dev));
}
#endif

#if DEVICE_KV_SET_ENABLE
static AsterStatus save(void *ctx, void *h, const void *key, size_t key_length,
                        const void *value, size_t value_length, uint64_t timeout_ns)
{
    size_t *calls=ctx;
    CHECK(ctx==h && timeout_ns && key_length==3 && !memcmp(key,"key",3));
    CHECK(value_length==0 || (value_length==2 && !memcmp(value,"ok",2)));
    ++*calls;
    return ASTER_OK;
}

static void check_key_value(Aster *a)
{
    size_t calls=0;
    AsterDeviceOps ops=ASTER_DEVICE_OPS_INIT;
    ops.open=open_session;ops.close=close_session;ops.extra.kv.set_sync=save;
    AsterDeviceDescriptor desc=ASTER_DEVICE_DESCRIPTOR_INIT;
    desc.name="nvs";desc.name_len=3;desc.kind=ASTER_DEVICE_KV;desc.ops=&ops;desc.context=&calls;
    OK(aster_device_register(a,&desc));
    AsterDevice *device;OK(aster_device_open(a,"nvs",&device));
    OK(aster_kv_set_sync(device,"key",3,"ok",2,0));
    OK(aster_kv_set_sync(device,"key",3,NULL,0,0));
    CHECK(aster_kv_set_sync(device,"\xff",1,NULL,0,0)==ASTER_INVALID && calls==2);
    CHECK(aster_kv_set_sync(device,"key",3,"x",SIZE_MAX,0)==ASTER_LIMIT && calls==2);
    OK(aster_device_close(device));OK(aster_device_unregister(a,"nvs"));
}
#endif

int main(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory);
    AsterDeviceOps ops=ASTER_DEVICE_OPS_INIT;
    ops.open=open_session; ops.close=close_session;
    AsterDeviceDescriptor desc=ASTER_DEVICE_DESCRIPTOR_INIT;
    desc.name="profile";desc.name_len=7;desc.ops=&ops;
    for(uint32_t kind=ASTER_DEVICE_GPIO;kind<=ASTER_DEVICE_POWER;++kind){
        desc.kind=kind;
        AsterStatus st=aster_device_register(a,&desc);
        if(aster_device_kind_compiled(kind)){
            CHECK(st==ASTER_OK);OK(aster_device_unregister(a,"profile"));
        } else CHECK(st==ASTER_UNSUPPORTED);
    }
#if DEVICE_I2C_TRANSFER_ENABLE
    check_transfer(a);
#endif
#if DEVICE_KV_SET_ENABLE
    check_key_value(a);
#endif
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    return 0;
}
