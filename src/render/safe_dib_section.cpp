#include "render/safe_dib_section.h"
#include <utility>

namespace spotcloud::render {

SafeDIBSection::SafeDIBSection(SafeDIBSection&& other) noexcept {
    MoveFrom(std::move(other));
}

SafeDIBSection& SafeDIBSection::operator=(SafeDIBSection&& other) noexcept {
    if (this != &other) {
        Release();
        MoveFrom(std::move(other));
    }
    return *this;
}

void SafeDIBSection::MoveFrom(SafeDIBSection&& other) noexcept {
    m_hBitmap = other.m_hBitmap;
    m_hdcMem = other.m_hdcMem;
    m_hOldBitmap = other.m_hOldBitmap;
    m_pBits = other.m_pBits;
    m_width = other.m_width;
    m_height = other.m_height;

    other.m_hBitmap = nullptr;
    other.m_hdcMem = nullptr;
    other.m_hOldBitmap = nullptr;
    other.m_pBits = nullptr;
    other.m_width = 0;
    other.m_height = 0;
}

bool SafeDIBSection::Allocate(HDC hdcScreen, int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }

    // Release any previously held resources
    Release();

    m_hdcMem = ::CreateCompatibleDC(hdcScreen);
    if (!m_hdcMem) {
        return false;
    }

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height; // Top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    m_hBitmap = ::CreateDIBSection(m_hdcMem, &bmi, DIB_RGB_COLORS, &m_pBits, nullptr, 0);
    if (!m_hBitmap || !m_pBits) {
        Release();
        return false;
    }

    // Save previous stock bitmap so we can restore it before deletion
    m_hOldBitmap = static_cast<HBITMAP>(::SelectObject(m_hdcMem, m_hBitmap));
    if (!m_hOldBitmap) {
        Release();
        return false;
    }

    m_width = width;
    m_height = height;
    return true;
}

void SafeDIBSection::Release() noexcept {
    if (m_hdcMem && m_hOldBitmap) {
        ::SelectObject(m_hdcMem, m_hOldBitmap);
        m_hOldBitmap = nullptr;
    }
    if (m_hBitmap) {
        ::DeleteObject(m_hBitmap);
        m_hBitmap = nullptr;
    }
    if (m_hdcMem) {
        ::DeleteDC(m_hdcMem);
        m_hdcMem = nullptr;
    }
    m_pBits = nullptr;
    m_width = 0;
    m_height = 0;
}

} // namespace spotcloud::render
