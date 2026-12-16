#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <utility>
#include <type_traits>

namespace spotcloud::utils {

// Safe COM object release
template <typename T>
inline void SafeRelease(T*& ptr) noexcept {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

// ScopeExit / FinalAction RAII cleanup guard
template <typename F>
class ScopeExit {
public:
    explicit ScopeExit(F&& f) noexcept : m_action(std::move(f)), m_active(true) {}
    explicit ScopeExit(const F& f) noexcept : m_action(f), m_active(true) {}
    ~ScopeExit() noexcept {
        if (m_active) {
            m_action();
        }
    }

    ScopeExit(const ScopeExit&) = delete;
    ScopeExit& operator=(const ScopeExit&) = delete;

    ScopeExit(ScopeExit&& other) noexcept
        : m_action(std::move(other.m_action)), m_active(other.m_active) {
        other.m_active = false;
    }

    ScopeExit& operator=(ScopeExit&& other) noexcept {
        if (this != &other) {
            if (m_active) {
                m_action();
            }
            m_action = std::move(other.m_action);
            m_active = other.m_active;
            other.m_active = false;
        }
        return *this;
    }

    void Dismiss() noexcept { m_active = false; }

private:
    F m_action;
    bool m_active;
};

template <typename F>
[[nodiscard]] inline auto MakeScopeExit(F&& f) {
    return ScopeExit<std::decay_t<F>>(std::forward<F>(f));
}

// GdiObjectHandle wraps any HGDIOBJ (HBITMAP, HFONT, HBRUSH, HPEN, HRGN, etc.)
class GdiObjectHandle {
public:
    constexpr GdiObjectHandle() noexcept : m_handle(nullptr) {}
    explicit GdiObjectHandle(HGDIOBJ handle) noexcept : m_handle(handle) {}
    ~GdiObjectHandle() noexcept { Reset(); }

    GdiObjectHandle(const GdiObjectHandle&) = delete;
    GdiObjectHandle& operator=(const GdiObjectHandle&) = delete;

    GdiObjectHandle(GdiObjectHandle&& other) noexcept : m_handle(other.Release()) {}
    GdiObjectHandle& operator=(GdiObjectHandle&& other) noexcept {
        if (this != &other) {
            Reset(other.Release());
        }
        return *this;
    }

    void Reset(HGDIOBJ handle = nullptr) noexcept {
        if (m_handle) {
            ::DeleteObject(m_handle);
        }
        m_handle = handle;
    }

    [[nodiscard]] HGDIOBJ Release() noexcept {
        HGDIOBJ h = m_handle;
        m_handle = nullptr;
        return h;
    }

    [[nodiscard]] HGDIOBJ Get() const noexcept { return m_handle; }
    explicit operator bool() const noexcept { return m_handle != nullptr; }

    template <typename T>
    [[nodiscard]] T As() const noexcept { return reinterpret_cast<T>(m_handle); }

private:
    HGDIOBJ m_handle = nullptr;
};

// GdiDcHandle wraps HDC created by CreateCompatibleDC or CreateDC, requiring DeleteDC
class GdiDcHandle {
public:
    constexpr GdiDcHandle() noexcept : m_hdc(nullptr) {}
    explicit GdiDcHandle(HDC hdc) noexcept : m_hdc(hdc) {}
    ~GdiDcHandle() noexcept { Reset(); }

    GdiDcHandle(const GdiDcHandle&) = delete;
    GdiDcHandle& operator=(const GdiDcHandle&) = delete;

    GdiDcHandle(GdiDcHandle&& other) noexcept : m_hdc(other.Release()) {}
    GdiDcHandle& operator=(GdiDcHandle&& other) noexcept {
        if (this != &other) {
            Reset(other.Release());
        }
        return *this;
    }

    void Reset(HDC hdc = nullptr) noexcept {
        if (m_hdc) {
            ::DeleteDC(m_hdc);
        }
        m_hdc = hdc;
    }

    [[nodiscard]] HDC Release() noexcept {
        HDC h = m_hdc;
        m_hdc = nullptr;
        return h;
    }

    [[nodiscard]] HDC Get() const noexcept { return m_hdc; }
    explicit operator bool() const noexcept { return m_hdc != nullptr; }

private:
    HDC m_hdc = nullptr;
};

// GdiSelectObjectScope restores original GDI object upon exit
class GdiSelectObjectScope {
public:
    GdiSelectObjectScope(HDC hdc, HGDIOBJ hObj) noexcept
        : m_hdc(hdc), m_oldObj(::SelectObject(hdc, hObj)) {}

    ~GdiSelectObjectScope() noexcept {
        if (m_hdc && m_oldObj) {
            ::SelectObject(m_hdc, m_oldObj);
        }
    }

    GdiSelectObjectScope(const GdiSelectObjectScope&) = delete;
    GdiSelectObjectScope& operator=(const GdiSelectObjectScope&) = delete;

    [[nodiscard]] HGDIOBJ GetOldObject() const noexcept { return m_oldObj; }

private:
    HDC m_hdc = nullptr;
    HGDIOBJ m_oldObj = nullptr;
};

} // namespace spotcloud::utils
