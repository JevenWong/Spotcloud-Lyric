#include "title_cleaner.h"
#include "utils/string_utils.h"

#include <regex>

namespace spotcloud::netease {

std::wstring CleanTitle(const std::wstring& title) {
    if (title.empty()) {
        return title;
    }

    std::wstring cleaned = title;

    // 1. Strip all bracketed sections: handles ASCII (), [], {} and full-width Chinese （）, 【】.
    // Loop from innermost pairs outward so nested brackets are removed cleanly without a fixed keyword list.
    static const std::wregex bracketRegex(
        LR"([\(\[\{（【][^\(\[\{（【\)\]\}）】]*[\)\]\}）】])"
    );
    for (int pass = 0; pass < 8; ++pass) {
        std::wstring next = std::regex_replace(cleaned, bracketRegex, L" ");
        if (next == cleaned) {
            break;
        }
        cleaned = std::move(next);
    }

    // Collapse repeated spaces introduced by removing middle brackets.
    static const std::wregex spaceRegex(LR"([ \t]{2,})");
    cleaned = std::regex_replace(cleaned, spaceRegex, L" ");

    // 2. Strip trailing dash suffixes without relying on keywords.
    // Require whitespace on at least one side of ASCII '-' so hyphenated words like "Anti-Hero" stay intact,
    // while em-dash '—' and en-dash '–' always act as suffix separators.
    static const std::wregex dashRegex(
        LR"((?:\s+-\s*|\s*-\s+|\s*[—–]\s*).*$)"
    );
    cleaned = std::regex_replace(cleaned, dashRegex, L"");

    // 3. Trim leading and trailing whitespace
    cleaned = spotcloud::utils::Trim(cleaned);

    return cleaned.empty() ? title : cleaned;
}

} // namespace spotcloud::netease
