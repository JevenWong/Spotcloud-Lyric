#pragma once

#include <windows.h>
#include <dwmapi.h>
#include <string>
#include <vector>
#include <functional>
#include <memory>

#include "window/tray.h"
#include "window/hotkey.h"

#ifndef GET_X_LPARAM
#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#endif
#ifndef GET_Y_LPARAM
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))
#endif

namespace spotcloud::window {

// Inter-thread and application custom messages
constexpr UINT WM_APP_SMTC_UPDATE      = WM_APP + 1; // SMTC song or playback state changed
constexpr UINT WM_APP_NETEASE_UPDATE   = WM_APP + 2; // NetEase search / comments finished
constexpr UINT WM_APP_TRIGGER_REFETCH  = WM_APP + 4; // User requested re-fetch from tray
constexpr UINT WM_APP_SET_TRANSPARENCY = WM_APP + 6; // Panel opacity preset changed (lParam = level 0..3)
constexpr UINT WM_APP_SET_COLOR_SCHEME = WM_APP + 7; // Colour scheme changed (lParam = 0 regular, 1 colorful)
constexpr UINT WM_APP_COLOR_PALETTE    = WM_APP + 8; // Panel colorD computed off the UI thread (wParam = payload*)
constexpr UINT WM_APP_REFRESH_TRACK    = WM_APP + 9; // User requested SMTC track/cover refresh from tray
constexpr UINT WM_APP_SMTC_TIMELINE    = WM_APP + 11; // Active SMTC session timeline updated
constexpr UINT WM_APP_LYRICS_LOADED    = WM_APP + 12; // NetEase lyrics fetch finished (wParam = LyricsAsyncPayload*)
constexpr UINT WM_APP_SET_CLICK_THROUGH = WM_APP + 13; // Tray toggled click-through mode (lParam = 0/1)

enum class ViewMode {
    CollapsedCapsule = 0,
    ExpandedCard = 1,
    SubCommentsDrawer = 2
};

// Window shape: the layered window itself must be clipped to this radius, otherwise the acrylic
// accent policy tints/blurs the full rectangle and leaves square corners outside the drawn card.
// Keep in sync with render/ui_geometry.h kWindowCornerRadius.
constexpr float kWindowShapeRadiusDip = 16.0f;

// Hit-testing layout and geometry configuration
struct WindowHitTestLayout {
    int width = 480;
    int height = 58;
    // Pin icon exact bounding box in TopHeader: (x: 419..443, y: 9..33)
    RECT pinButtonRect = { 419, 9, 443, 33 };
    std::vector<RECT> interactiveRects;
    bool isLocked = false;
    bool isClickThrough = false;
    ViewMode viewMode = ViewMode::CollapsedCapsule;
    bool isExpanded = false;
    bool isModalOpen = false;
    int modalContentTop = 73; // y-threshold below which modal content captures clicks
    int resizeHandleHeight = 8; // Bottom 8px resize handle
    int minExpandedHeight = 140; // Minimum adjustable height in expanded mode
    int maxExpandedHeight = 800; // Maximum adjustable height in expanded mode

    // Creates default layout with TopHeader buttons
    static WindowHitTestLayout CreateDefaultLayout(int width = 480, int height = 58, bool isExpanded = false);
};

// Pure coordinate evaluation math: ptClient is in window client coordinates (0, 0 top-left)
[[nodiscard]] LRESULT EvaluateNcHitTest(POINT ptClient, const WindowHitTestLayout& layout);

// Undocumented SetWindowCompositionAttribute definitions for Windows 10/11 acrylic blur
enum ACCENT_STATE {
    ACCENT_DISABLED = 0,
    ACCENT_ENABLE_GRADIENT = 1,
    ACCENT_ENABLE_TRANSPARENTGRADIENT = 2,
    ACCENT_ENABLE_BLURBEHIND = 3,
    ACCENT_ENABLE_ACRYLICBLURBEHIND = 4,
    ACCENT_ENABLE_HOSTBACKDROP = 5,
    ACCENT_INVALID_STATE = 6
};

struct ACCENT_POLICY {
    ACCENT_STATE AccentState;
    DWORD AccentFlags;
    DWORD GradientColor;
    DWORD AnimationId;
};

struct WINDOWCOMPOSITIONATTRIBDATA {
    DWORD dwAttrib; // WCA_ACCENT_POLICY = 19
    PVOID pvData;
    SIZE_T cbData;
};

using pfnSetWindowCompositionAttribute = BOOL(WINAPI*)(HWND, WINDOWCOMPOSITIONATTRIBDATA*);

// Native Win32 Layered Window
class NativeWindow {
public:
    struct WindowConfig {
        std::wstring className = L"SpotCloudLyricWindowClass";
        std::wstring windowTitle = L"spotcloud-lyric";
        int x = CW_USEDEFAULT;
        int y = CW_USEDEFAULT;
        int width = 480;
        int height = 58;
        bool isLocked = false;
        bool isClickThrough = false;
        bool isExpanded = false;
        ViewMode viewMode = ViewMode::CollapsedCapsule;
        DWORD dwStyle = WS_POPUP | WS_VISIBLE;
        DWORD dwExStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE;
    };

    // Callback signatures
    using ResizeCallback = std::function<void(int width, int height)>;
    using ExitSizeMoveCallback = std::function<void(int width, int height)>;
    using DestroyCallback = std::function<void()>;
    using CustomMessageCallback = std::function<LRESULT(UINT uMsg, WPARAM wParam, LPARAM lParam)>;
    using PaintCallback = std::function<void(HWND hWnd)>;
    using LockStateChangedCallback = std::function<void(bool isLocked)>;
    using DpiChangedCallback = std::function<void(UINT dpi, float dpiScale, const RECT* suggestedRect)>;

    NativeWindow();
    virtual ~NativeWindow();

    NativeWindow(const NativeWindow&) = delete;
    NativeWindow& operator=(const NativeWindow&) = delete;

    // Registers window class and creates HWND
    bool Create(const WindowConfig& config = WindowConfig{});

    // Shows or hides window
    void Show(bool show = true);
    void Hide() { Show(false); }
    [[nodiscard]] bool IsVisible() const;

    // Destroys window and posts quit message
    void Destroy();

    // Accessors
    [[nodiscard]] HWND GetHwnd() const noexcept { return m_hWnd; }
    [[nodiscard]] bool IsValid() const noexcept { return m_hWnd != nullptr && ::IsWindow(m_hWnd); }
    [[nodiscard]] const WindowHitTestLayout& GetHitTestLayout() const noexcept { return m_layout; }
    [[nodiscard]] WindowHitTestLayout& GetHitTestLayout() noexcept { return m_layout; }
    [[nodiscard]] UINT GetDpi() const noexcept { return m_dpi; }
    [[nodiscard]] float GetDpiScale() const noexcept { return m_dpiScale; }

    // Hit-testing
    [[nodiscard]] LRESULT HitTest(POINT ptScreen) const;
    [[nodiscard]] LRESULT HandleNcHitTest(LPARAM lParam) const;

    // State mutators
    void SetLocked(bool locked);
    [[nodiscard]] bool IsLocked() const noexcept { return m_layout.isLocked; }

    void SetClickThrough(bool enabled);
    [[nodiscard]] bool IsClickThrough() const noexcept { return m_layout.isClickThrough; }

    void SetViewMode(ViewMode mode);
    [[nodiscard]] ViewMode GetViewMode() const noexcept { return m_layout.viewMode; }

    void SetExpanded(bool expanded);
    [[nodiscard]] bool IsExpanded() const noexcept { return m_layout.isExpanded; }

    void SetModalOpen(bool modalOpen);
    [[nodiscard]] bool IsModalOpen() const noexcept { return m_layout.isModalOpen; }

    void SetWindowSize(int width, int height);
    void SetWindowPos(int x, int y);

    void AddInteractiveRect(const RECT& rect);
    void ClearInteractiveRects();

    // DWM Blur
    bool ApplyBlur();
    [[nodiscard]] bool IsBlurSupported() const noexcept { return m_blurSupported; }

    // Reserved hook: the panel outline comes from the card + blur region, not a window clip.
    void ApplyRoundedWindowShape();

    // Tray & Hotkey integration
    TrayIcon& GetTrayIcon() noexcept { return m_tray; }
    const TrayIcon& GetTrayIcon() const noexcept { return m_tray; }
    bool InitTray(HICON hIcon = nullptr, const std::wstring& tooltip = DEFAULT_TRAY_TOOLTIP);

    // Forwards the panel-opacity preset to the tray menu's check mark state.
    void SetTransparencyLevel(int level) noexcept { m_tray.SetTransparencyLevel(level); }

    // Forwards the colour-scheme preset to the tray menu's check mark state.
    void SetColorScheme(int scheme) noexcept { m_tray.SetColorScheme(scheme); }

    HotkeyManager& GetHotkeyManager() noexcept { return m_hotkey; }
    const HotkeyManager& GetHotkeyManager() const noexcept { return m_hotkey; }
    bool InitHotkey(int hotkeyId = ID_HOTKEY_PIN_LOCK, UINT modifiers = MOD_CONTROL | MOD_SHIFT, UINT vk = 'L');

    // Callbacks
    void SetResizeCallback(ResizeCallback cb) { m_resizeCallback = std::move(cb); }
    void SetExitSizeMoveCallback(ExitSizeMoveCallback cb) { m_exitSizeMoveCallback = std::move(cb); }
    void SetDestroyCallback(DestroyCallback cb) { m_destroyCallback = std::move(cb); }
    void SetCustomMessageCallback(CustomMessageCallback cb) { m_customMessageCallback = std::move(cb); }
    void SetPaintCallback(PaintCallback cb) { m_paintCallback = std::move(cb); }
    void SetLockStateChangedCallback(LockStateChangedCallback cb) { m_lockCallback = std::move(cb); }
    void SetDpiChangedCallback(DpiChangedCallback cb) { m_dpiChangedCallback = std::move(cb); }

    // Static WndProc for Win32 dispatch
    static LRESULT CALLBACK StaticWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    // Instance message handler
    virtual LRESULT HandleMessage(UINT uMsg, WPARAM wParam, LPARAM lParam);

private:
    HWND m_hWnd = nullptr;
    WindowHitTestLayout m_layout;
    TrayIcon m_tray;
    HotkeyManager m_hotkey;
    bool m_blurSupported = false;
    bool m_classRegistered = false;
    std::wstring m_className;

    ResizeCallback m_resizeCallback;
    ExitSizeMoveCallback m_exitSizeMoveCallback;
    DestroyCallback m_destroyCallback;
    CustomMessageCallback m_customMessageCallback;
    PaintCallback m_paintCallback;
    LockStateChangedCallback m_lockCallback;
    DpiChangedCallback m_dpiChangedCallback;

    UINT m_dpi = 96;
    float m_dpiScale = 1.0f;

    bool RegisterWindowClass(const std::wstring& className);
    void UnregisterWindowClass();
};

} // namespace spotcloud::window
