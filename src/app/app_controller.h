#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>

#include "app/app_state.h"
#include "app/async_tasks.h"
#include "app/cover_appearance.h"
#include "app/input_handler.h"
#include "app/lyric_sync.h"
#include "render/d2d_renderer.h"
#include "render/ui_components.h"
#include "smtc/smtc_controller.h"
#include "smtc/smtc_listener.h"
#include "window/window.h"

namespace spotcloud::app {

class AppController {
public:
    AppController();
    ~AppController();

    // Initializes window, Direct2D, SMTC, NetEase, and loads configuration
    bool Initialize(HINSTANCE hInstance, int nCmdShow);

    // Runs main Win32 message loop
    int Run();

    // Gracefully destroys window and requests exit
    void Exit();

private:
    void SetupWindowCallbacks();

    // Message handler routed from NativeWindow
    LRESULT OnWindowMessage(UINT uMsg, WPARAM wParam, LPARAM lParam);

    // WM_DPICHANGED: syncs renderer DPI and render context, then re-layouts and re-renders
    void OnDpiChanged(UINT dpi, float dpiScale, const RECT* suggestedRect);

    // Custom events
    void OnSmtcUpdate(std::unique_ptr<spotcloud::smtc::TrackInfo> track);
    void OnNetEaseUpdate(std::unique_ptr<NetEaseAsyncPayload> payload);
    void OnLyricsLoaded(std::unique_ptr<LyricsAsyncPayload> payload);

    // Rebuilds m_renderCtx if D2DRenderer recreated its target after D2DERR_RECREATE_TARGET
    void SyncRenderContextAfterTargetChange();

    // Tray-triggered track/cover refresh: requeries SMTC first, falls back to Pause->Play pulse
    void StartTrackRefresh();

    // Carousel Navigation
    void NextComment();
    void PrevComment();

    // (Re)arms the capsule carousel for the comment currently shown: the dwell time scales with
    // that comment's character count and is clamped to kCarouselMinDwellMs..kCarouselMaxDwellMs.
    // Schedules a single wake-up, so an idle widget consumes no timer ticks.
    void RestartCarouselDwell();

    // Render & Sync
    void RenderAndPresent();
    void UpdateLayoutGeometry();
    void SyncWindowHeight();

private:
    AppState m_state;

    spotcloud::window::NativeWindow m_window;
    spotcloud::render::D2DRenderer m_renderer;
    spotcloud::render::D2DRenderContext m_renderCtx;
    bool m_renderCtxValid = false;
    uint64_t m_renderTargetGeneration = 0;
    HICON m_trayIcon = nullptr;

    spotcloud::smtc::SmtcListener m_smtcListener;
    spotcloud::smtc::SmtcController m_smtcController;
    AsyncTaskDispatcher m_asyncTasks;
    LyricSyncController m_lyricSync;
    CoverAppearanceManager m_coverAppearance;
    InputHandler m_inputHandler;

    UINT_PTR m_carouselTimerId = 0;
    UINT_PTR m_refreshTimerId = 0;
    UINT_PTR m_marqueeTimerId = 0;
    UINT_PTR m_capsuleClickTimerId = 0;
    std::chrono::steady_clock::time_point m_marqueeStartTime;
    uint64_t m_smtcVisualRevision = 0;
    uint64_t m_refreshBaselineRevision = 0;
    std::atomic<bool> m_isExiting{false};

    // Optimal cover decode size computed once at startup based on screen DPI scale and 2x supersampling
    uint32_t m_coverDecodeSize = 112;
};

} // namespace spotcloud::app
