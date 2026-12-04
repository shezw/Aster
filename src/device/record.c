/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/device.h"
#include <string.h>
enum { RECORD_HEADER=36 };
static void write_le(unsigned char *p,uint64_t value,unsigned count)
{for(unsigned i=0;i<count;++i){p[i]=(unsigned char)value;value>>=8;}}
static uint64_t read_le(const unsigned char *p,unsigned count)
{uint64_t v=0;for(unsigned i=0;i<count;++i)v|=(uint64_t)p[i]<<(i*8);return v;}
AsterStatus aster_device_event_encode(const AsterDeviceEvent *e,void *output,size_t capacity,size_t *written)
{
    if(!written)return ASTER_INVALID;
    *written=0;if(!e || (e->length && !e->data))return ASTER_INVALID;
    if(e->length>UINT32_MAX || e->length>SIZE_MAX-RECORD_HEADER)return ASTER_LIMIT;
    *written=RECORD_HEADER+e->length;
    if(!output || capacity<*written)return ASTER_LIMIT;
    unsigned char *p=output;
    /* memmove first allows in-place reframing of the payload. */
    if(e->length)memmove(p+RECORD_HEADER,e->data,e->length);
    memcpy(p,"ADE1",4);write_le(p+4,e->kind,4);write_le(p+8,e->type,4);write_le(p+12,e->value,4);
    write_le(p+16,e->timestamp_ns,8);write_le(p+24,e->subscription_id,8);write_le(p+32,e->length,4);
    return ASTER_OK;
}
AsterStatus aster_device_event_decode(const void *input,size_t length,AsterDeviceEvent *out)
{
    if(!input || !out)return ASTER_INVALID;
    *out=(AsterDeviceEvent){0};const unsigned char *p=input;
    if(length<RECORD_HEADER || memcmp(p,"ADE1",4))return ASTER_CORRUPT;
    size_t size=(size_t)read_le(p+32,4);
    if(size!=length-RECORD_HEADER)return ASTER_CORRUPT;
    *out=(AsterDeviceEvent){.kind=(AsterDeviceKind)read_le(p+4,4),.type=(AsterDeviceEventType)read_le(p+8,4),
        .value=(uint32_t)read_le(p+12,4),.timestamp_ns=read_le(p+16,8),.subscription_id=read_le(p+24,8),.data=p+RECORD_HEADER,.length=size};
    return ASTER_OK;
}
