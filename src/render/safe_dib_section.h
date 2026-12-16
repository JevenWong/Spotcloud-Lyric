#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace spotcloud::render {

class SafeDIBSection {
public:
    SafeDIBSection() noexcept = default;
    ~SafeDIBSection() noexcept { Release(); }

    // Non-copyable
    SafeDIBSection(const SafeDIBSection&) = delete;
    SafeDIBSection& operator=(const SafeDIBSection&) = delete;

    // Movable
    SafeDIBSection(SafeDIBSection&& other) noexcept;
    SafeDIBSection& operator=(SafeDIBSection&& other) noexcept;

    // Allocates top-down 32-bit premultiplied ARGB DIBSection
    bool Allocate(HDC hdcScreen, int width, int height);

    // Releases GDI handles with stock bitmap restoration
    void Release() noexcept;

    [[nodiscard]] HDC GetDC() const noexcept { return m_hdcMem; }
    [[nodiscard]] HBITMAP GetBitmap() const noexcept { return m_hBitmap; }
    [[nodiscard]] void* GetBits() const noexcept { return m_pBits; }
    [[nodiscard]] int GetWidth() const noexcept { return m_width; }
    [[nodiscard]] int GetHeight() const noexcept { return m_height; }
    [[nodiscard]] bool IsValid() const noexcept {
        return m_hBitmap != nullptr && m_hdcMem != nullptr && m_pBits != nullptr;
    }

private:
    void MoveFrom(SafeDIBSection&& other) noexcept;

    HBITMAP m_hBitmap = nullptr;
    HDC m_hdcMem = nullptr;
    HBITMAP m_hOldBitmap = nullptr;
    void* m_pBits = nullptr;
    int m_width = 0;
    int m_height = 0;
};

} // namespace spotcloud::render
