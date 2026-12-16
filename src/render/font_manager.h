#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwrite.h>
#include <d2d1.h>
#include <string>
#include <unordered_map>

namespace spotcloud::render {

enum class TextStyle {
    Title,          // 15 DIP, Semi-Bold (600), single-line with ellipsis
    ArtistAlbum,    // 12 DIP, Medium (500), trailing alignment, single-line with ellipsis
    Lyric,          // 13 DIP, Medium (500), center-aligned, single-line with ellipsis
    CollapsedComment, // 13 DIP, Medium (500), line spacing 1.4x, word wrap enabled
    CommentBody,    // 12 DIP, Medium (500), line spacing 1.4x, word wrap enabled
    CommentAuthor,  // 11 DIP, Semi-Bold (600), single-line with ellipsis
    Meta,           // 11 DIP, Medium (500)
    Badge,          // 10 DIP, Semi-Bold (600)
    Small,          // 10.5 DIP, Medium (500)
    Tab,            // 12 DIP, Semi-Bold (600)
    EmptyState      // 11 DIP, Medium (500), center-aligned
};

class FontManager {
public:
    FontManager();
    ~FontManager();

    // Non-copyable
    FontManager(const FontManager&) = delete;
    FontManager& operator=(const FontManager&) = delete;

    // Movable
    FontManager(FontManager&& other) noexcept;
    FontManager& operator=(FontManager&& other) noexcept;

    bool Initialize();
    void Shutdown() noexcept;

    [[nodiscard]] IDWriteFactory* GetFactory() const noexcept { return m_pDWriteFactory; }
    [[nodiscard]] IDWriteTextFormat* GetFormat(TextStyle style) const noexcept;
    [[nodiscard]] const std::wstring& GetFontFamily() const noexcept { return m_fontFamily; }

    // Creates an IDWriteTextLayout for custom formatted text or measurement
    HRESULT CreateLayout(
        const std::wstring& text,
        TextStyle style,
        float maxWidth,
        float maxHeight,
        IDWriteTextLayout** ppLayout
    ) const;

    // Measures exact bounding box for text
    [[nodiscard]] D2D1_SIZE_F MeasureText(
        const std::wstring& text,
        TextStyle style,
        float maxWidth = 10000.0f,
        float maxHeight = 10000.0f
    ) const;

    // Height of the digit "0" above the baseline for `style`'s font, as a fraction of the em
    // size. 0 when the font face or its metrics are unavailable.
    [[nodiscard]] float GetDigitEmHeight(TextStyle style) const;

private:
    void ReleaseResources() noexcept;
    bool CreateCachedFormats();

    IDWriteFactory* m_pDWriteFactory = nullptr;
    IDWriteInlineObject* m_pEllipsisTrimming = nullptr;
    std::unordered_map<TextStyle, IDWriteTextFormat*> m_formats;
    std::wstring m_fontFamily = L"Segoe UI";
};

} // namespace spotcloud::render
