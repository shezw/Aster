/* Aster | Structured cloning and ArrayBuffer transfer in the target realm | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

/* Convert the entire Web IDL sequence before reporting duplicate or
 * non-transferable objects. Iterating the sequence can invoke application code. */
static int clone_transfer_list(JSContext *ctx,JSValueConst options,JSObjectList *list,int *uncloneable)
{
    if(JS_IsNull(options) || JS_IsUndefined(options))return 0;
    if(!JS_IsObject(options)){
        JS_ThrowTypeError(ctx,"structuredClone options must be a dictionary");
        return -1;
    }
    JSValue sequence=JS_GetPropertyStr(ctx,options,"transfer");
    if(JS_IsException(sequence))return -1;
    if(JS_IsUndefined(sequence))return 0;
    if(!JS_IsObject(sequence)){
        JS_FreeValue(ctx,sequence);
        JS_ThrowTypeError(ctx,"transfer must be an iterable object");
        return -1;
    }
    JSValue iterator=JS_GetIterator(ctx,sequence,FALSE);
    JS_FreeValue(ctx,sequence);
    if(JS_IsException(iterator))return -1;
    JSValue next=JS_GetProperty(ctx,iterator,JS_ATOM_next);
    int status=-1;
    bool invalid=false;
    if(!JS_IsException(next)){
        for(;;){
            BOOL done;
            JSValue item=JS_IteratorNext(ctx,iterator,next,0,NULL,&done);
            if(JS_IsException(item))break;
            if(done){*uncloneable=invalid;status=invalid?-1:0;break;}
            if(!JS_IsObject(item)){
                JS_FreeValue(ctx,item);
                JS_ThrowTypeError(ctx,"transfer entries must be objects");
                break;
            }
            JSObject *p=JS_VALUE_GET_OBJ(item);
            if(invalid || p->class_id!=JS_CLASS_ARRAY_BUFFER || js_object_list_find(ctx,list,p)>=0){
                invalid=true;
                JS_FreeValue(ctx,item);
            }else if(js_object_list_add(ctx,list,p)<0){
                JS_FreeValue(ctx,item);
                break;
            }
            /* For valid entries list owns the iterator's reference until cleanup. */
        }
    }
    JS_FreeValue(ctx,next);JS_FreeValue(ctx,iterator);
    return status;
}

JSValue aster_qjs_structured_clone(JSContext *ctx,JSValueConst value,JSValueConst options,int *uncloneable)
{
    JSObjectList list;
    js_object_list_init(&list);
    JSValue result=JS_EXCEPTION,*moved=NULL;
    uint8_t *bytes=NULL;
    size_t length=0;
    int count=0;
    *uncloneable=0;
    if(clone_transfer_list(ctx,options,&list,uncloneable)<0)goto cleanup;
    if(!list.object_count && !JS_IsObject(value) && !JS_IsSymbol(value)){
        result=JS_DupValue(ctx,value);
        goto cleanup;
    }
    bytes=aster_write_object(ctx,&length,value,JS_WRITE_OBJ_REFERENCE,NULL,NULL,uncloneable,&list);
    if(!bytes)goto cleanup;
    if(list.object_count){
        moved=js_malloc(ctx,sizeof(*moved)*(size_t)list.object_count);
        if(!moved)goto cleanup;
    }
    /* A getter can mutate a listed buffer while serializing the graph.
     * Move its final backing store exactly once, in transfer-list order. */
    for(;count<list.object_count;++count){
        JSObject *p=list.object_tab[count].obj;
        if(p->u.array_buffer->detached){*uncloneable=1;goto cleanup;}
        moved[count]=js_array_buffer_transfer(ctx,JS_MKPTR(JS_TAG_OBJECT,p),0,NULL,0);
        if(JS_IsException(moved[count]))goto cleanup;
    }
    result=aster_read_object(ctx,bytes,length,JS_READ_OBJ_REFERENCE|ASTER_QJS_READ_STORAGE,moved,count);
cleanup:
    js_free(ctx,bytes);
    for(int i=0;i<count;++i)JS_FreeValue(ctx,moved[i]);
    js_free(ctx,moved);
    for(int i=0;i<list.object_count;++i)JS_FreeValue(ctx,JS_MKPTR(JS_TAG_OBJECT,list.object_tab[i].obj));
    js_object_list_end(ctx,&list);
    return result;
}
