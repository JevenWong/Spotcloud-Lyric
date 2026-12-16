#pragma once

#include <string>
#include <vector>
#include <optional>
#include <cstdint>

namespace spotcloud::netease {

struct CandidateSong {
    int64_t id = 0;
    std::wstring name;
    std::wstring artists;
    std::wstring album;
    std::string picUrl;
    int64_t durationMs = 0;
};

constexpr int64_t kMatchDurationToleranceMs = 6000;

struct MatchSelectionResult {
    std::optional<CandidateSong> song;
    bool matchedWithinDuration = false;
    bool matchedTitleAndArtist = false;
};

// Normalizes album string: lowercases, strips whitespace and Chinese book brackets 《》
[[nodiscard]] std::wstring NormalizeAlbum(const std::wstring& album);

// Returns true when candidate's title contains targetTitle (when non-empty) and
// candidate's artists contain targetArtist (when non-empty), case-insensitively
// after Traditional->Simplified Chinese normalization and whitespace collapsing.
[[nodiscard]] bool SongMatchesTitleAndArtist(
    const std::wstring& candTitle,
    const std::wstring& candArtists,
    const std::wstring& targetTitle,
    const std::wstring& targetArtist
);

// Returns the selected candidate together with match metadata.
// 1. Returns empty result if candidates is empty.
// 2. When targetDurationMs > 0, scans candidates in search rank order and returns
//    the first candidate with durationMs > 0, |diff| < 6000 ms, and matching title/artist.
// 3. When targetDurationMs <= 0, returns the first candidate matching title/artist.
// 4. Otherwise falls back to candidates[0] with matchedWithinDuration=false (for NetEase comments).
[[nodiscard]] MatchSelectionResult SelectBestMatchDetailed(
    const std::vector<CandidateSong>& candidates,
    const std::wstring& targetAlbum = L"",
    int64_t targetDurationMs = 0,
    const std::wstring& targetTitle = L"",
    const std::wstring& targetArtist = L""
);

// Song Matching Selection with Duration Tolerance (< 6s), title/artist containment, and fallback
// Directly returns SelectBestMatchDetailed(...).song.
[[nodiscard]] std::optional<CandidateSong> SelectBestMatch(
    const std::vector<CandidateSong>& candidates,
    const std::wstring& targetAlbum = L"",
    int64_t targetDurationMs = 0,
    const std::wstring& targetTitle = L"",
    const std::wstring& targetArtist = L""
);

} // namespace spotcloud::netease
