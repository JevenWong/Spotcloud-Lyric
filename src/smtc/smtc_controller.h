#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>

namespace spotcloud::smtc {

class SmtcListener;

enum class MediaCommand {
    TogglePlayPause,
    NextTrack,
    PreviousTrack,
    Play,
    Pause
};

struct SmtcPositionSample {
    int64_t positionMs = 0;
    int64_t durationMs = 0;
    bool hasLiveTimeline = false; // True when provider populates LastUpdatedTime
};

// Abstract media playback control interface
class ISmtcController {
public:
    virtual ~ISmtcController() = default;
    virtual void TogglePlayPause() = 0;
    virtual void NextTrack() = 0;
    virtual void PreviousTrack() = 0;
    virtual void Play() = 0;
    virtual void Pause() = 0;
};

using SessionSupplier = std::function<winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession()>;
using FallbackHandler = std::function<void(int appCommand)>;

class SmtcController : public ISmtcController {
public:
    SmtcController();
    explicit SmtcController(SmtcListener* listener);
    explicit SmtcController(SessionSupplier sessionSupplier);
    ~SmtcController() override = default;

    // ISmtcController overrides (all non-blocking)
    void TogglePlayPause() override;
    void NextTrack() override;
    void PreviousTrack() override;
    void Play() override;
    void Pause() override;

    // Sends a brief Pause -> Play pulse if currently Playing to nudge stuck SMTC providers
    void PulsePlayPause(int delayMs = 60);

    // Estimates the active session's live playback position in milliseconds using SMTC timeline
    // properties and extrapolates elapsed time from LastUpdatedTime while Playing.
    [[nodiscard]] int64_t GetCurrentPositionMs() const;
    [[nodiscard]] SmtcPositionSample GetPositionSample() const;

    // Attach active listener or session supplier
    void SetListener(SmtcListener* listener);
    void SetSessionSupplier(SessionSupplier supplier);

    // Testing and fallback instrumentation
    void SetFallbackHandler(FallbackHandler handler);
    [[nodiscard]] bool LastCommandUsedFallback() const noexcept { return m_lastUsedFallback.load(); }
    [[nodiscard]] int GetLastFallbackAppCommand() const noexcept { return m_lastFallbackAppCommand.load(); }

    // Execute standard Win32 APPCOMMAND and keybd simulation fallback
    static bool SendAppCommandFallback(int appCommand);

private:
    void DispatchCommand(MediaCommand cmd);
    winrt::fire_and_forget ExecuteCommandAsync(
        MediaCommand cmd,
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session);
    winrt::fire_and_forget ExecutePulsePlayPauseAsync(
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session,
        int delayMs);

    void TriggerFallback(MediaCommand cmd);

private:
    SessionSupplier m_sessionSupplier;
    FallbackHandler m_fallbackHandler;
    std::atomic<bool> m_lastUsedFallback{false};
    std::atomic<int> m_lastFallbackAppCommand{0};
    std::atomic<bool> m_isPulsing{false};
};

} // namespace spotcloud::smtc
