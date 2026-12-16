#pragma once

#include <windows.h>
#include <shellapi.h>
#include <string>
#include <functional>

namespace spotcloud::window {

constexpr UINT WM_APP_TRAY = WM_APP + 10;

constexpr UINT ID_TRAY_SHOW_HIDE     = 1001;
constexpr UINT ID_TRAY_REFRESH_TRACK = 1002;
constexpr UINT ID_TRAY_CLICK_THROUGH = 1003;
constexpr UINT ID_TRAY_EXIT          = 1004;
// Panel opacity presets (submenu "透明度"): I (opaque) .. IIII (most transparent).
// Level index = cmd - ID_TRAY_TRANS_I.
constexpr UINT ID_TRAY_TRANS_I     = 1005;
constexpr UINT ID_TRAY_TRANS_II    = 1006;
constexpr UINT ID_TRAY_TRANS_III   = 1007;
constexpr UINT ID_TRAY_TRANS_IIII  = 1008;
constexpr int  kTrayTransparencyLevels = 4;

// Settings > 色彩方案: 常规 / 多彩.
constexpr UINT ID_TRAY_COLOR_REGULAR = 1010;
constexpr UINT ID_TRAY_COLOR_COLORFUL = 1011;
constexpr int  kTrayColorSchemeCount = 2;

inline constexpr const wchar_t* DEFAULT_TRAY_TOOLTIP = L"SpotCloud - lyric";

class TrayIcon {
public:
    using CommandCallback = std::function<void(UINT cmdId)>;

    TrayIcon();
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;
    TrayIcon(TrayIcon&& other) noexcept;
    TrayIcon& operator=(TrayIcon&& other) noexcept;

    // Initializes and adds icon to system tray
    bool Add(HWND hWnd, HICON hIcon = nullptr, const std::wstring& tooltip = DEFAULT_TRAY_TOOLTIP);

    // Removes icon from system tray
    bool Remove();

    // Updates tray tooltip text
    bool SetTooltip(const std::wstring& tooltip);

    // Updates tray icon
    bool SetIcon(HICON hIcon);

    // Checks whether tray icon is currently added
    [[nodiscard]] bool IsAdded() const noexcept { return m_added; }
    [[nodiscard]] HWND GetHwnd() const noexcept { return m_hWnd; }
    [[nodiscard]] const NOTIFYICONDATAW& GetNotifyIconData() const noexcept { return m_nid; }

    // Sets command execution callback
    void SetCommandCallback(CommandCallback cb) { m_commandCallback = std::move(cb); }

    // Handles WM_APP_TRAY message dispatched from WndProc
    bool HandleTrayMessage(WPARAM wParam, LPARAM lParam);

    // Current panel-opacity preset (0..3), only used to check the right menu entry.
    void SetTransparencyLevel(int level) noexcept { m_transparencyLevel = level; }
    [[nodiscard]] int GetTransparencyLevel() const noexcept { return m_transparencyLevel; }

    // Current colour-scheme preset (0 = 常规, 1 = 多彩), only used to check the right menu entry.
    void SetColorScheme(int scheme) noexcept { m_colorScheme = scheme; }
    [[nodiscard]] int GetColorScheme() const noexcept { return m_colorScheme; }

    // Current click-through state, used to check/uncheck "面板穿透" in the tray menu.
    void SetClickThrough(bool enabled) noexcept { m_clickThrough = enabled; }
    [[nodiscard]] bool IsClickThrough() const noexcept { return m_clickThrough; }

    // Builds the tray context popup menu (caller owns the returned HMENU and must DestroyMenu)
    [[nodiscard]] HMENU BuildContextMenu() const;

    // Displays the tray context popup menu at ptScreen
    void ShowContextMenu(POINT ptScreen);

private:
    HWND m_hWnd = nullptr;
    NOTIFYICONDATAW m_nid = {};
    HICON m_ownedIcon = nullptr;
    bool m_added = false;
    int m_transparencyLevel = 2; // 0 = I (opaque), 2 = III, 3 = IIII (most transparent)
    int m_colorScheme = 0;       // 0 = 常规, 1 = 多彩
    bool m_clickThrough = false;
    CommandCallback m_commandCallback;
};

} // namespace spotcloud::window
