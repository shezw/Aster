/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Included in the locked QuickJS translation unit. Window code can read the
 * first nine captures of the last successful built-in match. The constructor
 * and the stored strings belong to this realm. */
static void aster_set_captures(JSContext *ctx, JSValueConst *groups, int count)
{
    for(int i=0;i<count || i<ctx->aster_capture_count;++i){
        JSString *next=NULL;
        if(i<count && JS_IsString(groups[i]))
            next=JS_VALUE_GET_STRING(JS_DupValue(ctx,groups[i]));
        if(ctx->aster_capture[i])
            JS_FreeValue(ctx,JS_MKPTR(JS_TAG_STRING,ctx->aster_capture[i]));
        ctx->aster_capture[i]=next;
    }
    ctx->aster_capture_count=count;
}

static JSValue aster_read_capture(JSContext *ctx, JSValueConst self, int index)
{
    if(!js_same_value(ctx,self,ctx->regexp_ctor))
        return JS_ThrowTypeError(ctx,"Expected RegExp constructor");
    JSString *value=ctx->aster_capture[index];
    return value?JS_DupValue(ctx,JS_MKPTR(JS_TAG_STRING,value)):JS_AtomToString(ctx,JS_ATOM_empty_string);
}

int aster_qjs_enable_regexp_captures(JSContext *ctx)
{
    static const JSCFunctionListEntry properties[]={
        JS_CGETSET_MAGIC_DEF("$1",aster_read_capture,NULL,0),
        JS_CGETSET_MAGIC_DEF("$2",aster_read_capture,NULL,1),
        JS_CGETSET_MAGIC_DEF("$3",aster_read_capture,NULL,2),
        JS_CGETSET_MAGIC_DEF("$4",aster_read_capture,NULL,3),
        JS_CGETSET_MAGIC_DEF("$5",aster_read_capture,NULL,4),
        JS_CGETSET_MAGIC_DEF("$6",aster_read_capture,NULL,5),
        JS_CGETSET_MAGIC_DEF("$7",aster_read_capture,NULL,6),
        JS_CGETSET_MAGIC_DEF("$8",aster_read_capture,NULL,7),
        JS_CGETSET_MAGIC_DEF("$9",aster_read_capture,NULL,8)
    };
    int rc=JS_SetPropertyFunctionList(ctx,ctx->regexp_ctor,properties,countof(properties));
    if(rc>=0)ctx->aster_capture_enabled=1;
    return rc;
}

/* String replacement's fast path doesn't construct match arrays or call JS.
 * Only materialize captures of its final successful match. Never pin a large
 * input string merely because a small substring matched. */
static int aster_replace_captures(JSContext *ctx, JSString *source, uint8_t **pairs, int count)
{
    JSValue values[9];
    for(int i=0;i<count;++i){
        uint8_t *start=pairs[2*i],*end=pairs[2*i+1];
        values[i]=JS_UNDEFINED;
        if(start && end && start!=end){
            values[i]=js_sub_string(ctx,source,(start-source->u.str8)>>source->is_wide_char,
                                    (end-source->u.str8)>>source->is_wide_char);
            if(JS_IsException(values[i])){
                for(int j=0;j<i;++j)JS_FreeValue(ctx,values[j]);
                return -1;
            }
        }
    }
    aster_set_captures(ctx,values,count);
    for(int i=0;i<count;++i)JS_FreeValue(ctx,values[i]);
    return 0;
}
