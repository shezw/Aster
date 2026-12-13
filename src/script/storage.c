/* Aster | Origin-scoped Web Storage areas | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"

enum { ACCESS=-1, LENGTH=ASTER_STORAGE_LENGTH, KEY=ASTER_STORAGE_KEY,
    GET=ASTER_STORAGE_GET, SET=ASTER_STORAGE_SET, REMOVE=ASTER_STORAGE_REMOVE,
    CLEAR=ASTER_STORAGE_CLEAR, KEYS=ASTER_STORAGE_KEYS };
enum { AREA_QUOTA = 5 * 1024 * 1024 };

typedef struct StorageItem {
    struct StorageItem *next;
    uint32_t hash;
    size_t key_len,value_len;
    char bytes[]; /* Length-delimited WTF-8 preserves embedded NUL and lone UTF-16 surrogates. */
} StorageItem;

typedef struct StorageArea {
    struct StorageArea *next;
    StorageItem **buckets;
    size_t capacity,count,bytes,origin_len;
    bool session,mounted;
    char origin[];
} StorageArea;

static void clear_items(Aster *owner,StorageArea *area)
{
    for(size_t i=0;i<area->capacity;++i){
        StorageItem *item=area->buckets[i];
        while(item){StorageItem *next=item->next;aster_free(owner,item);item=next;}
    }
    aster_free(owner,area->buckets);
    area->buckets=NULL;area->capacity=0;area->count=0;area->bytes=0;
}

static void close_areas(Aster *owner)
{
    StorageArea *area=owner->storage_areas;
    while(area){
        StorageArea *next=area->next;
        clear_items(owner,area);aster_free(owner,area);area=next;
    }
    owner->storage_areas=NULL;
}

static uint32_t key_hash(const char *data,size_t len)
{
    uint32_t hash=2166136261u;
    for(size_t i=0;i<len;++i)hash=(hash^(unsigned char)data[i])*16777619u;
    return hash;
}

static StorageItem **slot(StorageArea *area,const char *key,size_t length,uint32_t hash)
{
    if(!area || !area->capacity)return NULL;
    StorageItem **p=&area->buckets[hash%area->capacity];
    while(*p && ((*p)->hash!=hash || (*p)->key_len!=length || memcmp((*p)->bytes,key,length)))p=&(*p)->next;
    return p;
}

static bool grow(Aster *owner,StorageArea *area)
{
    if(area->capacity>area->count)return true;
    size_t capacity=area->capacity?area->capacity*2:8;
    StorageItem **buckets=aster_allocate(owner,capacity*sizeof(*buckets));
    if(!buckets)return false;
    memset(buckets,0,capacity*sizeof(*buckets));
    for(size_t i=0;i<area->capacity;++i){
        StorageItem *p=area->buckets[i];
        while(p){StorageItem *next=p->next;size_t index=p->hash%capacity;
            p->next=buckets[index];buckets[index]=p;p=next;}
    }
    aster_free(owner,area->buckets);area->buckets=buckets;area->capacity=capacity;return true;
}

static AsterStatus put(Aster *owner,StorageArea *area,const char *key,size_t k,const char *value,size_t v,uint32_t hash)
{
    StorageItem **p=slot(area,key,k,hash),*old=p?*p:NULL;
    if(old && old->value_len==v && !memcmp(old->bytes+k,value,v))return ASTER_OK;
    size_t retained=area->bytes-(old?k+old->value_len:0);
    if(k>AREA_QUOTA-retained || v>AREA_QUOTA-retained-k)return ASTER_LIMIT;
    StorageItem *item=aster_allocate(owner,sizeof(*item)+k+v);
    if(!item)return ASTER_NOMEM;
    if(!old){
        if(!grow(owner,area)){aster_free(owner,item);return ASTER_NOMEM;}
        p=&area->buckets[hash%area->capacity];++area->count;
    }
    *item=(StorageItem){.next=old?old->next:*p,.hash=hash,.key_len=k,.value_len=v};
    memcpy(item->bytes,key,k);memcpy(item->bytes+k,value,v);
    *p=item;area->bytes=retained+k+v;aster_free(owner,old);
    return ASTER_OK;
}

static JSValue keys(JSContext *ctx,StorageArea *area,bool all,uint32_t index)
{
    if(!all && (!area || index>=area->count))return JS_NULL;
    JSValue array=all?JS_NewArray(ctx):JS_UNDEFINED;
    if(JS_IsException(array))return array;
    uint32_t n=0;
    for(size_t i=0;area && i<area->capacity;++i){
        for(StorageItem *p=area->buckets[i];p;p=p->next,++n){
            if(!all && n!=index)continue;
            JSValue key=JS_NewStringLen(ctx,p->bytes,p->key_len);
            if(!all)return key;
            if(JS_IsException(key) || JS_DefinePropertyValueUint32(ctx,array,n,key,JS_PROP_C_W_E)<0){
                JS_FreeValue(ctx,array);return JS_EXCEPTION;
            }
        }
    }
    return array;
}

AsterStatus aster_script_share_local_storage(Aster *child,Aster *parent)
{
    if(!child || !parent || child==parent || parent->storage_parent==child)return ASTER_INVALID;
    if(child->closed || parent->closed)return ASTER_CLOSED;
    if(child->script || child->storage_areas || child->storage_parent)return ASTER_BUSY;
    child->storage_parent=parent->storage_parent?parent->storage_parent:parent;
    return ASTER_OK;
}

AsterStatus aster_script_copy_session_storage(Aster *child,Aster *parent)
{
    if(!child || !parent || child==parent)return ASTER_INVALID;
    if(child->closed || parent->closed)return ASTER_CLOSED;
    if(child->script || child->storage_areas)return ASTER_BUSY;
    for(StorageArea *area=parent->storage_areas;area;area=area->next){
        if(!area->session)continue;
        StorageArea *copy=aster_allocate(child,sizeof(*copy)+area->origin_len);
        if(!copy){close_areas(child);return ASTER_NOMEM;}
        *copy=(StorageArea){.session=true,.mounted=area->mounted,.origin_len=area->origin_len,
                            .next=child->storage_areas};
        memcpy(copy->origin,area->origin,area->origin_len);
        child->storage_areas=copy;
        for(size_t i=0;i<area->capacity;++i){
            for(StorageItem *item=area->buckets[i];item;item=item->next){
                AsterStatus st=put(child,copy,item->bytes,item->key_len,item->bytes+item->key_len,
                                   item->value_len,item->hash);
                if(st!=ASTER_OK){close_areas(child);return st;}
            }
        }
    }
    if(child->storage_areas)child->storage_close=close_areas;
    return ASTER_OK;
}

typedef struct { JSContext *ctx; JSValue value; bool many; uint32_t next; } StorageResult;

static AsterStatus emit_result(void *opaque,const char *bytes,size_t length)
{
    StorageResult *result=opaque;
    JSValue value=JS_NewStringLen(result->ctx,bytes,length);
    if(JS_IsException(value))return ASTER_NOMEM;
    if(!result->many)result->value=value;
    else if(JS_DefinePropertyValueUint32(result->ctx,result->value,result->next++,value,JS_PROP_C_W_E)<0)
        return ASTER_NOMEM;
    return ASTER_OK;
}

static JSValue durable(JSContext *ctx,const AsterStorageProvider *provider,AsterStorageRequest req,
                       int argc,JSValueConst *argv)
{
    if(req.op==ASTER_STORAGE_KEY && (argc<3 || JS_ToUint32(ctx,&req.index,argv[2])<0))return JS_EXCEPTION;
    if(req.op==ASTER_STORAGE_GET || req.op==ASTER_STORAGE_SET || req.op==ASTER_STORAGE_REMOVE){
        if(argc<(req.op==ASTER_STORAGE_SET?4:3))return JS_ThrowTypeError(ctx,"Missing storage argument");
        req.key=JS_ToCStringLen(ctx,&req.key_len,argv[2]);if(!req.key)return JS_EXCEPTION;
    }
    if(req.op==ASTER_STORAGE_SET){
        req.value=JS_ToCStringLen(ctx,&req.value_len,argv[3]);
        if(!req.value){JS_FreeCString(ctx,req.key);return JS_EXCEPTION;}
    }
    StorageResult out={.ctx=ctx,.many=req.op==ASTER_STORAGE_KEYS};
    out.value=out.many?JS_NewArray(ctx):(req.op==ASTER_STORAGE_GET || req.op==ASTER_STORAGE_KEY?JS_NULL:JS_UNDEFINED);
    uint32_t count=0;
    AsterStatus status=JS_IsException(out.value)?ASTER_NOMEM:
        provider->perform(provider->context,&req,emit_result,&out,&count);
    JS_FreeCString(ctx,req.key);JS_FreeCString(ctx,req.value);
    if(status!=ASTER_OK){
        JS_FreeValue(ctx,out.value);
        if(status==ASTER_LIMIT || (req.op==ASTER_STORAGE_SET && status!=ASTER_DENIED))
            return script_dom_error(ctx,"QuotaExceededError","Could not store the value");
        return status==ASTER_NOMEM?JS_ThrowOutOfMemory(ctx):script_dom_error(ctx,"SecurityError","Storage unavailable");
    }
    return req.op==ASTER_STORAGE_LENGTH?JS_NewUint32(ctx,count):out.value;
}

JSValue script_storage_access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    int32_t op;
    if(argc<2 || JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    --op; /* The private Window binding reserves zero for its accessor. */
    AsterScript *s=script_context(ctx);
    bool session=JS_ToBool(ctx,argv[1])!=0;
    const char *origin=s->document->address;
    if(origin && !strcmp(origin,"about:blank") && s->document->source_path.length)
        origin=html_string(&s->document->source_path);
    size_t n=0;bool mounted=false;
    if(origin && (!strncmp(origin,"https://",8) || !strncmp(origin,"http://",7))){
        const char *host=strstr(origin,"://")+3;
        n=(size_t)(host-origin)+strcspn(host,"/?#");
    }else if(origin && !strncmp(origin,"file:///",8) && s->owner->app){
        /* All resources of one mounted application share a private area. */
        mounted=true;origin=aster_mounted_path(s->owner);n=strlen(origin);
    }else return script_dom_error(ctx,"SecurityError","This document has no storage origin");
    if(op==ACCESS)return JS_UNDEFINED;
    if(!session && s->config.local_storage){
        AsterStorageRequest request={.op=(AsterStorageOp)op,.origin=origin,.origin_len=n,
            .mounted_app=mounted,.quota_bytes=AREA_QUOTA};
        return durable(ctx,s->config.local_storage,request,argc,argv);
    }
    Aster *owner=!session && s->owner->storage_parent?s->owner->storage_parent:s->owner;
    StorageArea **link=&owner->storage_areas;
    while(*link && ((*link)->session!=session || (*link)->mounted!=mounted ||
          n!=(*link)->origin_len || memcmp(origin,(*link)->origin,n)))link=&(*link)->next;
    StorageArea *area=*link;
    if(op==LENGTH)return JS_NewUint32(ctx,area?(uint32_t)area->count:0);
    if(op==CLEAR){
        if(area){*link=area->next;clear_items(owner,area);aster_free(owner,area);}
        return JS_UNDEFINED;
    }
    if(op==KEYS || op==KEY){
        uint32_t index=0;
        if(op==KEY && (argc<3 || JS_ToUint32(ctx,&index,argv[2])<0))return JS_EXCEPTION;
        return keys(ctx,area,op==KEYS,index);
    }
    if(argc<(op==SET?4:3))return JS_ThrowTypeError(ctx,"Missing storage argument");
    /* JS argument conversion is completed by the Web IDL binding before
     * looking up the area: conversion can reenter storage and mutate it. */
    size_t k=0,v=0;const char *key=JS_ToCStringLen(ctx,&k,argv[2]);
    if(!key)return JS_EXCEPTION;
    uint32_t hash=key_hash(key,k);
    StorageItem **p=slot(area,key,k,hash),*item=p?*p:NULL;
    JSValue result=JS_UNDEFINED;
    if(op==GET)result=item?JS_NewStringLen(ctx,item->bytes+k,item->value_len):JS_NULL;
    else if(op==REMOVE && item){
        *p=item->next;area->bytes-=k+item->value_len;--area->count;aster_free(owner,item);
        if(!area->count){*link=area->next;clear_items(owner,area);aster_free(owner,area);}
    }else if(op==SET){
        const char *value=JS_ToCStringLen(ctx,&v,argv[3]);
        if(!value)result=JS_EXCEPTION;
        else{
            bool fresh=!area;
            if(fresh){
                area=aster_allocate(owner,sizeof(*area)+n);
                if(area){*area=(StorageArea){.session=session,.mounted=mounted,.origin_len=n};memcpy(area->origin,origin,n);}
            }
            AsterStatus status=area?put(owner,area,key,k,value,v,hash):ASTER_NOMEM;
            if(fresh && area){
                if(status==ASTER_OK){area->next=owner->storage_areas;owner->storage_areas=area;owner->storage_close=close_areas;}
                else aster_free(owner,area);
            }
            if(status!=ASTER_OK)result=script_dom_error(ctx,"QuotaExceededError","Storage quota or memory exhausted");
            JS_FreeCString(ctx,value);
        }
    }
    JS_FreeCString(ctx,key);return result;
}
#if ASTER_INSPECTOR_ENABLE
void script_storage_inspect(Aster *owner,void (*visitor)(void *,const ScriptStorageAreaInfo *),void *ctx)
{
    if(!owner || !visitor)return;
    Aster *shared=owner->storage_parent?owner->storage_parent:owner;
    for(StorageArea *a=owner->storage_areas;a;a=a->next){
        if(!a->session && shared!=owner)continue;
        ScriptStorageAreaInfo info={
            .origin=a->origin,.origin_len=a->origin_len,
            .count=a->count,.bytes=a->bytes,.quota=AREA_QUOTA,
            .session=a->session,.mounted=a->mounted
        };
        visitor(ctx,&info);
    }
    if(shared!=owner){
        for(StorageArea *a=shared->storage_areas;a;a=a->next){
            if(a->session)continue;
            ScriptStorageAreaInfo info={
                .origin=a->origin,.origin_len=a->origin_len,
                .count=a->count,.bytes=a->bytes,.quota=AREA_QUOTA,
                .session=false,.mounted=a->mounted
            };
            visitor(ctx,&info);
        }
    }
}
#endif
