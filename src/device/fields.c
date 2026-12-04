/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "device_internal.h"
#include <math.h>
static const AsterDeviceField *field(AsterDeviceFields v,size_t i)
{return (const AsterDeviceField *)((const unsigned char *)v.fields+i*v.field_size);}
bool device_utf8(const void *data,size_t size,bool name)
{
    const unsigned char *p=data;
    for(size_t i=0;i<size;){uint32_t c=p[i++],min=0;unsigned more=0;
        if(c<128){if(!c && name)return false;continue;}
        if(c>=0xc2 && c<=0xdf){c&=31;more=1;min=128;}
        else if(c>=0xe0 && c<=0xef){c&=15;more=2;min=2048;}
        else if(c>=0xf0 && c<=0xf4){c&=7;more=3;min=65536;}else return false;
        if(more>size-i)return false;
        while(more--){if((p[i]&192)!=128)return false;c=(c<<6)|(p[i++]&63);}
        if(c<min || c>0x10ffff || (c>=0xd800 && c<=0xdfff))return false;
    }return true;
}
AsterStatus device_fields_measure(AsterDeviceFields v,size_t limit,size_t *bytes,const AsterDeviceField **identity)
{
    *bytes=0;if(identity)*identity=NULL;
    if(v.count && (!v.fields || v.field_size<sizeof(AsterDeviceField) ||
       v.field_size%_Alignof(AsterDeviceField) || (uintptr_t)v.fields%_Alignof(AsterDeviceField) ||
       v.count>SIZE_MAX/v.field_size))return ASTER_INVALID;
    for(size_t i=0;i<v.count;++i){const AsterDeviceField *f=field(v,i);
        if(f->name_len>limit-*bytes || f->data_len>limit-*bytes-f->name_len)return ASTER_LIMIT;
        if(!f->id_e || !f->type_e || !f->name_len || !f->name || (f->data_len && !f->data) ||
           !device_utf8(f->name,f->name_len,true))return ASTER_INVALID;
        size_t width=0;
        switch(f->type_e){
        case ASTER_DEVICE_BOOL:width=1;break;
        case ASTER_DEVICE_NUMBER:case ASTER_DEVICE_U64:case ASTER_DEVICE_I64:width=8;break;
        case ASTER_DEVICE_U32:case ASTER_DEVICE_I32:width=4;break;
        case ASTER_DEVICE_STRING:if(!device_utf8(f->data,f->data_len,false))return ASTER_INVALID;break;
        default:break; /* Unknown types retained as opaque bytes. */
        }
        if(width && f->data_len!=width)return ASTER_INVALID;
        if(f->type_e==ASTER_DEVICE_BOOL && *(const uint8_t *)f->data>1)return ASTER_INVALID;
        if(f->type_e==ASTER_DEVICE_NUMBER){double n;memcpy(&n,f->data,8);if(!isfinite(n))return ASTER_INVALID;}
        for(size_t j=0;j<i;++j){const AsterDeviceField *other=field(v,j);
            if(other->id_e==f->id_e || (other->name_len==f->name_len && !memcmp(other->name,f->name,f->name_len)))return ASTER_INVALID;}
        if(f->name_len>SIZE_MAX-*bytes || f->data_len>SIZE_MAX-*bytes-f->name_len)return ASTER_LIMIT;
        *bytes+=(size_t)f->name_len+f->data_len;
        if(identity && f->id_e==ASTER_DEVICE_ID){
            if(f->type_e!=ASTER_DEVICE_STRING || !f->data_len)return ASTER_INVALID;*identity=f;}
    }return ASTER_OK;
}
AsterStatus device_fields_create(Aster *a,DeviceFields *out,size_t count,size_t bytes)
{
    *out=(DeviceFields){0};if(!count && !bytes)return ASTER_OK;
    if(count>(SIZE_MAX-bytes)/sizeof(AsterDeviceField))return ASTER_LIMIT;
    AsterDeviceField *fields=aster_allocate(a,count*sizeof(*fields)+bytes);if(!fields)return ASTER_NOMEM;
    *out=(DeviceFields){.fields=fields,.bytes=(unsigned char *)(fields+count),.capacity=count,.byte_capacity=bytes};return ASTER_OK;
}
void device_fields_destroy(Aster *a,DeviceFields *v){aster_free(a,v->fields);*v=(DeviceFields){0};}
AsterStatus device_fields_copy(DeviceFields *out,AsterDeviceFields v)
{
    if(v.count>out->capacity)return ASTER_LIMIT;
    size_t size;AsterStatus st=device_fields_measure(v,out->byte_capacity,&size,NULL);if(st!=ASTER_OK)return st;
    if(size>out->byte_capacity)return ASTER_LIMIT;
    unsigned char *p=out->bytes;
    for(size_t i=0;i<v.count;++i){const AsterDeviceField *f=field(v,i);out->fields[i]=*f;
        out->fields[i].name=(const char *)p;memcpy(p,f->name,f->name_len);p+=f->name_len;
        out->fields[i].data=p;if(f->data_len)memcpy(p,f->data,f->data_len);p+=f->data_len;
    }out->count=v.count;return ASTER_OK;
}
