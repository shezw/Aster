/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "intl_bytecode.inc"
#include "intl_parts.h"
#include "intl_collator.h"
#include "intl_list.h"
#include "intl_locale.h"
#include "qjs_modules.h"
#include <unicode/ucol.h>
#include <limits.h>
#include <math.h>
#include <unicode/ucal.h>
#include <unicode/unum.h>
#include <unicode/stringoptions.h>
#include <unicode/ucurr.h>
#include <unicode/udat.h>
#include <unicode/udatpg.h>
#include <unicode/uloc.h>
#include <unicode/unumberformatter.h>
#include <unicode/upluralrules.h>
#include <unicode/ureldatefmt.h>
#include <unicode/ustring.h>

int32_t aster_icu_canonical_tag(const char *, int32_t, char *, int32_t, UErrorCode *);
JSValue script_intl_locale_settings(JSContext *, JSValueConst, int, JSValueConst *);
static JSClassID formatter_class;
typedef struct {
    UNumberFormatter *number;
    UDateFormat *date;
} Formatter;

static JSValue icu_error(JSContext *ctx, UErrorCode code)
{
    if (code == U_MEMORY_ALLOCATION_ERROR) return JS_ThrowOutOfMemory(ctx);
    return JS_ThrowRangeError(ctx, "Intl: %s", u_errorName(code));
}

static void close_formatter(JSRuntime *rt, JSValue value)
{
    Formatter *f = JS_GetOpaque(value, formatter_class);
    if (!f) return;
    if (f->number) unumf_close(f->number);
    if (f->date) udat_close(f->date);
    js_free_rt(rt, f);
}

JSValue script_intl_text(JSContext *ctx, const UChar *s, int32_t length)
{
    return aster_qjs_from_utf16(ctx,s,(size_t)length);
}

typedef struct { const char *s; size_t n; } TagPart;

static TagPart next_part(const char **remaining)
{
    const char *start=*remaining, *end=strchr(start,'-');
    if (!end) end=start+strlen(start);
    *remaining=*end?end+1:end;
    return (TagPart){start,(size_t)(end-start)};
}

static int letters(TagPart p)
{
    for (size_t i=0;i<p.n;++i) {
        unsigned c=(unsigned char)p.s[i]|32;
        if (c<'a' || c>'z') return 0;
    }
    return p.n!=0;
}

static int language_part(TagPart p)
{
    return (p.n==2 || p.n==3 || (p.n>=5 && p.n<=8)) && letters(p);
}

/* BCP 47 accepts extlangs and additional transformed languages that are
 * outside UTS 35's unicode_locale_id grammar. ICU checks regular BCP 47. */
static int unicode_locale_id(const char *tag)
{
    TagPart part=next_part(&tag);
    if (!language_part(part)) return 0;
    enum { BEFORE_SCRIPT, BEFORE_REGION, BEFORE_VARIANTS } base = BEFORE_SCRIPT;
    const char *variants = NULL;
    int ext=0, first=0, tlang=0;
    while (*tag) {
        part=next_part(&tag);
        if (part.n==1) {
            ext=(unsigned char)part.s[0]|32;
            if (ext=='x') return 1;
            first=1; tlang=0;
        } else {
            /* A three-letter alphabetic subtag after the base language is
             * neither a region nor a variant in UTS 35, even after a region. */
            if (!ext) {
                if (base == BEFORE_SCRIPT && part.n == 4 && letters(part)) base = BEFORE_REGION;
                else if (base <= BEFORE_REGION && ((part.n == 2 && letters(part)) ||
                         (part.n == 3 && strspn(part.s, "0123456789") == 3))) base = BEFORE_VARIANTS;
                else {
                    if (part.n < 4 || part.n > 8 || (part.n == 4 && (part.s[0] < '0' || part.s[0] > '9'))) return 0;
                    base = BEFORE_VARIANTS;
                    if (!variants) variants = part.s;
                    for (const char *v = variants; v < part.s;) {
                        TagPart previous = next_part(&v);
                        if (previous.n != part.n) continue;
                        size_t i = 0;
                        while (i < part.n && (previous.s[i] | 32) == (part.s[i] | 32)) ++i;
                        if (i == part.n) return 0;
                    }
                }
            }
            if (ext=='u' && part.n==2 && !letters((TagPart){part.s+1,1})) return 0;
            if (ext=='t') {
                int field=part.n==2 && letters((TagPart){part.s,1}) && part.s[1]>='0' && part.s[1]<='9';
                if (field) tlang=0;
                else if (first) {
                    if (!language_part(part)) return 0;
                    tlang=1;
                    const char *rest=tag;
                    TagPart next=next_part(&rest);
                    if (next.n==3 && letters(next)) return 0;
                } else if (tlang && part.n==3 && letters(part)) return 0;
            }
            first=0;
        }
    }
    return 1;
}

JSValue script_intl_canonical_tag(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    size_t length;
    const char *input = JS_ToCStringLen(ctx,&length,argv[0]);
    if (!input) return JS_EXCEPTION;
    UErrorCode error = U_ZERO_ERROR;
    char local[ULOC_FULLNAME_CAPACITY], *buffer = local;
    int32_t n = 0;
    if (length > INT32_MAX || strlen(input) != length || !unicode_locale_id(input)) error = U_ILLEGAL_ARGUMENT_ERROR;
    else n = aster_icu_canonical_tag(input,(int32_t)length,local,sizeof(local),&error);
    if (U_SUCCESS(error) && n >= (int32_t)sizeof(local)) {
        buffer = js_malloc(ctx,(size_t)n+1);
        if (buffer) n = aster_icu_canonical_tag(input,(int32_t)length,buffer,n,&error);
    }
    JSValue result = JS_EXCEPTION;
    if (U_FAILURE(error)) result = icu_error(ctx,error);
    else if (buffer) {
        buffer[n] = 0;
        result = script_locale_from_icu(ctx,input,NULL,buffer,n);
    }
    JS_FreeCString(ctx,input);
    if (buffer != local) js_free(ctx,buffer);
    return result;
}

/* The tag has already been canonicalized and stripped of extensions. The
 * available IDs come from each service's own resources. Keep lookup local
 * to this call so process-wide locale or timezone state is never changed. */
static JSValue match_locale(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    size_t length;
    const char *tag = JS_ToCStringLen(ctx,&length,argv[0]);
    if (!tag) return JS_EXCEPTION;
    int32_t service;
    if (JS_ToInt32(ctx,&service,argv[1]) < 0) {JS_FreeCString(ctx,tag); return JS_EXCEPTION;}
    int32_t count = service == 3 ? uloc_countAvailable() :
                    service == 2 ? ucol_countAvailable() : service ? udat_countAvailable() : unum_countAvailable();
    JSValue result = JS_NULL;
    while (length) {
        char maximized[ULOC_FULLNAME_CAPACITY]={0};
        if (memchr(tag,'-',length) && length < ULOC_FULLNAME_CAPACITY) {
            char candidate[ULOC_FULLNAME_CAPACITY];
            memcpy(candidate,tag,length); candidate[length]=0;
            UErrorCode e=U_ZERO_ERROR;
            uloc_addLikelySubtags(candidate,maximized,sizeof(maximized),&e);
            if (U_FAILURE(e)) maximized[0]=0;
        }
        for (int32_t i=0; i<count; ++i) {
            const char *id = service == 3 ? uloc_getAvailable(i) :
                             service == 2 ? ucol_getAvailable(i) : service ? udat_getAvailable(i) : unum_getAvailable(i);
            if (*maximized && !strcmp(id,maximized)) {result=JS_NewStringLen(ctx,tag,length); goto done;}
            if (strlen(id) != length) continue;
            size_t j=0;
            while (j<length && (id[j]==tag[j] || (id[j]=='_' && tag[j]=='-'))) ++j;
            if (j==length) { result=JS_NewStringLen(ctx,tag,length); goto done; }
        }
        while (length && tag[length-1]!='-') --length;
        if (length) --length;
    }
done:
    JS_FreeCString(ctx,tag);
    return result;
}

static JSValue currency_digits(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    const char *code=JS_ToCString(ctx,argv[0]);
    if (!code) return JS_EXCEPTION;
    UChar currency[4]={0};
    u_uastrncpy(currency,code,3);
    JS_FreeCString(ctx,code);
    UErrorCode error=U_ZERO_ERROR;
    int32_t digits=ucurr_getDefaultFractionDigits(currency,&error);
    return JS_NewInt32(ctx,U_FAILURE(error)?2:digits);
}

static JSValue time_zone(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    UErrorCode error=U_ZERO_ERROR;
    UChar input[256], output[256];
    int32_t n=0;
    if (JS_IsUndefined(argv[0])) {
        n=ucal_getDefaultTimeZone(input,256,&error);
    } else {
        size_t len;
        const char *s=JS_ToCStringLen(ctx,&len,argv[0]);
        if (!s) return JS_EXCEPTION;
        if (len>=256 || strlen(s)!=len) error=U_ILLEGAL_ARGUMENT_ERROR;
        else u_strFromUTF8(input,256,&n,s,(int32_t)len,&error);
        JS_FreeCString(ctx,s);
    }
    if (U_SUCCESS(error) && n && (input[0]=='+' || input[0]=='-')) {
        int m=n==6 && input[3]==':'?4:3;
        if ((n!=3 && n!=5 && (n!=6 || m!=4)) || input[1]<'0' || input[1]>'9' || input[2]<'0' || input[2]>'9')
            return JS_ThrowRangeError(ctx,"Invalid time zone offset");
        int hours=(input[1]-'0')*10+input[2]-'0', minutes=0;
        if (n>3) {
            if (input[m]<'0' || input[m]>'9' || input[m+1]<'0' || input[m+1]>'9') return JS_ThrowRangeError(ctx,"Invalid time zone offset");
            minutes=(input[m]-'0')*10+input[m+1]-'0';
        }
        if (hours>23 || minutes>59) return JS_ThrowRangeError(ctx,"Invalid time zone offset");
        char offset[7]={(hours || minutes)?(char)input[0]:'+', (char)input[1], (char)input[2], ':',
            (char)('0'+minutes/10), (char)('0'+minutes%10), 0};
        return JS_NewString(ctx,offset);
    }
    UBool system=0;
    if (U_SUCCESS(error)) {
        int32_t size=ucal_getCanonicalTimeZoneID(input,n,output,256,&system,&error);
        if (!system || U_FAILURE(error)) {
            error=U_ZERO_ERROR;
            UEnumeration *zones=ucal_openTimeZones(&error);
            int32_t zone_length;
            const UChar *zone;
            while (zones && (zone=uenum_unext(zones,&zone_length,&error))) {
                if (n==zone_length && !u_strncasecmp(input,zone,n,U_FOLD_CASE_DEFAULT)) {
                    size=ucal_getCanonicalTimeZoneID(zone,n,output,256,&system,&error);
                    break;
                }
            }
            if (zones) uenum_close(zones);
        }
        n=size;
    }
    if (U_FAILURE(error) || !system) return JS_ThrowRangeError(ctx,"Invalid time zone");
    if (!u_strcmp(output,(const UChar *)u"Etc/UTC") || !u_strcmp(output,(const UChar *)u"Etc/GMT"))
        return JS_NewString(ctx,"UTC");
    return script_intl_text(ctx,output,n);
}

static JSValue create_formatter(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    int date=JS_ToBool(ctx,argv[0]);
    const char *locale=JS_ToCString(ctx,argv[1]), *skeleton=NULL, *tz=NULL;
    JSValue result=JS_EXCEPTION;
    if (!locale) goto done;
    skeleton=JS_ToCString(ctx,argv[2]);
    if (!skeleton) goto done;
    UChar spec[384];
    size_t length=strlen(skeleton);
    if (length>=sizeof(spec)/sizeof(*spec)) { JS_ThrowRangeError(ctx,"Formatting pattern too long"); goto done; }
    u_uastrcpy(spec,skeleton);
    result=JS_NewObjectClass(ctx,formatter_class);
    if (JS_IsException(result)) goto done;
    Formatter *f=js_mallocz(ctx,sizeof(*f));
    UErrorCode error=U_ZERO_ERROR;
    if (!f) goto failed;
    JS_SetOpaque(result,f);
    if (!date) {
        f->number=unumf_openForSkeletonAndLocale(spec,(int32_t)length,locale,&error);
    } else {
        tz=JS_ToCString(ctx,argv[3]);
        if (!tz) goto failed;
        UChar zone[256], pattern[512];
        if (strlen(tz)>=256) { JS_ThrowRangeError(ctx,"Invalid time zone"); goto failed; }
        if (*tz=='+' || *tz=='-') {u_uastrcpy(zone,"GMT"); u_uastrcpy(zone+3,tz);}
        else u_uastrcpy(zone,tz);
        int32_t ds,ts;
        if (JS_ToInt32(ctx,&ds,argv[4]) || JS_ToInt32(ctx,&ts,argv[5])) goto failed;
        if (ds>=0 || ts>=0) f->date=udat_open((UDateFormatStyle)ts,(UDateFormatStyle)ds,locale,zone,-1,NULL,0,&error);
        else {
            UDateTimePatternGenerator *generator=udatpg_open(locale,&error);
            int32_t size=0;
            if (U_SUCCESS(error)) size=udatpg_getBestPatternWithOptions(generator,spec,(int32_t)length,
                                       UDATPG_MATCH_HOUR_FIELD_LENGTH,pattern,512,&error);
            if (generator) udatpg_close(generator);
            if (U_SUCCESS(error)) f->date=udat_open(UDAT_PATTERN,UDAT_PATTERN,locale,zone,-1,pattern,size,&error);
        }
        if (U_SUCCESS(error)) {
            UCalendar *cal=ucal_clone(udat_getCalendar(f->date),&error);
            const char *type=cal && U_SUCCESS(error)?ucal_getType(cal,&error):NULL;
            if (type && !strcmp(type,"gregorian")) {
                ucal_setGregorianChange(cal,-8640000000000000.0,&error);
                if (U_SUCCESS(error)) udat_setCalendar(f->date,cal);
            }
            if (cal) ucal_close(cal);
        }
    }
    if (U_SUCCESS(error)) goto done;
    icu_error(ctx,error);
failed:
    JS_FreeValue(ctx,result);
    result=JS_EXCEPTION;
done:
    JS_FreeCString(ctx,locale); JS_FreeCString(ctx,skeleton); JS_FreeCString(ctx,tz);
    return result;
}

static JSValue format_value(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    Formatter *f=JS_GetOpaque2(ctx,argv[0],formatter_class);
    if (!f) return JS_EXCEPTION;
    UErrorCode error=U_ZERO_ERROR;
    int parts=argc>2 && JS_ToBool(ctx,argv[2]);
    if (f->number) {
        int nan=0,infinite=0,negative=0;
        UFormattedNumber *formatted=unumf_openResult(&error);
        if (U_FAILURE(error)) return icu_error(ctx,error);
        JSValue result=JS_EXCEPTION;
        if (JS_IsString(argv[1]) || JS_IsBigInt(ctx,argv[1])) {
            size_t len;
            const char *s=JS_ToCStringLen(ctx,&len,argv[1]);
            if (!s) goto finish;
            negative=len && *s=='-';
            if (len>INT32_MAX) error=U_ILLEGAL_ARGUMENT_ERROR;
            else unumf_formatDecimal(f->number,s,(int32_t)len,formatted,&error);
            JS_FreeCString(ctx,s);
        } else {
            double value;
            if (JS_ToFloat64(ctx,&value,argv[1])<0) goto finish;
            nan=isnan(value); infinite=isinf(value); negative=signbit(value);
            unumf_formatDouble(f->number,value,formatted,&error);
        }
        int32_t length=0;
        const UFormattedValue *v=unumf_resultAsValue(formatted,&error);
        const UChar *text=U_SUCCESS(error)?ufmtval_getString(v,&length,&error):NULL;
        if (U_FAILURE(error)) result=icu_error(ctx,error);
        else if (parts) result=script_intl_number_parts(ctx,text,length,v,nan,infinite,negative,argc>3 && JS_ToBool(ctx,argv[3]));
        else result=script_intl_text(ctx,text,length);
finish:
        unumf_closeResult(formatted);
        return result;
    }
    double time;
    if (JS_ToFloat64(ctx,&time,argv[1])<0) return JS_EXCEPTION;
    if (!isfinite(time) || fabs(time)>8640000000000000.0) return JS_ThrowRangeError(ctx,"Invalid time value");
    UChar local[256], *buffer=local;
    UFieldPositionIterator *iter=parts?ufieldpositer_open(&error):NULL;
    int32_t n=udat_formatForFields(f->date,trunc(time),local,256,iter,&error);
    if (error==U_BUFFER_OVERFLOW_ERROR) {
        buffer=js_malloc(ctx,(size_t)n*sizeof(*buffer));
        if (!buffer) {if (iter) ufieldpositer_close(iter); return JS_EXCEPTION;}
        error=U_ZERO_ERROR;
        udat_formatForFields(f->date,trunc(time),buffer,n,iter,&error);
    }
    JSValue result=U_FAILURE(error)?icu_error(ctx,error):parts?script_intl_date_parts(ctx,buffer,n,iter):script_intl_text(ctx,buffer,n);
    if (iter) ufieldpositer_close(iter);
    if (buffer!=local) js_free(ctx,buffer);
    return result;
}

static JSValue plural_select(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Missing PluralRules arguments");
    const char *locale = JS_ToCString(ctx, argv[0]);
    if (!locale) return JS_EXCEPTION;
    int ordinal = JS_ToBool(ctx, argv[1]);
    double value = 0;
    if (ordinal < 0 || JS_ToFloat64(ctx, &value, argv[2]) < 0) {
        JS_FreeCString(ctx, locale);
        return JS_EXCEPTION;
    }
    UErrorCode err = U_ZERO_ERROR;
    UPluralRules *rules = uplrules_openForType(locale, ordinal ? UPLURAL_TYPE_ORDINAL : UPLURAL_TYPE_CARDINAL, &err);
    JS_FreeCString(ctx, locale);
    if (U_FAILURE(err)) return icu_error(ctx, err);
    UChar buf[32];
    int32_t len = uplrules_select(rules, value, buf, 32, &err);
    uplrules_close(rules);
    if (U_FAILURE(err)) return icu_error(ctx, err);
    return script_intl_text(ctx, buf, len);
}

static JSValue plural_keywords(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Missing PluralRules arguments");
    const char *locale = JS_ToCString(ctx, argv[0]);
    if (!locale) return JS_EXCEPTION;
    int ordinal = JS_ToBool(ctx, argv[1]);
    if (ordinal < 0) { JS_FreeCString(ctx, locale); return JS_EXCEPTION; }
    UErrorCode err = U_ZERO_ERROR;
    UPluralRules *rules = uplrules_openForType(locale, ordinal ? UPLURAL_TYPE_ORDINAL : UPLURAL_TYPE_CARDINAL, &err);
    JS_FreeCString(ctx, locale);
    if (U_FAILURE(err)) return icu_error(ctx, err);
    UEnumeration *en = uplrules_getKeywords(rules, &err);
    if (U_FAILURE(err)) { uplrules_close(rules); return icu_error(ctx, err); }
    JSValue arr = JS_NewArray(ctx);
    uint32_t idx = 0;
    if (!JS_IsException(arr)) {
        const char *kw;
        int32_t len = 0;
        while ((kw = uenum_next(en, &len, &err)) != NULL && U_SUCCESS(err)) {
            if (JS_SetPropertyUint32(ctx, arr, idx++, JS_NewStringLen(ctx, kw, (size_t)len)) < 0) {
                JS_FreeValue(ctx, arr);
                arr = JS_EXCEPTION;
                break;
            }
        }
    }
    uenum_close(en);
    uplrules_close(rules);
    if (U_FAILURE(err)) { JS_FreeValue(ctx, arr); return icu_error(ctx, err); }
    return arr;
}

static JSValue format_relative_time(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (argc < 5) return JS_ThrowTypeError(ctx, "Missing RelativeTimeFormat arguments");
    const char *locale = JS_ToCString(ctx, argv[0]);
    if (!locale) return JS_EXCEPTION;
    int32_t style_id = 0, numeric_auto = 0, unit_id = 0;
    double value = 0;
    if (JS_ToInt32(ctx, &style_id, argv[1]) < 0 ||
        JS_ToInt32(ctx, &numeric_auto, argv[2]) < 0 ||
        JS_ToFloat64(ctx, &value, argv[3]) < 0 ||
        JS_ToInt32(ctx, &unit_id, argv[4]) < 0) {
        JS_FreeCString(ctx, locale);
        return JS_EXCEPTION;
    }
    static const UDateRelativeDateTimeFormatterStyle styles[] = {
        UDAT_STYLE_LONG, UDAT_STYLE_SHORT, UDAT_STYLE_NARROW
    };
    static const URelativeDateTimeUnit units[] = {
        UDAT_REL_UNIT_YEAR, UDAT_REL_UNIT_QUARTER, UDAT_REL_UNIT_MONTH, UDAT_REL_UNIT_WEEK,
        UDAT_REL_UNIT_DAY, UDAT_REL_UNIT_HOUR, UDAT_REL_UNIT_MINUTE, UDAT_REL_UNIT_SECOND
    };
    if (style_id < 0 || style_id > 2 || unit_id < 0 || unit_id > 7) {
        JS_FreeCString(ctx, locale);
        return JS_ThrowRangeError(ctx, "Invalid relative time option");
    }
    UErrorCode err = U_ZERO_ERROR;
    URelativeDateTimeFormatter *fmt = ureldatefmt_open(locale, NULL, styles[style_id], UDISPCTX_CAPITALIZATION_NONE, &err);
    JS_FreeCString(ctx, locale);
    if (U_FAILURE(err)) return icu_error(ctx, err);
    UChar local[128], *buf = local;
    int32_t cap = 128;
    int32_t n = numeric_auto
        ? ureldatefmt_format(fmt, value, units[unit_id], buf, cap, &err)
        : ureldatefmt_formatNumeric(fmt, value, units[unit_id], buf, cap, &err);
    if (err == U_BUFFER_OVERFLOW_ERROR) {
        buf = js_malloc(ctx, (size_t)(n + 1) * sizeof(*buf));
        if (!buf) { ureldatefmt_close(fmt); return JS_EXCEPTION; }
        err = U_ZERO_ERROR;
        n = numeric_auto
            ? ureldatefmt_format(fmt, value, units[unit_id], buf, n + 1, &err)
            : ureldatefmt_formatNumeric(fmt, value, units[unit_id], buf, n + 1, &err);
    }
    JSValue result = U_FAILURE(err) ? icu_error(ctx, err) : script_intl_text(ctx, buf, n);
    if (buf != local) js_free(ctx, buf);
    ureldatefmt_close(fmt);
    return result;
}

int script_intl_context_init(JSContext *ctx, const char *preferred)
{
    JSRuntime *rt=JS_GetRuntime(ctx);
    JSClassDef def={.class_name="IntlFormatter",.finalizer=close_formatter};
    JS_NewClassID(&formatter_class);
    if ((!JS_IsRegisteredClass(rt,formatter_class) && JS_NewClass(rt,formatter_class,&def)<0) ||
        script_intl_collator_class(rt)<0) return -1;
    JSValue args[]={JS_NewCFunction(ctx,script_intl_canonical_tag,"canonicalTag",1),
        JS_NewCFunction(ctx,match_locale,"matchLocale",2),JS_NewCFunction(ctx,currency_digits,"currencyDigits",1),
        JS_NewCFunction(ctx,time_zone,"timeZone",1),JS_NewCFunction(ctx,create_formatter,"createFormatter",6),
        JS_NewCFunction(ctx,format_value,"formatValue",2),JS_NewString(ctx,preferred),
        JS_NewCFunction(ctx,script_intl_locale_settings,"localeSettings",7),
        JS_NewCFunction(ctx,script_intl_collator,"createCollator",8),
        JS_NewCFunction(ctx,script_intl_bound_compare,"bindCompare",1),
        JS_NewCFunction(ctx,script_intl_register_collator,"registerCollator",2),
        JS_NewCFunction(ctx,script_intl_collator_options,"collatorOptions",1),
        JS_NewCFunction(ctx,script_intl_list_register,"registerListFormat",2),
        JS_NewCFunction(ctx,script_intl_list_format,"formatList",4),
        JS_NewCFunction(ctx,script_intl_list_options,"listOptions",1),
        JS_NewCFunction(ctx,script_intl_locale_register,"registerLocale",0),
        JS_NewCFunction(ctx,script_intl_locale_tag,"localeTag",1),
        JS_NewCFunction(ctx,plural_select,"pluralSelect",3),
        JS_NewCFunction(ctx,plural_keywords,"pluralKeywords",2),
        JS_NewCFunction(ctx,format_relative_time,"formatRelativeTime",5)};
    int status=-1;
    for (size_t i=0;i<sizeof(args)/sizeof(*args);++i) if (JS_IsException(args[i])) goto done;
    JSValue init=script_eval_builtin(ctx,intl_bytecode,sizeof(intl_bytecode));
    if (!JS_IsException(init)) {
        JSValue ret=JS_Call(ctx,init,JS_UNDEFINED,sizeof(args)/sizeof(*args),args);
        status=JS_IsException(ret)?-1:0;
        JS_FreeValue(ctx,ret);
    }
    JS_FreeValue(ctx,init);
done:
    for (size_t i=0;i<sizeof(args)/sizeof(*args);++i) JS_FreeValue(ctx,args[i]);
    return status;
}
