
#pragma once

#include <string>
#include <iostream>
#include <algorithm>
#include <locale>

// Defined in MiscUtility.cpp. Rejects input that is not valid UTF-8 instead of
// substituting replacement characters.
bool TVPEncodeUTF8ToUTF16(ttstr &output, const std::string &source);

struct equal_char_ignorecase {
    inline bool operator()(char x, char y) const {
        std::locale loc;
        return std::tolower(x, loc) == std::tolower(y, loc);
    }
};

inline bool icomp(const std::string &x, const std::string &y) {
    return x.size() == y.size() &&
        std::equal(x.begin(), x.end(), y.begin(), equal_char_ignorecase());
}

struct equal_wchar_ignorecase {
    inline bool operator()(wchar_t x, wchar_t y) const {
        std::locale loc;
        return std::tolower(x, loc) == std::tolower(y, loc);
    }
};

inline bool icomp(const std::wstring &x, const std::wstring &y) {
    return x.size() == y.size() &&
        std::equal(x.begin(), x.end(), y.begin(), equal_wchar_ignorecase());
}

static int ttstr_find_first_not_of(const ttstr &str, const ttstr &r) {
    const tjs_char *const begin = str.c_str();
    for(const tjs_char *p = begin; *p; ++p) {
        if(r.IndexOf(*p) == -1)
            return static_cast<int>(p - begin);
    }
    return -1;
}

static int ttstr_find_last_not_of(const ttstr &str, const ttstr &r) {
    const tjs_char *const begin = str.c_str();
    for(int i = str.length() - 1; i >= 0; --i) {
        if(r.IndexOf(begin[i]) == -1)
            return i;
    }
    return -1;
}

inline ttstr Trim(const ttstr &val) {
    static const tjs_char *TRIM_STR =
        TJS_W(" \01\02\03\04\05\06\a\b\t\n\v\f\r\x0E\x0F\x7F\x10\x11"
              "\x12\x13\x14"
              "\x15\x16\x17\x18\x19\x1A\x1B\x1C\x1D\x1E\x1F");
    int pos = ttstr_find_first_not_of(val, TRIM_STR);
    int lastpos = ttstr_find_last_not_of(val, TRIM_STR);
    if(pos < 0)
        return {}; // empty or blank
    return val.SubString(pos, lastpos - pos + 1);
}
