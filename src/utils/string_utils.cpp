#include "utils/string_utils.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>

namespace spotcloud::utils {

std::wstring Utf8ToUtf16(std::string_view utf8Str) {
    if (utf8Str.empty()) {
        return {};
    }

    int len = ::MultiByteToWideChar(
        CP_UTF8,
        0,
        utf8Str.data(),
        static_cast<int>(utf8Str.size()),
        nullptr,
        0
    );

    if (len <= 0) {
        return {};
    }

    std::wstring result(len, L'\0');
    ::MultiByteToWideChar(
        CP_UTF8,
        0,
        utf8Str.data(),
        static_cast<int>(utf8Str.size()),
        result.data(),
        len
    );

    return result;
}

std::string Utf16ToUtf8(std::wstring_view utf16Str) {
    if (utf16Str.empty()) {
        return {};
    }

    int len = ::WideCharToMultiByte(
        CP_UTF8,
        0,
        utf16Str.data(),
        static_cast<int>(utf16Str.size()),
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (len <= 0) {
        return {};
    }

    std::string result(len, '\0');
    ::WideCharToMultiByte(
        CP_UTF8,
        0,
        utf16Str.data(),
        static_cast<int>(utf16Str.size()),
        result.data(),
        len,
        nullptr,
        nullptr
    );

    return result;
}

std::string TrimLeft(std::string_view str, std::string_view delimiters) {
    size_t start = str.find_first_not_of(delimiters);
    return (start == std::string_view::npos) ? std::string{} : std::string(str.substr(start));
}

std::string TrimRight(std::string_view str, std::string_view delimiters) {
    size_t end = str.find_last_not_of(delimiters);
    return (end == std::string_view::npos) ? std::string{} : std::string(str.substr(0, end + 1));
}

std::string Trim(std::string_view str, std::string_view delimiters) {
    size_t start = str.find_first_not_of(delimiters);
    if (start == std::string_view::npos) {
        return {};
    }
    size_t end = str.find_last_not_of(delimiters);
    return std::string(str.substr(start, end - start + 1));
}

std::wstring TrimLeft(std::wstring_view str, std::wstring_view delimiters) {
    size_t start = str.find_first_not_of(delimiters);
    return (start == std::wstring_view::npos) ? std::wstring{} : std::wstring(str.substr(start));
}

std::wstring TrimRight(std::wstring_view str, std::wstring_view delimiters) {
    size_t end = str.find_last_not_of(delimiters);
    return (end == std::wstring_view::npos) ? std::wstring{} : std::wstring(str.substr(0, end + 1));
}

std::wstring Trim(std::wstring_view str, std::wstring_view delimiters) {
    size_t start = str.find_first_not_of(delimiters);
    if (start == std::wstring_view::npos) {
        return {};
    }
    size_t end = str.find_last_not_of(delimiters);
    return std::wstring(str.substr(start, end - start + 1));
}

void TrimInPlace(std::string& str, std::string_view delimiters) {
    str = Trim(str, delimiters);
}

void TrimInPlace(std::wstring& str, std::wstring_view delimiters) {
    str = Trim(str, delimiters);
}

std::string UrlEncode(std::string_view str, bool encodeSlash) {
    std::string encoded;
    encoded.reserve(str.size() * 3 / 2);
    static const char hexChars[] = "0123456789ABCDEF";

    for (unsigned char c : str) {
        if ((c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            encoded.push_back(static_cast<char>(c));
        } else if (!encodeSlash && c == '/') {
            encoded.push_back('/');
        } else {
            encoded.push_back('%');
            encoded.push_back(hexChars[(c >> 4) & 0x0F]);
            encoded.push_back(hexChars[c & 0x0F]);
        }
    }
    return encoded;
}

static inline int HexDigitValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string UrlDecode(std::string_view str, bool plusAsSpace) {
    std::string decoded;
    decoded.reserve(str.size());

    for (size_t i = 0; i < str.size(); ++i) {
        char c = str[i];
        if (c == '%' && i + 2 < str.size()) {
            int high = HexDigitValue(str[i + 1]);
            int low = HexDigitValue(str[i + 2]);
            if (high != -1 && low != -1) {
                decoded.push_back(static_cast<char>((high << 4) | low));
                i += 2;
                continue;
            }
        }
        if (plusAsSpace && c == '+') {
            decoded.push_back(' ');
        } else {
            decoded.push_back(c);
        }
    }
    return decoded;
}

std::wstring ToSimplifiedChinese(std::wstring_view str) {
    if (str.empty()) {
        return {};
    }

    int len = ::LCMapStringEx(
        L"zh-CN",
        LCMAP_SIMPLIFIED_CHINESE,
        str.data(),
        static_cast<int>(str.size()),
        nullptr,
        0,
        nullptr, nullptr, 0
    );

    if (len <= 0) {
        len = ::LCMapStringW(
            MAKELCID(MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED), SORT_DEFAULT),
            LCMAP_SIMPLIFIED_CHINESE,
            str.data(),
            static_cast<int>(str.size()),
            nullptr,
            0
        );
        if (len <= 0) {
            return std::wstring(str);
        }
        std::wstring result(len, L'\0');
        ::LCMapStringW(
            MAKELCID(MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED), SORT_DEFAULT),
            LCMAP_SIMPLIFIED_CHINESE,
            str.data(),
            static_cast<int>(str.size()),
            result.data(),
            len
        );
        return result;
    }

    std::wstring result(len, L'\0');
    ::LCMapStringEx(
        L"zh-CN",
        LCMAP_SIMPLIFIED_CHINESE,
        str.data(),
        static_cast<int>(str.size()),
        result.data(),
        len,
        nullptr, nullptr, 0
    );

    return result;
}

} // namespace spotcloud::utils
