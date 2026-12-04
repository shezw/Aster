/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "intl_collator.h"
#include <limits.h>
#include <string.h>
#include <unicode/ucal.h>
#include <unicode/udatpg.h>
#include <unicode/uloc.h>
#include <unicode/unumsys.h>

/* Only values enumerated by ICU below are written into these locale IDs. */
enum { ID_CAPACITY = 512, KEY_CAPACITY = 96 };
static const char *const cycles[]={"h11","h12","h23","h24"};

static int supported_value(int key, const char *locale, const char *value)
{
    if (!value || !*value || strlen(value)>=KEY_CAPACITY) return 0;
    UErrorCode error=U_ZERO_ERROR;
    if (key==0) {
        UEnumeration *cal=ucal_getKeywordValuesForLocale("calendar",locale,0,&error);
        const char *name;
        int found=0;
        while (cal && (name=uenum_next(cal,NULL,&error))) {
            const char *type=uloc_toUnicodeLocaleType("calendar",name);
            if (type && !strcmp(type,value)) {found=1; break;}
        }
        if (cal) uenum_close(cal);
        return found;
    }
    if (key==1) {
        UNumberingSystem *system=unumsys_openByName(value,&error);
        int found=U_SUCCESS(error) && system && !unumsys_isAlgorithmic(system);
        if (system) unumsys_close(system);
        return found;
    }
    for (int i=0;i<4;++i) if (!strcmp(value,cycles[i])) return 1;
    return 0;
}

char *script_intl_locale_id(JSContext *ctx, const char *tag)
{
    UErrorCode e=U_ZERO_ERROR;
    int32_t n=uloc_forLanguageTag(tag,NULL,0,NULL,&e);
    if ((U_FAILURE(e) && e!=U_BUFFER_OVERFLOW_ERROR) || n==INT32_MAX) {
        JS_ThrowRangeError(ctx,"Invalid locale ID"); return NULL;
    }
    char *id=js_malloc(ctx,(size_t)n+1);
    if (!id) return NULL;
    e=U_ZERO_ERROR;
    uloc_forLanguageTag(tag,id,n+1,NULL,&e);
    if (U_FAILURE(e)) {js_free(ctx,id); JS_ThrowRangeError(ctx,"Invalid locale ID"); return NULL;}
    return id;
}

JSValue script_intl_locale_settings(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self; (void)argc;
    const char *input[7]={0};
    const int date=JS_ToBool(ctx,argv[2]);
    char *requested=NULL;
    JSValue result=JS_EXCEPTION;
    for (int i=0;i<7;++i) {
        if (i==2 || i==5 || JS_IsUndefined(argv[i])) continue;
        input[i]=JS_ToCString(ctx,argv[i]);
        if (!input[i]) goto done;
    }
    requested=script_intl_locale_id(ctx,input[1]);
    if (!requested) goto done;
    UErrorCode error=U_ZERO_ERROR;
    char used[ID_CAPACITY], exposed[ID_CAPACITY], tag[ID_CAPACITY];
    uloc_forLanguageTag(input[0],used,sizeof(used),NULL,&error);
    if (U_FAILURE(error)) goto failed;
    strcpy(exposed,used);
    const char *keys[]={"calendar","numbers","hours"};
    const int indices[]={3,4,6};
    for (int k=0;k<3;++k) {
        if (!date && k!=1) continue;
        char extension[KEY_CAPACITY]={0};
        UErrorCode e=U_ZERO_ERROR;
        uloc_getKeywordValue(requested,keys[k],extension,sizeof(extension),&e);
        const char *value=U_SUCCESS(e) && supported_value(k,used,extension)?extension:NULL;
        int retain=value!=NULL;
        const char *override=input[indices[k]];
        if (k==0) {
            if (override) override=uloc_toUnicodeLocaleType("calendar",override);
            const char *canonical=uloc_toUnicodeLocaleType("calendar",extension);
            if (canonical && supported_value(0,used,canonical)) {value=canonical; retain=1;}
        }
        if (k==2 && !JS_IsUndefined(argv[5])) continue;
        if (override && (!value || strcmp(value,override)) && supported_value(k,used,override)) {
            value=override; retain=0;
        }
        if (value) {
            const char *legacy=uloc_toLegacyType(keys[k],value);
            uloc_setKeywordValue(keys[k],legacy,used,sizeof(used),&error);
            if (retain) uloc_setKeywordValue(keys[k],legacy,exposed,sizeof(exposed),&error);
        }
    }
    result=JS_NewObjectProto(ctx,JS_NULL);
    if (JS_IsException(result)) goto done;
    uloc_toLanguageTag(exposed,tag,sizeof(tag),1,&error);
    if (U_FAILURE(error)) goto failed;
    if (JS_SetPropertyStr(ctx,result,"locale",JS_NewString(ctx,tag))<0) goto property_error;
    UNumberingSystem *ns=unumsys_open(used,&error);
    if (!ns || U_FAILURE(error)) {if (ns) unumsys_close(ns); goto failed;}
    JSValue numbering=JS_NewString(ctx,unumsys_getName(ns));
    unumsys_close(ns);
    if (JS_IsException(numbering) || JS_SetPropertyStr(ctx,result,"numberingSystem",numbering)<0) goto property_error;
    if (date) {
        UCalendar *cal=ucal_open(NULL,0,used,UCAL_DEFAULT,&error);
        const char *type=cal?ucal_getType(cal,&error):NULL;
        const char *ca=type?uloc_toUnicodeLocaleType("calendar",type):NULL;
        JSValue calendar=ca?JS_NewString(ctx,ca):JS_UNDEFINED;
        if (cal) ucal_close(cal);
        if (U_FAILURE(error) || !ca) {JS_FreeValue(ctx,calendar); goto failed;}
        if (JS_IsException(calendar) || JS_SetPropertyStr(ctx,result,"calendar",calendar)<0) goto property_error;
        UDateTimePatternGenerator *pg=udatpg_open(used,&error);
        int hc=pg && U_SUCCESS(error)?(int)udatpg_getDefaultHourCycle(pg,&error):0;
        if (pg) udatpg_close(pg);
        if (U_FAILURE(error) || hc<0 || hc>3) goto failed;
        if (!JS_IsUndefined(argv[5])) {
            const int twelve=JS_ToBool(ctx,argv[5]);
            if (twelve && hc>=2) hc=1;
            if (!twelve && hc<2) hc=2;
            uloc_setKeywordValue("hours",cycles[hc],used,sizeof(used),&error);
        }
        if (JS_SetPropertyStr(ctx,result,"hourCycle",JS_NewString(ctx,cycles[hc]))<0) goto property_error;
    }
    if (U_FAILURE(error)) goto failed;
    if (JS_SetPropertyStr(ctx,result,"icu",JS_NewString(ctx,used))<0) goto property_error;
    goto done;
failed:
    if (error==U_MEMORY_ALLOCATION_ERROR) JS_ThrowOutOfMemory(ctx);
    else JS_ThrowRangeError(ctx,"Intl locale: %s",u_errorName(error));
property_error:
    JS_FreeValue(ctx,result); result=JS_EXCEPTION;
done:
    for (int i=0;i<7;++i) JS_FreeCString(ctx,input[i]);
    js_free(ctx,requested);
    return result;
}
