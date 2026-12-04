/* Aster | ECMA-402 list formatting with ICU | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "intl_list.h"
#include "intl_parts.h"
#include "qjs_modules.h"
#include <limits.h>
#include <unicode/ulistformatter.h>

typedef struct {
    UListFormatter *icu;
    JSValue locale;
    int type, style;
} ListFormat;

static JSClassID list_class, binding_class;
static const char *const types[] = {"conjunction","disjunction","unit"};
static const char *const styles[] = {"long","short","narrow"};

static JSValue icu_failure(JSContext *ctx, UErrorCode error)
{
    return error == U_MEMORY_ALLOCATION_ERROR ? JS_ThrowOutOfMemory(ctx) :
           JS_ThrowRangeError(ctx,"ICU list formatting: %s",u_errorName(error));
}

static void close_list(JSRuntime *rt, JSValue value)
{
    ListFormat *f = JS_GetOpaque(value,list_class);
    if (!f) return;
    if (f->icu) ulistfmt_close(f->icu);
    JS_FreeValueRT(rt,f->locale);
    js_free_rt(rt,f);
}

static int index_option(JSContext *ctx, JSValue options, uint32_t index, int32_t *out)
{
    JSValue v = JS_GetPropertyUint32(ctx,options,index);
    int status = JS_IsException(v) ? -1 : JS_ToInt32(ctx,out,v);
    JS_FreeValue(ctx,v);
    return status;
}

static JSValue construct(JSContext *ctx, JSValueConst target, int argc, JSValueConst *argv)
{
    JSValue object = aster_qjs_object_from_constructor(ctx,target,list_class);
    if (JS_IsException(object)) return object;
    JSValue init = JS_GetClassProto(ctx,binding_class);
    JSValue options = JS_Call(ctx,init,JS_UNDEFINED,argc,argv);
    JS_FreeValue(ctx,init);
    if (JS_IsException(options)) goto fail;
    ListFormat *f = js_mallocz(ctx,sizeof(*f));
    if (!f) goto fail;
    JS_SetOpaque(object,f);
    f->locale = JS_GetPropertyUint32(ctx,options,0);
    if (JS_IsException(f->locale) || index_option(ctx,options,1,&f->type)<0 ||
        index_option(ctx,options,2,&f->style)<0) goto fail;
    if ((unsigned)f->type >= 3 || (unsigned)f->style >= 3) {
        JS_ThrowInternalError(ctx,"Invalid list format configuration"); goto fail;
    }
    const char *locale = JS_ToCString(ctx,f->locale);
    if (!locale) goto fail;
    UErrorCode error = U_ZERO_ERROR;
    const UListFormatterType kind[] = {ULISTFMT_TYPE_AND,ULISTFMT_TYPE_OR,ULISTFMT_TYPE_UNITS};
    const UListFormatterWidth width[] = {ULISTFMT_WIDTH_WIDE,ULISTFMT_WIDTH_SHORT,ULISTFMT_WIDTH_NARROW};
    f->icu = ulistfmt_openForType(locale,kind[f->type],width[f->style],&error);
    JS_FreeCString(ctx,locale);
    if (U_FAILURE(error)) {icu_failure(ctx,error); goto fail;}
    JS_FreeValue(ctx,options);
    return object;
fail:
    JS_FreeValue(ctx,options);
    JS_FreeValue(ctx,object);
    return JS_EXCEPTION;
}

JSValue script_intl_list_register(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    JSRuntime *rt = JS_GetRuntime(ctx);
    JSClassDef def = {.class_name="ListFormat",.finalizer=close_list};
    JSClassDef bindings = {.class_name="IntlListBindings"};
    JS_NewClassID(&list_class);
    JS_NewClassID(&binding_class);
    if ((!JS_IsRegisteredClass(rt,list_class) && JS_NewClass(rt,list_class,&def)<0) ||
        (!JS_IsRegisteredClass(rt,binding_class) && JS_NewClass(rt,binding_class,&bindings)<0))
        return JS_ThrowOutOfMemory(ctx);
    JSValue ctor = JS_NewCFunction2(ctx,construct,"ListFormat",0,JS_CFUNC_constructor,0);
    if (JS_IsException(ctor)) return ctor;
    if (JS_SetConstructor(ctx,ctor,argv[1])<0) {JS_FreeValue(ctx,ctor); return JS_EXCEPTION;}
    JS_SetClassProto(ctx,list_class,JS_DupValue(ctx,argv[1]));
    JS_SetClassProto(ctx,binding_class,JS_DupValue(ctx,argv[0]));
    return ctor;
}

static int field(JSContext *ctx, JSValue object, const char *name, JSValue value)
{
    return JS_IsException(value) ? -1 : JS_DefinePropertyValueStr(ctx,object,name,value,JS_PROP_C_W_E);
}

JSValue script_intl_list_options(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    ListFormat *f = JS_GetOpaque2(ctx,argv[0],list_class);
    if (!f) return JS_EXCEPTION;
    JSValue obj = JS_NewObject(ctx);
    if (JS_IsException(obj)) return obj;
    if (field(ctx,obj,"locale",JS_DupValue(ctx,f->locale))<0 ||
        field(ctx,obj,"type",JS_NewString(ctx,types[f->type]))<0 ||
        field(ctx,obj,"style",JS_NewString(ctx,styles[f->style]))<0) {
        JS_FreeValue(ctx,obj); return JS_EXCEPTION;
    }
    return obj;
}

static JSValue formatted(JSContext *ctx, UFormattedList *result, int parts)
{
    UErrorCode error = U_ZERO_ERROR;
    const UFormattedValue *value = ulistfmt_resultAsValue(result,&error);
    int32_t length = 0;
    const UChar *text = ufmtval_getString(value,&length,&error);
    if (U_FAILURE(error)) return icu_failure(ctx,error);
    if (!parts) return script_intl_text(ctx,text,length);
    JSValue array = JS_NewArray(ctx);
    if (JS_IsException(array)) return array;
    UConstrainedFieldPosition *pos = ucfpos_open(&error);
    ucfpos_constrainCategory(pos,UFIELD_CATEGORY_LIST,&error);
    uint32_t index = 0;
    while (ufmtval_nextPosition(value,pos,&error)) {
        int32_t start,end;
        ucfpos_getIndexes(pos,&start,&end,&error);
        int element = ucfpos_getField(pos,&error) == ULISTFMT_ELEMENT_FIELD;
        if (U_FAILURE(error)) break;
        if (script_intl_append_part(ctx,array,index++,element?"element":"literal",text+start,end-start)<0) {
            JS_FreeValue(ctx,array); array=JS_EXCEPTION; break;
        }
    }
    if (pos) ucfpos_close(pos);
    if (U_FAILURE(error)) {JS_FreeValue(ctx,array); return icu_failure(ctx,error);}
    return array;
}

/* ICU accepts a vector of UTF-16 pointers with explicit lengths. Keep each
 * flattened engine string alive until ICU has consumed all the inputs. */
static JSValue format_strings(JSContext *ctx, ListFormat *f, JSValue list, uint32_t n, int parts)
{
    enum { SMALL = 8 };
    JSValue flat_stack[SMALL], *flat = flat_stack;
    const UChar *ptr_stack[SMALL], **ptr = ptr_stack;
    int32_t len_stack[SMALL], *len = len_stack;
    UChar small[128], *scratch = small;
    JSValue output = JS_EXCEPTION;
    UFormattedList *result = NULL;
    size_t latin = 0;
    uint32_t held = 0;
    if (n>SMALL) {
        if ((size_t)n>SIZE_MAX/(sizeof(*flat)+sizeof(*ptr)+sizeof(*len))) return JS_ThrowOutOfMemory(ctx);
        flat = js_malloc(ctx,n*(sizeof(*flat)+sizeof(*ptr)+sizeof(*len)));
        if (!flat) return JS_EXCEPTION;
        ptr = (const UChar **)(flat+n);
        len = (int32_t *)(ptr+n);
    }
    for (uint32_t i=0; i<n; i++) {
        JSValue item = JS_GetPropertyUint32(ctx,list,i);
        if (JS_IsException(item)) goto done;
        flat[i] = JS_ToString(ctx,item);
        JS_FreeValue(ctx,item);
        if (JS_IsException(flat[i])) goto done;
        held++;
        AsterQJSStringView v = aster_qjs_string_view(flat[i]);
        ptr[i] = v.wide;
        len[i] = (int32_t)v.length;
        if (!v.wide) {
            if (v.length > INT32_MAX-latin) {JS_ThrowOutOfMemory(ctx); goto done;}
            latin += v.length;
        }
    }
    if (latin > sizeof(small)/sizeof(small[0])) {
        scratch = js_malloc(ctx,latin*sizeof(*scratch));
        if (!scratch) goto done;
    }
    UChar *next = scratch;
    for (uint32_t i=0; i<n; i++) if (!ptr[i]) {
        const uint8_t *bytes = aster_qjs_string_view(flat[i]).bytes;
        ptr[i] = next;
        for (int32_t j=0; j<len[i]; j++) *next++ = bytes[j];
    }
    UErrorCode error = U_ZERO_ERROR;
    result = ulistfmt_openResult(&error);
    if (U_SUCCESS(error)) ulistfmt_formatStringsToResult(f->icu,ptr,len,(int32_t)n,result,&error);
    output = U_FAILURE(error) ? icu_failure(ctx,error) : formatted(ctx,result,parts);
done:
    if (result) ulistfmt_closeResult(result);
    if (scratch != small) js_free(ctx,scratch);
    for (uint32_t i=0; i<held; i++) JS_FreeValue(ctx,flat[i]);
    if (flat != flat_stack) js_free(ctx,flat);
    return output;
}

JSValue script_intl_list_format(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    ListFormat *f = JS_GetOpaque2(ctx,argv[0],list_class);
    if (!f) return JS_EXCEPTION;
    JSValue list = JS_Call(ctx,argv[2],JS_UNDEFINED,1,&argv[1]);
    if (JS_IsException(list)) return list;
    JSValue length = JS_GetPropertyStr(ctx,list,"length"), result = JS_EXCEPTION;
    uint32_t count;
    if (!JS_IsException(length) && JS_ToUint32(ctx,&count,length)==0)
        result = count > INT32_MAX ? JS_ThrowRangeError(ctx,"List too long") :
                 format_strings(ctx,f,list,count,JS_ToBool(ctx,argv[3]));
    JS_FreeValue(ctx,length);
    JS_FreeValue(ctx,list);
    return result;
}
