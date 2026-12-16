#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace spotcloud::smtc {

// Win32 Inter-thread message for SMTC updates
#ifndef WM_APP_SMTC_UPDATE
constexpr UINT WM_APP_SMTC_UPDATE = WM_APP + 1;
#endif
#ifndef WM_APP_SMTC_TIMELINE
constexpr UINT WM_APP_SMTC_TIMELINE = WM_APP + 11;
#endif

// Playback status enumeration matching SMTC states
enum class PlaybackStatus : int32_t {
    Stopped = 0,
    Playing = 1,
    Paused = 2
};

// Alias for ARCHITECTURE.md naming alignment
using PlaybackState = PlaybackStatus;

// Data model representing a snapshot of media session track info
struct TrackInfo {
    uint64_t sequenceNumber = 0;       // Monotonically increasing sequence stamp
    std::wstring title;                 // Track title
    std::wstring artist;                // Artist name
    std::wstring album;                 // Album name
    std::wstring sourceAppId;           // AUMID or process identifier
    std::vector<uint8_t> thumbnailBytes;// Raw JPEG/PNG stream bytes from SMTC
    int64_t durationMs = 0;             // Track duration in milliseconds
    int64_t positionMs = 0;             // Current playback position in milliseconds
    PlaybackStatus status = PlaybackStatus::Stopped; // Playback status
    bool isPlaying = false;             // Convenient boolean matching status == Playing
    bool isVideo = false;               // True when SMTC PlaybackType explicitly reports Video

    [[nodiscard]] bool IsValid() const noexcept {
        return !title.empty();
    }

    [[nodiscard]] bool IsPlaying() const noexcept {
        return status == PlaybackStatus::Playing || isPlaying;
    }

    void SetStatus(PlaybackStatus newStatus) noexcept {
        status = newStatus;
        isPlaying = (newStatus == PlaybackStatus::Playing);
    }

    void Clear() {
        sequenceNumber = 0;
        title.clear();
        artist.clear();
        album.clear();
        sourceAppId.clear();
        thumbnailBytes.clear();
        durationMs = 0;
        positionMs = 0;
        status = PlaybackStatus::Stopped;
        isPlaying = false;
        isVideo = false;
    }

    bool operator==(const TrackInfo& other) const noexcept {
        return sequenceNumber == other.sequenceNumber &&
               title == other.title &&
               artist == other.artist &&
               album == other.album &&
               sourceAppId == other.sourceAppId &&
               durationMs == other.durationMs &&
               positionMs == other.positionMs &&
               status == other.status &&
               isPlaying == other.isPlaying &&
               isVideo == other.isVideo &&
               thumbnailBytes == other.thumbnailBytes;
    }

    bool operator!=(const TrackInfo& other) const noexcept {
        return !(*this == other);
    }
};

// Type alias for payload transferred across threads
using TrackInfoPayload = TrackInfo;

} // namespace spotcloud::smtc
