/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "intl_parts.h"
#include <unicode/udat.h>
#include <unicode/unum.h>
#include <string.h>

enum Part { LITERAL, INTEGER, GROUP, DECIMAL, FRACTION, CURRENCY, UNIT, PERCENT, NAN_PART, INF_PART,
            PLUS_SIGN, MINUS_SIGN, EXP_SYMBOL, EXP_MINUS, EXP_INTEGER, COMPACT,
            ERA, YEAR, MONTH, DAY, WEEKDAY, DAY_PERIOD, HOUR, MINUTE, SECOND, SUBSECOND, ZONE, YEAR_NAME, RELATED_YEAR };
static const char *const names[]={"literal","integer","group","decimal","fraction","currency","unit","percentSign","nan","infinity",
    "plusSign","minusSign","exponentSeparator","exponentMinusSign","exponentInteger","compact",
    "era","year","month","day","weekday","dayPeriod","hour","minute","second","fractionalSecond","timeZoneName","yearName","relatedYear"};

int script_intl_append_part(JSContext *ctx, JSValue array, uint32_t index, const char *name,
                       const UChar *text, int32_t length)
{
    JSValue item=JS_NewObject(ctx);
    if (JS_IsException(item)) return -1;
    JSValue type=JS_NewString(ctx,name);
    if (JS_IsException(type) || JS_DefinePropertyValueStr(ctx,item,"type",type,JS_PROP_C_W_E)<0) goto fail;
    JSValue value=script_intl_text(ctx,text,length);
    if (JS_IsException(value) || JS_DefinePropertyValueStr(ctx,item,"value",value,JS_PROP_C_W_E)<0) goto fail;
    return JS_DefinePropertyValueUint32(ctx,array,index,item,JS_PROP_C_W_E);
fail:
    JS_FreeValue(ctx,item);
    return -1;
}

static int append_part(JSContext *ctx, JSValue array, uint32_t index, enum Part kind,
                       const UChar *text, int32_t length)
{
    return script_intl_append_part(ctx,array,index,names[kind],text,length);
}

JSValue script_intl_number_parts(JSContext *ctx, const UChar *text, int32_t n, const UFormattedValue *value,
                                 int nan, int infinite, int negative, int unit)
{
    uint8_t *kinds=js_mallocz(ctx,(size_t)n+1);
    if (!kinds) return JS_EXCEPTION;
    UErrorCode error=U_ZERO_ERROR;
    UConstrainedFieldPosition *pos=ucfpos_open(&error);
    if (pos) ucfpos_constrainCategory(pos,UFIELD_CATEGORY_NUMBER,&error);
    while (U_SUCCESS(error) && ufmtval_nextPosition(value,pos,&error)) {
        int32_t start,end;
        ucfpos_getIndexes(pos,&start,&end,&error);
        int field=ucfpos_getField(pos,&error);
        if (U_FAILURE(error) || start<0 || end>n || start>=end) continue;
        enum Part kind;
        switch (field) {
        case UNUM_INTEGER_FIELD: kind=nan?NAN_PART:infinite?INF_PART:INTEGER; break;
        case UNUM_FRACTION_FIELD: kind=FRACTION; break;
        case UNUM_DECIMAL_SEPARATOR_FIELD: kind=DECIMAL; break;
        case UNUM_GROUPING_SEPARATOR_FIELD: kind=GROUP; break;
        case UNUM_SIGN_FIELD: kind=negative?MINUS_SIGN:PLUS_SIGN; break;
        case UNUM_EXPONENT_SIGN_FIELD: kind=EXP_MINUS; break;
        case UNUM_EXPONENT_FIELD: kind=EXP_INTEGER; break;
        case UNUM_EXPONENT_SYMBOL_FIELD: kind=EXP_SYMBOL; break;
        case UNUM_CURRENCY_FIELD: kind=CURRENCY; break;
        case UNUM_PERCENT_FIELD: kind=unit?UNIT:PERCENT; break;
        case UNUM_MEASURE_UNIT_FIELD: kind=UNIT; break;
        case UNUM_COMPACT_FIELD: kind=COMPACT; break;
        default: continue;
        }
        /* ICU reports a single integer spanning its nested grouping fields. */
        if (field==UNUM_INTEGER_FIELD) {
            for (int32_t i=start;i<end;++i) if (!kinds[i]) kinds[i]=(uint8_t)kind;
        } else memset(kinds+start,kind,(size_t)(end-start));
    }
    if (pos) ucfpos_close(pos);
    JSValue result=U_FAILURE(error)?JS_ThrowInternalError(ctx,"Intl fields: %s",u_errorName(error)):JS_NewArray(ctx);
    if (!JS_IsException(result)) {
        uint32_t index=0;
        for (int32_t i=0,j;i<n;i=j) {
            for (j=i+1;j<n && kinds[j]==kinds[i];++j) {}
            if (append_part(ctx,result,index++,(enum Part)kinds[i],text+i,j-i)<0) {
                JS_FreeValue(ctx,result); result=JS_EXCEPTION; break;
            }
        }
    }
    js_free(ctx,kinds);
    return result;
}

static enum Part date_kind(int f)
{
    switch (f) {
    case UDAT_ERA_FIELD: return ERA;
    case UDAT_YEAR_FIELD: case UDAT_EXTENDED_YEAR_FIELD: return YEAR;
    case UDAT_RELATED_YEAR_FIELD: return RELATED_YEAR;
    case UDAT_YEAR_NAME_FIELD: return YEAR_NAME;
    case UDAT_MONTH_FIELD: case UDAT_STANDALONE_MONTH_FIELD: return MONTH;
    case UDAT_DATE_FIELD: return DAY;
    case UDAT_DAY_OF_WEEK_FIELD: case UDAT_DOW_LOCAL_FIELD: case UDAT_STANDALONE_DAY_FIELD: return WEEKDAY;
    case UDAT_HOUR1_FIELD: case UDAT_HOUR0_FIELD: case UDAT_HOUR_OF_DAY0_FIELD: case UDAT_HOUR_OF_DAY1_FIELD: return HOUR;
    case UDAT_MINUTE_FIELD: return MINUTE;
    case UDAT_SECOND_FIELD: return SECOND;
    case UDAT_FRACTIONAL_SECOND_FIELD: return SUBSECOND;
    case UDAT_AM_PM_FIELD: case UDAT_AM_PM_MIDNIGHT_NOON_FIELD: case UDAT_FLEXIBLE_DAY_PERIOD_FIELD: return DAY_PERIOD;
    case UDAT_TIMEZONE_FIELD: case UDAT_TIMEZONE_GENERIC_FIELD: case UDAT_TIMEZONE_RFC_FIELD:
    case UDAT_TIMEZONE_SPECIAL_FIELD: case UDAT_TIMEZONE_LOCALIZED_GMT_OFFSET_FIELD:
    case UDAT_TIMEZONE_ISO_FIELD: case UDAT_TIMEZONE_ISO_LOCAL_FIELD: return ZONE;
    default: return LITERAL;
    }
}

JSValue script_intl_date_parts(JSContext *ctx, const UChar *text, int32_t n, UFieldPositionIterator *iter)
{
    JSValue result=JS_NewArray(ctx);
    if (JS_IsException(result)) return result;
    int32_t at=0, start,end,f;
    uint32_t index=0;
    while ((f=ufieldpositer_next(iter,&start,&end))>=0) {
        if (start<at || end>n || start>=end) continue;
        if (start>at && append_part(ctx,result,index++,LITERAL,text+at,start-at)<0) goto fail;
        if (append_part(ctx,result,index++,date_kind(f),text+start,end-start)<0) goto fail;
        at=end;
    }
    if (at<n && append_part(ctx,result,index,LITERAL,text+at,n-at)<0) goto fail;
    return result;
fail:
    JS_FreeValue(ctx,result);
    return JS_EXCEPTION;
}
