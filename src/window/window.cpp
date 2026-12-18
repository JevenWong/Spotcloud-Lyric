#include "window/window.h"
#include <cmath>

namespace spotcloud::window {

static UINT QueryDpiForHwnd(HWND hWnd) {
    if (!hWnd) return 96;
    HMODULE hUser32 = ::GetModuleHandleW(L"user32.dll");
    if (hUser32) {
        using PFN_GetDpiForWindow = UINT(WINAPI*)(HWND);
        auto pfn = reinterpret_cast<PFN_GetDpiForWindow>(::GetProcAddress(hUser32, "GetDpiForWindow"));
        if (pfn) {
            UINT dpi = pfn(hWnd);
            if (dpi > 0) return dpi;
        }
    }
    HDC hdc = ::GetDC(hWnd);
    UINT dpi = 96;
    if (hdc) {
        dpi = static_cast<UINT>(::GetDeviceCaps(hdc, LOGPIXELSX));
        ::ReleaseDC(hWnd, hdc);
    }
    return dpi > 0 ? dpi : 96;
}

WindowHitTestLayout WindowHitTestLayout::CreateDefaultLayout(int width, int height, bool isExpanded) {
    WindowHitTestLayout layout;
    layout.width = width;
    layout.height = height;
    layout.isExpanded = isExpanded;
    layout.viewMode = isExpanded ? ViewMode::ExpandedCard : ViewMode::CollapsedCapsule;
    layout.pinButtonRect = { 419, 9, 443, 33 };

    // Default interactive controls on TopHeader right side
    layout.interactiveRects.push_back({ 280, 9, 354, 33 }); // PlayCtl Pill
    layout.interactiveRects.push_back({ 360, 9, 410, 33 }); // Candidate Switch ("换源")
    layout.interactiveRects.push_back({ 448, 9, 472, 33 }); // Expand / Collapse ("⌄")

    return layout;
}

LRESULT EvaluateNcHitTest(POINT ptClient, const WindowHitTestLayout& layout) {
    // 0. Boundary check: coordinates outside window bounds return HTNOWHERE
    if (ptClient.x < 0 || ptClient.x >= layout.width || ptClient.y < 0 || ptClient.y >= layout.height) {
        return HTNOWHERE;
    }

    // 0.5 Click-through mode: the entire panel becomes transparent to mouse input so users can
    // interact with windows beneath it (toggled via the system tray menu).
    if (layout.isClickThrough) {
        return HTTRANSPARENT;
    }

    // 1. Pin button hotspot: Always returns HTCLIENT in both locked and unlocked modes
    if (::PtInRect(&layout.pinButtonRect, ptClient)) {
        return HTCLIENT;
    }

    // 2. Vertical resize handle rect (bottom 8px): checked before the modal trap so the user
    // can resize the panel even while the candidate modal is open.
    // Only active in expanded-equivalent modes (ExpandedCard, SubCommentsDrawer, modal).
    const bool isExpandedMode = layout.isExpanded ||
                                (layout.viewMode == ViewMode::ExpandedCard) ||
                                (layout.viewMode == ViewMode::SubCommentsDrawer);
    if (isExpandedMode && ptClient.y >= (layout.height - layout.resizeHandleHeight)) {
        return HTBOTTOM;
    }

    // 3. Modal open mode: when modal (e.g. Candidate Source Correction) is visible,
    // the content area (y >= modalContentTop) captures all clicks to prevent spurious
    // interactions. The header area above that threshold falls through to the normal
    // interactive-rect / HTCAPTION evaluation so the user can drag the window from there.
    if (layout.isModalOpen && ptClient.y >= layout.modalContentTop) {
        return HTCLIENT;
    }

    // 4. Interactive controls (media controls, tabs, comments, buttons) return HTCLIENT
    for (const auto& rect : layout.interactiveRects) {
        if (::PtInRect(&rect, ptClient)) {
            return HTCLIENT;
        }
    }

    // 5. Background regions: return HTCLIENT when pinned/locked to prevent window dragging
    // while keeping all panel interactions active, or HTCAPTION when unlocked.
    return layout.isLocked ? HTCLIENT : HTCAPTION;
}

// NativeWindow implementation
NativeWindow::NativeWindow() {
    m_layout = WindowHitTestLayout::CreateDefaultLayout();
}

NativeWindow::~NativeWindow() {
    Destroy();
    UnregisterWindowClass();
}

bool NativeWindow::RegisterWindowClass(const std::wstring& className) {
    if (m_classRegistered && m_className == className) {
        return true;
    }

    HINSTANCE hInstance = ::GetModuleHandleW(nullptr);

    WNDCLASSEXW wcex = {};
    wcex.cbSize = sizeof(WNDCLASSEXW);
    wcex.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wcex.lpfnWndProc = NativeWindow::StaticWndProc;
    wcex.cbClsExtra = 0;
    wcex.cbWndExtra = 0;
    wcex.hInstance = hInstance;
    HICON hAppIcon = static_cast<HICON>(::LoadImageW(
        hInstance,
        MAKEINTRESOURCEW(101),
        IMAGE_ICON,
        ::GetSystemMetrics(SM_CXICON),
        ::GetSystemMetrics(SM_CYICON),
        LR_DEFAULTCOLOR
    ));
    if (!hAppIcon) {
        hAppIcon = static_cast<HICON>(::LoadImageW(
            nullptr,
            L"resources\\app.ico",
            IMAGE_ICON,
            ::GetSystemMetrics(SM_CXICON),
            ::GetSystemMetrics(SM_CYICON),
            LR_LOADFROMFILE | LR_DEFAULTCOLOR
        ));
    }
    HICON hAppIconSm = static_cast<HICON>(::LoadImageW(
        hInstance,
        MAKEINTRESOURCEW(101),
        IMAGE_ICON,
        ::GetSystemMetrics(SM_CXSMICON),
        ::GetSystemMetrics(SM_CYSMICON),
        LR_DEFAULTCOLOR
    ));
    if (!hAppIconSm) {
        hAppIconSm = static_cast<HICON>(::LoadImageW(
            nullptr,
            L"resources\\app.ico",
            IMAGE_ICON,
            ::GetSystemMetrics(SM_CXSMICON),
            ::GetSystemMetrics(SM_CYSMICON),
            LR_LOADFROMFILE | LR_DEFAULTCOLOR
        ));
    }

    wcex.hIcon = hAppIcon ? hAppIcon : ::LoadIconW(nullptr, IDI_APPLICATION);
    wcex.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wcex.hbrBackground = nullptr; // layered window manages its own DC / alpha background
    wcex.lpszMenuName = nullptr;
    wcex.lpszClassName = className.c_str();
    wcex.hIconSm = hAppIconSm ? hAppIconSm : ::LoadIconW(nullptr, IDI_APPLICATION);

    ATOM atom = ::RegisterClassExW(&wcex);
    if (!atom && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    m_className = className;
    m_classRegistered = true;
    return true;
}

void NativeWindow::UnregisterWindowClass() {
    if (m_classRegistered && !m_className.empty()) {
        ::UnregisterClassW(m_className.c_str(), ::GetModuleHandleW(nullptr));
        m_classRegistered = false;
        m_className.clear();
    }
}

bool NativeWindow::Create(const WindowConfig& config) {
    if (IsValid()) {
        return true;
    }

    if (!RegisterWindowClass(config.className)) {
        return false;
    }

    m_layout.width = config.width;
    m_layout.height = config.height;
    m_layout.isLocked = config.isLocked;
    m_layout.isClickThrough = config.isClickThrough;
    m_layout.isExpanded = config.isExpanded;
    m_layout.viewMode = config.viewMode;

    DWORD exStyle = config.dwExStyle;
    if (config.isClickThrough) {
        exStyle |= WS_EX_TRANSPARENT;
    } else {
        exStyle &= ~static_cast<DWORD>(WS_EX_TRANSPARENT);
    }
    m_tray.SetClickThrough(config.isClickThrough);

    HINSTANCE hInstance = ::GetModuleHandleW(nullptr);

    HWND hWnd = ::CreateWindowExW(
        exStyle,
        config.className.c_str(),
        config.windowTitle.c_str(),
        config.dwStyle,
        config.x,
        config.y,
        config.width,
        config.height,
        nullptr,
        nullptr,
        hInstance,
        this
    );

    if (!hWnd) {
        return false;
    }

    m_hWnd = hWnd;

    // Detect DPI for the newly created window on target monitor
    m_dpi = QueryDpiForHwnd(hWnd);
    m_dpiScale = static_cast<float>(m_dpi) / 96.0f;

    // If DPI scale is not 1.0, adjust window to correct initial physical size based on DIP dimensions
    if (m_dpi != 96) {
        int initPhysW = static_cast<int>(std::round(m_layout.width * m_dpiScale));
        int initPhysH = static_cast<int>(std::round(m_layout.height * m_dpiScale));
        ::SetWindowPos(m_hWnd, nullptr, 0, 0, initPhysW, initPhysH, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    // Apply the frosted-glass blur, then shape the window so the acrylic tint cannot paint a
    // square rectangle around the rounded panel.
    ApplyBlur();
    ApplyRoundedWindowShape();

    return true;
}

void NativeWindow::Show(bool show) {
    if (IsValid()) {
        ::ShowWindow(m_hWnd, show ? SW_SHOWNOACTIVATE : SW_HIDE);
    }
}

bool NativeWindow::IsVisible() const {
    return IsValid() && (::IsWindowVisible(m_hWnd) != FALSE);
}

void NativeWindow::Destroy() {
    if (IsValid()) {
        ::DestroyWindow(m_hWnd);
        m_hWnd = nullptr;
    }
}

LRESULT NativeWindow::HitTest(POINT ptScreen) const {
    POINT ptClient = ptScreen;
    if (IsValid()) {
        ::ScreenToClient(m_hWnd, &ptClient);
    }
    float scale = (m_dpiScale > 0.0f) ? m_dpiScale : 1.0f;
    POINT ptDip = {
        static_cast<LONG>(std::round(ptClient.x / scale)),
        static_cast<LONG>(std::round(ptClient.y / scale))
    };
    return EvaluateNcHitTest(ptDip, m_layout);
}

LRESULT NativeWindow::HandleNcHitTest(LPARAM lParam) const {
    POINT ptScreen = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
    POINT ptClient = ptScreen;
    if (IsValid()) {
        ::ScreenToClient(m_hWnd, &ptClient);
    }
    float scale = (m_dpiScale > 0.0f) ? m_dpiScale : 1.0f;
    POINT ptDip = {
        static_cast<LONG>(std::round(ptClient.x / scale)),
        static_cast<LONG>(std::round(ptClient.y / scale))
    };
    return EvaluateNcHitTest(ptDip, m_layout);
}

void NativeWindow::SetLocked(bool locked) {
    if (m_layout.isLocked != locked) {
        m_layout.isLocked = locked;
        if (m_lockCallback) {
            m_lockCallback(locked);
        }
        if (IsValid()) {
            ::InvalidateRect(m_hWnd, nullptr, TRUE);
        }
    }
}

void NativeWindow::SetClickThrough(bool enabled) {
    m_layout.isClickThrough = enabled;
    m_tray.SetClickThrough(enabled);
    if (IsValid()) {
        LONG_PTR exStyle = ::GetWindowLongPtrW(m_hWnd, GWL_EXSTYLE);
        LONG_PTR desiredStyle = enabled
            ? (exStyle | WS_EX_TRANSPARENT)
            : (exStyle & ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT));
        if (desiredStyle != exStyle) {
            ::SetWindowLongPtrW(m_hWnd, GWL_EXSTYLE, desiredStyle);
            ::SetWindowPos(
                m_hWnd,
                nullptr,
                0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED
            );
        }
    }
}

void NativeWindow::SetViewMode(ViewMode mode) {
    m_layout.viewMode = mode;
    m_layout.isExpanded = (mode != ViewMode::CollapsedCapsule);
    if (IsValid()) {
        ::InvalidateRect(m_hWnd, nullptr, TRUE);
    }
}

void NativeWindow::SetExpanded(bool expanded) {
    m_layout.isExpanded = expanded;
    m_layout.viewMode = expanded ? ViewMode::ExpandedCard : ViewMode::CollapsedCapsule;
    if (IsValid()) {
        ::InvalidateRect(m_hWnd, nullptr, TRUE);
    }
}

void NativeWindow::SetModalOpen(bool modalOpen) {
    m_layout.isModalOpen = modalOpen;
    if (IsValid()) {
        ::InvalidateRect(m_hWnd, nullptr, TRUE);
    }
}

void NativeWindow::SetWindowSize(int width, int height) {
    m_layout.width = width;
    m_layout.height = height;
    if (IsValid()) {
        float scale = (m_dpiScale > 0.0f) ? m_dpiScale : 1.0f;
        int physW = static_cast<int>(std::round(width * scale));
        int physH = static_cast<int>(std::round(height * scale));
        ::SetWindowPos(m_hWnd, nullptr, 0, 0, physW, physH, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        ApplyRoundedWindowShape();
    }
}

void NativeWindow::SetWindowPos(int x, int y) {
    if (IsValid()) {
        ::SetWindowPos(m_hWnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void NativeWindow::AddInteractiveRect(const RECT& rect) {
    m_layout.interactiveRects.push_back(rect);
}

void NativeWindow::ClearInteractiveRects() {
    m_layout.interactiveRects.clear();
}

// Frosted-glass acrylic (SetWindowCompositionAttribute). Enabled: the panel keeps the system blur
// and tint. The renderer then fills the whole window rectangle and DWM's rounding supplies the
// outline; without it the card would draw its own rounded shape (see IsBlurSupported()).
constexpr bool kUseAcrylicBlur = false;

bool NativeWindow::ApplyBlur() {
    if (!IsValid()) {
        return false;
    }

    if (!kUseAcrylicBlur) {
        m_blurSupported = false;
        return false;
    }

    // Check if DWM composition is enabled
    BOOL dwmEnabled = FALSE;
    if (FAILED(::DwmIsCompositionEnabled(&dwmEnabled)) || !dwmEnabled) {
        m_blurSupported = false;
        return false;
    }

    // 1. Try SetWindowCompositionAttribute (Windows 10/11 Acrylic / BlurBehind). The acrylic tint
    //    is what makes the panel read as frosted glass instead of a see-through card, so it stays.
    HMODULE hUser32 = ::GetModuleHandleW(L"user32.dll");
    if (hUser32) {
        auto setWindowCompAttr = reinterpret_cast<pfnSetWindowCompositionAttribute>(
            ::GetProcAddress(hUser32, "SetWindowCompositionAttribute")
        );
        if (setWindowCompAttr) {
            ACCENT_POLICY policy = {};
            policy.AccentState = ACCENT_ENABLE_ACRYLICBLURBEHIND; // 4
            policy.AccentFlags = 2; // draw border or background
            policy.GradientColor = 0x3D16161A; // tinted dark background (AABBGGRR, 24% alpha)
            policy.AnimationId = 0;

            WINDOWCOMPOSITIONATTRIBDATA data = {};
            data.dwAttrib = 19; // WCA_ACCENT_POLICY
            data.pvData = &policy;
            data.cbData = sizeof(policy);

            if (setWindowCompAttr(m_hWnd, &data)) {
                m_blurSupported = true;
                return true;
            }

            // Fall back to ACCENT_ENABLE_BLURBEHIND (3)
            policy.AccentState = ACCENT_ENABLE_BLURBEHIND;
            if (setWindowCompAttr(m_hWnd, &data)) {
                m_blurSupported = true;
                return true;
            }
        }
    }

    // 2. Fallback to DwmEnableBlurBehindWindow
    DWM_BLURBEHIND bb = {};
    bb.dwFlags = DWM_BB_ENABLE;
    bb.fEnable = TRUE;
    bb.hRgnBlur = NULL;
    const HRESULT hr = ::DwmEnableBlurBehindWindow(m_hWnd, &bb);
    m_blurSupported = SUCCEEDED(hr);
    return m_blurSupported;
}

void NativeWindow::ApplyRoundedWindowShape() {
    if (!IsValid()) {
        return;
    }

    // Window-level rounding exists only to clip the acrylic tint that covers the whole window
    // rectangle. Without the material the card's own rounded fill defines the shape, and its
    // antialiased arc is both rounder and free of the tint sliver.
    if (!kUseAcrylicBlur) {
        return;
    }

    // Let DWM round the layered window so its arc also clips the acrylic tint that covers the
    // whole window rectangle. A window region does not clip that tint (it only clips our layered
    // content), which is exactly how the pale corner sliver appeared.
    DWM_WINDOW_CORNER_PREFERENCE preference = DWMWCP_ROUND;
    if (SUCCEEDED(::DwmSetWindowAttribute(
            m_hWnd, DWMWA_WINDOW_CORNER_PREFERENCE, &preference, sizeof(preference)))) {
        // Windows 11 otherwise draws its own light frame border along the rounded edge.
        COLORREF noBorder = DWMWA_COLOR_NONE;
        ::DwmSetWindowAttribute(m_hWnd, DWMWA_BORDER_COLOR, &noBorder, sizeof(noBorder));
        return;
    }

    // Older builds: fall back to a window region (hard edge, but the panel colour is uniform).
    RECT client = {};
    ::GetClientRect(m_hWnd, &client);
    if (client.right <= 0 || client.bottom <= 0) {
        return;
    }

    const int radius = static_cast<int>(std::lround(kWindowShapeRadiusDip * m_dpiScale));
    HRGN rgn = ::CreateRoundRectRgn(0, 0, client.right + 1, client.bottom + 1, radius * 2, radius * 2);
    if (rgn) {
        ::SetWindowRgn(m_hWnd, rgn, TRUE); // The system owns the region after this call
    }
}

bool NativeWindow::InitTray(HICON hIcon, const std::wstring& tooltip) {
    if (!IsValid()) {
        return false;
    }

    if (m_tray.Add(m_hWnd, hIcon, tooltip)) {
        m_tray.SetCommandCallback([this](UINT cmdId) {
            switch (cmdId) {
            case ID_TRAY_SHOW_HIDE:
                Show(!IsVisible());
                break;
            case ID_TRAY_REFRESH_TRACK:
                if (m_customMessageCallback) {
                    m_customMessageCallback(WM_APP_REFRESH_TRACK, 0, 0);
                }
                break;
            case ID_TRAY_CLICK_THROUGH:
                if (m_customMessageCallback) {
                    m_customMessageCallback(
                        WM_APP_SET_CLICK_THROUGH, 0, m_layout.isClickThrough ? 0 : 1);
                }
                break;
            case ID_TRAY_TRANS_I:
            case ID_TRAY_TRANS_II:
            case ID_TRAY_TRANS_III:
            case ID_TRAY_TRANS_IIII:
                // Forward as a preset index so the controller can map it to an opacity.
                if (m_customMessageCallback) {
                    m_customMessageCallback(
                        WM_APP_SET_TRANSPARENCY, 0, cmdId - ID_TRAY_TRANS_I);
                }
                break;
            case ID_TRAY_EXIT:
                Destroy();
                break;
            case ID_TRAY_COLOR_REGULAR:
            case ID_TRAY_COLOR_COLORFUL:
                if (m_customMessageCallback) {
                    m_customMessageCallback(
                        WM_APP_SET_COLOR_SCHEME, 0,
                        cmdId == ID_TRAY_COLOR_COLORFUL ? 1 : 0);
                }
                break;
            default:
                break;
            }
        });
        return true;
    }
    return false;
}

bool NativeWindow::InitHotkey(int hotkeyId, UINT modifiers, UINT vk) {
    if (!IsValid()) {
        return false;
    }

    if (m_hotkey.Register(m_hWnd, hotkeyId, modifiers, vk)) {
        m_hotkey.SetCallback([this](int id) {
            if (id == ID_HOTKEY_PIN_LOCK) {
                SetLocked(!m_layout.isLocked);
            }
        });
        return true;
    }
    return false;
}

LRESULT CALLBACK NativeWindow::StaticWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    NativeWindow* pThis = nullptr;
    if (uMsg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        pThis = reinterpret_cast<NativeWindow*>(cs->lpCreateParams);
        ::SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        if (pThis) {
            pThis->m_hWnd = hWnd;
        }
    } else {
        pThis = reinterpret_cast<NativeWindow*>(::GetWindowLongPtrW(hWnd, GWLP_USERDATA));
    }

    if (pThis) {
        return pThis->HandleMessage(uMsg, wParam, lParam);
    }
    return ::DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

LRESULT NativeWindow::HandleMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_NCHITTEST:
        return HandleNcHitTest(lParam);

    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        if (m_layout.isExpanded) {
            float scale = (m_dpiScale > 0.0f) ? m_dpiScale : 1.0f;
            mmi->ptMinTrackSize.y = static_cast<LONG>(std::round(static_cast<float>(m_layout.minExpandedHeight) * scale));
            mmi->ptMaxTrackSize.y = static_cast<LONG>(std::round(static_cast<float>(m_layout.maxExpandedHeight) * scale));
        }
        return 0;
    }

    case WM_SIZING: {
        if (m_layout.isExpanded) {
            auto* rc = reinterpret_cast<RECT*>(lParam);
            float scale = (m_dpiScale > 0.0f) ? m_dpiScale : 1.0f;
            int minH = static_cast<int>(std::round(static_cast<float>(m_layout.minExpandedHeight) * scale));
            int maxH = static_cast<int>(std::round(static_cast<float>(m_layout.maxExpandedHeight) * scale));
            int h = rc->bottom - rc->top;
            if (h < minH) rc->bottom = rc->top + minH;
            if (h > maxH) rc->bottom = rc->top + maxH;
        }
        return TRUE;
    }

    case WM_DPICHANGED: {
        UINT newDpiX = LOWORD(wParam);
        UINT newDpiY = HIWORD(wParam);
        (void)newDpiY;
        auto* prc = reinterpret_cast<RECT*>(lParam);
        m_dpi = newDpiX;
        m_dpiScale = static_cast<float>(newDpiX) / 96.0f;

        if (prc) {
            ::SetWindowPos(
                m_hWnd,
                nullptr,
                prc->left,
                prc->top,
                prc->right - prc->left,
                prc->bottom - prc->top,
                SWP_NOZORDER | SWP_NOACTIVATE
            );
        }
        ApplyRoundedWindowShape();
        if (m_dpiChangedCallback) {
            m_dpiChangedCallback(m_dpi, m_dpiScale, prc);
        }
        return 0;
    }

    case WM_DWMCOMPOSITIONCHANGED: {
        BOOL compositionEnabled = FALSE;
        if (SUCCEEDED(::DwmIsCompositionEnabled(&compositionEnabled)) && compositionEnabled) {
            ApplyBlur();
            ApplyRoundedWindowShape();
        } else {
            m_blurSupported = false;
        }
        if (m_paintCallback) {
            m_paintCallback(m_hWnd);
        }
        return 0;
    }

    case WM_WINDOWPOSCHANGED: {
        auto* lpwp = reinterpret_cast<WINDOWPOS*>(lParam);
        if (!(lpwp->flags & SWP_NOSIZE)) {
            float scale = (m_dpiScale > 0.0f) ? m_dpiScale : 1.0f;
            int dipWidth = static_cast<int>(std::round(lpwp->cx / scale));
            int dipHeight = static_cast<int>(std::round(lpwp->cy / scale));
            if (dipHeight > 0 && (dipHeight != m_layout.height || dipWidth != m_layout.width)) {
                m_layout.width = dipWidth;
                m_layout.height = dipHeight;
                if (m_resizeCallback) {
                    m_resizeCallback(dipWidth, dipHeight);
                }
            }
        }
        return ::DefWindowProcW(m_hWnd, uMsg, wParam, lParam);
    }

    case WM_EXITSIZEMOVE: {
        if (m_exitSizeMoveCallback) {
            m_exitSizeMoveCallback(m_layout.width, m_layout.height);
        }
        return 0;
    }

    case WM_HOTKEY: {
        if (m_hotkey.HandleHotkey(wParam, lParam)) {
            return 0;
        }
        break;
    }

    case WM_APP_TRAY: {
        m_tray.HandleTrayMessage(wParam, lParam);
        return 0;
    }

    case WM_COMMAND: {
        UINT cmdId = LOWORD(wParam);
        switch (cmdId) {
        case ID_TRAY_SHOW_HIDE:
            Show(!IsVisible());
            return 0;
        case ID_TRAY_REFRESH_TRACK:
            if (m_customMessageCallback) {
                m_customMessageCallback(WM_APP_REFRESH_TRACK, 0, 0);
            }
            return 0;
        case ID_TRAY_EXIT:
            Destroy();
            return 0;
        default:
            break;
        }
        break;
    }

    case WM_PAINT: {
        if (m_paintCallback) {
            m_paintCallback(m_hWnd);
        }
        PAINTSTRUCT ps;
        ::BeginPaint(m_hWnd, &ps);
        ::EndPaint(m_hWnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        // Layered window handles background painting via Direct2D / alpha blend
        return 1;

    case WM_DESTROY: {
        m_hotkey.Unregister();
        m_tray.Remove();
        if (m_destroyCallback) {
            m_destroyCallback();
        }
        ::PostQuitMessage(0);
        m_hWnd = nullptr;
        return 0;
    }

    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_LBUTTONDBLCLK:
    case WM_NCLBUTTONDBLCLK:
    case WM_RBUTTONUP:
    case WM_MOUSEMOVE:
    case WM_MOUSELEAVE:
    case WM_MOUSEWHEEL:
    case WM_TIMER:
    case WM_KEYDOWN:
    case WM_APP_SMTC_UPDATE:
    case WM_APP_NETEASE_UPDATE:
    case WM_APP_TRIGGER_REFETCH:
    case WM_APP_SET_TRANSPARENCY:
    case WM_APP_SET_COLOR_SCHEME:
    case WM_APP_COLOR_PALETTE:
    case WM_APP_REFRESH_TRACK:
    case WM_APP_LYRICS_LOADED:
    case WM_APP_SMTC_TIMELINE:
    case WM_APP_SET_CLICK_THROUGH: {
        if (m_customMessageCallback) {
            return m_customMessageCallback(uMsg, wParam, lParam);
        }
        break;
    }

    default:
        break;
    }

    return ::DefWindowProcW(m_hWnd, uMsg, wParam, lParam);
}

} // namespace spotcloud::window











