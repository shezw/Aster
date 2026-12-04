/* Aster | Locale-aware string comparison | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "intl_collator.h"
#include "qjs_modules.h"
#include <string.h>
#include <unicode/ucol.h>
#include <unicode/uloc.h>


static JSClassID collator_class, instance_class;
typedef struct { JSValue settings, bound; } Instance;

static void free_instance(JSRuntime *rt, JSValue value)
{
    Instance *i = JS_GetOpaque(value,instance_class);
    if (i) {
        JS_FreeValueRT(rt,i->settings);
        JS_FreeValueRT(rt,i->bound);
        js_free_rt(rt,i);
    }
}

static void mark_instance(JSRuntime *rt, JSValueConst value, JS_MarkFunc *mark)
{
    Instance *i = JS_GetOpaque(value,instance_class);
    if (i) {JS_MarkValue(rt,i->settings,mark); JS_MarkValue(rt,i->bound,mark);}
}
static void close_collator(JSRuntime *rt, JSValue value)
{
    (void)rt;
    UCollator *coll = JS_GetOpaque(value, collator_class);
    if (coll) ucol_close(coll);
}

int script_intl_collator_class(JSRuntime *rt)
{
    JSClassDef def = {.class_name = "IntlCollator", .finalizer = close_collator};
    JS_NewClassID(&collator_class);
    if (!JS_IsRegisteredClass(rt,collator_class) && JS_NewClass(rt,collator_class,&def)<0) return -1;
    JSClassDef wrapper = {.class_name="Collator",.finalizer=free_instance,.gc_mark=mark_instance};
    JS_NewClassID(&instance_class);
    return JS_IsRegisteredClass(rt,instance_class) ? 0 : JS_NewClass(rt,instance_class,&wrapper);
}

/* Only advertise collation types that ICU actually implements for this locale.
 * Special search/standard types are chosen by usage and are never options. */
static int available(const char *locale, const char *type, UErrorCode *error)
{
    if (!type || !*type || !strcmp(type,"search") || !strcmp(type,"standard")) return 0;
    UEnumeration *names = ucol_getKeywordValuesForLocale("collation", locale, 0, error);
    int found = 0;
    const char *name;
    while (names && (name = uenum_next(names, NULL, error))) {
        const char *canonical = uloc_toUnicodeLocaleType("co", name);
        if (canonical && !strcmp(type, canonical)) {found = 1; break;}
    }
    if (names) uenum_close(names);
    return found;
}

static const char *extension(const char *locale, const char *key, char buffer[64])
{
    UErrorCode error = U_ZERO_ERROR;
    int32_t n = uloc_getKeywordValue(locale, uloc_toLegacyKey(key), buffer, 64, &error);
    if (U_FAILURE(error) || n <= 0 || n >= 64) return NULL;
    return uloc_toUnicodeLocaleType(key, buffer);
}

static void set_keyword(char *locale, int32_t cap, const char *key, const char *value, UErrorCode *error)
{
    uloc_setKeywordValue(uloc_toLegacyKey(key), uloc_toLegacyType(key, value), locale, cap, error);
}

static int text_field(JSContext *ctx, JSValue object, const char *key, const char *text)
{
    JSValue value = JS_NewString(ctx,text);
    return JS_IsException(value) ? -1 : JS_SetPropertyStr(ctx,object,key,value);
}

JSValue script_intl_collator(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    /* base, requested, usage, collation, numeric, caseFirst, sensitivity, punctuation */
    const char *args[8] = {0};
    char *requested = NULL;
    UCollator *coll = NULL;
    JSValue result = JS_EXCEPTION;
    UErrorCode error = U_ZERO_ERROR;
    for (int i=0; i<7; i++) {
        if (!JS_IsUndefined(argv[i])) {
            args[i] = JS_ToCString(ctx,argv[i]);
            if (!args[i]) goto done;
        }
    }
    requested = script_intl_locale_id(ctx,args[1]);
    if (!requested) goto done;
    /* The matched base comes from ICU's finite available-locale list. The only
     * keywords copied into either ID are individually verified below. */
    char used[512], exposed[512], tag[512];
    uloc_forLanguageTag(args[0], used, sizeof(used), NULL, &error);
    if (U_FAILURE(error) || error == U_STRING_NOT_TERMINATED_WARNING) goto failed;
    strcpy(exposed, used);
    int search = !strcmp(args[2],"search");
    char co_buf[64], kn_buf[64], kf_buf[64];
    const char *co = extension(requested,"co",co_buf);
    if (!available(used,co,&error)) co = NULL;
    int keep_co = co != NULL;
    if (available(used,args[3],&error) && (!co || strcmp(co,args[3]))) {
        co = args[3]; keep_co = 0;
    }
    const char *kn = extension(requested,"kn",kn_buf);
    if (kn && strcmp(kn,"true") && strcmp(kn,"false")) kn = NULL;
    int keep_kn = kn != NULL;
    if (args[4] && (!kn || strcmp(args[4],kn))) {kn = args[4]; keep_kn = 0;}
    const char *kf = extension(requested,"kf",kf_buf);
    if (kf && strcmp(kf,"upper") && strcmp(kf,"lower") && strcmp(kf,"false")) kf = NULL;
    int keep_kf = kf != NULL;
    if (args[5] && (!kf || strcmp(args[5],kf))) {kf = args[5]; keep_kf = 0;}
    if (keep_co) set_keyword(exposed,sizeof(exposed),"co",co,&error);
    if (keep_kn) set_keyword(exposed,sizeof(exposed),"kn",kn,&error);
    if (keep_kf) set_keyword(exposed,sizeof(exposed),"kf",kf,&error);
    if (search || co) set_keyword(used,sizeof(used),"co",search ? "search" : co,&error);
    uloc_toLanguageTag(exposed,tag,sizeof(tag),1,&error);
    coll = ucol_open(used,&error);
    if (!coll || U_FAILURE(error)) goto failed;
    ucol_setAttribute(coll,UCOL_NORMALIZATION_MODE,UCOL_ON,&error);
    if (kn) ucol_setAttribute(coll,UCOL_NUMERIC_COLLATION,!strcmp(kn,"true") ? UCOL_ON : UCOL_OFF,&error);
    if (kf) ucol_setAttribute(coll,UCOL_CASE_FIRST,!strcmp(kf,"upper") ? UCOL_UPPER_FIRST :
                               !strcmp(kf,"lower") ? UCOL_LOWER_FIRST : UCOL_OFF,&error);
    const char *sensitivity = args[6];
    if (!sensitivity && !search) sensitivity = "variant";
    if (sensitivity) {
        UCollationStrength strength = !strcmp(sensitivity,"variant") ? UCOL_TERTIARY :
                                      !strcmp(sensitivity,"accent") ? UCOL_SECONDARY : UCOL_PRIMARY;
        ucol_setStrength(coll,strength);
        ucol_setAttribute(coll,UCOL_CASE_LEVEL,!strcmp(sensitivity,"case") ? UCOL_ON : UCOL_OFF,&error);
    } else {
        UCollationStrength strength = ucol_getStrength(coll);
        sensitivity = strength == UCOL_PRIMARY ?
            (ucol_getAttribute(coll,UCOL_CASE_LEVEL,&error)==UCOL_ON ? "case" : "base") :
            strength == UCOL_SECONDARY ? "accent" : "variant";
    }
    if (!JS_IsUndefined(argv[7])) {
        ucol_setAttribute(coll,UCOL_ALTERNATE_HANDLING,JS_ToBool(ctx,argv[7]) ? UCOL_SHIFTED : UCOL_NON_IGNORABLE,&error);
    }
    UColAttributeValue case_first = ucol_getAttribute(coll,UCOL_CASE_FIRST,&error);
    int numeric = ucol_getAttribute(coll,UCOL_NUMERIC_COLLATION,&error) == UCOL_ON;
    int punctuation = ucol_getAttribute(coll,UCOL_ALTERNATE_HANDLING,&error) == UCOL_SHIFTED;
    if (U_FAILURE(error)) goto failed;
    result = JS_NewObjectProtoClass(ctx,JS_NULL,collator_class);
    if (JS_IsException(result)) goto done;
    JS_SetOpaque(result,coll);
    coll = NULL;
    if (text_field(ctx,result,"locale",tag)<0 || text_field(ctx,result,"usage",args[2])<0 ||
        text_field(ctx,result,"sensitivity",sensitivity)<0 ||
        JS_SetPropertyStr(ctx,result,"ignorePunctuation",JS_NewBool(ctx,punctuation))<0 ||
        text_field(ctx,result,"collation",!search && co ? co : "default")<0 ||
        JS_SetPropertyStr(ctx,result,"numeric",JS_NewBool(ctx,numeric))<0 ||
        text_field(ctx,result,"caseFirst",case_first == UCOL_UPPER_FIRST ? "upper" :
                   case_first == UCOL_LOWER_FIRST ? "lower" : "false")<0) {
        JS_FreeValue(ctx,result); result = JS_EXCEPTION;
    }
    goto done;
failed:
    if (error == U_MEMORY_ALLOCATION_ERROR) JS_ThrowOutOfMemory(ctx);
    else JS_ThrowRangeError(ctx,"ICU collation: %s",u_errorName(error));
done:
    if (coll) ucol_close(coll);
    js_free(ctx,requested);
    for (int i=0; i<7; i++) JS_FreeCString(ctx,args[i]);
    return result;
}

/* Hold flat engine strings while ICU is reading them. UTF-16 storage is
 * borrowed directly; Latin-1 labels only need widening, never UTF-8 decoding. */
typedef struct { UChar local[96], *heap; const UChar *data; int32_t length; } CompareString;

static int compare_string(JSContext *ctx, JSValueConst flat, CompareString *out)
{
    AsterQJSStringView view = aster_qjs_string_view(flat);
    out->length = (int32_t)view.length;
    if (view.wide) {out->data = view.wide; return 0;}
    UChar *wide = out->local;
    if (view.length > sizeof(out->local)/sizeof(out->local[0])) {
        wide = out->heap = js_malloc(ctx,view.length*sizeof(UChar));
        if (!wide) return -1;
    }
    for (size_t i=0; i<view.length; i++) wide[i] = view.bytes[i];
    out->data = wide;
    return 0;
}

static JSValue compare(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)self; (void)argc; (void)magic;
    UCollator *coll = JS_GetOpaque(data[0],collator_class);
    JSValue left = JS_ToString(ctx,argv[0]);
    if (JS_IsException(left)) return left;
    JSValue right = JS_ToString(ctx,argv[1]), result = JS_EXCEPTION;
    CompareString a = {0}, b = {0};
    if (!JS_IsException(right) && compare_string(ctx,left,&a)==0 && compare_string(ctx,right,&b)==0) {
        result = JS_NewInt32(ctx,ucol_strcoll(coll,a.data,a.length,b.data,b.length));
    }
    js_free(ctx,b.heap); js_free(ctx,a.heap);
    JS_FreeValue(ctx,right); JS_FreeValue(ctx,left);
    return result;
}

static JSValue construct(JSContext *ctx, JSValueConst target, int argc, JSValueConst *argv)
{
    JSValue object = aster_qjs_object_from_constructor(ctx,target,instance_class);
    if (JS_IsException(object)) return object;
    Instance *i = js_malloc(ctx,sizeof(*i));
    if (!i) {JS_FreeValue(ctx,object); return JS_EXCEPTION;}
    JSValue init = JS_GetClassProto(ctx,collator_class);
    i->settings = JS_Call(ctx,init,JS_UNDEFINED,argc,argv);
    i->bound = JS_UNDEFINED;
    JS_FreeValue(ctx,init);
    if (JS_IsException(i->settings)) {
        js_free(ctx,i); JS_FreeValue(ctx,object); return JS_EXCEPTION;
    }
    JS_SetOpaque(object,i);
    return object;
}

JSValue script_intl_register_collator(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    JSValue ctor = JS_NewCFunction2(ctx,construct,"Collator",0,JS_CFUNC_constructor_or_func,0);
    if (JS_IsException(ctor)) return ctor;
    if (JS_SetConstructor(ctx,ctor,argv[1])<0) {JS_FreeValue(ctx,ctor); return JS_EXCEPTION;}
    /* Settings handles always have a null prototype. Their per-realm class
     * slot roots the intrinsic initializer independently of global Intl. */
    JS_SetClassProto(ctx,collator_class,JS_DupValue(ctx,argv[0]));
    JS_SetClassProto(ctx,instance_class,JS_DupValue(ctx,argv[1]));
    return ctor;
}

JSValue script_intl_collator_options(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    Instance *i = JS_GetOpaque2(ctx,argv[0],instance_class);
    return i ? JS_DupValue(ctx,i->settings) : JS_EXCEPTION;
}

JSValue script_intl_bound_compare(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    Instance *i = JS_GetOpaque2(ctx,argv[0],instance_class);
    if (!i) return JS_EXCEPTION;
    if (JS_IsUndefined(i->bound)) {
        JSValue fn = JS_NewCFunctionData(ctx,compare,2,0,1,&i->settings);
        if (JS_IsException(fn)) return fn;
        i->bound = fn;
    }
    return JS_DupValue(ctx,i->bound);
}
