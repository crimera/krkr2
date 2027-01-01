#include "ncbind.hpp"
#include "host/platform/Platform.h"

#define NCB_MODULE_NAME TJS_W("getLangName.dll")

// The original returns the English name of the user's UI language
// (GetLocaleInfoW LOCALE_SENGLANGUAGE), for example "Japanese".
static ttstr LanguageName() {
    static const struct {
        const char *code;
        const tjs_char *name;
    } names[] = {
        { "ja", TJS_W("Japanese") }, { "zh", TJS_W("Chinese") },
        { "ko", TJS_W("Korean") },   { "fr", TJS_W("French") },
        { "de", TJS_W("German") },   { "es", TJS_W("Spanish") },
    };
    const std::string code = TVPGetCurrentLanguage().substr(0, 2);
    for(const auto &entry : names)
        if(code == entry.code)
            return entry.name;
    return TJS_W("English");
}

static tjs_error GetLangName(tTJSVariant *result, tjs_int, tTJSVariant **,
                             iTJSDispatch2 *) {
    if(result)
        *result = LanguageName();
    return TJS_S_OK;
}

NCB_ATTACH_FUNCTION(getCurrentUILangName, System, GetLangName);
NCB_ATTACH_FUNCTION(getCurrentLocaleName, System, GetLangName);
