#pragma once

#include <string>
#include <string_view>

namespace spotcloud::utils {

// Checks whether the text contains bracket characters '[' and ']'
[[nodiscard]] bool MightContainEmoticon(std::wstring_view text) noexcept;

// Replaces NetEase comment emoticon shortcodes (e.g. [可爱], [憨笑], [大笑], [爱心])
// with standard Unicode emojis. Unrecognized bracketed tokens are kept intact.
[[nodiscard]] std::wstring ReplaceNeteaseEmoticons(std::wstring_view text);

} // namespace spotcloud::utils
