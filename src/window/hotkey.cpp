#include "window/hotkey.h"

namespace spotcloud::window {

HotkeyManager::HotkeyManager() = default;

HotkeyManager::~HotkeyManager() {
    Unregister();
}

HotkeyManager::HotkeyManager(HotkeyManager&& other) noexcept
    : m_hWnd(other.m_hWnd)
    , m_hotkeyId(other.m_hotkeyId)
    , m_modifiers(other.m_modifiers)
    , m_vk(other.m_vk)
    , m_isRegistered(other.m_isRegistered)
    , m_callback(std::move(other.m_callback)) {
    other.m_hWnd = nullptr;
    other.m_hotkeyId = 0;
    other.m_modifiers = 0;
    other.m_vk = 0;
    other.m_isRegistered = false;
}

HotkeyManager& HotkeyManager::operator=(HotkeyManager&& other) noexcept {
    if (this != &other) {
        Unregister();
        m_hWnd = other.m_hWnd;
        m_hotkeyId = other.m_hotkeyId;
        m_modifiers = other.m_modifiers;
        m_vk = other.m_vk;
        m_isRegistered = other.m_isRegistered;
        m_callback = std::move(other.m_callback);

        other.m_hWnd = nullptr;
        other.m_hotkeyId = 0;
        other.m_modifiers = 0;
        other.m_vk = 0;
        other.m_isRegistered = false;
    }
    return *this;
}

bool HotkeyManager::Register(HWND hWnd, int hotkeyId, UINT modifiers, UINT vk) {
    if (m_isRegistered) {
        Unregister();
    }

    if (!hWnd || !::IsWindow(hWnd)) {
        return false;
    }

    if (::RegisterHotKey(hWnd, hotkeyId, modifiers, vk)) {
        m_hWnd = hWnd;
        m_hotkeyId = hotkeyId;
        m_modifiers = modifiers;
        m_vk = vk;
        m_isRegistered = true;
        return true;
    }

    return false;
}

bool HotkeyManager::Unregister() {
    if (m_isRegistered && m_hWnd) {
        ::UnregisterHotKey(m_hWnd, m_hotkeyId);
        m_isRegistered = false;
        m_hWnd = nullptr;
        m_hotkeyId = 0;
        m_modifiers = 0;
        m_vk = 0;
        return true;
    }
    return false;
}

bool HotkeyManager::HandleHotkey(WPARAM wParam, LPARAM /*lParam*/) {
    const int hotkeyId = static_cast<int>(wParam);
    if (m_isRegistered && hotkeyId == m_hotkeyId) {
        if (m_callback) {
            m_callback(m_hotkeyId);
        }
        return true;
    }
    return false;
}

} // namespace spotcloud::window
