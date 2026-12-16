#include "song_matcher.h"
#include "utils/string_utils.h"

#include <cstdlib>
#include <cwctype>

namespace spotcloud::netease {

namespace {

std::wstring NormalizeForContainment(const std::wstring& text) {
    std::wstring simplified = spotcloud::utils::ToSimplifiedChinese(text);
    std::wstring result;
    result.reserve(simplified.size());
    bool prevSpace = true; // trims leading spaces
    for (wchar_t ch : simplified) {
        if (iswspace(ch)) {
            if (!prevSpace) {
                result.push_back(L' ');
                prevSpace = true;
            }
            continue;
        }
        result.push_back(static_cast<wchar_t>(towlower(ch)));
        prevSpace = false;
    }
    if (!result.empty() && result.back() == L' ') {
        result.pop_back();
    }
    return result;
}

bool ArtistMatches(const std::wstring& normCandArtists, const std::wstring& normTargetArtist) {
    if (normTargetArtist.empty()) {
        return true;
    }
    if (normCandArtists.empty()) {
        return false;
    }
    if (normCandArtists.find(normTargetArtist) != std::wstring::npos) {
        return true;
    }

    // Multi-artist queries (e.g., "A, B" vs "B / A") should still match when every searched artist is present.
    size_t start = 0;
    bool hasSeparator = false;
    bool allTokensMatched = true;
    while (start <= normTargetArtist.size()) {
        size_t sep = normTargetArtist.find_first_of(L",/&、", start);
        if (sep == std::wstring::npos) {
            sep = normTargetArtist.size();
        } else {
            hasSeparator = true;
        }
        std::wstring token = spotcloud::utils::Trim(normTargetArtist.substr(start, sep - start));
        if (!token.empty() && normCandArtists.find(token) == std::wstring::npos) {
            allTokensMatched = false;
            break;
        }
        start = sep + 1;
    }
    return hasSeparator && allTokensMatched;
}

bool SongMatchesNormalized(
    const std::wstring& candTitle,
    const std::wstring& candArtists,
    const std::wstring& normTargetTitle,
    const std::wstring& normTargetArtist
) {
    if (!normTargetTitle.empty()) {
        const std::wstring normCandTitle = NormalizeForContainment(candTitle);
        if (normCandTitle.find(normTargetTitle) == std::wstring::npos) {
            return false;
        }
    }

    if (!normTargetArtist.empty()) {
        const std::wstring normCandArtists = NormalizeForContainment(candArtists);
        if (!ArtistMatches(normCandArtists, normTargetArtist)) {
            return false;
        }
    }

    return true;
}

} // namespace

std::wstring NormalizeAlbum(const std::wstring& album) {
    std::wstring result;
    result.reserve(album.size());
    for (wchar_t ch : album) {
        if (ch == L' ' || ch == L'\t' || ch == L'\r' || ch == L'\n' ||
            ch == L'《' || ch == L'》' || iswspace(ch)) {
            continue;
        }
        result.push_back(static_cast<wchar_t>(towlower(ch)));
    }
    return spotcloud::utils::ToSimplifiedChinese(result);
}

bool SongMatchesTitleAndArtist(
    const std::wstring& candTitle,
    const std::wstring& candArtists,
    const std::wstring& targetTitle,
    const std::wstring& targetArtist
) {
    return SongMatchesNormalized(
        candTitle,
        candArtists,
        NormalizeForContainment(targetTitle),
        NormalizeForContainment(targetArtist));
}

MatchSelectionResult SelectBestMatchDetailed(
    const std::vector<CandidateSong>& candidates,
    const std::wstring& targetAlbum,
    int64_t targetDurationMs,
    const std::wstring& targetTitle,
    const std::wstring& targetArtist
) {
    (void)targetAlbum;

    if (candidates.empty()) {
        return MatchSelectionResult{};
    }

    const std::wstring normTargetTitle = NormalizeForContainment(targetTitle);
    const std::wstring normTargetArtist = NormalizeForContainment(targetArtist);

    // Priority 1: When a valid track duration is provided, pick the first candidate in
    // NetEase search rank order whose duration differs by strictly less than 6 seconds
    // AND whose title/artists contain the searched song title and artist.
    if (targetDurationMs > 0) {
        for (const auto& candidate : candidates) {
            if (candidate.durationMs > 0 &&
                std::llabs(candidate.durationMs - targetDurationMs) < kMatchDurationToleranceMs &&
                SongMatchesNormalized(candidate.name, candidate.artists, normTargetTitle, normTargetArtist)) {
                return MatchSelectionResult{ candidate, true, true };
            }
        }
    } else {
        for (const auto& candidate : candidates) {
            if (SongMatchesNormalized(candidate.name, candidate.artists, normTargetTitle, normTargetArtist)) {
                return MatchSelectionResult{ candidate, false, true };
            }
        }
    }

    // Fallback: No candidate matched all criteria (or duration unavailable with no title/artist match).
    // Keep rank-0 candidate for NetEase comments fallback.
    const bool rank0MatchesText = SongMatchesNormalized(
        candidates[0].name, candidates[0].artists, normTargetTitle, normTargetArtist);
    return MatchSelectionResult{ candidates[0], false, rank0MatchesText };
}

std::optional<CandidateSong> SelectBestMatch(
    const std::vector<CandidateSong>& candidates,
    const std::wstring& targetAlbum,
    int64_t targetDurationMs,
    const std::wstring& targetTitle,
    const std::wstring& targetArtist
) {
    return SelectBestMatchDetailed(candidates, targetAlbum, targetDurationMs, targetTitle, targetArtist).song;
}

bool SongMatchesNormalized(
    const std::wstring& candTitle,
    const std::wstring& candArtists,
    const std::wstring& normTargetTitle,
    const std::wstring& normTargetArtist
) {
    if (!normTargetTitle.empty()) {
        const std::wstring normCandTitle = NormalizeForContainment(candTitle);
        if (normCandTitle.find(normTargetTitle) == std::wstring::npos) {
            return false;
        }
    }

    if (!normTargetArtist.empty()) {
        const std::wstring normCandArtists = NormalizeForContainment(candArtists);
        if (!ArtistMatches(normCandArtists, normTargetArtist)) {
            return false;
        }
    }

    return true;
}

} // namespace spotcloud::netease
