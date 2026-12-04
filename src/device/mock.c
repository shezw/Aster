/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/device_mock.h"
#include <string.h>
#include "aster/device_config.h"
typedef struct MockWatch MockWatch;
typedef struct MockRequest MockRequest;
typedef struct {
    Aster *owner;AsterDeviceKind kind;uint64_t latency, registration;
    uint32_t settings[32],frequencies[32],frequency,mode,signals,sleep_ms;
    uint8_t cursor,bytes[256];size_t used;bool running;
    uint32_t pins;unsigned char gatt[128];size_t gatt_size;
} MockDevice;
typedef struct {MockDevice *device;MockWatch *watches;MockRequest *requests;bool connected,paired,mute_notifications;} MockHandle;
struct MockWatch {MockWatch *next;uint64_t id;AsterDeviceEventType type;};
struct MockRequest {MockRequest *next;MockHandle *handle;uint64_t id,timer;AsterDeviceCall call;};
#if DEVICE_BLE_CONNECT_ENABLE
static const unsigned char peer[]={0xc0,0x00,0x00,0x00,0x00,0x01};
#endif
static AsterStatus opened(void *context,Aster *a,void **out)
{
    MockHandle *h=aster_allocate(a,sizeof(*h));if(!h)return ASTER_NOMEM;
    *h=(MockHandle){.device=context};*out=h;return ASTER_OK;
}
static AsterStatus emit(MockHandle *h,AsterDeviceEventType type,uint32_t value,const void *data,size_t length)
{
    AsterStatus result=ASTER_OK;
    for(MockWatch *w=h->watches;w;w=w->next)if(w->type==type){
        AsterStatus st=aster_device_emit(h->device->owner,w->id,value,data,length);
        if(result==ASTER_OK)result=st;
    }
    return result;
}
static void unlink_request(MockRequest *r)
{MockRequest **p=&r->handle->requests;while(*p!=r)p=&(*p)->next;*p=r->next;}
#if DEVICE_WLAN_ENABLE
static AsterStatus wlan_snapshot(MockDevice *d,const char *link,const char *ssid,size_t ssid_size)
{
    bool connected=strcmp(link,"disconnected")!=0;
    uint8_t up=connected;double rssi=connected?-42:0;
    const char *ip=connected?"192.0.2.2":"";
    AsterDeviceField state[]={
        {1,ASTER_DEVICE_BOOL,9,"connected",1,&up},
        {2,ASTER_DEVICE_STRING,4,"link",(uint32_t)strlen(link),link},
        {3,ASTER_DEVICE_STRING,4,"ssid",(uint32_t)ssid_size,ssid},
        {4,ASTER_DEVICE_NUMBER,4,"rssi",8,&rssi},
        {5,ASTER_DEVICE_STRING,4,"ipv4",(uint32_t)strlen(ip),ip},
        {6,ASTER_DEVICE_STRING,3,"mac",17,"02:00:00:00:00:01"}
    };
    return aster_device_publish(d->owner,d->registration,ASTER_DEVICE_FIELDS(state));
}
static AsterStatus wlan_state(MockDevice *d,bool connected)
{
    return wlan_snapshot(d,connected?"connected":"disconnected",connected?"AsterLab":"",connected?8:0);
}
#endif
static AsterStatus execute(MockHandle *h,const AsterDeviceCall *c,void *output,AsterDeviceSyncResult *result)
{
    MockDevice *d=h->device;
    AsterStatus st=ASTER_OK;uint32_t value=0;const void *data=NULL;size_t length=0;
    (void)d;(void)emit;
    switch(c->operation){
#if DEVICE_GPIO_READ_ENABLE
    case ASTER_GPIO_READ:
        if(c->selector>=32)st=ASTER_INVALID;else value=(d->pins>>c->selector)&1u;
        break;
#endif
#if DEVICE_GPIO_WRITE_ENABLE
    case ASTER_GPIO_WRITE:
        if(c->selector>=32 || c->value>1)st=ASTER_INVALID;
        else{d->pins=(d->pins&~(1u<<c->selector))|(c->value<<c->selector);value=c->value;
            unsigned char pin=(unsigned char)c->selector;st=emit(h,ASTER_GPIO_CHANGED,value,&pin,1);}
        break;
#endif
#if DEVICE_UART_WRITE_ENABLE
    case ASTER_UART_WRITE:
#if DEVICE_UART_READ_ENABLE
        {
            /* The loopback RX FIFO can overrun independently of transmitted bytes. */
            size_t free_bytes=sizeof(d->bytes)-d->used;
            size_t received=c->length<free_bytes?c->length:free_bytes;
            if(received)memcpy(d->bytes+d->used,c->data,received);
            d->used+=received;
#if DEVICE_UART_EVENT_ERROR_ENABLE
            if(received<c->length)
                st=emit(h,ASTER_UART_ERROR,(uint32_t)(c->length-received),NULL,0);
#endif
        }
#endif
        value=(uint32_t)c->length;
        {
            AsterStatus delivery=emit(h,ASTER_UART_DATA,value,c->data,c->length);
            if(st==ASTER_OK)st=delivery;
        }
        break;
#endif
#if DEVICE_BLE_SCAN_ENABLE
    case ASTER_BLE_SCAN:{
        /* address[6], address type, signed RSSI, then BLE advertising data. */
        const unsigned char advertisement[]={0xc0,0,0,0,0,1,0,214,2,1,6,10,9,'A','s','t','e','r','M','o','c','k'};
        st=emit(h,ASTER_BLE_ADVERTISEMENT,1,advertisement,sizeof(advertisement));value=1;break;}
#endif
#if DEVICE_BLE_CONNECT_ENABLE
    case ASTER_BLE_CONNECT:
        if(c->selector || c->length!=sizeof(peer) || memcmp(c->data,peer,sizeof(peer)))st=ASTER_NOT_FOUND;
        else{h->connected=true;value=1;}break;
#endif
#if DEVICE_BLE_DISCONNECT_ENABLE
    case ASTER_BLE_DISCONNECT:
        h->connected=false;st=emit(h,ASTER_BLE_DISCONNECTED,0,NULL,0);break;
#endif
#if DEVICE_BLE_READ_CHARACTERISTIC_ENABLE || DEVICE_BLE_WRITE_CHARACTERISTIC_ENABLE
    case ASTER_BLE_GATT_READ:
    case ASTER_BLE_GATT_WRITE:
        if(!h->connected)st=ASTER_CLOSED;
        else if(c->selector!=0x25)st=ASTER_NOT_FOUND;
        else if(c->operation==ASTER_BLE_GATT_READ){data=d->gatt;length=d->gatt_size;value=c->selector;}
        else if(c->length>sizeof(d->gatt))st=ASTER_LIMIT;
        else{if(c->length)memcpy(d->gatt,c->data,c->length);d->gatt_size=c->length;value=c->selector;
            if(!h->mute_notifications)st=emit(h,ASTER_BLE_NOTIFICATION,value,d->gatt,d->gatt_size);}
        break;
#endif
#if DEVICE_WLAN_CONNECT_ENABLE
    case ASTER_WLAN_CONNECT:
        if(c->length!=8 || memcmp(c->data,"AsterLab",8))st=ASTER_NOT_FOUND;
        else st=wlan_state(d,true);break;
#endif
#if DEVICE_WLAN_DISCONNECT_ENABLE
    case ASTER_WLAN_DISCONNECT:st=wlan_state(d,false);break;
#endif
#include "mock_peripherals.inc"
    default:st=ASTER_UNSUPPORTED;break;
    }
    if(length>c->result_capacity)return ASTER_LIMIT;
    if(length)memcpy(output,data,length);
    *result=(AsterDeviceSyncResult){value,length};return st;
}
static void perform(Aster *a,void *context)
{
    MockRequest *r=context;unlink_request(r);
    size_t capacity=r->call.result_capacity;
    void *out=capacity?aster_allocate(a,capacity):NULL;
    AsterDeviceSyncResult result={0};
    AsterStatus st=capacity && !out?ASTER_NOMEM:execute(r->handle,&r->call,out,&result);
    (void)aster_device_complete(a,r->id,st,result.value,out,result.length);
    aster_free(a,out);aster_free(a,r);
}
static AsterStatus submitted(void *context,void *opaque,uint64_t id,const AsterDeviceCall *call)
{
    MockDevice *d=context;MockHandle *h=opaque;
    MockRequest *r=aster_allocate(d->owner,sizeof(*r));if(!r)return ASTER_NOMEM;
    *r=(MockRequest){.handle=h,.id=id,.call=*call};
    AsterStatus st=aster_timer_start(d->owner,d->latency,0,perform,r,&r->timer);
    if(st!=ASTER_OK){aster_free(d->owner,r);return st;}
    r->next=h->requests;h->requests=r;return ASTER_OK;
}
static void cancelled(void *context,void *opaque,uint64_t id)
{
    MockDevice *d=context;MockHandle *h=opaque;
    for(MockRequest *r=h->requests;r;r=r->next)if(r->id==id){
        aster_timer_cancel(d->owner,r->timer);unlink_request(r);aster_free(d->owner,r);return;
    }
}
static AsterStatus watched(void *context,void *opaque,AsterDeviceEventType type,uint64_t id)
{
    MockDevice *d=context;MockHandle *h=opaque;MockWatch *w=aster_allocate(d->owner,sizeof(*w));if(!w)return ASTER_NOMEM;
    *w=(MockWatch){h->watches,id,type};h->watches=w;return ASTER_OK;
}
static void unwatched(void *context,void *opaque,uint64_t id)
{
    MockDevice *d=context;MockHandle *h=opaque;MockWatch **p=&h->watches;
    while(*p && (*p)->id!=id)p=&(*p)->next;
    if(*p){MockWatch *w=*p;*p=w->next;aster_free(d->owner,w);}
}
static void closed(void *context,void *opaque)
{
    MockDevice *d=context;MockHandle *h=opaque;
    while(h->requests)cancelled(context,h,h->requests->id);
    while(h->watches)unwatched(context,h,h->watches->id);
    aster_free(d->owner,h);
}
static void destroyed(void *context)
{MockDevice *d=context;aster_free(d->owner,d);}
#include "device_mock_callbacks.inc"
AsterStatus aster_device_mock_register(Aster *a,const char *name,AsterDeviceKind kind,uint64_t latency)
{
    if(!a || !name || kind>=ASTER_DEVICE_CUSTOM)return ASTER_INVALID;
    if(!aster_device_kind_compiled(kind))return ASTER_UNSUPPORTED;
    (void)submitted;
    MockDevice *d=aster_allocate(a,sizeof(*d));if(!d)return ASTER_NOMEM;
    *d=(MockDevice){.owner=a,.kind=kind,.latency=latency,.gatt={50},.gatt_size=1};
    AsterDeviceOps ops=ASTER_DEVICE_OPS_INIT;
    ops.open=opened;ops.cancel=cancelled;ops.watch=watched;ops.unwatch=unwatched;ops.close=closed;ops.destroy=destroyed;
#include "device_mock_install.inc"
    AsterDeviceField information[8]={
        {ASTER_DEVICE_DRIVER,ASTER_DEVICE_STRING,6,"driver",10,"aster.mock"},
        {ASTER_DEVICE_VENDOR,ASTER_DEVICE_STRING,6,"vendor",5,"Aster"},
        {ASTER_DEVICE_MODEL,ASTER_DEVICE_STRING,5,"model",23,"deterministic simulator"},
        {ASTER_DEVICE_VERSION,ASTER_DEVICE_STRING,7,"version",1,"3"}
    };
    AsterDeviceDescriptor desc=ASTER_DEVICE_DESCRIPTOR_INIT;
    desc.name=name;desc.name_len=name?(uint32_t)strlen(name):0;desc.kind=kind;desc.ops=&ops;desc.context=d;
    size_t fields=4;
    const uint32_t block_size=16, block_count=sizeof(d->bytes)/16, channels=32;
    if(kind==ASTER_DEVICE_BLOCK) {
        information[fields++]=(AsterDeviceField){0x10000,ASTER_DEVICE_U32,9,"blockSize",4,&block_size};
        information[fields++]=(AsterDeviceField){0x10001,ASTER_DEVICE_U32,10,"blockCount",4,&block_count};
    }
    if(kind==ASTER_DEVICE_SENSOR || kind==ASTER_DEVICE_ADC || kind==ASTER_DEVICE_DAC ||
       kind==ASTER_DEVICE_PWM || kind==ASTER_DEVICE_POWER) {
        information[fields++]=(AsterDeviceField){0x10002,ASTER_DEVICE_U32,8,"channels",4,&channels};
    }
    if(kind==ASTER_DEVICE_SENSOR || kind==ASTER_DEVICE_ADC) {
        information[fields++]=(AsterDeviceField){0x10003,ASTER_DEVICE_STRING,8,"encoding",5,"u16le"};
        information[fields++]=(AsterDeviceField){0x10004,ASTER_DEVICE_STRING,4,"unit",3,"raw"};
    }
    desc.information=(AsterDeviceFields){information,(uint32_t)fields,sizeof(*information)};
    if(kind==ASTER_DEVICE_WLAN){desc.state_capacity=6;desc.state_bytes=256;}
    AsterStatus st=aster_device_register_driver(a,&desc,&d->registration);
#if DEVICE_WLAN_ENABLE
    if(st==ASTER_OK && kind==ASTER_DEVICE_WLAN){
        st=wlan_state(d,false);
        if(st!=ASTER_OK){aster_device_unregister(a,name);return st;}
    }
#endif
    if(st!=ASTER_OK)destroyed(d);
    return st;
}

AsterStatus aster_device_mock_install(Aster *a,uint64_t latency)
{
    static const struct { const char *name; AsterDeviceKind kind; } devices[] = {
#if DEVICE_GPIO_ENABLE
        {"gpio.panel", ASTER_DEVICE_GPIO},
#endif
#if DEVICE_UART_ENABLE
        {"uart.debug", ASTER_DEVICE_UART},
        {"uart.sensor", ASTER_DEVICE_UART},
#endif
#if DEVICE_BLE_ENABLE
        {"ble.main", ASTER_DEVICE_BLE},
#endif
#if DEVICE_WLAN_ENABLE
        {"wlan.main", ASTER_DEVICE_WLAN},
#endif
#if DEVICE_I2C_ENABLE
        {"i2c.main", ASTER_DEVICE_I2C},
#endif
#if DEVICE_SPI_ENABLE
        {"spi.main", ASTER_DEVICE_SPI},
#endif
#if DEVICE_PWM_ENABLE
        {"pwm.main", ASTER_DEVICE_PWM},
#endif
#if DEVICE_ADC_ENABLE
        {"adc.main", ASTER_DEVICE_ADC},
#endif
#if DEVICE_DAC_ENABLE
        {"dac.main", ASTER_DEVICE_DAC},
#endif
#if DEVICE_CAN_ENABLE
        {"can.main", ASTER_DEVICE_CAN},
#endif
#if DEVICE_BLOCK_ENABLE
        {"block.main", ASTER_DEVICE_BLOCK},
#endif
#if DEVICE_KV_ENABLE
        {"kv.main", ASTER_DEVICE_KV},
#endif
#if DEVICE_SENSOR_ENABLE
        {"sensor.main", ASTER_DEVICE_SENSOR},
#endif
#if DEVICE_POWER_ENABLE
        {"power.main", ASTER_DEVICE_POWER},
#endif
        {NULL, 0}
    };
    for(size_t i=0;devices[i].name;++i){
        AsterStatus st=aster_device_mock_register(a,devices[i].name,devices[i].kind,latency);
        if(st!=ASTER_OK){
            while(i)aster_device_unregister(a,devices[--i].name);
            return st;
        }
    }
    return ASTER_OK;
}
