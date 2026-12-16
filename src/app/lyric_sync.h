#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <cstdint>

#include "netease/lyric_data.h"
#include "render/ui_components.h"
#include "smtc/smtc_controller.h"

namespace spotcloud::app {

// Coordinates lyric line synchronization, fallback playback clock extrapolation, and the
// 250 ms polling timer when an active SMTC provider does not supply a live timeline.
class LyricSyncController {
public:
    // Periodic timer id for synchronized lyric line polling (250 ms while playing)
    static constexpr UINT_PTR kLyricTimerId = 1004;
    static constexpr UINT kLyricIntervalMs = 250;

    void ApplyLoadedLyrics(
        int64_t songId,
        spotcloud::netease::LyricsData lyrics,
        spotcloud::render::RenderState& renderState,
        const spotcloud::smtc::SmtcController& smtcController,
        HWND hwnd
    );
    void UpdateCurrentLyricLine(
        spotcloud::render::RenderState& renderState,
        const spotcloud::smtc::SmtcController& smtcController,
        bool& outChanged
    );
    void ResetLyricsState(
        spotcloud::render::RenderState& renderState,
        spotcloud::render::RenderState::LyricLoadState targetState,
        HWND hwnd
    );
    void ResetFallbackClock(int64_t initialPosMs, bool isPlaying);
    void SetFallbackClockPlaying(bool isPlaying);
    void StartTimer(HWND hwnd);
    void StopTimer(HWND hwnd);

    [[nodiscard]] int64_t CurrentSongId() const noexcept { return m_currentLyricsSongId; }
    void SetCurrentSongId(int64_t songId) noexcept { m_currentLyricsSongId = songId; }

    [[nodiscard]] std::chrono::steady_clock::time_point LineChangeTime() const noexcept { return m_lyricLineChangeTime; }
    void SetLineChangeTime(std::chrono::steady_clock::time_point time) noexcept { m_lyricLineChangeTime = time; }

private:
    [[nodiscard]] int64_t GetEffectivePlaybackPositionMs(
        const spotcloud::render::RenderState& renderState,
        const spotcloud::smtc::SmtcController& smtcController
    );

    UINT_PTR m_lyricTimerId = 0;
    std::chrono::steady_clock::time_point m_lyricLineChangeTime{};
    int64_t m_currentLyricsSongId = 0;
    int64_t m_fallbackAnchorPosMs = 0;
    int64_t m_lastObservedSmtcPosMs = -1;
    std::chrono::steady_clock::time_point m_fallbackAnchorTime{};
    bool m_fallbackClockRunning = false;
};

} // namespace spotcloud::app
