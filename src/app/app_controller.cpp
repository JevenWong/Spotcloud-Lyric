#include "app/app_controller.h"

#include "render/animation.h"
#include "render/ui_geometry.h"
#include "utils/string_utils.h"
#include "resource.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace spotcloud::app {

// Win32 timer id for the capsule carousel dwell (one-shot: re-armed for every comment).
constexpr UINT_PTR kCarouselTimerId = 1001;
// One-shot timer id waiting for ForceRequeryActiveSession before falling back to Pause/Play pulse.
constexpr UINT_PTR kRefreshFallbackTimerId = 1002;
constexpr UINT kRefreshFallbackDelayMs = 200;
constexpr int kRefreshPulsePauseMs = 60;
// Periodic timer id for horizontal marquee text scrolling (30 FPS)
constexpr UINT_PTR kMarqueeTimerId = 1003;
constexpr UINT kMarqueeIntervalMs = 30;
// One-shot timer id deferring collapsed-capsule single-click navigation until the
// double-click window expires so a double-click enters sub-comments without flipping first.
constexpr UINT_PTR kCapsuleClickTimerId = 1005;

static_assert(spotcloud::render::kTransparencyLevelCount == spotcloud::window::kTrayTransparencyLevels,
              "tray submenu entries must match the panel-opacity table");

// Panel colours and opacities live in render/ui_components.h (kPanelBaseColor / kLikeColor /
// kPanelOpacityByLevel); the tray preset only selects the panel-opacity entry.

namespace {

void StopTimer(HWND hwnd, UINT_PTR& timerId) noexcept {
    if (timerId != 0) {
        if (hwnd) {
            ::KillTimer(hwnd, timerId);
        }
        timerId = 0;
    }
}

} // namespace

AppController::AppController()
    : m_inputHandler(InputHandler::Host{
          m_state,
          m_window,
          m_renderCtx,
          m_smtcController,
          m_asyncTasks,
          [this]() { RenderAndPresent(); },
          [this]() { UpdateLayoutGeometry(); },
          [this]() { SyncWindowHeight(); },
          [this]() { NextComment(); },
          [this]() { PrevComment(); },
          [this]() { RestartCarouselDwell(); },
          [this]() { StopTimer(m_window.GetHwnd(), m_carouselTimerId); },
          [this]() { m_marqueeStartTime = std::chrono::steady_clock::now(); },
          [this]() {
              HWND hwnd = m_window.GetHwnd();
              if (hwnd && ::IsWindow(hwnd)) {
                  const UINT delayMs = std::max<UINT>(::GetDoubleClickTime(), 1u);
                  m_capsuleClickTimerId = ::SetTimer(hwnd, kCapsuleClickTimerId, delayMs, nullptr);
              }
          },
          [this]() { StopTimer(m_window.GetHwnd(), m_capsuleClickTimerId); },
      }) {}

AppController::~AppController() {
    Exit();
}

bool AppController::Initialize(HINSTANCE hInstance, int nCmdShow) {
    (void)hInstance;
    (void)nCmdShow;

    // 1. Load persisted configuration
    m_state.settings = spotcloud::config::LoadConfig();
    // Clamp persisted values (hand-edited or stale configs) so the tray check mark and the panel
    // opacity agree.
    if (m_state.settings.transparencyLevel < 0 ||
        m_state.settings.transparencyLevel >= spotcloud::window::kTrayTransparencyLevels) {
        m_state.settings.transparencyLevel = spotcloud::render::kDefaultTransparencyLevel;
    }
    if (m_state.settings.colorScheme < 0 ||
        m_state.settings.colorScheme >= spotcloud::window::kTrayColorSchemeCount) {
        m_state.settings.colorScheme = 0;
    }

    // 2. Compute screen placement
    int screenW = ::GetSystemMetrics(SM_CXSCREEN);
    int defaultX = (screenW - spotcloud::render::kWindowWidth) / 2;
    int defaultY = 40;
    int x = (m_state.settings.geometry.x >= 0) ? m_state.settings.geometry.x : defaultX;
    int y = (m_state.settings.geometry.y >= 0) ? m_state.settings.geometry.y : defaultY;

    // 3. Create Win32 Native Layered Window
    spotcloud::window::NativeWindow::WindowConfig winConfig;
    winConfig.x = x;
    winConfig.y = y;
    winConfig.width = spotcloud::render::kWindowWidth;
    winConfig.height = spotcloud::render::kCollapsedHeightDefault;
    winConfig.isLocked = m_state.settings.isPinned;
    winConfig.isClickThrough = m_state.settings.clickThrough;
    winConfig.isExpanded = false;
    winConfig.viewMode = spotcloud::window::ViewMode::CollapsedCapsule;

    if (!m_window.Create(winConfig)) {
        ::OutputDebugStringA("spotcloud-lyric: Failed to create NativeWindow\n");
        return false;
    }

    SetupWindowCallbacks();

    // 4. Initialize D2D Renderer & D2DRenderContext
    if (!m_renderer.Initialize(spotcloud::render::kMaxRenderWidth, spotcloud::render::kMaxRenderHeight)) {
        ::OutputDebugStringA("spotcloud-lyric: Failed to initialize D2DRenderer\n");
        return false;
    }

    if (!spotcloud::render::CreateD2DRenderContext(
            m_renderer.GetRenderTarget(),
            m_renderer.GetFactory(),
            m_renderer.GetRoundStrokeStyle(),
            m_renderer.GetFontManager(),
            m_renderCtx)) {
        ::OutputDebugStringA("spotcloud-lyric: Failed to create D2DRenderContext\n");
        return false;
    }
    m_renderCtxValid = true;
    m_renderTargetGeneration = m_renderer.GetTargetGeneration();

    // Sync render context with the window's monitor DPI so text/icons render at native
    // pixel density without a second scaling pass (BeginDraw uses identity transform).
    const float dpiScale = (m_window.GetDpiScale() > 0.0f) ? m_window.GetDpiScale() : 1.0f;
    m_renderCtx.dpiScale = dpiScale;

    // Compute optimal cover decode size once at startup based on screen DPI scale and 2x supersampling
    m_coverDecodeSize = static_cast<uint32_t>(std::clamp(
        static_cast<int>(std::round(spotcloud::render::kCoverSize * dpiScale * 2.0f)),
        112,
        512
    ));

    // Text alignment baseline stays None (original float-coordinate drawing).
    // Optional test switch before launch: SPOTCLOUD_TEXT_SNAP=0 none, 1 dip-grid, 2 physical-pixel.
    {
        wchar_t snapBuf[8] = {};
        if (::GetEnvironmentVariableW(L"SPOTCLOUD_TEXT_SNAP", snapBuf, 8) > 0) {
            int snapVal = ::_wtoi(snapBuf);
            if (snapVal >= 0 && snapVal <= 2) {
                m_renderCtx.textSnapMode = static_cast<spotcloud::render::TextSnapMode>(snapVal);
            }
        }
    }

    // 5. Initialize Shell Tray
    HICON hTrayIcon = static_cast<HICON>(::LoadImageW(
        ::GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(IDI_APP_ICON),
        IMAGE_ICON,
        ::GetSystemMetrics(SM_CXSMICON),
        ::GetSystemMetrics(SM_CYSMICON),
        LR_DEFAULTCOLOR
    ));
    if (!hTrayIcon) {
        hTrayIcon = static_cast<HICON>(::LoadImageW(
            nullptr,
            L"resources\\app.ico",
            IMAGE_ICON,
            ::GetSystemMetrics(SM_CXSMICON),
            ::GetSystemMetrics(SM_CYSMICON),
            LR_LOADFROMFILE | LR_DEFAULTCOLOR
        ));
    }
    m_trayIcon = hTrayIcon;
    m_window.InitTray(hTrayIcon, spotcloud::window::DEFAULT_TRAY_TOOLTIP);

    // 6. Setup SMTC Listener and Controller
    m_smtcListener.SetMusicOnly(m_state.settings.musicOnlyFilter);
    m_smtcListener.SetTargetHwnd(m_window.GetHwnd());
    m_smtcController.SetListener(&m_smtcListener);
    m_smtcListener.Start();

    // 7. Initial State Setup
    m_state.render.windowWidth = spotcloud::render::kWindowWidth;
    m_state.render.windowHeight = spotcloud::render::kCollapsedHeightDefault;
    m_state.render.isLocked = m_state.settings.isPinned;
    m_state.render.glassBlurEnabled = m_window.IsBlurSupported();
    m_state.render.transparencyLevel = m_state.settings.transparencyLevel;
    m_window.SetTransparencyLevel(m_state.settings.transparencyLevel);
    m_state.render.colorScheme = (m_state.settings.colorScheme == 1)
        ? spotcloud::render::ColorScheme::Colorful
        : spotcloud::render::ColorScheme::Regular;
    m_window.SetColorScheme(m_state.settings.colorScheme);
    m_state.render.isExpanded = false;
    m_state.render.viewMode = spotcloud::window::ViewMode::CollapsedCapsule;
    m_state.render.expandedPanelHeight = (m_state.settings.geometry.expandedHeight > 0)
        ? std::clamp(m_state.settings.geometry.expandedHeight, spotcloud::render::kExpandedHeightMin, spotcloud::render::kExpandedHeightMax)
        : spotcloud::render::kExpandedHeightDefault;

    SyncWindowHeight();
    UpdateLayoutGeometry();
    RenderAndPresent();

    // 8. Show Window
    m_window.Show(true);

    // 9. Arm the capsule carousel (no-op until the first comments arrive)
    RestartCarouselDwell();

    return true;
}

void AppController::SetupWindowCallbacks() {
    m_window.SetPaintCallback([this](HWND) {
        RenderAndPresent();
    });

    m_window.SetLockStateChangedCallback([this](bool isLocked) {
        m_state.render.isLocked = isLocked;
        m_state.settings.isPinned = isLocked;
        spotcloud::config::SaveConfig(m_state.settings);
        UpdateLayoutGeometry();
        RenderAndPresent();
    });

    m_window.SetResizeCallback([this](int width, int height) {
        m_state.render.windowWidth = width;
        int clampedH = height;
        if (m_state.render.isExpanded) {
            clampedH = std::clamp(height, spotcloud::render::kExpandedHeightMin, spotcloud::render::kExpandedHeightMax);
            m_state.render.expandedPanelHeight = clampedH;
        }
        m_state.render.windowHeight = clampedH;
        UpdateLayoutGeometry();
        RenderAndPresent();
    });

    m_window.SetExitSizeMoveCallback([this](int width, int height) {
        (void)width;
        if (m_state.render.isExpanded) {
            int clampedH = std::clamp(height, spotcloud::render::kExpandedHeightMin, spotcloud::render::kExpandedHeightMax);
            m_state.settings.geometry.expandedHeight = clampedH;
            spotcloud::config::SaveConfig(m_state.settings);
        }
    });

    m_window.SetCustomMessageCallback([this](UINT uMsg, WPARAM wParam, LPARAM lParam) -> LRESULT {
        return OnWindowMessage(uMsg, wParam, lParam);
    });

    // Suggested RECT is applied by NativeWindow::HandleMessage before this callback fires;
    // here we only sync renderer DPI / layout DIP sizes and re-render at the new density.
    m_window.SetDpiChangedCallback([this](UINT dpi, float dpiScale, const RECT* suggestedRect) {
        OnDpiChanged(dpi, dpiScale, suggestedRect);
    });
}

LRESULT AppController::OnWindowMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case spotcloud::window::WM_APP_SMTC_UPDATE: {
        std::unique_ptr<spotcloud::smtc::TrackInfo> track(reinterpret_cast<spotcloud::smtc::TrackInfo*>(wParam));
        if (track) {
            OnSmtcUpdate(std::move(track));
        }
        return 0;
    }
    case spotcloud::window::WM_APP_NETEASE_UPDATE: {
        std::unique_ptr<NetEaseAsyncPayload> payload(reinterpret_cast<NetEaseAsyncPayload*>(wParam));
        if (payload) {
            OnNetEaseUpdate(std::move(payload));
        }
        return 0;
    }
    case spotcloud::window::WM_APP_TRIGGER_REFETCH: {
        if (!m_state.render.track.title.empty()) {
            const bool canFetch = !m_state.render.track.artist.empty() && !m_state.render.track.isVideo;
            m_lyricSync.ResetLyricsState(
                m_state.render,
                canFetch
                    ? spotcloud::render::RenderState::LyricLoadState::Loading
                    : spotcloud::render::RenderState::LyricLoadState::Unavailable,
                m_window.GetHwnd());
            m_state.render.isLoading = true;
            RenderAndPresent();
            if (canFetch) {
                m_asyncTasks.StartSearchAndMatch(
                    m_window.GetHwnd(),
                    m_state.currentTrackKey,
                    m_state.render.track.title,
                    m_state.render.track.artist,
                    m_state.render.track.album,
                    m_state.render.track.durationMs
                );
            }
        }
        return 0;
    }
    case spotcloud::window::WM_APP_SET_TRANSPARENCY: {
        // lParam carries the preset index (0..3) routed from the tray submenu.
        int level = static_cast<int>(lParam);
        if (level < 0 || level >= spotcloud::window::kTrayTransparencyLevels) {
            break; // Ignore out-of-range indices
        }
        m_state.settings.transparencyLevel = level;
        m_state.render.transparencyLevel = level;
        m_window.SetTransparencyLevel(level);
        spotcloud::config::SaveConfig(m_state.settings); // Persist for the next launch
        RenderAndPresent();                              // Takes effect on the next frame
        return 0;
    }
    case spotcloud::window::WM_APP_SET_COLOR_SCHEME: {
        // lParam: 0 = 常规, 1 = 多彩.
        const int scheme = static_cast<int>(lParam);
        if (scheme < 0 || scheme >= spotcloud::window::kTrayColorSchemeCount) {
            break; // Ignore out-of-range indices
        }
        const auto requested = (scheme == 1)
            ? spotcloud::render::ColorScheme::Colorful
            : spotcloud::render::ColorScheme::Regular;
        if (m_state.render.colorScheme == requested) {
            return 0;
        }
        m_state.render.colorScheme = requested;
        m_state.settings.colorScheme = scheme;
        m_coverAppearance.InvalidatePendingPalette(); // Drop any generation still running for the previous choice
        m_window.SetColorScheme(scheme);
        if (requested == spotcloud::render::ColorScheme::Colorful) {
            m_coverAppearance.EnsureCoverPaletteForColorful(m_renderer, m_state.render);
        }
        m_coverAppearance.RefreshColorSchemeColors(
            m_state.render, m_state.currentTrackKey, m_window.GetHwnd(), m_asyncTasks);
        spotcloud::config::SaveConfig(m_state.settings); // Persist for the next launch
        RenderAndPresent();
        return 0;
    }
    case spotcloud::window::WM_APP_COLOR_PALETTE: {
        std::unique_ptr<ColorfulPalettePayload> payload(
            reinterpret_cast<ColorfulPalettePayload*>(wParam));
        if (payload && m_coverAppearance.HandleColorfulPalette(
                std::move(payload), m_state.render, m_state.currentTrackKey)) {
            RenderAndPresent();
        }
        return 0;
    }
    case spotcloud::window::WM_APP_REFRESH_TRACK: {
        StartTrackRefresh();
        return 0;
    }
    case spotcloud::window::WM_APP_LYRICS_LOADED: {
        std::unique_ptr<LyricsAsyncPayload> payload(
            reinterpret_cast<LyricsAsyncPayload*>(wParam));
        if (payload) {
            OnLyricsLoaded(std::move(payload));
        }
        return 0;
    }
    case spotcloud::window::WM_APP_SMTC_TIMELINE: {
        bool changed = false;
        m_lyricSync.UpdateCurrentLyricLine(m_state.render, m_smtcController, changed);
        if (changed) {
            RenderAndPresent();
        }
        return 0;
    }
    case spotcloud::window::WM_APP_SET_CLICK_THROUGH: {
        const bool enabled = (lParam != 0);
        m_window.SetClickThrough(enabled);
        m_state.settings.clickThrough = enabled;
        spotcloud::config::SaveConfig(m_state.settings);
        if (enabled && (m_state.render.mousePos.x != -1 || m_state.render.mousePos.y != -1)) {
            m_state.render.mousePos = { -1, -1 };
            RenderAndPresent();
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        // lParam is physical client pixels; hit rects are DIP — convert before comparing
        POINT pt = m_inputHandler.ClientPointToDip({ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) });
        m_inputHandler.HandleLeftButtonDown(pt);
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        POINT pt = m_inputHandler.ClientPointToDip({ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) });
        m_inputHandler.HandleDoubleClick(pt);
        return 0;
    }
    case WM_NCLBUTTONDBLCLK: {
        POINT ptScreen = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        POINT ptClient = ptScreen;
        ::ScreenToClient(m_window.GetHwnd(), &ptClient);
        POINT pt = m_inputHandler.ClientPointToDip(ptClient);
        m_inputHandler.HandleDoubleClick(pt);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        short delta = GET_WHEEL_DELTA_WPARAM(wParam);
        m_inputHandler.HandleMouseWheel(delta);
        return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, m_window.GetHwnd(), 0 };
        ::TrackMouseEvent(&tme);
        POINT pt = m_inputHandler.ClientPointToDip({ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) });
        m_inputHandler.HandleMouseMove(pt);
        return 0;
    }
    case WM_MOUSELEAVE: {
        m_state.render.mousePos = { -1, -1 };
        RenderAndPresent();
        return 0;
    }
    case WM_TIMER: {
        if (wParam == kCarouselTimerId) {
            // One-shot: the next comment arms its own wake-up from within NextComment().
            StopTimer(m_window.GetHwnd(), m_carouselTimerId);
            NextComment();
            return 0;
        }
        if (wParam == kRefreshFallbackTimerId) {
            StopTimer(m_window.GetHwnd(), m_refreshTimerId);
            // If SMTC requery still returned the exact same track & cover, nudge the player.
            if (m_smtcVisualRevision == m_refreshBaselineRevision) {
                m_smtcController.PulsePlayPause(kRefreshPulsePauseMs);
            }
            return 0;
        }
        if (wParam == kMarqueeTimerId) {
            RenderAndPresent();
            return 0;
        }
        if (wParam == kCapsuleClickTimerId) {
            StopTimer(m_window.GetHwnd(), m_capsuleClickTimerId);
            m_inputHandler.FlushPendingCapsuleClick();
            return 0;
        }
        if (wParam == LyricSyncController::kLyricTimerId) {
            bool changed = false;
            m_lyricSync.UpdateCurrentLyricLine(m_state.render, m_smtcController, changed);
            if (changed) {
                RenderAndPresent();
            }
            return 0;
        }
        return 0;
    }
    }
    return ::DefWindowProcW(m_window.GetHwnd(), uMsg, wParam, lParam);
}

void AppController::OnDpiChanged(UINT dpi, float dpiScale, const RECT* suggestedRect) {
    (void)dpi;
    (void)suggestedRect; // already applied to the HWND by NativeWindow via SetWindowPos

    // Keep render context in sync; BeginDraw derives target DPI from this scale each frame,
    // so text and vector icons rasterize at native pixel density (no double scaling).
    m_renderCtx.dpiScale = dpiScale;
    UpdateLayoutGeometry();
    RenderAndPresent();
}

void AppController::OnSmtcUpdate(std::unique_ptr<spotcloud::smtc::TrackInfo> track) {
    if (!track) return;

    // Convert song title, artist, and album from Traditional Chinese to Simplified Chinese
    track->title = spotcloud::utils::ToSimplifiedChinese(track->title);
    track->artist = spotcloud::utils::ToSimplifiedChinese(track->artist);
    track->album = spotcloud::utils::ToSimplifiedChinese(track->album);

    std::wstring key = track->title + L" - " + track->artist;
    bool isSameSong = (!m_state.currentTrackKey.empty() && m_state.currentTrackKey == key);
    const bool hasRealSmtcCover = !m_coverAppearance.IsPlaceholderCover(track->thumbnailBytes);

    if (isSameSong) {
        // Status / position update with zero network traffic; hot-swap cover only when SMTC
        // provides real non-placeholder album art that differs from the currently displayed cover.
        m_state.render.track = *track;
        m_lyricSync.SetFallbackClockPlaying(track->IsPlaying());
        if (m_state.render.currentLyrics.valid) {
            bool changed = false;
            m_lyricSync.UpdateCurrentLyricLine(m_state.render, m_smtcController, changed);
            if (track->IsPlaying()) {
                m_lyricSync.StartTimer(m_window.GetHwnd());
            } else {
                m_lyricSync.StopTimer(m_window.GetHwnd());
            }
        }
        if (hasRealSmtcCover && track->thumbnailBytes != m_coverAppearance.LastCoverBytes()) {
            ++m_smtcVisualRevision;
            StopTimer(m_window.GetHwnd(), m_refreshTimerId);
            m_coverAppearance.InvalidatePendingPalette();
            m_coverAppearance.ApplyCoverBytes(
                track->thumbnailBytes, m_coverDecodeSize, m_renderer, m_renderCtx, m_state.render);
            m_coverAppearance.RefreshColorSchemeColors(
                m_state.render, m_state.currentTrackKey, m_window.GetHwnd(), m_asyncTasks);
        }
        RenderAndPresent();
        return;
    }

    ++m_smtcVisualRevision;
    StopTimer(m_window.GetHwnd(), m_refreshTimerId);
    const bool canFetchComments = !track->title.empty() && !track->artist.empty() && !track->isVideo;
    // Start in lyric layout immediately whenever a track can be queried so the header never jumps
    // mid-song; OnNetEaseUpdate / OnLyricsLoaded switches back to Unavailable if no lyrics exist.
    m_lyricSync.ResetLyricsState(
        m_state.render,
        canFetchComments
            ? spotcloud::render::RenderState::LyricLoadState::Loading
            : spotcloud::render::RenderState::LyricLoadState::Unavailable,
        m_window.GetHwnd());
    m_lyricSync.ResetFallbackClock(std::max<int64_t>(0, track->positionMs), track->IsPlaying());

    // New song detected
    m_state.currentTrackKey = key;
    m_coverAppearance.InvalidatePendingPalette(); // A pending colorD result belongs to the previous track
    m_coverAppearance.ClearLastCoverBytes();
    m_state.render.track = *track;
    m_state.render.titleColor = kDefaultTitleColor;
    m_state.render.accentColor = kDefaultAccentColor;
    m_state.render.coverPaletteValid = false;
    m_state.render.panelColor = spotcloud::render::kPanelBaseColor;
    m_state.render.commentColor = kDefaultCommentColor;
    m_state.render.isLoading = canFetchComments;
    m_state.render.activeCommentIndex = 0;
    m_state.render.scrollOffsetHot = 0.0f;
    m_state.render.scrollOffsetLatest = 0.0f;
    m_state.render.hotComments.clear();
    m_state.render.allComments.clear();
    m_state.render.totalComments = 0;
    m_state.render.hotCommentsHasMore = true;
    m_state.render.allCommentsHasMore = true;
    m_state.render.loadingMoreComments = false;
    m_state.render.candidates.clear();
    m_state.render.matchedSong.reset();
    ResetSubCommentsState(m_state.render);
    m_state.render.isCandidateModalOpen = false;
    m_marqueeStartTime = std::chrono::steady_clock::now();
    m_inputHandler.CancelPendingCapsuleClick();
    StopTimer(m_window.GetHwnd(), m_carouselTimerId); // No comments loaded yet for the new track

    // Decode direct SMTC thumbnail bytes only if it is real artwork (not Spotify placeholder logo)
    m_coverAppearance.ApplyCoverBytes(
        hasRealSmtcCover ? track->thumbnailBytes : std::vector<uint8_t>{},
        m_coverDecodeSize, m_renderer, m_renderCtx, m_state.render);

    m_coverAppearance.RefreshColorSchemeColors(
        m_state.render, m_state.currentTrackKey, m_window.GetHwnd(), m_asyncTasks);
    SyncWindowHeight();
    RenderAndPresent();

    // Trigger async search on NetEase only when title & artist are present and media is not video
    if (canFetchComments) {
        m_asyncTasks.StartSearchAndMatch(
            m_window.GetHwnd(),
            m_state.currentTrackKey,
            track->title,
            track->artist,
            track->album,
            track->durationMs);
    }
}

void AppController::SyncRenderContextAfterTargetChange() {
    const uint64_t currentGen = m_renderer.GetTargetGeneration();
    if (currentGen == m_renderTargetGeneration) {
        return;
    }
    m_renderTargetGeneration = currentGen;

    const auto prevSnapMode = m_renderCtx.textSnapMode;
    const float prevDpiScale = m_renderCtx.dpiScale;
    spotcloud::render::ReleaseD2DRenderContext(m_renderCtx);
    m_renderCtxValid = spotcloud::render::CreateD2DRenderContext(
        m_renderer.GetRenderTarget(),
        m_renderer.GetFactory(),
        m_renderer.GetRoundStrokeStyle(),
        m_renderer.GetFontManager(),
        m_renderCtx);
    if (m_renderCtxValid) {
        m_renderCtx.textSnapMode = prevSnapMode;
        m_renderCtx.dpiScale = prevDpiScale;
        if (!m_coverAppearance.LastCoverBytes().empty()) {
            m_coverAppearance.ApplyCoverBytes(
                m_coverAppearance.LastCoverBytes(),
                m_coverDecodeSize, m_renderer, m_renderCtx, m_state.render);
        }
    }
}

void AppController::StartTrackRefresh() {
    HWND hwnd = m_window.GetHwnd();
    StopTimer(hwnd, m_refreshTimerId);
    m_refreshBaselineRevision = m_smtcVisualRevision;
    m_smtcListener.ForceRequeryActiveSession();

    if (hwnd && ::IsWindow(hwnd)) {
        m_refreshTimerId = ::SetTimer(hwnd, kRefreshFallbackTimerId, kRefreshFallbackDelayMs, nullptr);
    }
}

void AppController::OnNetEaseUpdate(std::unique_ptr<NetEaseAsyncPayload> payload) {
    if (!payload) return;

    switch (payload->type) {
    case NetEaseMsgType::SearchCompleted:
    case NetEaseMsgType::CommentsLoaded: {
        if (!payload->trackKey.empty() && payload->trackKey != m_state.currentTrackKey) {
            break; // Stale response from an earlier track
        }
        m_state.render.candidates = std::move(payload->candidates);
        m_state.render.candidateScrollOffset = 0.0f;
        m_state.render.matchedSong = std::move(payload->matchedSong);
        m_state.render.hotComments = std::move(payload->hotComments);
        m_state.render.allComments = std::move(payload->latestComments);
        m_state.render.totalComments = (payload->total > 0) ? payload->total : 0;
        m_state.render.scrollOffsetHot = 0.0f;
        m_state.render.scrollOffsetLatest = 0.0f;
        m_state.render.hotCommentsHasMore = (m_state.render.hotComments.size() >= 20);
        m_state.render.allCommentsHasMore = (m_state.render.allComments.size() >= 20);
        m_state.render.isLoading = false;
        m_state.render.loadingMoreComments = false;
        ResetSubCommentsState(m_state.render);
        if (m_state.render.isExpanded) {
            m_window.SetViewMode(spotcloud::window::ViewMode::ExpandedCard);
            m_state.render.viewMode = spotcloud::window::ViewMode::ExpandedCard;
            UpdateLayoutGeometry();
        }

        if (payload->type == NetEaseMsgType::SearchCompleted) {
            if (payload->hasLyricsFetch) {
                const int64_t lyricSongId = m_state.render.matchedSong.has_value()
                    ? m_state.render.matchedSong->id
                    : 0;
                m_lyricSync.ApplyLoadedLyrics(
                    lyricSongId,
                    std::move(payload->lyrics),
                    m_state.render,
                    m_smtcController,
                    m_window.GetHwnd());
            } else if (m_state.render.matchedSong.has_value() && m_state.render.matchedSong->id > 0) {
                if (m_state.render.matchedSong->id != m_lyricSync.CurrentSongId()) {
                    m_lyricSync.SetCurrentSongId(m_state.render.matchedSong->id);
                    m_asyncTasks.StartFetchLyrics(
                        m_window.GetHwnd(),
                        m_state.currentTrackKey,
                        m_lyricSync.CurrentSongId());
                }
            } else {
                m_lyricSync.ResetLyricsState(
                    m_state.render,
                    spotcloud::render::RenderState::LyricLoadState::Unavailable,
                    m_window.GetHwnd());
            }
        }

        if (m_state.render.matchedSong.has_value() &&
            !m_state.render.matchedSong->picUrl.empty() &&
            m_renderCtx.coverBitmap == nullptr) {
            m_asyncTasks.StartFetchCover(
                m_window.GetHwnd(),
                m_state.currentTrackKey,
                m_state.render.matchedSong->picUrl);
        }

        RestartCarouselDwell();
        SyncWindowHeight();
        RenderAndPresent();
        break;
    }
    case NetEaseMsgType::MoreCommentsLoaded: {
        m_state.render.loadingMoreComments = false;
        if (!m_state.render.matchedSong.has_value() || m_state.render.matchedSong->id != payload->songId) {
            break;
        }

        auto& targetList = (payload->targetTab == spotcloud::render::RenderState::CommentTab::Hot)
            ? m_state.render.hotComments
            : m_state.render.allComments;

        size_t addedCount = 0;
        for (auto& item : payload->moreComments) {
            bool exists = false;
            for (const auto& existing : targetList) {
                if (existing.commentId == item.commentId) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                targetList.push_back(std::move(item));
                addedCount++;
            }
        }

        bool hasMore = (payload->moreComments.size() >= 10 && addedCount > 0);
        if (payload->targetTab == spotcloud::render::RenderState::CommentTab::Hot) {
            m_state.render.hotCommentsHasMore = hasMore;
        } else {
            m_state.render.allCommentsHasMore = hasMore;
            m_state.render.totalComments = std::max(m_state.render.totalComments, static_cast<int32_t>(m_state.render.allComments.size()));
            // The "全部评论 (N)" pill resizes with the count; refresh the hit-test layout.
            UpdateLayoutGeometry();
        }

        RenderAndPresent();
        break;
    }
    case NetEaseMsgType::SubCommentsLoaded: {
        // Drop a late first page if the user already opened a different floor thread.
        if (m_state.render.isSubCommentsOpen &&
            m_state.render.activeParentComment.has_value() &&
            payload->parentCommentId != 0 &&
            m_state.render.activeParentComment->commentId != payload->parentCommentId) {
            break;
        }
        m_state.render.subComments = std::move(payload->subComments);
        m_state.render.subCommentsTotal = payload->total;
        m_state.render.subCommentsNextTime = payload->nextTime;
        m_state.render.subCommentsHasMore = payload->hasMore && !m_state.render.subComments.empty();
        m_state.render.loadingSubComments = false;
        m_state.render.loadingMoreSubComments = false;
        RenderAndPresent();
        break;
    }
    case NetEaseMsgType::MoreSubCommentsLoaded: {
        m_state.render.loadingMoreSubComments = false;
        if (!m_state.render.isSubCommentsOpen ||
            !m_state.render.activeParentComment.has_value() ||
            m_state.render.activeParentComment->commentId != payload->parentCommentId) {
            break; // Drawer closed or switched threads while this page was in flight.
        }

        size_t addedCount = 0;
        for (auto& item : payload->moreComments) {
            bool exists = std::any_of(
                m_state.render.subComments.begin(),
                m_state.render.subComments.end(),
                [&item](const spotcloud::netease::CommentItem& existing) {
                    return existing.commentId == item.commentId;
                });
            if (!exists) {
                m_state.render.subComments.push_back(std::move(item));
                ++addedCount;
            }
        }

        m_state.render.subCommentsNextTime = payload->nextTime;
        // Stop paging when the server reports no continuation, or when a page added nothing new
        // (guards against re-requesting the same cursor in a loop).
        m_state.render.subCommentsHasMore = payload->hasMore && addedCount > 0;
        if (m_state.render.subComments.size() > static_cast<size_t>(m_state.render.subCommentsTotal)) {
            m_state.render.subCommentsTotal = static_cast<int32_t>(m_state.render.subComments.size());
        }
        RenderAndPresent();
        break;
    }
    case NetEaseMsgType::CoverLoaded: {
        // Guard 1: drop stale downloads from a superseded song.
        // Guard 2: SMTC real artwork takes strict priority; if it arrived first, ignore fallback.
        if (payload->trackKey != m_state.currentTrackKey || m_renderCtx.coverBitmap != nullptr) {
            break;
        }
        if (!payload->imageBytes.empty()) {
            ++m_smtcVisualRevision;
            StopTimer(m_window.GetHwnd(), m_refreshTimerId);
            m_coverAppearance.InvalidatePendingPalette();
            m_coverAppearance.ApplyCoverBytes(
                payload->imageBytes, m_coverDecodeSize, m_renderer, m_renderCtx, m_state.render);
            m_coverAppearance.RefreshColorSchemeColors(
                m_state.render, m_state.currentTrackKey, m_window.GetHwnd(), m_asyncTasks);
            RenderAndPresent();
        }
        break;
    }
    case NetEaseMsgType::Error: {
        if (!payload->trackKey.empty() && payload->trackKey != m_state.currentTrackKey) {
            break;
        }
        if (m_state.render.lyricState == spotcloud::render::RenderState::LyricLoadState::Loading) {
            m_lyricSync.ResetLyricsState(
                m_state.render,
                spotcloud::render::RenderState::LyricLoadState::Unavailable,
                m_window.GetHwnd());
        }
        m_state.render.isLoading = false;
        m_state.render.loadingMoreComments = false;
        ResetSubCommentsState(m_state.render);
        if (m_state.render.isExpanded) {
            m_window.SetViewMode(spotcloud::window::ViewMode::ExpandedCard);
            m_state.render.viewMode = spotcloud::window::ViewMode::ExpandedCard;
            UpdateLayoutGeometry();
        }
        RenderAndPresent();
        break;
    }
    }
}

void AppController::OnLyricsLoaded(std::unique_ptr<LyricsAsyncPayload> payload) {
    if (!payload) {
        return;
    }
    if (payload->trackKey != m_state.currentTrackKey) {
        return;
    }
    if (payload->songId != m_lyricSync.CurrentSongId()) {
        return;
    }

    m_lyricSync.ApplyLoadedLyrics(
        payload->songId,
        std::move(payload->lyrics),
        m_state.render,
        m_smtcController,
        m_window.GetHwnd());
    RenderAndPresent();
}

void AppController::NextComment() {
    const auto& list = !m_state.render.hotComments.empty() ? m_state.render.hotComments : m_state.render.allComments;
    if (list.empty()) return;

    m_state.render.activeCommentIndex = (m_state.render.activeCommentIndex + 1) % list.size();
    RestartCarouselDwell();
    SyncWindowHeight();
    RenderAndPresent();
}

void AppController::PrevComment() {
    const auto& list = !m_state.render.hotComments.empty() ? m_state.render.hotComments : m_state.render.allComments;
    if (list.empty()) return;

    if (m_state.render.activeCommentIndex == 0) {
        m_state.render.activeCommentIndex = list.size() - 1;
    } else {
        --m_state.render.activeCommentIndex;
    }
    RestartCarouselDwell();
    SyncWindowHeight();
    RenderAndPresent();
}

void AppController::RestartCarouselDwell() {
    // The capsule always cycles 精彩热评 (hot comments) and only falls back to the latest list
    // when the song has no hot comments at all.
    const auto& list = !m_state.render.hotComments.empty() ? m_state.render.hotComments
                                                          : m_state.render.allComments;
    HWND hwnd = m_window.GetHwnd();
    if (list.empty()) {
        StopTimer(hwnd, m_carouselTimerId);
        return;
    }

    // Dwell time is derived from the visible comment's character count, clamped to the
    // configured floor and ceiling.
    const auto& comment = list[m_state.render.activeCommentIndex % list.size()];
    m_state.carouselDelayMs = spotcloud::render::CalculateCarouselDelayMs(comment.content.length());

    // Only the collapsed capsule rotates, and only when there is more than one comment to cycle through.
    const bool shouldRotate = !m_state.render.isExpanded &&
                              list.size() > 1;

    if (shouldRotate && hwnd && ::IsWindow(hwnd)) {
        // Re-arming the same id resets the interval, so each comment schedules its own single
        // wake-up instead of the old 500 ms polling tick.
        m_carouselTimerId = ::SetTimer(hwnd, kCarouselTimerId,
                                       static_cast<UINT>(m_state.carouselDelayMs), nullptr);
    } else {
        StopTimer(hwnd, m_carouselTimerId);
    }
}

void AppController::RenderAndPresent() {
    if (!m_renderCtxValid) return;
    HWND hwnd = m_window.GetHwnd();
    if (!hwnd || !::IsWindow(hwnd)) return;

    int w = m_state.render.windowWidth;
    int h = m_state.render.windowHeight;
    if (w <= 0 || h <= 0) return;

    if (m_marqueeStartTime.time_since_epoch().count() == 0) {
        m_marqueeStartTime = std::chrono::steady_clock::now();
    }
    auto now = std::chrono::steady_clock::now();
    m_state.render.marqueeTimeSec = std::chrono::duration<double>(now - m_marqueeStartTime).count();
    auto lineChangeTime = m_lyricSync.LineChangeTime();
    if (lineChangeTime.time_since_epoch().count() == 0) {
        lineChangeTime = now;
        m_lyricSync.SetLineChangeTime(now);
    }
    m_state.render.lyricMarqueeTimeSec = std::chrono::duration<double>(now - lineChangeTime).count();
    m_state.render.hasMarqueeText = false;

    if (m_renderer.BeginDraw(w, h, m_window.GetDpiScale())) {
        spotcloud::render::RenderFullFrame(m_renderCtx, m_state.render);
        const HRESULT hrEnd = m_renderer.EndDraw();
        if (m_renderer.GetTargetGeneration() != m_renderTargetGeneration) {
            SyncRenderContextAfterTargetChange();
            if (m_renderCtxValid && m_renderer.BeginDraw(w, h, m_window.GetDpiScale())) {
                spotcloud::render::RenderFullFrame(m_renderCtx, m_state.render);
                m_renderer.EndDraw();
            }
        }
        (void)hrEnd;

        RECT rc;
        ::GetWindowRect(hwnd, &rc);
        m_renderer.Present(hwnd, rc.left, rc.top, w, h, 255);
    }

    if (m_state.render.hasMarqueeText) {
        if (m_marqueeTimerId == 0) {
            m_marqueeTimerId = ::SetTimer(hwnd, kMarqueeTimerId, kMarqueeIntervalMs, nullptr);
        }
    } else {
        StopTimer(hwnd, m_marqueeTimerId);
    }
}

void AppController::UpdateLayoutGeometry() {
    auto& layout = m_window.GetHitTestLayout();
    layout.width = m_state.render.windowWidth;
    layout.height = m_state.render.windowHeight;
    layout.isLocked = m_state.render.isLocked;
    layout.isClickThrough = m_window.IsClickThrough();
    layout.isExpanded = m_state.render.isExpanded;
    layout.isModalOpen = m_state.render.isCandidateModalOpen;
    layout.modalContentTop = static_cast<int>(spotcloud::render::kCandidatePanelTop);
    layout.viewMode = m_state.render.viewMode;
    layout.minExpandedHeight = spotcloud::render::kExpandedHeightMin;
    layout.maxExpandedHeight = spotcloud::render::kExpandedHeightMax;
    layout.interactiveRects.clear();
    layout.pinButtonRect = spotcloud::render::kRectPinButton;

    // TopHeader Controls
    layout.interactiveRects.push_back(spotcloud::render::kRectPlayCtlPill);
    layout.interactiveRects.push_back(spotcloud::render::kRectCandidateSwitchBtn);
    layout.interactiveRects.push_back(spotcloud::render::kRectPinButton);
    layout.interactiveRects.push_back(spotcloud::render::kRectExpandCollapseBtn);

    if (m_state.render.isExpanded) {
        if (m_state.render.isSubCommentsOpen) {
            layout.interactiveRects.push_back(spotcloud::render::kRectDrawerBackBtn);
            RECT rcSub = { 7, static_cast<LONG>(spotcloud::render::kExpandedListTop), m_state.render.windowWidth - 7, m_state.render.windowHeight - 10 };
            layout.interactiveRects.push_back(rcSub);
        } else {
            layout.interactiveRects.push_back(spotcloud::render::LayoutHotTab(m_renderCtx).pill);
            layout.interactiveRects.push_back(spotcloud::render::LayoutLatestTab(m_renderCtx, m_state.render.totalComments).pill);
            RECT rcCards = { 7, 105, m_state.render.windowWidth - 7, m_state.render.windowHeight - 8 };
            layout.interactiveRects.push_back(rcCards);
        }
    } else {
        RECT rcCapsule = { 7, 65, m_state.render.windowWidth - 7, m_state.render.windowHeight };
        layout.interactiveRects.push_back(rcCapsule);
    }
}

void AppController::SyncWindowHeight() {
    int targetH = spotcloud::render::kCollapsedHeightDefault;
    if (m_state.render.isExpanded) {
        targetH = (m_state.render.expandedPanelHeight > 0)
            ? std::clamp(m_state.render.expandedPanelHeight, spotcloud::render::kExpandedHeightMin, spotcloud::render::kExpandedHeightMax)
            : spotcloud::render::kExpandedHeightDefault;
    } else {
        targetH = spotcloud::render::CalculateCollapsedHeight(m_renderCtx, m_state.render);
    }

    m_state.render.windowHeight = targetH;
    m_window.SetWindowSize(spotcloud::render::kWindowWidth, targetH);
    UpdateLayoutGeometry();
}

int AppController::Run() {
    MSG msg{};
    // The carousel is driven by a one-shot timer that re-arms itself after each comment, so the
    // loop simply blocks in GetMessage and the widget stays at 0% CPU between wake-ups.
    while (::GetMessageW(&msg, nullptr, 0, 0)) {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

void AppController::Exit() {
    if (m_isExiting.exchange(true)) return;
    m_asyncTasks.Cancel();

    const HWND hwnd = m_window.GetHwnd();
    StopTimer(hwnd, m_carouselTimerId);
    StopTimer(hwnd, m_refreshTimerId);
    m_lyricSync.StopTimer(hwnd);
    StopTimer(hwnd, m_marqueeTimerId);
    StopTimer(hwnd, m_capsuleClickTimerId);

    m_smtcListener.Stop();

    if (m_renderCtxValid) {
        spotcloud::render::ReleaseD2DRenderContext(m_renderCtx);
        m_renderCtxValid = false;
    }
    m_renderer.Shutdown();
    m_window.Destroy();

    if (m_trayIcon) {
        ::DestroyIcon(m_trayIcon);
        m_trayIcon = nullptr;
    }
}

} // namespace spotcloud::app
