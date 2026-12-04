/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "intl_locale.h"
#include <unicode/localebuilder.h>
#include <unicode/bytestream.h>
#include <unicode/locid.h>

// ICU exposes CLDR alias canonicalization on Locale. All JS bindings use C11.
extern "C" int32_t aster_icu_canonical_tag(const char *input, int32_t length,
                                           char *output, int32_t capacity, UErrorCode *error)
{
    icu::Locale locale = icu::Locale::forLanguageTag(icu::StringPiece(input, length), *error);
    locale.canonicalize(*error);
    icu::CheckedArrayByteSink sink(output, capacity);
    locale.toLanguageTag(sink, *error);
    return sink.NumberOfBytesAppended();
}

extern "C" int32_t aster_icu_locale_update(const char *tag, const char *const *options, LocaleAction action,
                                           char *output, int32_t capacity, UErrorCode *error)
{
    icu::Locale locale = icu::Locale::forLanguageTag(tag, *error);
    if (action == L_BUILD) {
        icu::LocaleBuilder builder;
        builder.setLocale(locale);
        if (options[L_LANGUAGE])
            builder.setLanguage(options[L_LANGUAGE]);
        if (options[L_SCRIPT])
            builder.setScript(options[L_SCRIPT]);
        if (options[L_REGION])
            builder.setRegion(options[L_REGION]);
        if (options[L_VARIANTS])
            builder.setVariant(options[L_VARIANTS]);
        const char *const keys[] = {"ca", "co", "fw", "hc", "kf", "kn", "nu"};
        for (int i = L_CALENDAR; i < L_OPTIONS; ++i)
            if (options[i])
                builder.setUnicodeLocaleKeyword(keys[i - L_CALENDAR], options[i]);
        locale = builder.build(*error);
        locale.canonicalize(*error);
    } else if (action == L_MAXIMIZE)
        locale.addLikelySubtags(*error);
    else
        locale.minimizeSubtags(*error);
    icu::CheckedArrayByteSink sink(output, capacity);
    locale.toLanguageTag(sink, *error);
    return sink.NumberOfBytesAppended();
}
