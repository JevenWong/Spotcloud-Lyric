#include "app/lyric_sync.h"

#include <algorithm>
#include <utility>

namespace spotcloud::app {

void LyricSyncController::ApplyLoadedLyrics(
    int64_t songId,
    spotcloud::netease::LyricsData lyrics,
    spotcloud::render::RenderState& renderState,
    const spotcloud::smtc::SmtcController& smtcController,
    HWND hwnd) {

    m_currentLyricsSongId = songId;
    renderState.currentLyrics = std::move(lyrics);
    renderState.currentLyricLine = -1;
    m_lyricLineChangeTime = std::chrono::steady_clock::now();

    if (renderState.currentLyrics.valid) {
        renderState.lyricState = spotcloud::render::RenderState::LyricLoadState::Available;
        bool changed = false;
        UpdateCurrentLyricLine(renderState, smtcController, changed);
        if (renderState.track.IsPlaying()) {
            StartTimer(hwnd);
        } else {
            StopTimer(hwnd);
        }
    } else {
        renderState.lyricState = spotcloud::render::RenderState::LyricLoadState::Unavailable;
        StopTimer(hwnd);
    }
}

void LyricSyncController::UpdateCurrentLyricLine(
    spotcloud::render::RenderState& renderState,
    const spotcloud::smtc::SmtcController& smtcController,
    bool& outChanged) {

    outChanged = false;
    if (!renderState.currentLyrics.valid) {
        return;
    }

    const int64_t posMs = GetEffectivePlaybackPositionMs(renderState, smtcController);
    const int newLine = renderState.currentLyrics.FindCurrentLine(posMs);
    if (newLine != renderState.currentLyricLine) {
        renderState.currentLyricLine = newLine;
        m_lyricLineChangeTime = std::chrono::steady_clock::now();
        outChanged = true;
    }
}

void LyricSyncController::ResetLyricsState(
    spotcloud::render::RenderState& renderState,
    spotcloud::render::RenderState::LyricLoadState targetState,
    HWND hwnd) {

    StopTimer(hwnd);
    renderState.lyricState = targetState;
    renderState.currentLyrics = {};
    renderState.currentLyricLine = -1;
    m_currentLyricsSongId = 0;
}

void LyricSyncController::ResetFallbackClock(int64_t initialPosMs, bool isPlaying) {
    m_fallbackAnchorPosMs = std::max<int64_t>(0, initialPosMs);
    m_lastObservedSmtcPosMs = m_fallbackAnchorPosMs;
    m_fallbackAnchorTime = std::chrono::steady_clock::now();
    m_fallbackClockRunning = isPlaying;
}

void LyricSyncController::SetFallbackClockPlaying(bool isPlaying) {
    const auto now = std::chrono::steady_clock::now();
    if (m_fallbackClockRunning == isPlaying) {
        return;
    }
    if (!isPlaying) {
        if (m_fallbackAnchorTime.time_since_epoch().count() > 0 && now > m_fallbackAnchorTime) {
            m_fallbackAnchorPosMs +=
                std::chrono::duration_cast<std::chrono::milliseconds>(now - m_fallbackAnchorTime).count();
        }
        m_fallbackClockRunning = false;
    } else {
        m_fallbackAnchorTime = now;
        m_fallbackClockRunning = true;
    }
}

int64_t LyricSyncController::GetEffectivePlaybackPositionMs(
    const spotcloud::render::RenderState& renderState,
    const spotcloud::smtc::SmtcController& smtcController) {

    const auto sample = smtcController.GetPositionSample();
    if (sample.hasLiveTimeline) {
        return sample.positionMs;
    }

    const auto now = std::chrono::steady_clock::now();
    if (sample.positionMs > 0 && sample.positionMs != m_lastObservedSmtcPosMs) {
        m_fallbackAnchorPosMs = sample.positionMs;
        m_fallbackAnchorTime = now;
    }
    m_lastObservedSmtcPosMs = sample.positionMs;

    int64_t posMs = m_fallbackAnchorPosMs;
    if (m_fallbackClockRunning && m_fallbackAnchorTime.time_since_epoch().count() > 0 && now > m_fallbackAnchorTime) {
        posMs += std::chrono::duration_cast<std::chrono::milliseconds>(now - m_fallbackAnchorTime).count();
    }

    const int64_t maxDurationMs = (sample.durationMs > 0)
        ? sample.durationMs
        : (renderState.matchedSong.has_value() ? renderState.matchedSong->durationMs : 0);
    if (maxDurationMs > 0 && posMs > maxDurationMs) {
        posMs = maxDurationMs;
    }
    return std::max<int64_t>(0, posMs);
}

void LyricSyncController::StartTimer(HWND hwnd) {
    if (m_lyricTimerId != 0) {
        return;
    }
    if (hwnd && ::IsWindow(hwnd)) {
        m_lyricTimerId = ::SetTimer(hwnd, kLyricTimerId, kLyricIntervalMs, nullptr);
    }
}

void LyricSyncController::StopTimer(HWND hwnd) {
    if (m_lyricTimerId != 0) {
        if (hwnd) {
            ::KillTimer(hwnd, static_cast<UINT_PTR>(m_lyricTimerId));
        }
        m_lyricTimerId = 0;
    }
}

} // namespace spotcloud::app
