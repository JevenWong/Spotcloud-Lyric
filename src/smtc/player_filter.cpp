#include "smtc/player_filter.h"
#include "utils/string_utils.h"

#include <algorithm>
#include <cwctype>

namespace spotcloud::smtc {

namespace {

// Dedicated music players whitelist (China mainland, international streaming, and local/Hi-Fi players).
// Short collision-prone tokens (e.g. "zune", "moo", "soda") are avoided in favor of specific
// identifiers so video/streaming apps like ZuneVideo, Moonlight, or Soda Player never false-match.
const std::vector<std::wstring> kWhitelist = {
    // China mainland players & third-party desktop clients
    L"spotify",
    L"cloudmusic",
    L"netease",
    L"qqmusic",
    L"kugou",
    L"kuwo",
    L"kwmusic",
    L"sodamusic",
    L"qishui",
    L"migumusic",
    L"ttplayer",
    L"qianqian",
    L"yesplaymusic",
    L"lx-music",
    L"lxmusic",
    L"musicfree",
    L"listen1",
    L"feeluown",
    L"cider",
    L"moomusic",
    L"moo.exe",
    // International streaming clients
    L"applemusic",
    L"apple music",
    L"apple.music",
    L"itunes",
    L"tidal",
    L"deezer",
    L"qobuz",
    L"amazonmusic",
    L"amazon music",
    L"youtubemusic",
    L"youtube music",
    L"ytmdesktop",
    L"pandora",
    L"soundcloud",
    // Local / Hi-Fi / OS music players
    L"foobar2000",
    L"musicbee",
    L"aimp",
    L"winamp",
    L"roon",
    L"plexamp",
    L"audirvana",
    L"dopamine",
    L"harmonoid",
    L"strawberry",
    L"clementine",
    L"mediamonkey",
    L"feishin",
    L"sonixd",
    L"supersonic",
    L"groove",
    L"zunemusic"
};

bool HasValidTitle(const SessionCandidate& c) {
    return !utils::Trim(c.title).empty();
}

} // namespace

const std::vector<std::wstring>& PlayerFilter::GetWhitelist() {
    return kWhitelist;
}

std::wstring PlayerFilter::NormalizeIdentifier(std::wstring_view identifier) {
    if (identifier.empty()) {
        return {};
    }

    // 1. Path trimming: if path separators exist, extract only the filename component
    while (identifier.size() > 1 && (identifier.back() == L'\\' || identifier.back() == L'/')) {
        identifier.remove_suffix(1);
    }
    size_t lastSep = identifier.find_last_of(L"\\/");
    if (lastSep != std::wstring_view::npos) {
        identifier = identifier.substr(lastSep + 1);
    }

    // 2. Handle UWP leading '!' if identifier starts with '!' (e.g. "!Spotify" -> "Spotify")
    while (!identifier.empty() && identifier.front() == L'!') {
        identifier.remove_prefix(1);
    }

    // 3. Lowercase conversion
    std::wstring lower;
    lower.reserve(identifier.size());
    for (wchar_t ch : identifier) {
        lower.push_back(static_cast<wchar_t>(std::towlower(ch)));
    }
    return lower;
}

bool PlayerFilter::IsSpotify(std::wstring_view identifier) {
    if (identifier.empty()) {
        return false;
    }
    std::wstring norm = NormalizeIdentifier(identifier);
    return norm.find(L"spotify") != std::wstring::npos;
}

bool PlayerFilter::IsSpotifyCandidate(std::wstring_view identifier, std::wstring_view resolvedAppName) {
    return IsSpotify(identifier) || IsSpotify(resolvedAppName);
}

bool PlayerFilter::IsMusicPlayer(std::wstring_view identifier, std::wstring_view /*artist*/) {
    if (identifier.empty()) {
        return false;
    }

    std::wstring norm = NormalizeIdentifier(identifier);

    for (const auto& pattern : kWhitelist) {
        if (norm.find(pattern) != std::wstring::npos) {
            return true;
        }
    }

    return false;
}

bool PlayerFilter::IsMusicPlayerCandidate(std::wstring_view identifier, std::wstring_view resolvedAppName) {
    return IsMusicPlayer(identifier) || IsMusicPlayer(resolvedAppName);
}

bool PlayerFilter::IsAccepted(std::wstring_view identifier, std::wstring_view /*artist*/) const {
    if (identifier.empty()) {
        return false;
    }

    if (m_musicOnly) {
        return IsMusicPlayer(identifier);
    }

    return true;
}

bool PlayerFilter::IsAcceptedCandidate(std::wstring_view identifier, std::wstring_view resolvedAppName) const {
    if (identifier.empty() && resolvedAppName.empty()) {
        return false;
    }

    if (m_musicOnly) {
        return IsMusicPlayerCandidate(identifier, resolvedAppName);
    }

    return true;
}

void PlayerFilter::ParseArtistAndAlbum(const std::wstring& rawArtist, const std::wstring& rawAlbum,
                                      std::wstring& outArtist, std::wstring& outAlbum) {
    std::wstring trimmedArtist = utils::Trim(rawArtist);
    std::wstring trimmedAlbum = utils::Trim(rawAlbum);

    // If album is empty but artist is present, check for dash separators (e.g. Apple Music format)
    if (trimmedAlbum.empty() && !trimmedArtist.empty()) {
        const wchar_t* separators[] = { L" — ", L" – ", L" - ", L"—", L"–" };
        for (const auto* sep : separators) {
            size_t sepLen = wcslen(sep);
            size_t pos = trimmedArtist.find(sep);
            if (pos != std::wstring::npos && pos > 0 && pos + sepLen < trimmedArtist.size()) {
                std::wstring parsedArtist = utils::Trim(trimmedArtist.substr(0, pos));
                std::wstring parsedAlbum = utils::Trim(trimmedArtist.substr(pos + sepLen));
                if (!parsedArtist.empty() && !parsedAlbum.empty()) {
                    outArtist = std::move(parsedArtist);
                    outAlbum = std::move(parsedAlbum);
                    return;
                }
            }
        }
    }

    outArtist = std::move(trimmedArtist);
    outAlbum = std::move(trimmedAlbum);
}

int PlayerFilter::SelectPreferredSession(const std::vector<SessionCandidate>& candidates) const {
    return SelectPreferredSession(candidates, m_musicOnly);
}

int PlayerFilter::SelectPreferredSession(const std::vector<SessionCandidate>& candidates, bool musicOnly) {
    if (candidates.empty()) {
        return -1;
    }

    PlayerFilter filter(musicOnly);

    // Filter eligible indices
    std::vector<int> eligibleIndices;
    eligibleIndices.reserve(candidates.size());

    for (size_t i = 0; i < candidates.size(); ++i) {
        const auto& c = candidates[i];
        if (!c.isVideo && filter.IsAcceptedCandidate(c.sourceAppId, c.resolvedAppName)) {
            eligibleIndices.push_back(static_cast<int>(i));
        }
    }

    if (eligibleIndices.empty()) {
        return -1;
    }

    // Priority 1: Spotify session that is currently playing and has a valid title
    for (int idx : eligibleIndices) {
        const auto& c = candidates[idx];
        if (IsSpotifyCandidate(c.sourceAppId, c.resolvedAppName) && c.status == PlaybackStatus::Playing && HasValidTitle(c)) {
            return idx;
        }
    }

    // Priority 2: Any music player session that is currently playing and has a valid title
    for (int idx : eligibleIndices) {
        const auto& c = candidates[idx];
        if (c.status == PlaybackStatus::Playing && HasValidTitle(c)) {
            return idx;
        }
    }

    // Priority 3: Spotify session with a valid title (paused/stopped)
    for (int idx : eligibleIndices) {
        const auto& c = candidates[idx];
        if (IsSpotifyCandidate(c.sourceAppId, c.resolvedAppName) && HasValidTitle(c)) {
            return idx;
        }
    }

    // Priority 4: Any candidate session with a valid title
    for (int idx : eligibleIndices) {
        const auto& c = candidates[idx];
        if (HasValidTitle(c)) {
            return idx;
        }
    }

    return -1;
}

} // namespace spotcloud::smtc
