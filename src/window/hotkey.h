#pragma once

#include <windows.h>
#include <functional>

namespace spotcloud::window {

constexpr int ID_HOTKEY_PIN_LOCK = 9001;

class HotkeyManager {
public:
    using HotkeyCallback = std::function<void(int hotkeyId)>;

    HotkeyManager();
    ~HotkeyManager();

    HotkeyManager(const HotkeyManager&) = delete;
    HotkeyManager& operator=(const HotkeyManager&) = delete;
    HotkeyManager(HotkeyManager&& other) noexcept;
    HotkeyManager& operator=(HotkeyManager&& other) noexcept;

    // Registers the global hotkey (default: Ctrl+Shift+L, id: ID_HOTKEY_PIN_LOCK)
    bool Register(HWND hWnd, int hotkeyId = ID_HOTKEY_PIN_LOCK, UINT modifiers = MOD_CONTROL | MOD_SHIFT, UINT vk = 'L');

    // Unregisters the active hotkey
    bool Unregister();

    // Query registration status
    [[nodiscard]] bool IsRegistered() const noexcept { return m_isRegistered; }
    [[nodiscard]] int GetHotkeyId() const noexcept { return m_hotkeyId; }
    [[nodiscard]] HWND GetHwnd() const noexcept { return m_hWnd; }
    [[nodiscard]] UINT GetModifiers() const noexcept { return m_modifiers; }
    [[nodiscard]] UINT GetVk() const noexcept { return m_vk; }

    // Sets callback to invoke when hotkey fires
    void SetCallback(HotkeyCallback callback) { m_callback = std::move(callback); }

    // Evaluates WM_HOTKEY message; returns true if handled
    bool HandleHotkey(WPARAM wParam, LPARAM lParam);

private:
    HWND m_hWnd = nullptr;
    int m_hotkeyId = 0;
    UINT m_modifiers = 0;
    UINT m_vk = 0;
    bool m_isRegistered = false;
    HotkeyCallback m_callback;
};

} // namespace spotcloud::window
