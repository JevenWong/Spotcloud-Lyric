#include "window/tray.h"
#include <cstring>

namespace spotcloud::window {

TrayIcon::TrayIcon() {
    std::memset(&m_nid, 0, sizeof(m_nid));
    m_nid.cbSize = sizeof(NOTIFYICONDATAW);
}

TrayIcon::~TrayIcon() {
    Remove();
}

TrayIcon::TrayIcon(TrayIcon&& other) noexcept
    : m_hWnd(other.m_hWnd)
    , m_nid(other.m_nid)
    , m_ownedIcon(other.m_ownedIcon)
    , m_added(other.m_added)
    , m_commandCallback(std::move(other.m_commandCallback)) {
    other.m_hWnd = nullptr;
    other.m_ownedIcon = nullptr;
    other.m_added = false;
    std::memset(&other.m_nid, 0, sizeof(other.m_nid));
    other.m_nid.cbSize = sizeof(NOTIFYICONDATAW);
}

TrayIcon& TrayIcon::operator=(TrayIcon&& other) noexcept {
    if (this != &other) {
        Remove();
        m_hWnd = other.m_hWnd;
        m_nid = other.m_nid;
        m_ownedIcon = other.m_ownedIcon;
        m_added = other.m_added;
        m_commandCallback = std::move(other.m_commandCallback);

        other.m_hWnd = nullptr;
        other.m_ownedIcon = nullptr;
        other.m_added = false;
        std::memset(&other.m_nid, 0, sizeof(other.m_nid));
        other.m_nid.cbSize = sizeof(NOTIFYICONDATAW);
    }
    return *this;
}

bool TrayIcon::Add(HWND hWnd, HICON hIcon, const std::wstring& tooltip) {
    if (m_added) {
        Remove();
    }

    if (!hWnd || !::IsWindow(hWnd)) {
        return false;
    }

    m_hWnd = hWnd;
    std::memset(&m_nid, 0, sizeof(m_nid));
    m_nid.cbSize = sizeof(NOTIFYICONDATAW);
    m_nid.hWnd = hWnd;
    m_nid.uID = 1;
    m_nid.uFlags = NIF_MESSAGE | NIF_TIP;
    m_nid.uCallbackMessage = WM_APP_TRAY;

    if (hIcon) {
        m_nid.hIcon = hIcon;
        m_nid.uFlags |= NIF_ICON;
    } else {
        // Try loading application icon from embedded resource, then file fallback, then IDI_APPLICATION
        HMODULE hInst = ::GetModuleHandleW(nullptr);
        m_nid.hIcon = static_cast<HICON>(::LoadImageW(
            hInst,
            MAKEINTRESOURCEW(101),
            IMAGE_ICON,
            ::GetSystemMetrics(SM_CXSMICON),
            ::GetSystemMetrics(SM_CYSMICON),
            LR_DEFAULTCOLOR
        ));
        if (!m_nid.hIcon) {
            m_nid.hIcon = static_cast<HICON>(::LoadImageW(
                nullptr,
                L"resources\\app.ico",
                IMAGE_ICON,
                ::GetSystemMetrics(SM_CXSMICON),
                ::GetSystemMetrics(SM_CYSMICON),
                LR_LOADFROMFILE | LR_DEFAULTCOLOR
            ));
        }
        if (!m_nid.hIcon) {
            m_nid.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
        } else {
            m_ownedIcon = m_nid.hIcon;
        }
        if (m_nid.hIcon) {
            m_nid.uFlags |= NIF_ICON;
        }
    }

    wcsncpy_s(m_nid.szTip, tooltip.c_str(), _countof(m_nid.szTip) - 1);

    if (::Shell_NotifyIconW(NIM_ADD, &m_nid)) {
        m_added = true;
        return true;
    }

    if (m_ownedIcon) {
        ::DestroyIcon(m_ownedIcon);
        m_ownedIcon = nullptr;
        m_nid.hIcon = nullptr;
    }
    return false;
}

bool TrayIcon::Remove() {
    bool removed = false;
    if (m_added && m_hWnd) {
        ::Shell_NotifyIconW(NIM_DELETE, &m_nid);
        m_added = false;
        m_hWnd = nullptr;
        removed = true;
    }
    if (m_ownedIcon) {
        ::DestroyIcon(m_ownedIcon);
        m_ownedIcon = nullptr;
        m_nid.hIcon = nullptr;
    }
    return removed;
}

bool TrayIcon::SetTooltip(const std::wstring& tooltip) {
    wcsncpy_s(m_nid.szTip, tooltip.c_str(), _countof(m_nid.szTip) - 1);
    m_nid.uFlags |= NIF_TIP;

    if (m_added && m_hWnd) {
        return ::Shell_NotifyIconW(NIM_MODIFY, &m_nid) != FALSE;
    }
    return true;
}

bool TrayIcon::SetIcon(HICON hIcon) {
    m_nid.hIcon = hIcon;
    if (hIcon) {
        m_nid.uFlags |= NIF_ICON;
    } else {
        m_nid.uFlags &= ~NIF_ICON;
    }

    if (m_added && m_hWnd) {
        return ::Shell_NotifyIconW(NIM_MODIFY, &m_nid) != FALSE;
    }
    return true;
}

HMENU TrayIcon::BuildContextMenu() const {
    HMENU hMenu = ::CreatePopupMenu();
    if (!hMenu) {
        return nullptr;
    }

    ::AppendMenuW(hMenu, MF_STRING, ID_TRAY_SHOW_HIDE, L"显示/隐藏");

    const UINT clickThroughFlags = MF_STRING | (m_clickThrough ? MF_CHECKED : MF_UNCHECKED);
    ::AppendMenuW(hMenu, clickThroughFlags, ID_TRAY_CLICK_THROUGH, L"面板穿透");

    ::AppendMenuW(hMenu, MF_STRING, ID_TRAY_REFRESH_TRACK, L"状态刷新");

    // Colour scheme submenu directly in the tray menu; the active scheme gets a check mark.
    HMENU hColorMenu = ::CreatePopupMenu();
    if (hColorMenu) {
        const UINT regularFlags = MF_STRING | (m_colorScheme == 0 ? MF_CHECKED : MF_UNCHECKED);
        const UINT colorfulFlags = MF_STRING | (m_colorScheme == 1 ? MF_CHECKED : MF_UNCHECKED);
        ::AppendMenuW(hColorMenu, regularFlags, ID_TRAY_COLOR_REGULAR, L"常规");
        ::AppendMenuW(hColorMenu, colorfulFlags, ID_TRAY_COLOR_COLORFUL, L"多彩");
        ::AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hColorMenu), L"色彩方案");
    }

    // Panel opacity submenu; the active preset gets a check mark. The most transparent preset is
    // listed first so the menu reads from "most transparent" down to "opaque".
    HMENU hTransMenu = ::CreatePopupMenu();
    if (hTransMenu) {
        struct TransparencyEntry {
            int level;
            const wchar_t* label;
        };
        constexpr TransparencyEntry entries[kTrayTransparencyLevels] = {
            {3, L"IIII"},
            {2, L"III"},
            {1, L"II"},
            {0, L"I"},
        };
        for (const auto& entry : entries) {
            const UINT flags = MF_STRING |
                (m_transparencyLevel == entry.level ? MF_CHECKED : MF_UNCHECKED);
            ::AppendMenuW(hTransMenu, flags,
                          ID_TRAY_TRANS_I + static_cast<UINT>(entry.level), entry.label);
        }
        ::AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hTransMenu), L"透明度");
    }

    // Tips submenu: positioned directly below "透明度".
    HMENU hTipsMenu = ::CreatePopupMenu();
    if (hTipsMenu) {
        ::AppendMenuW(hTipsMenu, MF_STRING, 0, L"双击专辑封面可隐藏面板");
        ::AppendMenuW(hTipsMenu, MF_STRING, 0, L"双击歌曲名可跳转至歌曲网页");
        ::AppendMenuW(hTipsMenu, MF_STRING, 0, L"单击评论的左右半区可切换评论");
        ::AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hTipsMenu), L"Tips");
    }

    ::AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(hMenu, MF_STRING, ID_TRAY_EXIT, L"退出 spotcloud-lyric");
    return hMenu;
}

void TrayIcon::ShowContextMenu(POINT ptScreen) {
    if (!m_hWnd || !::IsWindow(m_hWnd)) {
        return;
    }

    HMENU hMenu = BuildContextMenu();
    if (!hMenu) {
        return;
    }

    // Per Win32 documentation: SetForegroundWindow must be called prior to TrackPopupMenuEx,
    // and PostMessage(WM_NULL) must follow to dismiss the menu correctly on click outside.
    ::SetForegroundWindow(m_hWnd);
    UINT cmd = ::TrackPopupMenuEx(
        hMenu,
        TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
        ptScreen.x,
        ptScreen.y,
        m_hWnd,
        nullptr
    );
    ::PostMessageW(m_hWnd, WM_NULL, 0, 0);
    ::DestroyMenu(hMenu);

    if (cmd != 0) {
        if (m_commandCallback) {
            m_commandCallback(cmd);
        } else {
            ::PostMessageW(m_hWnd, WM_COMMAND, MAKEWPARAM(cmd, 0), 0);
        }
    }
}

bool TrayIcon::HandleTrayMessage(WPARAM /*wParam*/, LPARAM lParam) {
    UINT msg = LOWORD(lParam);
    if (msg == WM_RBUTTONUP || msg == WM_CONTEXTMENU) {
        POINT pt;
        ::GetCursorPos(&pt);
        ShowContextMenu(pt);
        return true;
    }
    if (msg == WM_LBUTTONUP || msg == WM_LBUTTONDBLCLK) {
        if (m_commandCallback) {
            m_commandCallback(ID_TRAY_SHOW_HIDE);
        } else if (m_hWnd) {
            ::PostMessageW(m_hWnd, WM_COMMAND, MAKEWPARAM(ID_TRAY_SHOW_HIDE, 0), 0);
        }
        return true;
    }
    return false;
}

} // namespace spotcloud::window
