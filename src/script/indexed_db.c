/* Aster | IndexedDB request queue, transactional storage and event turns | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "../resource/web_url.h"
#include "indexed_db_bytecode.inc"
#include <math.h>
#include <stdlib.h>

enum { OPEN_DB=3, DELETE_DB, LIST_DB };
enum { READ_VALUE, READ_KEY, ADD_VALUE, PUT_VALUE, REMOVE_KEY, CLEAR_STORE,
       ALL_VALUES, ALL_KEYS, COUNT_KEYS, NEXT_CURSOR, NEXT_KEY_CURSOR, MAKE_STORE, DROP_STORE, MAKE_INDEX, DROP_INDEX };
enum { NOTIFY_UPGRADE, NOTIFY_OPEN, NOTIFY_DELETE, NOTIFY_VALUE, NOTIFY_ERROR,
       NOTIFY_COMPLETE, NOTIFY_ABORT, NOTIFY_BLOCKERS, NOTIFY_BLOCKED, NOTIFY_DATABASES, NOTIFY_ROLLBACK };
enum { B_START,B_SCHEMA,B_QUEUE,B_ABORT,B_COMMIT,B_ENCODE,B_DECODE,B_CMP,B_CHECK };
typedef struct IdRequest {
    struct IdRequest *next;
    JSValue target,store,lower,upper,value,index,after_primary,path;
    uint64_t generator_floor;
    int op;
    bool lower_open,upper_open,reverse,unique,unique_direction,auto_key;
    uint32_t limit;
} IdRequest;
typedef struct IdWork {
    struct IdWork *next;
    uint32_t id;
    int mode;
    bool active,started,committing,aborted,blocked,upgrade,delivered_tx,completed;
    const char *failure;
    char *origin;size_t origin_size;bool mounted;
    JSValue target,name;
    uint64_t version,old_version;
    AsterIdbTxn *txn;
    IdRequest *head,*tail;
} IdWork;
typedef struct ScriptIdb {
    AsterScript *script;
    const AsterIdbProvider *provider;
    AsterDeferred task;
    uint64_t retry;
    uint32_t serial;
    uint64_t capabilities;
    bool capabilities_known;
    JSValue notify;
    IdWork *head,*tail,*catalog_head,*catalog_tail;
} ScriptIdb;

static void run(Aster *,void *);
static void wake(ScriptIdb *b)
{
    if((b->head || b->catalog_head) && !b->retry && !b->task.queued_in)
        (void)aster_defer(b->script->owner,&b->task,run,b);
}
static const char *error_name(AsterStatus st)
{
    switch(st){
    case ASTER_INVALID:return "ConstraintError";
    case ASTER_LIMIT:return "QuotaExceededError";
    case ASTER_NOT_FOUND:return "NotFoundError";
    case ASTER_DENIED:return "ReadOnlyError";
    case ASTER_CANCELLED:return "AbortError";
    default:return "UnknownError";
    }
}
static JSValue error(JSContext *ctx,const char *name)
{return script_dom_error(ctx,name,"IndexedDB operation could not be performed");}

static AsterIdbBytes buffer(JSContext *ctx,JSValueConst value)
{
    size_t n=0;uint8_t *p=JS_IsUndefined(value)?NULL:JS_GetArrayBuffer(ctx,&n,value);
    return (AsterIdbBytes){p,n};
}
static JSValue name_bytes(JSContext *ctx,JSValueConst value)
{
    JSValue flat=JS_ToString(ctx,value);
    if(JS_IsException(flat))return flat;
    AsterQJSStringView s=aster_qjs_string_view(flat);
    uint8_t *p=js_malloc(ctx,s.length?2*s.length:1);
    if(!p){JS_FreeValue(ctx,flat);return JS_EXCEPTION;}
    for(size_t i=0;i<s.length;++i){
        unsigned u=s.wide?s.wide[i]:s.bytes[i];p[i*2]=(uint8_t)(u>>8);p[i*2+1]=(uint8_t)u;
    }
    JSValue result=JS_NewArrayBufferCopy(ctx,p,s.length*2);
    js_free(ctx,p);JS_FreeValue(ctx,flat);return result;
}
static JSValue read_name(JSContext *ctx,AsterIdbBytes name)
{
    if(name.size%2)return JS_ThrowTypeError(ctx,"Invalid stored object store name");
    if(!name.size)return JS_NewString(ctx,"");
    uint16_t *chars=js_malloc(ctx,name.size);
    if(!chars)return JS_EXCEPTION;
    const uint8_t *p=name.data;
    for(size_t i=0;i<name.size/2;++i)chars[i]=(uint16_t)((p[2*i]<<8)|p[2*i+1]);
    JSValue result=aster_qjs_from_utf16(ctx,chars,name.size/2);
    js_free(ctx,chars);return result;
}
static int compare(AsterIdbBytes a,AsterIdbBytes b)
{
    size_t prefix=a.size<b.size?a.size:b.size;
    int cmp=prefix?memcmp(a.data,b.data,prefix):0;
    return cmp<0?-1:cmp>0?1:a.size<b.size?-1:a.size>b.size;
}
static AsterStatus origin(AsterScript *s,HtmlBuffer *out,bool *mounted)
{
    const char *address=s->document->address;
    if(address && !strcmp(address,"about:blank") && s->document->source_path.length)
        address=html_string(&s->document->source_path);
    if(address && !strncmp(address,"file:///",8) && s->owner->app){
        const char *path=aster_mounted_path(s->owner);*mounted=true;
        return html_buffer_append(s->owner,out,path,strlen(path))?ASTER_OK:ASTER_NOMEM;
    }
    if(!address || (strncmp(address,"http://",7) && strncmp(address,"https://",8)))return ASTER_DENIED;
    *mounted=false;
    WebUrl url={0};AsterStatus st=web_url_parse(s->owner,address,strlen(address),NULL,&url);
    if(st==ASTER_OK)st=web_url_read(s->owner,&url,WEB_ORIGIN,out);
    web_url_free(s->owner,&url);return st;
}
static void dispose_request(JSContext *ctx,IdRequest *q)
{
    JS_FreeValue(ctx,q->target);JS_FreeValue(ctx,q->index);JS_FreeValue(ctx,q->after_primary);JS_FreeValue(ctx,q->path);JS_FreeValue(ctx,q->store);JS_FreeValue(ctx,q->lower);
    JS_FreeValue(ctx,q->upper);JS_FreeValue(ctx,q->value);js_free(ctx,q);
}
static void dispose_work(ScriptIdb *b,IdWork *w)
{
    JSContext *ctx=b->script->context;
    if(w->txn)(void)b->provider->finish(w->txn,false);
    while(w->head){IdRequest *q=w->head;w->head=q->next;dispose_request(ctx,q);}
    JS_FreeValue(ctx,w->target);JS_FreeValue(ctx,w->name);aster_free(b->script->owner,w->origin);js_free(ctx,w);
}
static JSValue notify(ScriptIdb *b,JSValueConst target,int event,JSValue a,JSValue c,JSValue d)
{
    JSContext *ctx=b->script->context;
    JSValue args[]={target,JS_NewInt32(ctx,event),a,c,d};
    JSValue result=JS_Call(ctx,b->notify,JS_UNDEFINED,5,args);
    JS_FreeValue(ctx,a);JS_FreeValue(ctx,c);JS_FreeValue(ctx,d);
    return result;
}
static bool send(ScriptIdb *b,JSValueConst target,int event,JSValue a,JSValue c,JSValue d)
{
    JSValue result=notify(b,target,event,a,c,d);JSContext *ctx=b->script->context;
    if(JS_IsException(result)){script_report_exception(b->script);return false;}
    bool ok=JS_ToBool(ctx,result)>0;JS_FreeValue(ctx,result);return ok;
}
static JSValue pack(JSContext *ctx,JSValueConst value)
{
    size_t n;int invalid=0;
    uint8_t *data=aster_qjs_write_storage(ctx,&n,value,&invalid);
    if(!data){
        if(invalid)return error(ctx,"DataCloneError");
        return JS_HasException(ctx)?JS_EXCEPTION:JS_ThrowOutOfMemory(ctx);
    }
    JSValue result=JS_NewArrayBufferCopy(ctx,data,n);js_free(ctx,data);return result;
}
static JSValue unpack(JSContext *ctx,AsterIdbBytes data)
{
    return JS_ReadObject(ctx,data.data,data.size,JS_READ_OBJ_REFERENCE|ASTER_QJS_READ_STORAGE);
}

/* Evaluate paths on the deserialized clone. Author getters have already
 * run once during serialization and cannot run inside the storage provider. */
static JSValue path_component(JSContext *ctx,JSValueConst value,JSValueConst path,bool *found)
{
    size_t length=0;
    const char *name=JS_ToCStringLen(ctx,&length,path);
    if(!name)return JS_EXCEPTION;
    JSValue item=JS_DupValue(ctx,value);
    for(size_t offset=0;offset<length;){
        const char *start=name+offset,*dot=memchr(start,'.',length-offset);
        size_t n=dot?(size_t)(dot-start):length-offset;
        JSAtom atom=JS_NewAtomLen(ctx,start,n);
        int own=atom?(JS_IsObject(item)?JS_GetOwnProperty(ctx,NULL,item,atom):
            JS_IsString(item) && n==6 && !memcmp(start,"length",6)):-1;
        if(!own && found)*found=false;
        JSValue child=own<0?JS_EXCEPTION:own?JS_GetProperty(ctx,item,atom):JS_UNDEFINED;
        JS_FreeAtom(ctx,atom);JS_FreeValue(ctx,item);item=child;
        if(JS_IsException(child) || !own)break;
        offset+=n+1;
    }
    JS_FreeCString(ctx,name);return item;
}

static int array_length(JSContext *ctx,JSValueConst array,uint32_t *n)
{
    JSValue length=JS_GetPropertyStr(ctx,array,"length");
    int st=JS_IsException(length)?-1:JS_ToUint32(ctx,n,length);
    JS_FreeValue(ctx,length);return st;
}
static JSValue extract_path(JSContext *ctx,JSValueConst value,JSValueConst path,bool *found)
{
    if(!JS_IsArray(ctx,path))return path_component(ctx,value,path,found);
    uint32_t n;
    if(array_length(ctx,path,&n)<0)return JS_EXCEPTION;
    JSValue keys=JS_NewArray(ctx);
    for(uint32_t i=0;i<n && !JS_IsException(keys);++i){
        JSValue field=JS_GetPropertyUint32(ctx,path,i);
        JSValue part=JS_IsException(field)?JS_EXCEPTION:path_component(ctx,value,field,found);
        JS_FreeValue(ctx,field);
        if(JS_IsException(part) || JS_SetPropertyUint32(ctx,keys,i,part)<0){JS_FreeValue(ctx,keys);return JS_EXCEPTION;}
    }
    return keys;
}
/* An undefined key is distinct from a missing own property. Define generated
 * segments on a clone, including own "__proto__" or "constructor" segments. */
static int inject_key(JSContext *ctx,JSValueConst value,JSValueConst path,uint64_t number,bool apply)
{
    size_t length=0;const char *name=JS_ToCStringLen(ctx,&length,path);
    if(!name)return -1;
    JSValue item=JS_DupValue(ctx,value);int ok=1;
    for(size_t offset=0;offset<length;){
        const char *start=name+offset,*dot=memchr(start,'.',length-offset);
        if(!aster_qjs_idb_key_object(item)){ok=0;break;}
        JSAtom atom=JS_NewAtomLen(ctx,start,dot?(size_t)(dot-start):length-offset);
        int own=atom?JS_GetOwnProperty(ctx,NULL,item,atom):-1;
        if(own<0)ok=-1;
        else if(!dot){
            if(apply && JS_DefinePropertyValue(ctx,item,atom,JS_NewFloat64(ctx,(double)number),JS_PROP_C_W_E)<0)ok=-1;
        }else if(!own && !apply){JS_FreeAtom(ctx,atom);break;}
        else{
            JSValue next=own?JS_GetProperty(ctx,item,atom):JS_NewObject(ctx);
            if(JS_IsException(next) || (!own && JS_DefinePropertyValue(ctx,item,atom,JS_DupValue(ctx,next),JS_PROP_C_W_E)<0))ok=-1;
            JS_FreeValue(ctx,item);item=next;
        }
        JS_FreeAtom(ctx,atom);
        if(ok<=0 || !dot)break;
        offset=(size_t)(dot-name)+1;
    }
    JS_FreeValue(ctx,item);JS_FreeCString(ctx,name);return ok;
}
typedef struct {JSContext *ctx;IdRequest *request;} Generated;
static AsterStatus make_generated(void *opaque,uint64_t number,AsterIdbBytes *key,AsterIdbBytes *value)
{
    Generated *g=opaque;JSContext *ctx=g->ctx;IdRequest *q=g->request;
    if(!JS_IsNull(q->path)){
        JSValue clone=unpack(ctx,buffer(ctx,q->value));
        int ok=JS_IsException(clone)?-1:inject_key(ctx,clone,q->path,number,true);
        JSValue packed=ok==1?pack(ctx,clone):JS_EXCEPTION;
        JS_FreeValue(ctx,clone);
        if(JS_IsException(packed))return ASTER_NOMEM;
        JS_FreeValue(ctx,q->value);q->value=packed;
    }
    q->lower=aster_qjs_idb_key(ctx,JS_NewFloat64(ctx,(double)number));
    if(JS_IsException(q->lower))return ASTER_NOMEM;
    *key=buffer(ctx,q->lower);*value=buffer(ctx,q->value);return ASTER_OK;
}
/* Validate synchronously at add/put time. Sequence generation itself belongs
 * to the executing request, so failures and aborts cannot consume a key. */
static int prepare_primary(JSContext *ctx,IdRequest *q,bool cursor_update)
{
    if(!JS_IsNull(q->path)){
        JSValue clone=unpack(ctx,buffer(ctx,q->value));
        if(JS_IsException(clone))return -1;
        bool found=true;
        JSValue key=extract_path(ctx,clone,q->path,&found);
        JSValue encoded=JS_IsException(key)?JS_EXCEPTION:found?aster_qjs_idb_key(ctx,key):JS_UNDEFINED;
        JS_FreeValue(ctx,key);
        int ok=JS_IsException(encoded)?-1:1;
        if(ok>0 && JS_IsUndefined(encoded)){
            ok=!found && q->auto_key && !cursor_update?inject_key(ctx,clone,q->path,0,false):0;
        }else if(ok>0 && cursor_update && compare(buffer(ctx,q->lower),buffer(ctx,encoded)))ok=0;
        JS_FreeValue(ctx,clone);
        if(ok<=0){JS_FreeValue(ctx,encoded);if(!ok)error(ctx,"DataError");return -1;}
        JS_FreeValue(ctx,q->lower);q->lower=encoded;
    }
    if(q->auto_key && !JS_IsUndefined(q->lower)){
        AsterIdbBytes raw=buffer(ctx,q->lower);
        JSValue key=aster_qjs_idb_read_key(ctx,raw.data,raw.size);
        if(JS_IsException(key))return -1;
        if(JS_IsNumber(key)){
            double v;JS_ToFloat64(ctx,&v,key);
            if(v>=1)q->generator_floor=(uint64_t)fmin(v,0x1p53)+1;
        }
        JS_FreeValue(ctx,key);
    }
    return 0;
}
static AsterStatus emit_index_key(JSContext *ctx,JSValueConst value,AsterIdbIndexKey emit,void *consumer)
{
    JSValue key=aster_qjs_idb_key(ctx,value);
    AsterStatus st=JS_IsException(key)?ASTER_NOMEM:JS_IsUndefined(key)?ASTER_OK:emit(consumer,buffer(ctx,key));
    JS_FreeValue(ctx,key);return st;
}
static AsterStatus extract_keys(void *context,AsterIdbBytes metadata,AsterIdbBytes clone,AsterIdbIndexKey emit,void *consumer)
{
    JSContext *ctx=context;
    JSValue schema=unpack(ctx,metadata);
    if(JS_IsException(schema))return ASTER_CORRUPT;
    JSValue path=JS_GetPropertyUint32(ctx,schema,0),multi=JS_GetPropertyUint32(ctx,schema,2);
    JSValue value=unpack(ctx,clone);
    JSValue key=JS_IsException(value) || JS_IsException(path)?JS_EXCEPTION:extract_path(ctx,value,path,NULL);
    AsterStatus st=ASTER_OK;
    if(JS_IsException(key) || JS_IsException(multi))st=ASTER_CORRUPT;
    else if(JS_ToBool(ctx,multi) && JS_IsArray(ctx,key)){
        uint32_t n=0;
        if(array_length(ctx,key,&n)<0)st=ASTER_CORRUPT;
        for(uint32_t i=0;i<n && st==ASTER_OK;++i){
            JSAtom atom=JS_NewAtomUInt32(ctx,i);
            int own=atom?JS_GetOwnProperty(ctx,NULL,key,atom):-1;
            if(own<0)st=ASTER_NOMEM;
            else if(own){
                JSValue part=JS_GetProperty(ctx,key,atom);
                st=JS_IsException(part)?ASTER_CORRUPT:emit_index_key(ctx,part,emit,consumer);
                JS_FreeValue(ctx,part);
            }
            JS_FreeAtom(ctx,atom);
        }
    }else st=emit_index_key(ctx,key,emit,consumer);
    JS_FreeValue(ctx,key);JS_FreeValue(ctx,value);JS_FreeValue(ctx,path);JS_FreeValue(ctx,multi);JS_FreeValue(ctx,schema);
    return st;
}

typedef struct {JSContext *ctx;int op;uint32_t count;JSValue result;} Result;
static AsterStatus row(void *opaque,AsterIdbBytes k,AsterIdbBytes v)
{
    Result *out=opaque;JSContext *ctx=out->ctx;JSValue item;
    uint32_t index=out->count++;
    if(out->op==NEXT_CURSOR || out->op==NEXT_KEY_CURSOR){
        item=JS_NewArray(ctx);
        if(JS_IsException(item))return ASTER_NOMEM;
        JSValue key=aster_qjs_idb_read_key(ctx,k.data,k.size);
        if(JS_IsException(key) || JS_SetPropertyUint32(ctx,item,0,key)<0){JS_FreeValue(ctx,item);return ASTER_CORRUPT;}
        if(out->op==NEXT_CURSOR){
            JSValue value=unpack(ctx,v);
            if(JS_IsException(value) || JS_SetPropertyUint32(ctx,item,1,value)<0){JS_FreeValue(ctx,item);return ASTER_CORRUPT;}
        }
    }else if(out->op==READ_KEY || out->op==ALL_KEYS)item=aster_qjs_idb_read_key(ctx,k.data,k.size);
    else item=unpack(ctx,v);
    if(JS_IsException(item))return ASTER_CORRUPT;
    if(out->op==ALL_VALUES || out->op==ALL_KEYS){
        if(JS_SetPropertyUint32(ctx,out->result,index,item)<0)return ASTER_NOMEM;
    }else out->result=item;
    return ASTER_OK;
}
static AsterStatus cursor_row(void *opaque,AsterIdbBytes key,AsterIdbBytes primary,AsterIdbBytes value)
{
    Result *out=opaque;JSContext *ctx=out->ctx;
    AsterStatus st=row(out,key,value);
    if(st!=ASTER_OK)return st;
    JSValue p=aster_qjs_idb_read_key(ctx,primary.data,primary.size);
    return JS_IsException(p) || JS_SetPropertyUint32(ctx,out->result,2,p)<0?ASTER_CORRUPT:ASTER_OK;
}
typedef struct {JSContext *ctx;JSValue array;uint32_t length;} Catalog;
static AsterStatus append_catalog(Catalog *c,JSValue name,JSValue data,JSValue schema)
{
    JSContext *ctx=c->ctx;JSValue pair=JS_NewArray(ctx);
    if(JS_IsException(pair) || JS_IsException(name) || JS_IsException(data) || JS_IsException(schema)){
        JS_FreeValue(ctx,name);JS_FreeValue(ctx,data);JS_FreeValue(ctx,schema);JS_FreeValue(ctx,pair);return ASTER_NOMEM;
    }
    if(!JS_IsUndefined(schema) && JS_SetPropertyUint32(ctx,pair,2,schema)<0){
        JS_FreeValue(ctx,name);JS_FreeValue(ctx,data);JS_FreeValue(ctx,pair);return ASTER_NOMEM;
    }
    if(JS_SetPropertyUint32(ctx,pair,0,name)<0){JS_FreeValue(ctx,data);JS_FreeValue(ctx,pair);return ASTER_NOMEM;}
    if(JS_SetPropertyUint32(ctx,pair,1,data)<0){JS_FreeValue(ctx,pair);return ASTER_NOMEM;}
    return JS_SetPropertyUint32(ctx,c->array,c->length++,pair)<0?ASTER_NOMEM:ASTER_OK;
}
static AsterStatus index_catalog(void *opaque,AsterIdbBytes key,AsterIdbBytes value)
{
    Catalog *c=opaque;JSContext *ctx=c->ctx;
    return append_catalog(c,read_name(ctx,key),unpack(ctx,value),JS_UNDEFINED);
}
static AsterStatus store_catalog(void *opaque,AsterIdbBytes key,AsterIdbBytes value)
{
    Catalog *c=opaque;JSContext *ctx=c->ctx;
    return append_catalog(c,JS_NewArrayBufferCopy(ctx,key.data,key.size),JS_NewArray(ctx),
                          value.size?unpack(ctx,value):JS_UNDEFINED);
}
static AsterStatus stores(ScriptIdb *b,IdWork *w,JSValue *out)
{
    if(!b->capabilities_known){
        uint64_t caps=0;
        AsterIdbRequest probe={.op=ASTER_IDB_CAPABILITIES,.count_out=&caps};
        AsterStatus st=b->provider->perform(w->txn,&probe,NULL,NULL);
        if(st!=ASTER_OK && st!=ASTER_UNSUPPORTED && st!=ASTER_INVALID && st!=ASTER_DENIED && st!=ASTER_NOT_FOUND)return st;
        b->capabilities=st==ASTER_OK?caps:0;b->capabilities_known=true;
    }
    JSContext *ctx=b->script->context;Catalog c={ctx,JS_NewArray(ctx),0};
    if(JS_IsException(c.array))return ASTER_NOMEM;
    AsterStatus st=b->provider->perform(w->txn,&(AsterIdbRequest){.op=ASTER_IDB_STORES},store_catalog,&c);
    /* Finish enumerating stores before asking for their indexes. A provider
     * need not support reentrant calls from its own catalog row callback. */
    for(uint32_t i=0;st==ASTER_OK && i<c.length;++i){
        JSValue entry=JS_GetPropertyUint32(ctx,c.array,i);
        if(JS_IsException(entry)){st=ASTER_NOMEM;break;}
        JSValue raw=JS_GetPropertyUint32(ctx,entry,0);
        AsterIdbBytes name=buffer(ctx,raw);
        JSValue decoded=read_name(ctx,name);
        if(JS_IsException(raw) || JS_IsException(decoded))st=ASTER_NOMEM;
        else if(b->capabilities&ASTER_IDB_HAS_INDEXES){
            Catalog indexes={ctx,JS_GetPropertyUint32(ctx,entry,1),0};
            AsterIdbRequest request={.op=ASTER_IDB_INDEXES,.store=name};
            st=JS_IsException(indexes.array)?ASTER_NOMEM:b->provider->perform(w->txn,&request,index_catalog,&indexes);
            JS_FreeValue(ctx,indexes.array);
        }
        if(st!=ASTER_OK)JS_FreeValue(ctx,decoded);
        else if(JS_SetPropertyUint32(ctx,entry,0,decoded)<0)st=ASTER_NOMEM;
        JS_FreeValue(ctx,raw);JS_FreeValue(ctx,entry);
    }
    if(st!=ASTER_OK){JS_FreeValue(ctx,c.array);return st;}
    *out=c.array;return ASTER_OK;
}
static AsterStatus execute(ScriptIdb *b,IdWork *w,IdRequest *q,JSValue *out)
{
    JSContext *ctx=b->script->context;
    AsterIdbRequest r={.store=buffer(ctx,q->store),.key=buffer(ctx,q->lower),
        .index=buffer(ctx,q->index),.after_primary=buffer(ctx,q->after_primary),
        .unique_direction=q->unique_direction,.unique=q->unique,.extract=extract_keys,.extract_context=ctx,
        .value=buffer(ctx,q->value),.upper=buffer(ctx,q->upper),.lower_open=q->lower_open,
        .upper_open=q->upper_open,.reverse=q->reverse,.limit=q->limit};
    r.lower=r.key;
    uint64_t count=0;
    r.keys_only=q->op==READ_KEY || q->op==ALL_KEYS || q->op==NEXT_KEY_CURSOR;
    Result result={ctx,q->op,0,JS_UNDEFINED};
    switch(q->op){
    case MAKE_STORE:r.op=ASTER_IDB_CREATE_STORE;break;
    case DROP_STORE:r.op=ASTER_IDB_DROP_STORE;break;
    case MAKE_INDEX:r.op=ASTER_IDB_CREATE_INDEX;break;
    case DROP_INDEX:r.op=ASTER_IDB_DROP_INDEX;break;
    case ADD_VALUE:r.op=ASTER_IDB_ADD;break;
    case PUT_VALUE:r.op=ASTER_IDB_PUT;break;
    case COUNT_KEYS:r.op=ASTER_IDB_COUNT;r.count_out=&count;break;
    case REMOVE_KEY:r.op=ASTER_IDB_REMOVE_RANGE;break;
    case CLEAR_STORE:r.op=ASTER_IDB_CLEAR;break;
    default:
        if(q->op==ALL_VALUES || q->op==ALL_KEYS)result.result=JS_NewArray(ctx);
        if(JS_IsException(result.result))return ASTER_NOMEM;
        r.op=ASTER_IDB_SCAN;
        if(q->op==NEXT_CURSOR || q->op==NEXT_KEY_CURSOR || q->op==READ_VALUE || q->op==READ_KEY)r.limit=1;
        break;
    }
    if(!JS_IsUndefined(q->index)){
        if(r.op==ASTER_IDB_SCAN){
            r.op=ASTER_IDB_SCAN_INDEX;
            if(q->op==NEXT_CURSOR || q->op==NEXT_KEY_CURSOR)r.index_row=cursor_row;
        }
        if(r.op==ASTER_IDB_COUNT)r.op=ASTER_IDB_COUNT_INDEX;
    }
    Generated generated={ctx,q};
    if(q->op==ADD_VALUE || q->op==PUT_VALUE){
        if(b->capabilities&(ASTER_IDB_HAS_GENERATORS|ASTER_IDB_HAS_INDEXES))
            r.op=q->op==ADD_VALUE?ASTER_IDB_ADD_INDEXED:ASTER_IDB_PUT_INDEXED;
        r.generator_floor=q->generator_floor;
        if(q->auto_key && !r.key.size){r.generate=make_generated;r.generate_context=&generated;}
    }
    AsterStatus st=b->provider->perform(w->txn,&r,row,&result);
    if(st==ASTER_OK && (q->op==ADD_VALUE || q->op==PUT_VALUE))
        result.result=aster_qjs_idb_read_key(ctx,buffer(ctx,q->lower).data,buffer(ctx,q->lower).size);
    if(st==ASTER_OK && q->op==COUNT_KEYS)result.result=JS_NewFloat64(ctx,(double)count);
    if(JS_IsException(result.result))st=ASTER_CORRUPT;
    if(st==ASTER_OK)*out=result.result;
    else{JS_FreeValue(ctx,result.result);if(JS_HasException(ctx))JS_FreeValue(ctx,JS_GetException(ctx));}
    return st;
}
static AsterStatus begin(ScriptIdb *b,IdWork *w,AsterIdbMode mode)
{
    w->old_version=0;
    return b->provider->begin(b->provider->context,w->mounted,(AsterIdbBytes){w->origin,w->origin_size},
        buffer(b->script->context,w->name),mode,&w->txn,&w->old_version);
}
static void retry(Aster *a,void *opaque)
{(void)a;ScriptIdb *b=opaque;b->retry=0;wake(b);}
static void wait_for_writer(ScriptIdb *b,IdWork *waiting)
{
    /* Existing transactions may finish after an open requested a version
     * change. Keep the per-database open/delete queue in creation order. */
    if(waiting->blocked){
        IdWork *prev=waiting;
        while(prev->next){
            IdWork *next=prev->next;
            if(next->mode<OPEN_DB || compare(buffer(b->script->context,next->name),buffer(b->script->context,waiting->name))){
                prev->next=next->next;
                if(b->tail==next)b->tail=prev;
                next->next=waiting;b->head=next;
                break;
            }
            prev=next;
        }
    }
    if(aster_timer_start(b->script->owner,4000000,0,retry,b,&b->retry)!=ASTER_OK){
        waiting->failure="UnknownError";waiting->aborted=true;
    }
}
static void fail_work(IdWork *w,const char *name){w->failure=name;w->aborted=true;w->active=false;}
static AsterStatus finish_store(ScriptIdb *b,IdWork *w,bool commit)
{
    AsterStatus st=w->txn?b->provider->finish(w->txn,commit):ASTER_OK;
    w->txn=NULL;return st;
}
static AsterStatus database_row(void *opaque,AsterIdbBytes name,uint64_t version)
{
    Result *r=opaque;JSContext *ctx=r->ctx;JSValue item=JS_NewObject(ctx);
    if(JS_IsException(item))return ASTER_NOMEM;
    JSValue label=read_name(ctx,name);
    if(JS_IsException(label) || JS_DefinePropertyValueStr(ctx,item,"name",label,JS_PROP_C_W_E)<0 ||
       JS_DefinePropertyValueStr(ctx,item,"version",JS_NewFloat64(ctx,(double)version),JS_PROP_C_W_E)<0){
        JS_FreeValue(ctx,item);return ASTER_NOMEM;
    }
    return JS_SetPropertyUint32(ctx,r->result,r->count++,item)<0?ASTER_NOMEM:ASTER_OK;
}
static void start_work(ScriptIdb *b,IdWork *w)
{
    JSContext *ctx=b->script->context;
    if(!b->provider){
        const AsterIdbProvider *provider=NULL;
        AsterStatus st=b->script->config.open_indexed_db(b->script->config.indexed_db_context,&provider);
        if(st==ASTER_BUSY){wait_for_writer(b,w);return;}
        if(st!=ASTER_OK){fail_work(w,error_name(st));return;}
        if(!provider || !provider->begin || !provider->perform || !provider->finish || !provider->databases){
            fail_work(w,"UnknownError");return;
        }
        b->provider=provider;
    }
    if(w->mode==LIST_DB){
        Result r={ctx,0,0,JS_NewArray(ctx)};
        AsterStatus st=JS_IsException(r.result)?ASTER_NOMEM:b->provider->databases(b->provider->context,w->mounted,
            (AsterIdbBytes){w->origin,w->origin_size},database_row,&r);
        if(st!=ASTER_OK){
            JS_FreeValue(ctx,r.result);
            if(st==ASTER_BUSY)wait_for_writer(b,w);
            else fail_work(w,error_name(st));
            return;
        }
        w->completed=true;send(b,w->target,NOTIFY_DATABASES,r.result,JS_UNDEFINED,JS_UNDEFINED);return;
    }
    if(w->mode<OPEN_DB){
        AsterStatus st=begin(b,w,(AsterIdbMode)w->mode);
        if(st==ASTER_BUSY){wait_for_writer(b,w);return;}
        if(st!=ASTER_OK || w->old_version!=w->version){fail_work(w,"InvalidStateError");return;}
        w->started=true;return;
    }
    AsterStatus st=begin(b,w,ASTER_IDB_READ);
    if(st==ASTER_BUSY){wait_for_writer(b,w);return;}
    if(st!=ASTER_OK && st!=ASTER_NOT_FOUND){fail_work(w,error_name(st));return;}
    uint64_t previous=w->old_version;
    if(st==ASTER_OK && w->mode==OPEN_DB && (!w->version || w->version==previous)){
        JSValue names=JS_UNDEFINED;st=stores(b,w,&names);
        AsterStatus done=finish_store(b,w,true);
        if(st!=ASTER_OK || done!=ASTER_OK){JS_FreeValue(ctx,names);fail_work(w,"UnknownError");return;}
        w->completed=true;send(b,w->target,NOTIFY_OPEN,JS_NewFloat64(ctx,(double)previous),names,JS_UNDEFINED);
        return;
    }
    if(w->txn)(void)finish_store(b,w,false);
    if(w->mode==OPEN_DB && w->version && w->version<previous){fail_work(w,"VersionError");return;}
    if(w->mode==DELETE_DB && st==ASTER_NOT_FOUND){
        w->completed=true;send(b,w->target,NOTIFY_DELETE,JS_NewInt32(ctx,0),JS_UNDEFINED,JS_UNDEFINED);return;
    }
    if(previous && send(b,w->target,NOTIFY_BLOCKERS,JS_NewFloat64(ctx,(double)previous),
            w->mode==DELETE_DB?JS_NULL:JS_NewFloat64(ctx,(double)w->version),JS_UNDEFINED)){
        if(!w->blocked){w->blocked=true;send(b,w->target,NOTIFY_BLOCKED,JS_NewFloat64(ctx,(double)previous),
                    w->mode==DELETE_DB?JS_NULL:JS_NewFloat64(ctx,(double)w->version),JS_UNDEFINED);}
        wait_for_writer(b,w);return;
    }
    st=begin(b,w,ASTER_IDB_UPGRADE);
    if(st==ASTER_BUSY){wait_for_writer(b,w);return;}
    if(st!=ASTER_OK){fail_work(w,error_name(st));return;}
    if(w->old_version!=previous){(void)finish_store(b,w,false);return;} /* another process upgraded */
    if(w->mode==DELETE_DB){
        st=b->provider->perform(w->txn,&(AsterIdbRequest){.op=ASTER_IDB_DROP},NULL,NULL);
        AsterStatus done=finish_store(b,w,st==ASTER_OK);
        if(st!=ASTER_OK || done!=ASTER_OK){fail_work(w,"UnknownError");return;}
        w->completed=true;send(b,w->target,NOTIFY_DELETE,JS_NewFloat64(ctx,(double)previous),JS_UNDEFINED,JS_UNDEFINED);
        return;
    }
    if(!w->version)w->version=1;
    st=b->provider->perform(w->txn,&(AsterIdbRequest){.op=ASTER_IDB_VERSION,.version=w->version},NULL,NULL);
    JSValue names=JS_UNDEFINED;
    if(st==ASTER_OK)st=stores(b,w,&names);
    if(st!=ASTER_OK){fail_work(w,error_name(st));return;}
    w->started=w->upgrade=w->active=true;
    if(!send(b,w->target,NOTIFY_UPGRADE,JS_NewFloat64(ctx,(double)previous),JS_NewFloat64(ctx,(double)w->version),names))
        fail_work(w,"AbortError");
}
static void step(ScriptIdb *b,IdWork *w)
{
    JSContext *ctx=b->script->context;
    if(w->delivered_tx){
        w->completed=true;
        if(w->aborted)send(b,w->target,NOTIFY_ERROR,JS_NewString(ctx,"AbortError"),JS_UNDEFINED,JS_UNDEFINED);
        else send(b,w->target,NOTIFY_OPEN,JS_NewFloat64(ctx,(double)w->version),JS_UNDEFINED,JS_UNDEFINED);
        return;
    }
    if(w->aborted && w->txn){
        if(w->upgrade)send(b,w->target,NOTIFY_ROLLBACK,JS_UNDEFINED,JS_UNDEFINED,JS_UNDEFINED);
        (void)finish_store(b,w,false);
    }
    if(!w->started && !w->aborted){start_work(b,w);return;}
    if(w->head){
        IdRequest *q=w->head;w->head=q->next;if(!w->head)w->tail=NULL;
        JSValue result=JS_UNDEFINED;
        AsterStatus st=w->aborted?ASTER_CANCELLED:execute(b,w,q,&result);
        if(q->op>=MAKE_STORE){
            if(st!=ASTER_OK && !w->aborted)fail_work(w,error_name(st));
            dispose_request(ctx,q);return;
        }
        w->active=!w->aborted && !w->committing;
        bool ok=st==ASTER_OK?send(b,q->target,NOTIFY_VALUE,result,JS_UNDEFINED,JS_UNDEFINED):
            send(b,q->target,NOTIFY_ERROR,JS_NewString(ctx,error_name(st)),JS_UNDEFINED,JS_UNDEFINED);
        if(!ok && !w->aborted)fail_work(w,st==ASTER_OK?"AbortError":error_name(st));
        dispose_request(ctx,q);return;
    }
    w->active=false;
    if(!w->aborted){
        AsterStatus st=finish_store(b,w,true);
        if(st!=ASTER_OK)fail_work(w,error_name(st));
    }
    w->delivered_tx=w->upgrade;w->completed=!w->upgrade;
    if(w->mode<OPEN_DB || w->upgrade)
        send(b,w->target,w->aborted?NOTIFY_ABORT:NOTIFY_COMPLETE,w->failure?JS_NewString(ctx,w->failure):JS_NULL,JS_UNDEFINED,JS_UNDEFINED);
    if(w->mode>=OPEN_DB && !w->upgrade){
        if(w->aborted)send(b,w->target,NOTIFY_ERROR,JS_NewString(ctx,w->upgrade?"AbortError":w->failure?w->failure:"AbortError"),JS_UNDEFINED,JS_UNDEFINED);
        else send(b,w->target,NOTIFY_OPEN,JS_NewFloat64(ctx,(double)w->version),JS_UNDEFINED,JS_UNDEFINED);
    }
}
static void run(Aster *owner,void *opaque)
{
    (void)owner;
    ScriptIdb *b=opaque;
    /* Catalog tasks can observe committed versions while an upgrade is open. */
    bool catalog=b->catalog_head!=NULL;
    IdWork *w=catalog?b->catalog_head:b->head;
    if(!w)return;
    script_enter(b->script);step(b,w);script_leave(b->script);
    if(w->completed){
        if(catalog){
            b->catalog_head=w->next;
            if(!b->catalog_head)b->catalog_tail=NULL;
        }else{
            b->head=w->next;
            if(!b->head)b->tail=NULL;
        }
        dispose_work(b,w);
    }
    wake(b);
}

static JSValue call(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    (void)self;AsterScript *s=script_context(ctx);ScriptIdb *b=s->idb;
    if(!argc)return JS_ThrowTypeError(ctx,"Missing IndexedDB argument");
    if(op==B_ENCODE){
        JSValue key=aster_qjs_idb_key(ctx,argv[0]);
        return JS_IsUndefined(key)?error(ctx,"DataError"):key;
    }
    if(op==B_DECODE){AsterIdbBytes v=buffer(ctx,argv[0]);return aster_qjs_idb_read_key(ctx,v.data,v.size);}
    if(op==B_CMP){if(argc<2)return JS_ThrowTypeError(ctx,"Two keys required");return JS_NewInt32(ctx,compare(buffer(ctx,argv[0]),buffer(ctx,argv[1])));}
    if(op==B_START){
        HtmlBuffer site={0};bool mounted=false;AsterStatus st=origin(s,&site,&mounted);
        if(st!=ASTER_OK){
            html_buffer_free(s->owner,&site);
            return st==ASTER_NOMEM?JS_ThrowOutOfMemory(ctx):error(ctx,"SecurityError");
        }
        int mode;double version;
        if(argc<4 || JS_ToInt32(ctx,&mode,argv[0])<0 || JS_ToFloat64(ctx,&version,argv[2])<0){
            html_buffer_free(s->owner,&site);return JS_EXCEPTION;
        }
        if(mode<0 || mode==ASTER_IDB_UPGRADE || mode>LIST_DB || !isfinite(version) || version<0 || version>=0x1p64){
            html_buffer_free(s->owner,&site);return JS_ThrowTypeError(ctx,"Invalid IndexedDB transaction");
        }
        IdWork *w=js_mallocz(ctx,sizeof(*w));
        if(!w){html_buffer_free(s->owner,&site);return JS_EXCEPTION;}
        w->name=name_bytes(ctx,argv[1]);
        if(JS_IsException(w->name)){js_free(ctx,w);html_buffer_free(s->owner,&site);return JS_EXCEPTION;}
        w->origin=site.data;w->origin_size=site.length;w->mounted=mounted;
        w->id=++b->serial;w->mode=mode;w->version=(uint64_t)version;w->active=mode<OPEN_DB;
        w->target=JS_DupValue(ctx,argv[3]);
        if(mode==LIST_DB){
            if(b->catalog_tail)b->catalog_tail->next=w;else b->catalog_head=w;
            b->catalog_tail=w;
        }else{
            if(b->tail)b->tail->next=w;else b->head=w;
            b->tail=w;
        }
        wake(b);return JS_NewUint32(ctx,w->id);
    }
    uint32_t id;if(JS_ToUint32(ctx,&id,argv[0])<0)return JS_EXCEPTION;
    IdWork *w=b->head;while(w && w->id!=id)w=w->next;
    if(!w || w->completed || w->delivered_tx || w->aborted || w->committing)return error(ctx,op==B_ABORT || op==B_COMMIT?"InvalidStateError":"TransactionInactiveError");
    if(op==B_ABORT){w->aborted=true;w->active=false;return JS_UNDEFINED;}
    if(!w->active)return error(ctx,op==B_COMMIT?"InvalidStateError":"TransactionInactiveError");
    if(op==B_CHECK)return JS_UNDEFINED;
    if(op==B_COMMIT){w->committing=true;w->active=false;return JS_UNDEFINED;}
    int action;
    if(argc<3 || JS_ToInt32(ctx,&action,argv[1])<0)return JS_EXCEPTION;
    JSValue store=name_bytes(ctx,argv[2]);
    if(JS_IsException(store))return store;
    if(op==B_SCHEMA && (!w->upgrade || action<0 || action>3 || (action>=2 && argc<4))){
        JS_FreeValue(ctx,store);return error(ctx,"InvalidStateError");
    }
    if(op==B_SCHEMA && action>=2 && !(b->capabilities&ASTER_IDB_HAS_INDEXES)){JS_FreeValue(ctx,store);return error(ctx,"NotSupportedError");}
    if(op!=B_SCHEMA && (op!=B_QUEUE || argc<8)){JS_FreeValue(ctx,store);return JS_ThrowTypeError(ctx,"Invalid request");}
    if(op==B_QUEUE && action>=ADD_VALUE && action<=CLEAR_STORE && w->mode==ASTER_IDB_READ){JS_FreeValue(ctx,store);return error(ctx,"ReadOnlyError");}
    IdRequest *q=js_mallocz(ctx,sizeof(*q));if(!q){JS_FreeValue(ctx,store);return JS_EXCEPTION;}
    *q=(IdRequest){.store=store,.target=JS_UNDEFINED,.index=JS_UNDEFINED,.path=JS_NULL,.after_primary=JS_UNDEFINED,.lower=JS_UNDEFINED,.upper=JS_UNDEFINED,.value=JS_UNDEFINED};
    if(op==B_SCHEMA){
        q->op=MAKE_STORE+action;
        if(action==0 && argc>=5 && !JS_IsUndefined(argv[4])){
            if(!(b->capabilities&ASTER_IDB_HAS_GENERATORS) && argc>=6 && JS_ToBool(ctx,argv[5])){dispose_request(ctx,q);return error(ctx,"NotSupportedError");}
            q->value=pack(ctx,argv[4]);
        }
        if(action>=2)q->index=name_bytes(ctx,argv[3]);
        if(action==2 && argc>=6){q->value=pack(ctx,argv[4]);q->unique=JS_ToBool(ctx,argv[5])>0;}
    }else{
        q->op=action;q->target=JS_DupValue(ctx,argv[3]);q->lower=JS_DupValue(ctx,argv[4]);q->upper=JS_DupValue(ctx,argv[5]);
        if(argc>9 && !JS_IsUndefined(argv[9]))q->index=name_bytes(ctx,argv[9]);
        if(argc>10)q->after_primary=JS_DupValue(ctx,argv[10]);
        uint32_t flags;
        if(JS_ToUint32(ctx,&flags,argv[6])<0 || JS_ToUint32(ctx,&q->limit,argv[7])<0){dispose_request(ctx,q);return JS_EXCEPTION;}
        q->lower_open=(flags&1)!=0;q->upper_open=(flags&2)!=0;q->reverse=(flags&4)!=0;q->unique_direction=(flags&8)!=0;
        if(action==ADD_VALUE || action==PUT_VALUE){
            /* A getter invoked by cloning cannot reenter this transaction. */
            w->active=false;q->value=pack(ctx,argc>8?argv[8]:JS_UNDEFINED);w->active=!w->aborted && !w->committing;
            if(argc>11 && !JS_IsUndefined(argv[11]))q->path=JS_DupValue(ctx,argv[11]);
            q->auto_key=argc>12 && JS_ToBool(ctx,argv[12])>0;
            if(!JS_IsException(q->value) && w->active && prepare_primary(ctx,q,!JS_IsUndefined(argv[4]) && !JS_IsNull(q->path))<0){
                dispose_request(ctx,q);return JS_EXCEPTION;
            }
            if(JS_IsException(q->value) || !w->active){bool exception=JS_IsException(q->value);dispose_request(ctx,q);return exception?JS_EXCEPTION:error(ctx,"TransactionInactiveError");}
        }
    }
    if(JS_IsException(q->index) || JS_IsException(q->value)){dispose_request(ctx,q);return JS_EXCEPTION;}
    if(w->tail)w->tail->next=q;else w->head=q;
    w->tail=q;return JS_UNDEFINED;
}
int script_idb_init(AsterScript *s)
{
    (void)s;
    return 0;
}
int script_idb_materialize(AsterScript *s)
{
    if(!s->config.open_indexed_db)return 0;
    if(s->idb && !JS_IsUndefined(s->idb->notify) && !JS_IsException(s->idb->notify))return 0;
    JSContext *ctx=s->context;
    ScriptIdb *b=s->idb;
    if(!b){
        b=js_mallocz(ctx,sizeof(*b));
        if(!b)return -1;
        s->idb=b;b->script=s;b->notify=JS_UNDEFINED;
    }
    JSValue init=script_eval_builtin(ctx,indexed_db_bytecode,sizeof(indexed_db_bytecode));
    if(JS_IsException(init)){script_idb_destroy(s);return -1;}
    JSValue args[10]={s->helpers};bool failed=false;
    for(int i=0;i<9;++i){args[i+1]=JS_NewCFunctionMagic(ctx,call,"idb",1,JS_CFUNC_generic_magic,i);failed|=JS_IsException(args[i+1]);}
    b->notify=failed?JS_EXCEPTION:JS_Call(ctx,init,JS_UNDEFINED,10,args);
    for(int i=1;i<10;++i)JS_FreeValue(ctx,args[i]);
    JS_FreeValue(ctx,init);
    if(JS_IsException(b->notify)){b->notify=JS_UNDEFINED;script_idb_destroy(s);return -1;}
    return 0;
}
void script_idb_checkpoint(AsterScript *s)
{
    if(!s->idb)return;
    for(IdWork *w=s->idb->head;w;w=w->next){
        if(!w->active)continue;
        w->active=false;
        if(!w->head && !w->aborted)w->committing=true;
    }
}
void script_idb_destroy(AsterScript *s)
{
    ScriptIdb *b=s->idb;if(!b)return;
    aster_deferred_cancel(s->owner,&b->task);if(b->retry)aster_timer_cancel(s->owner,b->retry);
    while(b->head){IdWork *w=b->head;b->head=w->next;dispose_work(b,w);}
    while(b->catalog_head){IdWork *w=b->catalog_head;b->catalog_head=w->next;dispose_work(b,w);}
    JS_FreeValue(s->context,b->notify);js_free(s->context,b);s->idb=NULL;
}
