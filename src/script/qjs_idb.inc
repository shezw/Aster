/* Aster | Ordered IndexedDB key encoding on the engine's internal slots | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
enum { IDBK_NUMBER=1, IDBK_DATE, IDBK_STRING, IDBK_BINARY, IDBK_ARRAY };

/* Every variable-length item ends with a zero marker. Data units have a
 * nonzero marker so prefixes, embedded NULs and nested arrays sort correctly. */
static int idbk_write(JSContext *ctx,JSValueConst v,DynBuf *out,JSObjectList *seen)
{
    if(js_check_stack_overflow(ctx->rt,0)){JS_ThrowStackOverflow(ctx);return -1;}
    JSObject *p=JS_IsObject(v)?JS_VALUE_GET_OBJ(v):NULL;
    int kind=p?p->class_id:0;
    if(JS_IsNumber(v) || kind==JS_CLASS_DATE){
        double n;uint64_t bits;
        if(JS_ToFloat64(ctx,&n,kind==JS_CLASS_DATE?p->u.object_data:v)<0)return -1;
        if(isnan(n))return 1;
        if(n==0)n=0; /* canonical +0 */
        memcpy(&bits,&n,8);
        bits=(bits>>63)?~bits:(bits^((uint64_t)1<<63));
        dbuf_putc(out,kind==JS_CLASS_DATE?IDBK_DATE:IDBK_NUMBER);
        for(int shift=56;shift>=0;shift-=8)dbuf_putc(out,(uint8_t)(bits>>shift));
    }else if(JS_IsString(v)){
        JSValue flat=JS_ToString(ctx,v);
        if(JS_IsException(flat))return -1;
        AsterQJSStringView s=aster_qjs_string_view(flat);
        dbuf_putc(out,IDBK_STRING);
        for(size_t i=0;i<s.length && !out->error;++i){
            uint16_t u=s.wide?s.wide[i]:s.bytes[i];
            uint8_t bytes[3]={1,(uint8_t)(u>>8),(uint8_t)u};
            dbuf_put(out,bytes,3);
        }
        JS_FreeValue(ctx,flat);dbuf_putc(out,0);
    }else if(kind==JS_CLASS_ARRAY_BUFFER || (kind>=JS_CLASS_UINT8C_ARRAY && kind<=JS_CLASS_DATAVIEW)){
        size_t offset=0,n;JSArrayBuffer *b;
        if(kind==JS_CLASS_ARRAY_BUFFER){b=p->u.array_buffer;n=b->byte_length;}
        else{
            JSTypedArray *view=p->u.typed_array;
            if(view->buffer->class_id==JS_CLASS_SHARED_ARRAY_BUFFER)return 1;
            b=view->buffer->u.array_buffer;offset=view->offset;
            n=view->track_rab?(offset<=b->byte_length?b->byte_length-offset:0):view->length;
            if(view->track_rab && kind!=JS_CLASS_DATAVIEW)n=(size_t)p->u.array.count<<typed_array_size_log2(kind);
            if(offset>b->byte_length || n>b->byte_length-offset)n=0;
        }
        if(b->detached)return 1;
        dbuf_putc(out,IDBK_BINARY);
        for(size_t i=0;i<n && !out->error;++i){uint8_t pair[]={1,b->data[offset+i]};dbuf_put(out,pair,2);}
        dbuf_putc(out,0);
    }else if(kind==JS_CLASS_ARRAY){
        if(js_object_list_find(ctx,seen,p)>=0)return 1;
        if(js_object_list_add(ctx,seen,p)<0)return -1;
        JS_DupValue(ctx,v); /* getters can remove previously visited subarrays */
        uint32_t length;
        if(js_get_length32(ctx,&length,v)<0)return -1;
        dbuf_putc(out,IDBK_ARRAY);
        for(uint32_t i=0;i<length && !out->error;++i){
            JSAtom atom=JS_NewAtomUInt32(ctx,i);
            if(!atom)return -1;
            int own=JS_GetOwnProperty(ctx,NULL,v,atom);
            JSValue item=own>0?JS_GetProperty(ctx,v,atom):JS_UNDEFINED;
            JS_FreeAtom(ctx,atom);
            if(own<=0)return own<0?-1:1;
            int rc=JS_IsException(item)?-1:idbk_write(ctx,item,out,seen);
            JS_FreeValue(ctx,item);if(rc)return rc;
        }
        dbuf_putc(out,0);
    }else return 1;
    if(out->error){JS_ThrowOutOfMemory(ctx);return -1;}
    return 0;
}

int aster_qjs_idb_key_object(JSValueConst value)
{
    JSClassID type=JS_GetClassID(value);
    return type==JS_CLASS_OBJECT || type==JS_CLASS_ARRAY;
}

JSValue aster_qjs_idb_key(JSContext *ctx,JSValueConst input)
{
    DynBuf out;js_dbuf_init(ctx,&out);
    JSObjectList seen;js_object_list_init(&seen);
    int rc=idbk_write(ctx,input,&out,&seen);
    for(int i=0;i<seen.object_count;++i)JS_FreeValue(ctx,JS_MKPTR(JS_TAG_OBJECT,seen.object_tab[i].obj));
    js_object_list_end(ctx,&seen);
    JSValue result=rc<0?JS_EXCEPTION:rc?JS_UNDEFINED:JS_NewArrayBufferCopy(ctx,out.buf,out.size);
    dbuf_free(&out);return result;
}

static JSValue idbk_read(JSContext *ctx,const uint8_t **cursor,const uint8_t *end)
{
    if(js_check_stack_overflow(ctx->rt,0))return JS_ThrowStackOverflow(ctx);
    const uint8_t *p=*cursor;
    if(p==end)goto invalid;
    uint8_t kind=*p++;
    if(kind==IDBK_NUMBER || kind==IDBK_DATE){
        if(end-p<8)goto invalid;
        uint64_t bits=0;for(unsigned i=0;i<8;++i)bits=(bits<<8)|*p++;
        bits=(bits>>63)?(bits^((uint64_t)1<<63)):~bits;
        double n;memcpy(&n,&bits,8);
        if(isnan(n))goto invalid;
        *cursor=p;return kind==IDBK_DATE?JS_NewDate(ctx,n):JS_NewFloat64(ctx,n);
    }
    if(kind==IDBK_STRING || kind==IDBK_BINARY){
        size_t unit=kind==IDBK_STRING?3:2,n=0;const uint8_t *base=p;
        while(p<end && *p==1 && (size_t)(end-p)>=unit){p+=unit;++n;}
        if(p==end || *p++)goto invalid;
        *cursor=p;
        if(kind==IDBK_STRING){
            StringBuffer s;if(string_buffer_init(ctx,&s,0))return JS_EXCEPTION;
            for(size_t i=0;i<n;++i)string_buffer_putc16(&s,((uint16_t)base[3*i+1]<<8)|base[3*i+2]);
            return string_buffer_end(&s);
        }
        uint8_t *bytes=js_malloc(ctx,n?n:1);if(!bytes)return JS_EXCEPTION;
        for(size_t i=0;i<n;++i)bytes[i]=base[2*i+1];
        JSValue value=JS_NewArrayBuffer(ctx,bytes,n,js_array_buffer_free,NULL,FALSE);
        if(JS_IsException(value))js_free(ctx,bytes);
        return value;
    }
    if(kind==IDBK_ARRAY){
        JSValue array=JS_NewArray(ctx);if(JS_IsException(array))return array;
        uint32_t index=0;
        while(p<end && *p){
            JSValue value=idbk_read(ctx,&p,end);
            if(JS_IsException(value) || JS_DefinePropertyValueUint32(ctx,array,index++,value,JS_PROP_C_W_E)<0){
                JS_FreeValue(ctx,array);return JS_EXCEPTION;
            }
        }
        if(p<end){*cursor=p+1;return array;}
        JS_FreeValue(ctx,array);
    }
invalid:
    return JS_ThrowTypeError(ctx,"Invalid stored database key");
}
JSValue aster_qjs_idb_read_key(JSContext *ctx,const uint8_t *p,size_t n)
{
    if(!p || !n)return JS_ThrowTypeError(ctx,"Empty stored key");
    const uint8_t *end=p+n;
    JSValue value=idbk_read(ctx,&p,end);
    if(!JS_IsException(value) && p!=end){JS_FreeValue(ctx,value);return JS_ThrowTypeError(ctx,"Trailing key bytes");}
    return value;
}
