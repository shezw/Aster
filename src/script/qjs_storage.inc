/* Aster | Structured session state for the pinned QuickJS data writer | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Included after QuickJS's private built-ins. Raw JS pointers and executable
 * code are never written into a session entry. Keep container identities
 * before visiting their children, including self-referential Maps and Sets. */
#include <stdbool.h>
static int storage_properties(BCWriterState *s, JSValueConst obj, int kind)
{
    JSContext *ctx=s->ctx;
    JSPropertyEnum *keys=NULL;
    uint32_t count, length;
    if(kind==JS_CLASS_ARRAY){
        if(js_get_length32(ctx,&length,obj))return -1;
        bc_put_leb128(s,length);
    }
    if(JS_GetOwnPropertyNames(ctx,&keys,&count,obj,JS_GPN_STRING_MASK|JS_GPN_ENUM_ONLY)<0)return -1;
    int ret=0;
    for(uint32_t i=0;i<count && ret==0;++i){
        JSAtom key=keys[i].atom;
        int present=JS_GetOwnProperty(ctx,NULL,obj,key);
        if(present<=0){ret=present;continue;}
        JSValue value=JS_GetProperty(ctx,obj,key);
        if(JS_IsException(value)){ret=-1;break;}
        bc_put_u8(s,1);
        ret=bc_put_atom(s,key);
        if(ret==0)ret=JS_WriteObjectRec(s,value);
        JS_FreeValue(ctx,value);
    }
    bc_put_u8(s,0);
    JS_FreePropertyEnum(ctx,keys,count);
    return ret;
}
static int storage_collection(BCWriterState *s, JSObject *p)
{
    JSMapState *map=p->u.map_state;
    /* A nested getter can clear or grow the collection. Snapshot entries
     * before recursively invoking any user code. */
    const size_t stride=p->class_id==JS_CLASS_MAP?2:1;
    if(map->record_count>SIZE_MAX/stride/sizeof(JSValue)){JS_ThrowOutOfMemory(s->ctx);return -1;}
    size_t n=(size_t)map->record_count*stride;
    JSValue *values=n?js_malloc(s->ctx,n*sizeof(*values)):NULL;
    if(n && !values)return -1;
    size_t count=0;
    struct list_head *pos;
    list_for_each(pos,&map->records){
        JSMapRecord *record=list_entry(pos,JSMapRecord,link);
        if(record->empty)continue;
        values[count++]=JS_DupValue(s->ctx,record->key);
        if(stride==2)values[count++]=JS_DupValue(s->ctx,record->value);
    }
    bc_put_leb128(s,(uint32_t)(count/stride));
    int ret=0;
    for(size_t i=0;i<count;++i){
        if(ret==0)ret=JS_WriteObjectRec(s,values[i]);
        JS_FreeValue(s->ctx,values[i]);
    }
    js_free(s->ctx,values);
    return ret;
}
static const JSAtom storage_error_fields[]={JS_ATOM_message,JS_ATOM_stack,JS_ATOM_cause};
static int storage_error_object(BCWriterState *s,JSValueConst obj)
{
    static const char *const names[]={"EvalError","RangeError","ReferenceError","SyntaxError","TypeError","URIError"};
    JSContext *ctx=s->ctx;
    JSValue name=JS_GetProperty(ctx,obj,JS_ATOM_name);
    if(JS_IsException(name))return -1;
    uint8_t type=JS_NATIVE_ERROR_COUNT;
    if(JS_IsString(name)){
        size_t length;
        const char *str=JS_ToCStringLen(ctx,&length,name);
        if(!str){JS_FreeValue(ctx,name);return -1;}
        for(size_t i=0;i<countof(names);++i)if(length==strlen(names[i]) && !memcmp(str,names[i],length))type=(uint8_t)i;
        JS_FreeCString(ctx,str);
    }
    JS_FreeValue(ctx,name);bc_put_u8(s,type);
    for(size_t i=0;i<countof(storage_error_fields);++i){
        JSPropertyDescriptor desc;
        int present=JS_GetOwnProperty(ctx,&desc,obj,storage_error_fields[i]);
        if(present<0)return -1;
        bool data=present && !(desc.flags&JS_PROP_GETSET);
        if(i==1 && data && !JS_IsString(desc.value))data=false;
        bc_put_u8(s,data);
        int ret=0;
        if(data){
            JSValue v=i==0?JS_ToString(ctx,desc.value):JS_DupValue(ctx,desc.value);
            ret=JS_IsException(v)?-1:JS_WriteObjectRec(s,v);
            JS_FreeValue(ctx,v);
        }
        if(present)js_free_desc(ctx,&desc);
        if(ret<0)return ret;
    }
    return 0;
}
static int aster_write_storage_object(BCWriterState *s, JSValueConst obj)
{
    JSObject *p=JS_VALUE_GET_OBJ(obj);
    const int kind=p->class_id;
    if(kind==JS_CLASS_ARRAY_BUFFER && s->transfers){
        int index=js_object_list_find(s->ctx,s->transfers,p);
        if(index>=0){
            /* Class zero is reserved for an out-of-band transfer. */
            bc_put_u8(s,BC_TAG_ASTER_STORAGE);bc_put_u8(s,0);
            bc_put_leb128(s,(uint32_t)index);
            return 0;
        }
    }
    /* Existing data tags preserve numeric, boxed and buffer values. */
    switch(kind){
    case JS_CLASS_DATE: case JS_CLASS_NUMBER: case JS_CLASS_STRING:
    case JS_CLASS_BOOLEAN: case JS_CLASS_BIG_INT:return 1;
    case JS_CLASS_ARRAY_BUFFER:
        if(!p->u.array_buffer->detached)return 1;
        break;
    case JS_CLASS_OBJECT: case JS_CLASS_ARRAY: case JS_CLASS_MAP: case JS_CLASS_SET:
    case JS_CLASS_REGEXP: case JS_CLASS_DATAVIEW: case JS_CLASS_ERROR:
        bc_put_u8(s,BC_TAG_ASTER_STORAGE);bc_put_u8(s,kind);
        if(kind==JS_CLASS_OBJECT || kind==JS_CLASS_ARRAY)return storage_properties(s,obj,kind);
        if(kind==JS_CLASS_MAP || kind==JS_CLASS_SET)return storage_collection(s,p);
        if(kind==JS_CLASS_ERROR)return storage_error_object(s,obj);
        if(kind==JS_CLASS_REGEXP){
            JSRegExp *re=&p->u.regexp;
            bc_put_leb128(s,(uint32_t)lre_get_flags(re->bytecode->u.str8));
            return JS_WriteObjectRec(s,JS_MKPTR(JS_TAG_STRING,re->pattern));
        }
        /* fall through to view encoding */
        goto view;
    default:
        if(kind>=JS_CLASS_UINT8C_ARRAY && kind<=JS_CLASS_FLOAT64_ARRAY){
            if(typed_array_is_oob(p))break;
            bc_put_u8(s,BC_TAG_ASTER_STORAGE);bc_put_u8(s,kind);
view:       {
                JSTypedArray *v=p->u.typed_array;
                JSArrayBuffer *buffer=v->buffer->u.array_buffer;
                if(buffer->detached || v->offset>buffer->byte_length ||
                   (!v->track_rab && (uint64_t)v->offset+v->length>buffer->byte_length))break;
                bc_put_leb128(s,v->offset);
                bc_put_u8(s,v->track_rab);
                bc_put_leb128(s,kind==JS_CLASS_DATAVIEW?v->length:p->u.array.count);
                return JS_WriteObjectRec(s,JS_MKPTR(JS_TAG_OBJECT,v->buffer));
            }
        }
        break;
    }
    *s->storage_error=1;
    return -1;
}
static JSValue aster_read_storage_object(BCReaderState *s)
{
    JSContext *ctx=s->ctx;
    uint8_t kind;
    uint32_t length;
    if(bc_get_u8(s,&kind))return JS_EXCEPTION;
    if(kind==0){
        uint32_t index;
        if(bc_get_leb128(s,&index))return JS_EXCEPTION;
        if(index>=s->transfer_count)return JS_ThrowTypeError(ctx,"Invalid transferred buffer index");
        JSValue buffer=s->transfers[index];
        if(BC_add_object_ref(s,buffer))return JS_EXCEPTION;
        return JS_DupValue(ctx,buffer);
    }
    if(kind==JS_CLASS_ERROR){
        uint8_t type;
        if(bc_get_u8(s,&type))return JS_EXCEPTION;
        JSValue obj=type<=JS_URI_ERROR?JS_NewObjectProtoClass(ctx,ctx->native_error_proto[type],JS_CLASS_ERROR):JS_NewError(ctx);
        if(JS_IsException(obj))return obj;
        if(BC_add_object_ref(s,obj))goto failed_error;
        for(size_t i=0;i<countof(storage_error_fields);++i){
            uint8_t present;if(bc_get_u8(s,&present))goto failed_error;
            if(!present)continue;
            JSValue v=JS_ReadObjectRec(s);
            if(JS_IsException(v) || JS_DefinePropertyValue(ctx,obj,storage_error_fields[i],v,JS_PROP_WRITABLE|JS_PROP_CONFIGURABLE)<0)goto failed_error;
        }
        return obj;
failed_error:
        JS_FreeValue(ctx,obj);return JS_EXCEPTION;
    }
    if(kind==JS_CLASS_OBJECT || kind==JS_CLASS_ARRAY){
        JSValue obj=kind==JS_CLASS_ARRAY?JS_NewArray(ctx):JS_NewObject(ctx);
        if(JS_IsException(obj))return obj;
        if(BC_add_object_ref(s,obj))goto failed_props;
        if(kind==JS_CLASS_ARRAY){
            if(bc_get_leb128(s,&length) || JS_SetProperty(ctx,obj,JS_ATOM_length,JS_NewUint32(ctx,length))<0)goto failed_props;
        }
        for(;;){
            uint8_t more;JSAtom key;
            if(bc_get_u8(s,&more))goto failed_props;
            if(!more)return obj;
            if(bc_get_atom(s,&key))goto failed_props;
            JSValue value=JS_ReadObjectRec(s);
            int ret=JS_IsException(value)?-1:JS_DefinePropertyValue(ctx,obj,key,value,JS_PROP_C_W_E);
            JS_FreeAtom(ctx,key);
            if(ret<0)goto failed_props;
        }
failed_props:
        JS_FreeValue(ctx,obj);return JS_EXCEPTION;
    }
    if(kind==JS_CLASS_MAP || kind==JS_CLASS_SET){
        int magic=kind==JS_CLASS_SET?MAGIC_SET:0;
        if(bc_get_leb128(s,&length))return JS_EXCEPTION;
        JSValue obj=js_map_constructor(ctx,JS_UNDEFINED,0,NULL,magic);
        if(JS_IsException(obj))return obj;
        if(BC_add_object_ref(s,obj))goto failed_map;
        for(uint32_t i=0;i<length;++i){
            JSValue args[2]={JS_ReadObjectRec(s),JS_UNDEFINED};
            if(JS_IsException(args[0]))goto failed_map;
            if(!magic)args[1]=JS_ReadObjectRec(s);
            JSValue ret=JS_IsException(args[1])?JS_EXCEPTION:js_map_set(ctx,obj,magic?1:2,args,magic);
            JS_FreeValue(ctx,args[0]);JS_FreeValue(ctx,args[1]);
            if(JS_IsException(ret))goto failed_map;
            JS_FreeValue(ctx,ret);
        }
        return obj;
failed_map:
        JS_FreeValue(ctx,obj);return JS_EXCEPTION;
    }
    if(kind==JS_CLASS_REGEXP){
        uint32_t flags;
        if(bc_get_leb128(s,&flags))return JS_EXCEPTION;
        char text[9];size_t used=0;
        const int bits[]={LRE_FLAG_INDICES,LRE_FLAG_GLOBAL,LRE_FLAG_IGNORECASE,LRE_FLAG_MULTILINE,
                          LRE_FLAG_DOTALL,LRE_FLAG_UNICODE,LRE_FLAG_UNICODE_SETS,LRE_FLAG_STICKY};
        for(size_t i=0;i<8;++i)if(flags&bits[i])text[used++]="dgimsuvy"[i];
        JSValue args[2]={JS_ReadObjectRec(s),JS_UNDEFINED};
        if(JS_IsException(args[0]))return JS_EXCEPTION;
        args[1]=JS_NewStringLen(ctx,text,used);
        JSValue bytecode=JS_IsException(args[1])?JS_EXCEPTION:js_compile_regexp(ctx,args[0],args[1]);
        JS_FreeValue(ctx,args[1]);
        if(JS_IsException(bytecode)){JS_FreeValue(ctx,args[0]);return JS_EXCEPTION;}
        JSValue obj=JS_NewRegexp(ctx,args[0],bytecode);
        if(!JS_IsException(obj) && BC_add_object_ref(s,obj)){JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
        return obj;
    }
    if(kind>=JS_CLASS_UINT8C_ARRAY && kind<=JS_CLASS_DATAVIEW){
        uint32_t offset;uint8_t automatic;
        if(bc_get_leb128(s,&offset) || bc_get_u8(s,&automatic) || bc_get_leb128(s,&length))return JS_EXCEPTION;
        uint32_t index=s->objects_count;
        if(BC_add_object_ref1(s,NULL))return JS_EXCEPTION;
        JSValue args[]={JS_ReadObjectRec(s),JS_NewUint32(ctx,offset),automatic?JS_UNDEFINED:JS_NewUint32(ctx,length)};
        if(JS_IsException(args[0]))return JS_EXCEPTION;
        JSValue obj=kind==JS_CLASS_DATAVIEW?js_dataview_constructor(ctx,JS_UNDEFINED,automatic?2:3,args):
                     js_typed_array_constructor(ctx,JS_UNDEFINED,automatic?2:3,args,kind);
        JS_FreeValue(ctx,args[0]);
        if(!JS_IsException(obj))s->objects[index]=JS_VALUE_GET_OBJ(obj);
        return obj;
    }
    return JS_ThrowTypeError(ctx,"Invalid session state record");
}
