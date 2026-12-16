#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "lyric_data.h"

namespace spotcloud::netease {

struct QqMusicSong {
    std::string mid;
    std::wstring name;
    std::wstring artists;
    int64_t durationMs = 0;
};

// Selects the first QQ Music candidate matching targetDurationMs within < 6s (or any candidate
// when targetDurationMs <= 0) whose title and artists contain targetTitle and targetArtist.
// Returns std::nullopt when no candidate satisfies the rules.
[[nodiscard]] std::optional<QqMusicSong> SelectQqMusicMatch(
    const std::vector<QqMusicSong>& candidates,
    int64_t targetDurationMs,
    const std::wstring& targetTitle = L"",
    const std::wstring& targetArtist = L""
);

// Decodes common HTML entities (&apos;, &quot;, &amp;, &lt;, &gt;, &#39;, etc.) returned in QQ LRC.
[[nodiscard]] std::string DecodeHtmlEntitiesUtf8(std::string_view input);

// Anonymous WinHTTP client for QQ Music search (musicu.fcg) and line-synced LRC retrieval.
class QqMusicClient {
public:
    QqMusicClient();
    ~QqMusicClient();

    QqMusicClient(const QqMusicClient&) = delete;
    QqMusicClient& operator=(const QqMusicClient&) = delete;
    QqMusicClient(QqMusicClient&&) noexcept;
    QqMusicClient& operator=(QqMusicClient&&) noexcept;

    // Searches songs via DoSearchForQQMusicMobile with DoSearchForQQMusicDesktop fallback.
    [[nodiscard]] std::vector<QqMusicSong> SearchSongs(const std::wstring& keyword, int limit = 15);

    // Fetches and parses Base64-encoded LRC lyrics for a QQ Music songMid.
    [[nodiscard]] LyricsData GetLyric(const std::string& songMid);

    // Searches QQ Music for keyword and fetches LRC for the first candidate satisfying the
    // duration rule (< 6s when targetDurationMs > 0) and title/artist containment rules.
    [[nodiscard]] LyricsData SearchAndGetLyric(
        const std::wstring& keyword,
        int64_t targetDurationMs,
        const std::wstring& targetTitle = L"",
        const std::wstring& targetArtist = L""
    );

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace spotcloud::netease
