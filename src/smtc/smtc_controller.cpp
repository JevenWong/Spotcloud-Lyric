#include "smtc/smtc_controller.h"
#include "smtc/smtc_listener.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>

namespace spotcloud::smtc {

SmtcController::SmtcController() = default;

SmtcController::SmtcController(SmtcListener* listener) {
    SetListener(listener);
}

SmtcController::SmtcController(SessionSupplier sessionSupplier)
    : m_sessionSupplier(std::move(sessionSupplier)) {}

void SmtcController::SetListener(SmtcListener* listener) {
    if (listener) {
        m_sessionSupplier = [listener]() {
            return listener->GetActiveSession();
        };
    } else {
        m_sessionSupplier = nullptr;
    }
}

void SmtcController::SetSessionSupplier(SessionSupplier supplier) {
    m_sessionSupplier = std::move(supplier);
}

void SmtcController::SetFallbackHandler(FallbackHandler handler) {
    m_fallbackHandler = std::move(handler);
}

void SmtcController::TogglePlayPause() {
    DispatchCommand(MediaCommand::TogglePlayPause);
}

void SmtcController::NextTrack() {
    DispatchCommand(MediaCommand::NextTrack);
}

void SmtcController::PreviousTrack() {
    DispatchCommand(MediaCommand::PreviousTrack);
}

void SmtcController::Play() {
    DispatchCommand(MediaCommand::Play);
}

void SmtcController::Pause() {
    DispatchCommand(MediaCommand::Pause);
}

void SmtcController::PulsePlayPause(int delayMs) {
    if (m_isPulsing.exchange(true)) {
        return;
    }

    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session{nullptr};
    if (m_sessionSupplier) {
        try {
            session = m_sessionSupplier();
        } catch (...) {
            session = nullptr;
        }
    }

    if (!session) {
        m_isPulsing.store(false);
        return;
    }

    ExecutePulsePlayPauseAsync(session, delayMs);
}

int64_t SmtcController::GetCurrentPositionMs() const {
    return GetPositionSample().positionMs;
}

SmtcPositionSample SmtcController::GetPositionSample() const {
    SmtcPositionSample sample;
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session{nullptr};
    if (m_sessionSupplier) {
        try {
            session = m_sessionSupplier();
        } catch (...) {
            session = nullptr;
        }
    }
    if (!session) {
        return sample;
    }

    try {
        auto timeline = session.GetTimelineProperties();
        if (!timeline) {
            return sample;
        }

        int64_t posMs = timeline.Position().count() / 10000;
        const int64_t endMs = timeline.EndTime().count() / 10000;
        const auto lastUpdated = timeline.LastUpdatedTime();
        sample.hasLiveTimeline = (lastUpdated.time_since_epoch().count() > 0);
        sample.durationMs = (endMs > 0) ? endMs : 0;

        auto pbInfo = session.GetPlaybackInfo();
        if (pbInfo &&
            pbInfo.PlaybackStatus() ==
                winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing) {
            if (sample.hasLiveTimeline) {
                const auto now = winrt::clock::now();
                if (now > lastUpdated) {
                    const int64_t elapsedMs =
                        std::chrono::duration_cast<std::chrono::milliseconds>(now - lastUpdated).count();
                    double rate = 1.0;
                    if (auto rateRef = pbInfo.PlaybackRate()) {
                        rate = rateRef.Value();
                    }
                    if (rate <= 0.0) {
                        rate = 1.0;
                    }
                    posMs += static_cast<int64_t>(static_cast<double>(elapsedMs) * rate);
                }
            }
        }

        if (posMs < 0) {
            posMs = 0;
        }
        if (endMs > 0 && posMs > endMs) {
            posMs = endMs;
        }
        sample.positionMs = posMs;
        return sample;
    } catch (...) {
        return SmtcPositionSample{};
    }
}

void SmtcController::DispatchCommand(MediaCommand cmd) {
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session{nullptr};
    if (m_sessionSupplier) {
        try {
            session = m_sessionSupplier();
        } catch (...) {
            session = nullptr;
        }
    }

    if (!session) {
        TriggerFallback(cmd);
        return;
    }

    ExecuteCommandAsync(cmd, session);
}

winrt::fire_and_forget SmtcController::ExecuteCommandAsync(
    MediaCommand cmd,
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session) {
    bool ok = false;
    try {
        switch (cmd) {
        case MediaCommand::TogglePlayPause:
            ok = co_await session.TryTogglePlayPauseAsync();
            break;
        case MediaCommand::NextTrack:
            ok = co_await session.TrySkipNextAsync();
            break;
        case MediaCommand::PreviousTrack:
            ok = co_await session.TrySkipPreviousAsync();
            break;
        case MediaCommand::Play:
            ok = co_await session.TryPlayAsync();
            break;
        case MediaCommand::Pause:
            ok = co_await session.TryPauseAsync();
            break;
        }
    } catch (...) {
        ok = false;
    }

    if (!ok) {
        TriggerFallback(cmd);
    } else {
        m_lastUsedFallback = false;
    }

    co_return;
}

winrt::fire_and_forget SmtcController::ExecutePulsePlayPauseAsync(
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session,
    int delayMs) {
    struct PulseWaitState {
        std::mutex mtx;
        std::condition_variable cv;
        bool pausedReady = false;
    };

    winrt::event_token pbToken{};
    try {
        co_await winrt::resume_background();

        using PlaybackStatus = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;
        auto pbInfo = session.GetPlaybackInfo();
        if (!pbInfo || pbInfo.PlaybackStatus() != PlaybackStatus::Playing) {
            m_isPulsing.store(false);
            co_return;
        }

        // Wait for the player to actually transition to Paused (with IsPlayEnabled=true) before
        // sending Play; Spotify Desktop keeps IsPlayEnabled=false while Playing, so calling
        // TryPlayAsync() too early after a fixed delay silently drops the Play command.
        auto waitState = std::make_shared<PulseWaitState>();
        pbToken = session.PlaybackInfoChanged(
            [waitState](winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession const& s,
                        winrt::Windows::Media::Control::PlaybackInfoChangedEventArgs const&) {
                try {
                    auto info = s.GetPlaybackInfo();
                    if (info && (info.PlaybackStatus() == PlaybackStatus::Paused || info.Controls().IsPlayEnabled())) {
                        std::lock_guard lock(waitState->mtx);
                        waitState->pausedReady = true;
                        waitState->cv.notify_all();
                    }
                } catch (...) {}
            });

        const bool pauseSent = co_await session.TryPauseAsync();
        if (pauseSent) {
            bool pausedObserved = false;
            {
                std::unique_lock lock(waitState->mtx);
                pausedObserved = waitState->cv.wait_for(
                    lock, std::chrono::milliseconds(1500),
                    [&waitState] { return waitState->pausedReady; });
            }

            if (pbToken) {
                try { session.PlaybackInfoChanged(pbToken); } catch (...) {}
                pbToken = {};
            }

            if (delayMs > 0 && pausedObserved) {
                co_await winrt::resume_after(std::chrono::milliseconds(delayMs));
            }

            // Resume playback and verify transition back to Playing (retry up to 3 times if
            // Controls.IsPlayEnabled lags slightly behind the Paused status update).
            for (int attempt = 0; attempt < 3; ++attempt) {
                auto curInfo = session.GetPlaybackInfo();
                if (!curInfo || curInfo.PlaybackStatus() == PlaybackStatus::Playing) {
                    break;
                }

                bool resumed = false;
                auto controls = curInfo.Controls();
                if (controls && controls.IsPlayEnabled()) {
                    resumed = co_await session.TryPlayAsync();
                } else if (controls && controls.IsPlayPauseToggleEnabled() &&
                           curInfo.PlaybackStatus() == PlaybackStatus::Paused) {
                    resumed = co_await session.TryTogglePlayPauseAsync();
                }

                if (resumed) {
                    co_await winrt::resume_after(std::chrono::milliseconds(120));
                    auto afterInfo = session.GetPlaybackInfo();
                    if (!afterInfo || afterInfo.PlaybackStatus() == PlaybackStatus::Playing) {
                        break;
                    }
                } else {
                    co_await winrt::resume_after(std::chrono::milliseconds(80));
                }
            }
        }
    } catch (...) {
        // Suppress WinRT RPC errors on transient session disconnects
    }

    if (pbToken) {
        try { session.PlaybackInfoChanged(pbToken); } catch (...) {}
    }

    m_isPulsing.store(false);
    co_return;
}

void SmtcController::TriggerFallback(MediaCommand cmd) {
    int appCmd = 0;
    switch (cmd) {
    case MediaCommand::TogglePlayPause:
        appCmd = APPCOMMAND_MEDIA_PLAY_PAUSE;
        break;
    case MediaCommand::NextTrack:
        appCmd = APPCOMMAND_MEDIA_NEXTTRACK;
        break;
    case MediaCommand::PreviousTrack:
        appCmd = APPCOMMAND_MEDIA_PREVIOUSTRACK;
        break;
    case MediaCommand::Play:
        appCmd = APPCOMMAND_MEDIA_PLAY;
        break;
    case MediaCommand::Pause:
        appCmd = APPCOMMAND_MEDIA_PAUSE;
        break;
    }

    m_lastUsedFallback = true;
    m_lastFallbackAppCommand = appCmd;

    if (m_fallbackHandler) {
        m_fallbackHandler(appCmd);
    } else {
        SendAppCommandFallback(appCmd);
    }
}

bool SmtcController::SendAppCommandFallback(int appCommand) {
    HWND target = ::GetForegroundWindow();
    if (!target) {
        target = ::GetDesktopWindow();
    }
    if (target) {
        LPARAM cmdLParam = MAKELPARAM(0, FAPPCOMMAND_KEY | appCommand);
        ::PostMessageW(target, WM_APPCOMMAND, reinterpret_cast<WPARAM>(target), cmdLParam);
    }

    WORD vk = 0;
    if (appCommand == APPCOMMAND_MEDIA_PLAY_PAUSE || appCommand == APPCOMMAND_MEDIA_PLAY || appCommand == APPCOMMAND_MEDIA_PAUSE) {
        vk = VK_MEDIA_PLAY_PAUSE;
    } else if (appCommand == APPCOMMAND_MEDIA_NEXTTRACK) {
        vk = VK_MEDIA_NEXT_TRACK;
    } else if (appCommand == APPCOMMAND_MEDIA_PREVIOUSTRACK) {
        vk = VK_MEDIA_PREV_TRACK;
    }

    if (vk != 0) {
        INPUT inputs[2] = {};
        inputs[0].type = INPUT_KEYBOARD;
        inputs[0].ki.wVk = vk;
        inputs[1].type = INPUT_KEYBOARD;
        inputs[1].ki.wVk = vk;
        inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
        ::SendInput(2, inputs, sizeof(INPUT));
    }
    return true;
}

} // namespace spotcloud::smtc
