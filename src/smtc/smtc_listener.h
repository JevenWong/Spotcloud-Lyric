#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// C++/WinRT headers
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include "smtc/track_info.h"
#include "smtc/player_filter.h"

namespace spotcloud::smtc {

using TrackInfoCallback = std::function<void(const TrackInfo&)>;

class SmtcListener {
public:
    SmtcListener();
    ~SmtcListener();

    // Non-copyable, non-movable
    SmtcListener(const SmtcListener&) = delete;
    SmtcListener& operator=(const SmtcListener&) = delete;
    SmtcListener(SmtcListener&&) = delete;
    SmtcListener& operator=(SmtcListener&&) = delete;

    // Start background MTA worker thread and event listeners
    bool Start();

    // Stop listener and join background worker thread (RAII clean shutdown)
    void Stop();

    [[nodiscard]] bool IsRunning() const noexcept { return m_running.load(); }

    // Register thread-safe callback for track info updates
    void SetCallback(TrackInfoCallback callback);

    // Register Win32 HWND for WM_APP_SMTC_UPDATE inter-thread messaging
    void SetTargetHwnd(HWND hwnd) noexcept;

    // Music-only filter configuration
    void SetMusicOnly(bool enable);
    [[nodiscard]] bool IsMusicOnly() const;

    // Returns current active WinRT session (or nullptr if none active)
    [[nodiscard]] winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession GetActiveSession() const;

    // Returns the latest track info snapshot
    [[nodiscard]] TrackInfo GetCurrentTrackInfo() const;

    // Returns current monotonic sequence stamp
    [[nodiscard]] uint64_t GetCurrentSequence() const noexcept { return m_smtcSequence.load(); }

    // Returns last delivered monotonic sequence stamp
    [[nodiscard]] uint64_t GetLastDeliveredSequence() const noexcept;

    // Manually trigger a refresh/poll of current sessions
    void RefreshSessions();

    // Force an immediate re-query of the active session's metadata and thumbnail
    void ForceRequeryActiveSession();

    // Delivers track info update to callback and/or HWND (thread-safe, monotonic sequence drop)
    void DeliverTrackInfo(const TrackInfo& info);

private:
    // Worker thread procedure initializing WinRT MTA
    void WorkerThreadProc();

    // Event handlers
    void OnCurrentSessionChanged(
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager const& sender,
        winrt::Windows::Media::Control::CurrentSessionChangedEventArgs const& args);

    void OnSessionsChanged(
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager const& sender,
        winrt::Windows::Media::Control::SessionsChangedEventArgs const& args);

    void OnPlaybackInfoChanged(
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession const& sender,
        winrt::Windows::Media::Control::PlaybackInfoChangedEventArgs const& args);

    void OnMediaPropertiesChanged(
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession const& sender,
        winrt::Windows::Media::Control::MediaPropertiesChangedEventArgs const& args);

    void OnTimelinePropertiesChanged(
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession const& sender,
        winrt::Windows::Media::Control::TimelinePropertiesChangedEventArgs const& args);

    // Trigger asynchronous session evaluation on the MTA worker thread
    void RequestEvaluate();

    // Helper to evaluate and bind to the best active session
    void EvaluateAndBindBestSession();

    // Synchronize event subscriptions across all accepted sessions
    void SyncWatchedSessions(
        const std::vector<winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession>& sessions,
        const std::vector<std::wstring>& sessionIds,
        const std::vector<std::wstring>& resolvedNames,
        bool musicOnly);
    void EnsureSessionWatched(
        const winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession& session);

    // Resolve an opaque AUMID (such as Chromium.<hash> for Spotify Desktop) via shell:AppsFolder
    std::wstring ResolveDisplayName(const std::wstring& aumid);

    struct WatchedSession {
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session{nullptr};
        winrt::event_token playbackToken{};
        winrt::event_token mediaPropsToken{};
        winrt::event_token timelineToken{};
    };

    static void RevokeWatchedSession(WatchedSession& watched) noexcept;
    void RevokeAllWatchedSessions() noexcept;

    // Async query of media properties and timeline
    winrt::fire_and_forget QuerySessionAsync(
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session,
        uint64_t sequenceNumber);

private:
    std::atomic<bool> m_running{false};
    std::atomic<uint64_t> m_smtcSequence{0};
    uint64_t m_lastDeliveredSequence{0};
    bool m_evalPending{false};

    std::thread m_workerThread;
    mutable std::mutex m_lifecycleMutex;
    mutable std::mutex m_stateMutex;
    mutable std::mutex m_evalMutex;
    mutable std::mutex m_deliveryMutex;
    std::condition_variable m_cv;

    // WinRT objects (m_sessionManager & m_watchedSessions owned by WorkerThreadProc)
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager m_sessionManager{nullptr};
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession m_activeSession{nullptr};
    std::vector<WatchedSession> m_watchedSessions;
    std::unordered_map<std::wstring, std::wstring> m_aumidNameCache;

    // Manager-level event registration tokens
    winrt::event_token m_tokenCurrentSession{};
    winrt::event_token m_tokenSessions{};

    PlayerFilter m_filter{true};
    TrackInfo m_currentTrack;
    TrackInfoCallback m_callback;
    HWND m_targetHwnd = nullptr;
};

} // namespace spotcloud::smtc
