#pragma once

#include <string>
#include <string_view>
#include <vector>
#include "smtc/track_info.h"

namespace spotcloud::smtc {

// Lightweight session candidate representation for filtering & prioritization
struct SessionCandidate {
    std::wstring sourceAppId;
    PlaybackStatus status = PlaybackStatus::Stopped;
    std::wstring title;
    std::wstring artist;
    std::wstring album;
    bool isVideo = false;
    void* userData = nullptr; // Optional pointer/handle back to underlying session
    std::wstring resolvedAppName; // OS-resolved display name (e.g., "Spotify" for "Chromium.<hash>")
};

class PlayerFilter {
public:
    PlayerFilter() = default;
    explicit PlayerFilter(bool musicOnly) noexcept : m_musicOnly(musicOnly) {}

    // Strict whitelist check: matches known Chinese, international, and local/Hi-Fi music players
    [[nodiscard]] static bool IsMusicPlayer(std::wstring_view identifier, std::wstring_view artist = L"");

    // Checks identifier OR OS-resolved display name against whitelist (never treats artist as app name)
    [[nodiscard]] static bool IsMusicPlayerCandidate(std::wstring_view identifier, std::wstring_view resolvedAppName);

    // Checks if identifier specifically belongs to Spotify
    [[nodiscard]] static bool IsSpotify(std::wstring_view identifier);
    [[nodiscard]] static bool IsSpotifyCandidate(std::wstring_view identifier, std::wstring_view resolvedAppName);

    // Evaluates whether a session candidate is accepted based on musicOnly policy
    [[nodiscard]] bool IsAccepted(std::wstring_view identifier, std::wstring_view artist = L"") const;
    [[nodiscard]] bool IsAcceptedCandidate(std::wstring_view identifier, std::wstring_view resolvedAppName) const;

    // Music-only toggle
    void SetMusicOnly(bool enable) noexcept { m_musicOnly = enable; }
    [[nodiscard]] bool IsMusicOnly() const noexcept { return m_musicOnly; }

    // Identifier normalization (case-folding, path trimming, package name clean-up)
    [[nodiscard]] static std::wstring NormalizeIdentifier(std::wstring_view identifier);

    // Metadata splitter: handles players (like Apple Music) that bundle "Artist — Album" into artist
    static void ParseArtistAndAlbum(const std::wstring& rawArtist, const std::wstring& rawAlbum,
                                   std::wstring& outArtist, std::wstring& outAlbum);

    // Selects the preferred session index according to priority hierarchy (excluding isVideo):
    // 1. Spotify playing (with valid title)
    // 2. Any music player playing (with valid title)
    // 3. Spotify paused/stopped (with valid title)
    // 4. Any music player with valid title
    // Returns index in candidates vector, or -1 if no candidate is eligible.
    [[nodiscard]] int SelectPreferredSession(const std::vector<SessionCandidate>& candidates) const;
    [[nodiscard]] static int SelectPreferredSession(const std::vector<SessionCandidate>& candidates, bool musicOnly);

    // Accessor for whitelist
    [[nodiscard]] static const std::vector<std::wstring>& GetWhitelist();

private:
    bool m_musicOnly = true;
};

} // namespace spotcloud::smtc
