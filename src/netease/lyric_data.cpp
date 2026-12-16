#include "netease/lyric_data.h"
#include "utils/string_utils.h"

#include <algorithm>
#include <cctype>

namespace spotcloud::netease {

namespace {

bool IsAsciiDigit(char ch) noexcept {
    return ch >= '0' && ch <= '9';
}

bool ParseUnsignedInt64(std::string_view sv, int64_t& out) noexcept {
    if (sv.empty()) {
        return false;
    }
    int64_t val = 0;
    for (char ch : sv) {
        if (!IsAsciiDigit(ch)) {
            return false;
        }
        val = val * 10 + (ch - '0');
    }
    out = val;
    return true;
}

bool ParseSignedInt64(std::string_view sv, int64_t& out) noexcept {
    std::string trimmed = spotcloud::utils::Trim(sv);
    std::string_view s(trimmed);
    if (s.empty()) {
        return false;
    }
    bool neg = false;
    if (s.front() == '-') {
        neg = true;
        s.remove_prefix(1);
    } else if (s.front() == '+') {
        s.remove_prefix(1);
    }
    int64_t mag = 0;
    if (!ParseUnsignedInt64(s, mag)) {
        return false;
    }
    out = neg ? -mag : mag;
    return true;
}

// Parses an LRC timestamp interior: "mm:ss", "mm:ss.xx", "mm:ss.xxx", or "mm:ss:xx".
bool ParseLrcTimestampTag(std::string_view tag, int64_t& outMs) noexcept {
    size_t colonPos = tag.find(':');
    if (colonPos == std::string_view::npos || colonPos == 0) {
        return false;
    }

    int64_t minutes = 0;
    if (!ParseUnsignedInt64(tag.substr(0, colonPos), minutes)) {
        return false;
    }

    std::string_view rest = tag.substr(colonPos + 1);
    size_t fracSep = rest.find_first_of(".:");
    std::string_view secPart = (fracSep == std::string_view::npos) ? rest : rest.substr(0, fracSep);

    int64_t seconds = 0;
    if (!ParseUnsignedInt64(secPart, seconds)) {
        return false;
    }

    int64_t millis = 0;
    if (fracSep != std::string_view::npos) {
        std::string_view fracPart = rest.substr(fracSep + 1);
        if (!fracPart.empty()) {
            // Take up to 3 digits for millisecond precision
            size_t len = std::min<size_t>(fracPart.size(), 3);
            int64_t rawFrac = 0;
            if (!ParseUnsignedInt64(fracPart.substr(0, len), rawFrac)) {
                return false;
            }
            if (fracPart.size() > 3) {
                // Ensure trailing digits are still digits
                int64_t dummy = 0;
                if (!ParseUnsignedInt64(fracPart.substr(3), dummy)) {
                    return false;
                }
            }
            if (len == 1) millis = rawFrac * 100;
            else if (len == 2) millis = rawFrac * 10;
            else millis = rawFrac;
        }
    }

    outMs = (minutes * 60 + seconds) * 1000 + millis;
    return true;
}

// Checks whether a position in a YRC line starts a syllable tag "(start,dur,unk)" and returns the
// index immediately after ')' on success.
bool TryConsumeYrcSyllableTag(std::string_view line, size_t openPos, size_t& afterClosePos) noexcept {
    if (openPos >= line.size() || line[openPos] != '(') {
        return false;
    }
    size_t closePos = line.find(')', openPos + 1);
    if (closePos == std::string_view::npos) {
        return false;
    }
    std::string_view inner = line.substr(openPos + 1, closePos - openPos - 1);
    size_t c1 = inner.find(',');
    if (c1 == std::string_view::npos) {
        return false;
    }
    size_t c2 = inner.find(',', c1 + 1);
    if (c2 == std::string_view::npos) {
        return false;
    }
    // Must not contain a 3rd comma inside the syllable tag
    if (inner.find(',', c2 + 1) != std::string_view::npos) {
        return false;
    }

    int64_t a = 0, b = 0, c = 0;
    if (!ParseUnsignedInt64(inner.substr(0, c1), a) ||
        !ParseUnsignedInt64(inner.substr(c1 + 1, c2 - c1 - 1), b) ||
        !ParseUnsignedInt64(inner.substr(c2 + 1), c)) {
        return false;
    }

    afterClosePos = closePos + 1;
    return true;
}

void FinalizeLyricsData(LyricsData& result, int64_t offsetMs = 0) {
    if (offsetMs != 0) {
        for (auto& line : result.lines) {
            line.startMs = std::max<int64_t>(0, line.startMs - offsetMs);
            if (line.endMs > 0) {
                line.endMs = std::max<int64_t>(line.startMs, line.endMs - offsetMs);
            }
        }
    }

    std::stable_sort(result.lines.begin(), result.lines.end(),
        [](const LyricLine& a, const LyricLine& b) {
            if (a.startMs != b.startMs) {
                return a.startMs < b.startMs;
            }
            // If two entries share the exact same timestamp, place non-empty text last so upper_bound - 1 picks it
            return a.text.empty() && !b.text.empty();
        });

    bool hasNonEmptyLine = std::any_of(result.lines.begin(), result.lines.end(),
        [](const LyricLine& l) { return !l.text.empty(); });
    result.valid = hasNonEmptyLine;
}

std::wstring NormalizeLyricText(std::string_view utf8) {
    std::string trimmed = spotcloud::utils::Trim(utf8);
    if (trimmed.empty()) {
        return {};
    }
    std::wstring wide = spotcloud::utils::Utf8ToUtf16(trimmed);
    return spotcloud::utils::Trim(spotcloud::utils::ToSimplifiedChinese(wide));
}

} // namespace

LyricsData ParseLrc(std::string_view lrcUtf8) {
    LyricsData result;
    if (lrcUtf8.empty()) {
        return result;
    }

    int64_t offsetMs = 0;
    size_t pos = 0;
    std::vector<int64_t> lineTimestamps;

    while (pos < lrcUtf8.size()) {
        size_t lineEnd = lrcUtf8.find('\n', pos);
        std::string_view rawLine = (lineEnd == std::string_view::npos)
            ? lrcUtf8.substr(pos)
            : lrcUtf8.substr(pos, lineEnd - pos);
        pos = (lineEnd == std::string_view::npos) ? lrcUtf8.size() : lineEnd + 1;

        std::string lineStr = spotcloud::utils::Trim(rawLine);
        if (lineStr.empty()) {
            continue;
        }
        std::string_view line(lineStr);

        lineTimestamps.clear();
        size_t cursor = 0;
        while (cursor < line.size() && line[cursor] == '[') {
            size_t closePos = line.find(']', cursor + 1);
            if (closePos == std::string_view::npos) {
                break;
            }
            std::string_view tag = line.substr(cursor + 1, closePos - cursor - 1);
            int64_t ms = 0;
            if (ParseLrcTimestampTag(tag, ms)) {
                lineTimestamps.push_back(ms);
                cursor = closePos + 1;
            } else {
                // Metadata tag like [offset:500], [ti:...], [ar:...]
                if (tag.size() > 7 && tag.substr(0, 7) == "offset:") {
                    int64_t parsedOffset = 0;
                    if (ParseSignedInt64(tag.substr(7), parsedOffset)) {
                        offsetMs = parsedOffset;
                    }
                }
                cursor = closePos + 1;
                // Metadata lines do not have lyric text attached after them
                if (lineTimestamps.empty()) {
                    cursor = line.size();
                    break;
                }
            }
        }

        if (lineTimestamps.empty()) {
            continue;
        }

        std::wstring text = NormalizeLyricText(line.substr(cursor));
        if (text.empty()) {
            continue;
        }
        for (int64_t ts : lineTimestamps) {
            result.lines.push_back(LyricLine{ ts, 0, text });
        }
    }

    FinalizeLyricsData(result, offsetMs);
    return result;
}

LyricsData ParseYrc(std::string_view yrcUtf8) {
    LyricsData result;
    if (yrcUtf8.empty()) {
        return result;
    }

    size_t pos = 0;
    std::string textBuf;

    while (pos < yrcUtf8.size()) {
        size_t lineEnd = yrcUtf8.find('\n', pos);
        std::string_view rawLine = (lineEnd == std::string_view::npos)
            ? yrcUtf8.substr(pos)
            : yrcUtf8.substr(pos, lineEnd - pos);
        pos = (lineEnd == std::string_view::npos) ? yrcUtf8.size() : lineEnd + 1;

        std::string lineStr = spotcloud::utils::Trim(rawLine);
        if (lineStr.empty() || lineStr.front() != '[') {
            continue; // Skip empty lines and JSON credit objects starting with '{'
        }
        std::string_view line(lineStr);

        size_t closePos = line.find(']', 1);
        if (closePos == std::string_view::npos) {
            continue;
        }

        std::string_view header = line.substr(1, closePos - 1);
        size_t commaPos = header.find(',');
        if (commaPos == std::string_view::npos) {
            continue;
        }

        int64_t startMs = 0;
        int64_t durationMs = 0;
        if (!ParseUnsignedInt64(header.substr(0, commaPos), startMs) ||
            !ParseUnsignedInt64(header.substr(commaPos + 1), durationMs)) {
            continue;
        }

        textBuf.clear();
        std::string_view body = line.substr(closePos + 1);
        size_t i = 0;
        while (i < body.size()) {
            if (body[i] == '(') {
                size_t nextIdx = 0;
                if (TryConsumeYrcSyllableTag(body, i, nextIdx)) {
                    i = nextIdx;
                    continue;
                }
            }
            textBuf.push_back(body[i]);
            ++i;
        }

        std::wstring wideText = NormalizeLyricText(textBuf);
        if (!wideText.empty()) {
            result.lines.push_back(LyricLine{ startMs, startMs + durationMs, std::move(wideText) });
        }
    }

    FinalizeLyricsData(result, 0);
    return result;
}

} // namespace spotcloud::netease
