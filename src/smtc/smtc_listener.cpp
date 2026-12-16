#include "smtc/smtc_listener.h"
#include "utils/string_utils.h"

#include <shlobj.h>
#include <shobjidl.h>

namespace spotcloud::smtc {

namespace {

bool IsPlaybackTypeVideo(
    const winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionMediaProperties& props) noexcept {
    if (!props) {
        return false;
    }
    try {
        auto pbType = props.PlaybackType();
        if (pbType && pbType.Value() == winrt::Windows::Media::MediaPlaybackType::Video) {
            return true;
        }
    } catch (...) {}
    return false;
}

} // namespace

SmtcListener::SmtcListener() = default;

SmtcListener::~SmtcListener() {
    Stop();
}

bool SmtcListener::Start() {
    std::lock_guard lock(m_lifecycleMutex);
    if (m_running.load()) {
        return true; // Already running
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    {
        std::lock_guard evalLock(m_evalMutex);
        m_evalPending = false;
    }

    m_running.store(true);
    m_workerThread = std::thread(&SmtcListener::WorkerThreadProc, this);
    return true;
}

void SmtcListener::Stop() {
    std::lock_guard lock(m_lifecycleMutex);
    if (!m_running.load()) {
        if (m_workerThread.joinable()) {
            m_workerThread.join();
        }
        return;
    }

    {
        std::lock_guard evalLock(m_evalMutex);
        m_running.store(false);
        m_evalPending = false;
    }
    m_cv.notify_all();

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    std::lock_guard stateLock(m_stateMutex);
    m_activeSession = nullptr;
    m_sessionManager = nullptr;
}

void SmtcListener::SetCallback(TrackInfoCallback callback) {
    std::lock_guard lock(m_stateMutex);
    m_callback = std::move(callback);
}

void SmtcListener::SetTargetHwnd(HWND hwnd) noexcept {
    std::lock_guard lock(m_stateMutex);
    m_targetHwnd = hwnd;
}

void SmtcListener::SetMusicOnly(bool enable) {
    {
        std::lock_guard lock(m_stateMutex);
        m_filter.SetMusicOnly(enable);
    }
    RefreshSessions();
}

bool SmtcListener::IsMusicOnly() const {
    std::lock_guard lock(m_stateMutex);
    return m_filter.IsMusicOnly();
}

winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession SmtcListener::GetActiveSession() const {
    std::lock_guard lock(m_stateMutex);
    return m_activeSession;
}

TrackInfo SmtcListener::GetCurrentTrackInfo() const {
    std::lock_guard lock(m_stateMutex);
    return m_currentTrack;
}

uint64_t SmtcListener::GetLastDeliveredSequence() const noexcept {
    std::lock_guard lock(m_stateMutex);
    return m_lastDeliveredSequence;
}

void SmtcListener::RefreshSessions() {
    RequestEvaluate();
}

void SmtcListener::ForceRequeryActiveSession() {
    if (!m_running.load()) {
        return;
    }
    auto active = GetActiveSession();
    if (active) {
        QuerySessionAsync(active, ++m_smtcSequence);
    } else {
        RequestEvaluate();
    }
}

void SmtcListener::RequestEvaluate() {
    if (!m_running.load()) {
        return;
    }
    {
        std::lock_guard evalLock(m_evalMutex);
        m_evalPending = true;
    }
    m_cv.notify_one();
}

void SmtcListener::WorkerThreadProc() {
    // Initialize MTA apartment for WinRT operations
    winrt::init_apartment(winrt::apartment_type::multi_threaded);

    try {
        auto asyncOp = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager::RequestAsync();
        m_sessionManager = asyncOp.get();

        if (m_sessionManager) {
            m_tokenCurrentSession = m_sessionManager.CurrentSessionChanged(
                { this, &SmtcListener::OnCurrentSessionChanged });
            m_tokenSessions = m_sessionManager.SessionsChanged(
                { this, &SmtcListener::OnSessionsChanged });

            EvaluateAndBindBestSession();
        }
    } catch (const winrt::hresult_error&) {
        // SMTC manager unavailable or RPC failure
        m_sessionManager = nullptr;
    } catch (...) {
        m_sessionManager = nullptr;
    }

    // Event-driven evaluation loop: sleeps at 0% CPU until woken by SMTC events or Stop().
    while (m_running.load()) {
        bool shouldEval = false;
        {
            std::unique_lock lock(m_evalMutex);
            m_cv.wait(lock, [this] { return !m_running.load() || m_evalPending; });
            if (!m_running.load()) {
                break;
            }
            m_evalPending = false;
            shouldEval = true;
        }
        if (shouldEval) {
            EvaluateAndBindBestSession();
        }
    }

    // Clean up manager tokens and all watched session tokens inside MTA before uninit_apartment
    if (m_sessionManager) {
        try {
            if (m_tokenCurrentSession) {
                m_sessionManager.CurrentSessionChanged(m_tokenCurrentSession);
                m_tokenCurrentSession = {};
            }
        } catch (...) {}
        try {
            if (m_tokenSessions) {
                m_sessionManager.SessionsChanged(m_tokenSessions);
                m_tokenSessions = {};
            }
        } catch (...) {}
    }

    RevokeAllWatchedSessions();
    {
        std::lock_guard stateLock(m_stateMutex);
        m_activeSession = nullptr;
    }
    m_sessionManager = nullptr;

    winrt::uninit_apartment();
}

void SmtcListener::OnCurrentSessionChanged(
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager const&,
    winrt::Windows::Media::Control::CurrentSessionChangedEventArgs const&) {
    RequestEvaluate();
}

void SmtcListener::OnSessionsChanged(
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager const&,
    winrt::Windows::Media::Control::SessionsChangedEventArgs const&) {
    RequestEvaluate();
}

void SmtcListener::OnPlaybackInfoChanged(
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession const& sender,
    winrt::Windows::Media::Control::PlaybackInfoChangedEventArgs const&) {
    if (!m_running.load()) return;

    auto active = GetActiveSession();
    if (active && active == sender) {
        bool stillPlaying = false;
        try {
            auto pbInfo = sender.GetPlaybackInfo();
            if (pbInfo) {
                stillPlaying = (pbInfo.PlaybackStatus() ==
                    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing);
            }
        } catch (...) {}

        if (stillPlaying) {
            QuerySessionAsync(sender, ++m_smtcSequence);
        } else {
            // Active session paused/stopped: re-evaluate so another playing session can take over
            RequestEvaluate();
        }
    } else {
        // Non-active watched session (e.g., newly launched Spotify) changed playback state
        RequestEvaluate();
    }
}

void SmtcListener::OnMediaPropertiesChanged(
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession const& sender,
    winrt::Windows::Media::Control::MediaPropertiesChangedEventArgs const&) {
    if (!m_running.load()) return;

    auto active = GetActiveSession();
    if (active && active == sender) {
        QuerySessionAsync(sender, ++m_smtcSequence);
    } else {
        // Non-active watched session populated/updated metadata (e.g., Spotify delayed metadata)
        RequestEvaluate();
    }
}

void SmtcListener::OnTimelinePropertiesChanged(
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession const& sender,
    winrt::Windows::Media::Control::TimelinePropertiesChangedEventArgs const&) {
    if (!m_running.load()) return;

    HWND hwnd = nullptr;
    {
        std::lock_guard lock(m_stateMutex);
        if (!m_activeSession || m_activeSession != sender) {
            return;
        }
        hwnd = m_targetHwnd;
    }

    if (hwnd && ::IsWindow(hwnd)) {
        ::PostMessageW(hwnd, WM_APP_SMTC_TIMELINE, 0, 0);
    }
}

void SmtcListener::EvaluateAndBindBestSession() {
    if (!m_sessionManager || !m_running.load()) return;

    std::vector<winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession> rawSessions;
    std::vector<std::wstring> rawIds;
    std::vector<std::wstring> resolvedNames;

    try {
        auto sessionsView = m_sessionManager.GetSessions();
        if (sessionsView) {
            for (auto const& session : sessionsView) {
                if (!session) continue;
                try {
                    std::wstring id = session.SourceAppUserModelId().c_str();
                    std::wstring resolved = ResolveDisplayName(id);
                    rawSessions.push_back(session);
                    rawIds.push_back(std::move(id));
                    resolvedNames.push_back(std::move(resolved));
                } catch (...) {}
            }
        }
    } catch (...) {}

    bool musicOnly = true;
    {
        std::lock_guard lock(m_stateMutex);
        musicOnly = m_filter.IsMusicOnly();
    }

    // Subscribe to all accepted whitelist sessions before querying properties so metadata updates
    // arriving during session startup (such as Spotify launching after SpotCloud) are never missed.
    SyncWatchedSessions(rawSessions, rawIds, resolvedNames, musicOnly);

    std::vector<SessionCandidate> candidates;
    candidates.reserve(rawSessions.size());

    for (size_t i = 0; i < rawSessions.size(); ++i) {
        if (!m_running.load()) return;
        const auto& session = rawSessions[i];
        SessionCandidate cand;
        cand.sourceAppId = rawIds[i];
        cand.resolvedAppName = resolvedNames[i];

        try {
            auto pbInfo = session.GetPlaybackInfo();
            if (pbInfo) {
                auto status = pbInfo.PlaybackStatus();
                if (status == winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing) {
                    cand.status = PlaybackStatus::Playing;
                } else if (status == winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Paused) {
                    cand.status = PlaybackStatus::Paused;
                } else {
                    cand.status = PlaybackStatus::Stopped;
                }
            }
        } catch (...) {}

        // Query media properties synchronously on worker MTA thread
        try {
            auto props = session.TryGetMediaPropertiesAsync().get();
            if (props) {
                cand.title = utils::Trim(props.Title().c_str());
                cand.artist = utils::Trim(props.Artist().c_str());
                cand.album = utils::Trim(props.AlbumTitle().c_str());
                cand.isVideo = IsPlaybackTypeVideo(props);
            }
        } catch (...) {}

        candidates.push_back(std::move(cand));
    }

    int bestIdx = PlayerFilter::SelectPreferredSession(candidates, musicOnly);
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession bestSession{nullptr};

    if (bestIdx >= 0 && bestIdx < static_cast<int>(rawSessions.size())) {
        bestSession = rawSessions[bestIdx];
    } else if (!rawSessions.empty()) {
        // Fallback: check if the manager's current session is accepted and not Video
        try {
            auto current = m_sessionManager.GetCurrentSession();
            if (current) {
                std::wstring currentId = current.SourceAppUserModelId().c_str();
                std::wstring currentResolved = ResolveDisplayName(currentId);
                bool currentIsVideo = false;
                for (size_t i = 0; i < rawSessions.size(); ++i) {
                    if (rawSessions[i] == current) {
                        currentIsVideo = candidates[i].isVideo;
                        break;
                    }
                }
                bool accepted = false;
                {
                    std::lock_guard lock(m_stateMutex);
                    accepted = m_filter.IsAcceptedCandidate(currentId, currentResolved);
                }
                if (accepted && !currentIsVideo) {
                    bestSession = current;
                }
            }
        } catch (...) {}
    }

    if (bestSession) {
        EnsureSessionWatched(bestSession);
    }

    {
        std::lock_guard lock(m_stateMutex);
        m_activeSession = bestSession;
    }

    // Query active session or deliver stopped state
    QuerySessionAsync(bestSession, ++m_smtcSequence);
}

winrt::fire_and_forget SmtcListener::QuerySessionAsync(
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session,
    uint64_t sequenceNumber) {
    TrackInfo info;
    info.sequenceNumber = sequenceNumber;

    if (!session) {
        info.status = PlaybackStatus::Stopped;
        info.isPlaying = false;
        DeliverTrackInfo(info);
        co_return;
    }

    try {
        info.sourceAppId = session.SourceAppUserModelId().c_str();

        auto playbackInfo = session.GetPlaybackInfo();
        if (playbackInfo) {
            auto status = playbackInfo.PlaybackStatus();
            if (status == winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing) {
                info.SetStatus(PlaybackStatus::Playing);
            } else if (status == winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Paused) {
                info.SetStatus(PlaybackStatus::Paused);
            } else {
                info.SetStatus(PlaybackStatus::Stopped);
            }
        }

        auto timeline = session.GetTimelineProperties();
        if (timeline) {
            info.positionMs = timeline.Position().count() / 10000;
            info.durationMs = timeline.EndTime().count() / 10000;
        }

        auto props = co_await session.TryGetMediaPropertiesAsync();
        if (props) {
            std::wstring rawTitle = props.Title().c_str();
            std::wstring rawArtist = props.Artist().c_str();
            std::wstring rawAlbum = props.AlbumTitle().c_str();

            info.title = utils::Trim(rawTitle);
            info.isVideo = IsPlaybackTypeVideo(props);
            PlayerFilter::ParseArtistAndAlbum(rawArtist, rawAlbum, info.artist, info.album);

            auto thumbRef = props.Thumbnail();
            if (thumbRef) {
                try {
                    auto stream = co_await thumbRef.OpenReadAsync();
                    if (stream) {
                        uint64_t streamSize = stream.Size();
                        if (streamSize > 0 && streamSize <= 10 * 1024 * 1024) {
                            uint32_t size = static_cast<uint32_t>(streamSize);
                            winrt::Windows::Storage::Streams::DataReader reader(stream.GetInputStreamAt(0));
                            co_await reader.LoadAsync(size);
                            info.thumbnailBytes.resize(size);
                            reader.ReadBytes(winrt::array_view<uint8_t>(info.thumbnailBytes));
                        }
                    }
                } catch (...) {
                    info.thumbnailBytes.clear();
                }
            }
        }

        DeliverTrackInfo(info);
    } catch (const winrt::hresult_error& ex) {
        HRESULT hr = ex.code();
        constexpr HRESULT kRoEClosed = static_cast<HRESULT>(0x80000013);
        constexpr HRESULT kRpcEDisconnected = static_cast<HRESULT>(0x80010108);
        constexpr HRESULT kRpcSServerUnavailable = static_cast<HRESULT>(0x800706BA);

        if (hr == kRoEClosed || hr == kRpcEDisconnected ||
            hr == kRpcSServerUnavailable || hr == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) ||
            FAILED(hr)) {
            {
                std::lock_guard lock(m_stateMutex);
                if (m_activeSession == session) {
                    m_activeSession = nullptr;
                }
            }
            TrackInfo stopped;
            stopped.sequenceNumber = ++m_smtcSequence;
            stopped.status = PlaybackStatus::Stopped;
            stopped.isPlaying = false;
            DeliverTrackInfo(stopped);
            RequestEvaluate();
        }
    } catch (...) {
        // Suppress unexpected exceptions to prevent crash
    }

    co_return;
}

void SmtcListener::SyncWatchedSessions(
    const std::vector<winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession>& sessions,
    const std::vector<std::wstring>& sessionIds,
    const std::vector<std::wstring>& resolvedNames,
    bool musicOnly) {
    for (auto it = m_watchedSessions.begin(); it != m_watchedSessions.end();) {
        bool stillPresent = false;
        for (const auto& s : sessions) {
            if (it->session == s) {
                stillPresent = true;
                break;
            }
        }
        if (!stillPresent) {
            RevokeWatchedSession(*it);
            it = m_watchedSessions.erase(it);
        } else {
            ++it;
        }
    }

    PlayerFilter filter(musicOnly);
    for (size_t i = 0; i < sessions.size(); ++i) {
        if (!filter.IsAcceptedCandidate(sessionIds[i], resolvedNames[i])) {
            continue;
        }
        EnsureSessionWatched(sessions[i]);
    }
}

std::wstring SmtcListener::ResolveDisplayName(const std::wstring& aumid) {
    if (aumid.empty() || PlayerFilter::IsMusicPlayer(aumid)) {
        return {};
    }

    if (auto it = m_aumidNameCache.find(aumid); it != m_aumidNameCache.end()) {
        return it->second;
    }

    std::wstring resolved;
    std::wstring parsingPath = L"shell:AppsFolder\\" + aumid;
    IShellItem* psi = nullptr;
    if (SUCCEEDED(::SHCreateItemFromParsingName(parsingPath.c_str(), nullptr, IID_PPV_ARGS(&psi))) && psi) {
        PWSTR displayName = nullptr;
        if (SUCCEEDED(psi->GetDisplayName(SIGDN_NORMALDISPLAY, &displayName)) && displayName) {
            resolved = displayName;
            ::CoTaskMemFree(displayName);
        }
        psi->Release();
    }

    m_aumidNameCache.emplace(aumid, resolved);
    return resolved;
}

void SmtcListener::EnsureSessionWatched(
    const winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession& session) {
    if (!session) return;
    for (const auto& w : m_watchedSessions) {
        if (w.session == session) {
            return;
        }
    }

    WatchedSession watched;
    watched.session = session;
    try {
        watched.playbackToken = session.PlaybackInfoChanged(
            { this, &SmtcListener::OnPlaybackInfoChanged });
        watched.mediaPropsToken = session.MediaPropertiesChanged(
            { this, &SmtcListener::OnMediaPropertiesChanged });
        watched.timelineToken = session.TimelinePropertiesChanged(
            { this, &SmtcListener::OnTimelinePropertiesChanged });
        m_watchedSessions.push_back(std::move(watched));
    } catch (...) {
        RevokeWatchedSession(watched);
    }
}

void SmtcListener::RevokeWatchedSession(WatchedSession& watched) noexcept {
    if (watched.session) {
        try {
            if (watched.playbackToken) {
                watched.session.PlaybackInfoChanged(watched.playbackToken);
            }
        } catch (...) {}
        try {
            if (watched.mediaPropsToken) {
                watched.session.MediaPropertiesChanged(watched.mediaPropsToken);
            }
        } catch (...) {}
        try {
            if (watched.timelineToken) {
                watched.session.TimelinePropertiesChanged(watched.timelineToken);
            }
        } catch (...) {}
    }
    watched.playbackToken = {};
    watched.mediaPropsToken = {};
    watched.timelineToken = {};
    watched.session = nullptr;
}

void SmtcListener::RevokeAllWatchedSessions() noexcept {
    for (auto& w : m_watchedSessions) {
        RevokeWatchedSession(w);
    }
    m_watchedSessions.clear();
}

void SmtcListener::DeliverTrackInfo(const TrackInfo& info) {
    // Delivery lock guarantees that sequence check, callback invocation,
    // and PostMessageW are strictly serialized and monotonic across threads.
    std::lock_guard deliveryLock(m_deliveryMutex);

    TrackInfoCallback cb;
    HWND hwnd = nullptr;
    {
        std::lock_guard lock(m_stateMutex);
        if (info.sequenceNumber < m_lastDeliveredSequence) {
            return; // Drop stale out-of-order completion atomically
        }
        m_lastDeliveredSequence = info.sequenceNumber;
        m_currentTrack = info;
        cb = m_callback;
        hwnd = m_targetHwnd;
    }

    if (cb) {
        try {
            cb(info);
        } catch (...) {}
    }

    if (hwnd && ::IsWindow(hwnd)) {
        auto* payload = new TrackInfo(info);
        if (!::PostMessageW(hwnd, WM_APP_SMTC_UPDATE,
                           reinterpret_cast<WPARAM>(payload),
                           static_cast<LPARAM>(info.status))) {
            delete payload;
        }
    }
}

} // namespace spotcloud::smtc
