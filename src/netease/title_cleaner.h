#pragma once

#include <string>

namespace spotcloud::netease {

// Strips bracketed segments and trailing dash suffixes without relying on a fixed keyword list.
// Handles ASCII brackets (), [], {} and full-width Chinese （）, 【】.
// Hyphenated words without whitespace around '-' (e.g. "Anti-Hero") are preserved.
// If the cleaned result is empty, returns the original title.
[[nodiscard]] std::wstring CleanTitle(const std::wstring& title);

} // namespace spotcloud::netease
