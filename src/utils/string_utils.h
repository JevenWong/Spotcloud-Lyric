#pragma once

#include <string>
#include <string_view>

namespace spotcloud::utils {

// UTF-8 <-> UTF-16 conversion using Win32 MultiByteToWideChar / WideCharToMultiByte (CP_UTF8)
[[nodiscard]] std::wstring Utf8ToUtf16(std::string_view utf8Str);
[[nodiscard]] std::string Utf16ToUtf8(std::wstring_view utf16Str);

// Convenience aliases
[[nodiscard]] inline std::wstring ToUtf16(std::string_view utf8Str) { return Utf8ToUtf16(utf8Str); }
[[nodiscard]] inline std::string ToUtf8(std::wstring_view utf16Str) { return Utf16ToUtf8(utf16Str); }
[[nodiscard]] inline std::wstring Utf8ToWide(std::string_view utf8Str) { return Utf8ToUtf16(utf8Str); }
[[nodiscard]] inline std::string WideToUtf8(std::wstring_view utf16Str) { return Utf16ToUtf8(utf16Str); }

// String trimming (default whitespace: space, \t, \r, \n, \v, \f)
[[nodiscard]] std::string TrimLeft(std::string_view str, std::string_view delimiters = " \t\r\n\v\f");
[[nodiscard]] std::string TrimRight(std::string_view str, std::string_view delimiters = " \t\r\n\v\f");
[[nodiscard]] std::string Trim(std::string_view str, std::string_view delimiters = " \t\r\n\v\f");

[[nodiscard]] std::wstring TrimLeft(std::wstring_view str, std::wstring_view delimiters = L" \t\r\n\v\f");
[[nodiscard]] std::wstring TrimRight(std::wstring_view str, std::wstring_view delimiters = L" \t\r\n\v\f");
[[nodiscard]] std::wstring Trim(std::wstring_view str, std::wstring_view delimiters = L" \t\r\n\v\f");

void TrimInPlace(std::string& str, std::string_view delimiters = " \t\r\n\v\f");
void TrimInPlace(std::wstring& str, std::wstring_view delimiters = L" \t\r\n\v\f");

// URL encode & decode
[[nodiscard]] std::string UrlEncode(std::string_view str, bool encodeSlash = true);
[[nodiscard]] std::string UrlDecode(std::string_view str, bool plusAsSpace = true);

// Traditional Chinese -> Simplified Chinese conversion using Win32 LCMapStringEx (zh-CN)
[[nodiscard]] std::wstring ToSimplifiedChinese(std::wstring_view str);

} // namespace spotcloud::utils
