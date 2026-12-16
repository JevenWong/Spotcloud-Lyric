#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace spotcloud::netease {

// Single synchronized lyric line
struct LyricLine {
    int64_t startMs = 0; // Line start timestamp in milliseconds
    int64_t endMs = 0;   // Optional line end timestamp in milliseconds (0 if unknown, e.g. LRC)
    std::wstring text;   // Simplified Chinese / normalized lyric text (empty = interlude clear line)
};

// Parsed lyric collection for a track
struct LyricsData {
    std::vector<LyricLine> lines;
    bool valid = false;

    // Returns the index of the active line at positionMs, or -1 if before the first line / invalid.
    [[nodiscard]] int FindCurrentLine(int64_t positionMs) const noexcept {
        if (!valid || lines.empty() || positionMs < lines.front().startMs) {
            return -1;
        }
        auto it = std::upper_bound(
            lines.begin(), lines.end(), positionMs,
            [](int64_t pos, const LyricLine& line) {
                return pos < line.startMs;
            });
        return static_cast<int>(std::distance(lines.begin(), it)) - 1;
    }
};

// Parses standard LRC text (UTF-8). Supports [mm:ss.xx], [mm:ss.xxx], [mm:ss:xx], [mm:ss],
// multi-timestamp lines, and [offset:ms].
[[nodiscard]] LyricsData ParseLrc(std::string_view lrcUtf8);

// Parses NetEase YRC word-by-word lyric text (UTF-8) into line-level entries.
[[nodiscard]] LyricsData ParseYrc(std::string_view yrcUtf8);

} // namespace spotcloud::netease
