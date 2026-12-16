#include "render/font_manager.h"
#include <utility>

namespace spotcloud::render {

FontManager::FontManager() = default;

FontManager::~FontManager() {
    Shutdown();
}

FontManager::FontManager(FontManager&& other) noexcept {
    m_pDWriteFactory = other.m_pDWriteFactory;
    m_pEllipsisTrimming = other.m_pEllipsisTrimming;
    m_formats = std::move(other.m_formats);
    m_fontFamily = std::move(other.m_fontFamily);

    other.m_pDWriteFactory = nullptr;
    other.m_pEllipsisTrimming = nullptr;
}

FontManager& FontManager::operator=(FontManager&& other) noexcept {
    if (this != &other) {
        Shutdown();
        m_pDWriteFactory = other.m_pDWriteFactory;
        m_pEllipsisTrimming = other.m_pEllipsisTrimming;
        m_formats = std::move(other.m_formats);
        m_fontFamily = std::move(other.m_fontFamily);

        other.m_pDWriteFactory = nullptr;
        other.m_pEllipsisTrimming = nullptr;
    }
    return *this;
}

bool FontManager::Initialize() {
    if (m_pDWriteFactory) {
        return true;
    }

    HRESULT hr = ::DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(&m_pDWriteFactory)
    );
    if (FAILED(hr) || !m_pDWriteFactory) {
        return false;
    }

    // Determine font family: prefer Microsoft YaHei UI for crisp native Chinese & Latin glyph rendering
    IDWriteFontCollection* pCollection = nullptr;
    if (SUCCEEDED(m_pDWriteFactory->GetSystemFontCollection(&pCollection)) && pCollection) {
        UINT32 index = 0;
        BOOL exists = FALSE;
        pCollection->FindFamilyName(L"Microsoft YaHei UI", &index, &exists);
        if (exists) {
            m_fontFamily = L"Microsoft YaHei UI";
        } else {
            pCollection->FindFamilyName(L"Segoe UI", &index, &exists);
            if (exists) {
                m_fontFamily = L"Segoe UI";
            } else {
                m_fontFamily = L"Microsoft YaHei";
            }
        }
        pCollection->Release();
    } else {
        m_fontFamily = L"Microsoft YaHei UI";
    }

    return CreateCachedFormats();
}

void FontManager::Shutdown() noexcept {
    ReleaseResources();
}

void FontManager::ReleaseResources() noexcept {
    for (auto& [style, format] : m_formats) {
        if (format) {
            format->Release();
        }
    }
    m_formats.clear();

    if (m_pEllipsisTrimming) {
        m_pEllipsisTrimming->Release();
        m_pEllipsisTrimming = nullptr;
    }

    if (m_pDWriteFactory) {
        m_pDWriteFactory->Release();
        m_pDWriteFactory = nullptr;
    }
}

bool FontManager::CreateCachedFormats() {
    if (!m_pDWriteFactory) {
        return false;
    }

    struct FormatSpec {
        TextStyle style;
        float fontSize;
        DWRITE_FONT_WEIGHT weight;
        DWRITE_TEXT_ALIGNMENT alignment;
        bool wordWrap;
        bool ellipsis;
        float lineSpacingFactor; // 0 for default
        DWRITE_PARAGRAPH_ALIGNMENT paragraphAlignment;
    };

    const FormatSpec specs[] = {
        { TextStyle::Title,         15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,  false, true,  0.0f, DWRITE_PARAGRAPH_ALIGNMENT_CENTER },
        { TextStyle::ArtistAlbum,   12.0f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_TRAILING, false, true,  0.0f, DWRITE_PARAGRAPH_ALIGNMENT_CENTER },
        { TextStyle::Lyric,            13.0f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_CENTER,   false, true,  0.0f, DWRITE_PARAGRAPH_ALIGNMENT_CENTER },
        { TextStyle::CollapsedComment, 13.0f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_LEADING,  true,  false, 1.4f, DWRITE_PARAGRAPH_ALIGNMENT_NEAR },
        { TextStyle::CommentBody,      12.0f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_LEADING,  true,  false, 1.4f, DWRITE_PARAGRAPH_ALIGNMENT_NEAR },
        { TextStyle::CommentAuthor, 11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,  false, true,  0.0f, DWRITE_PARAGRAPH_ALIGNMENT_CENTER },
        { TextStyle::Meta,          11.0f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_LEADING,  false, false, 0.0f, DWRITE_PARAGRAPH_ALIGNMENT_CENTER },
        { TextStyle::Badge,         10.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER,   false, false, 0.0f, DWRITE_PARAGRAPH_ALIGNMENT_CENTER },
        { TextStyle::Small,         10.5f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_LEADING,  false, false, 0.0f, DWRITE_PARAGRAPH_ALIGNMENT_CENTER },
        { TextStyle::Tab,           12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,  false, false, 0.0f, DWRITE_PARAGRAPH_ALIGNMENT_CENTER },
        { TextStyle::EmptyState,    11.0f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_CENTER,   true,  false, 1.3f, DWRITE_PARAGRAPH_ALIGNMENT_CENTER }
    };

    DWRITE_TRIMMING trimming = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };

    for (const auto& spec : specs) {
        IDWriteTextFormat* pFormat = nullptr;
        HRESULT hr = m_pDWriteFactory->CreateTextFormat(
            m_fontFamily.c_str(),
            nullptr,
            spec.weight,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            spec.fontSize,
            L"zh-cn",
            &pFormat
        );
        if (FAILED(hr) || !pFormat) {
            return false;
        }

        pFormat->SetTextAlignment(spec.alignment);
        pFormat->SetParagraphAlignment(spec.paragraphAlignment);
        pFormat->SetWordWrapping(spec.wordWrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);

        if (spec.lineSpacingFactor > 0.0f) {
            float lineSpacing = spec.fontSize * spec.lineSpacingFactor;
            float baseline = lineSpacing * 0.8f;
            pFormat->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lineSpacing, baseline);
        }

        if (spec.ellipsis) {
            if (!m_pEllipsisTrimming) {
                m_pDWriteFactory->CreateEllipsisTrimmingSign(pFormat, &m_pEllipsisTrimming);
            }
            if (m_pEllipsisTrimming) {
                pFormat->SetTrimming(&trimming, m_pEllipsisTrimming);
            }
        }

        m_formats[spec.style] = pFormat;
    }

    return true;
}

IDWriteTextFormat* FontManager::GetFormat(TextStyle style) const noexcept {
    auto it = m_formats.find(style);
    if (it != m_formats.end()) {
        return it->second;
    }
    return nullptr;
}

HRESULT FontManager::CreateLayout(
    const std::wstring& text,
    TextStyle style,
    float maxWidth,
    float maxHeight,
    IDWriteTextLayout** ppLayout
) const {
    if (!m_pDWriteFactory || !ppLayout) {
        return E_POINTER;
    }
    *ppLayout = nullptr;

    if (text.empty()) {
        return E_INVALIDARG;
    }

    IDWriteTextFormat* format = GetFormat(style);
    if (!format) {
        return E_FAIL;
    }

    HRESULT hr = m_pDWriteFactory->CreateTextLayout(
        text.c_str(),
        static_cast<UINT32>(text.length()),
        format,
        maxWidth,
        maxHeight,
        ppLayout
    );

    return hr;
}

D2D1_SIZE_F FontManager::MeasureText(
    const std::wstring& text,
    TextStyle style,
    float maxWidth,
    float maxHeight
) const {
    if (text.empty()) {
        return D2D1::SizeF(0.0f, 0.0f);
    }

    IDWriteTextLayout* pLayout = nullptr;
    HRESULT hr = CreateLayout(text, style, maxWidth, maxHeight, &pLayout);
    if (FAILED(hr) || !pLayout) {
        return D2D1::SizeF(0.0f, 0.0f);
    }

    DWRITE_TEXT_METRICS metrics = {};
    pLayout->GetMetrics(&metrics);
    pLayout->Release();

    return D2D1::SizeF(metrics.widthIncludingTrailingWhitespace, metrics.height);
}

float FontManager::GetDigitEmHeight(TextStyle style) const {
    IDWriteTextFormat* format = GetFormat(style);
    if (!m_pDWriteFactory || !format) {
        return 0.0f;
    }

    const UINT32 familyLen = format->GetFontFamilyNameLength();
    if (familyLen == 0) {
        return 0.0f;
    }
    // Room for the name plus its terminator whether or not the length counts it.
    std::wstring family(familyLen + 1, L'\0');
    if (FAILED(format->GetFontFamilyName(family.data(), familyLen + 1))) {
        return 0.0f;
    }
    while (!family.empty() && family.back() == L'\0') {
        family.pop_back();
    }

    IDWriteFontCollection* pCollection = nullptr;
    if (FAILED(m_pDWriteFactory->GetSystemFontCollection(&pCollection)) || !pCollection) {
        return 0.0f;
    }

    float emHeight = 0.0f;
    UINT32 index = 0;
    BOOL exists = FALSE;
    IDWriteFontFamily* pFontFamily = nullptr;
    if (SUCCEEDED(pCollection->FindFamilyName(family.c_str(), &index, &exists)) && exists &&
        SUCCEEDED(pCollection->GetFontFamily(index, &pFontFamily)) && pFontFamily) {
        IDWriteFont* pFont = nullptr;
        if (SUCCEEDED(pFontFamily->GetFirstMatchingFont(
                format->GetFontWeight(), format->GetFontStretch(), format->GetFontStyle(), &pFont)) && pFont) {
            IDWriteFontFace* pFace = nullptr;
            if (SUCCEEDED(pFont->CreateFontFace(&pFace)) && pFace) {
                DWRITE_FONT_METRICS fontMetrics = {};
                pFace->GetMetrics(&fontMetrics);
                // Top of the "0" black box above the baseline, in design units.
                UINT32 codePoint = L'0';
                UINT16 glyphIndex = 0;
                pFace->GetGlyphIndices(&codePoint, 1, &glyphIndex);
                DWRITE_GLYPH_METRICS glyphMetrics = {};
                if (glyphIndex != 0 && fontMetrics.designUnitsPerEm > 0 &&
                    SUCCEEDED(pFace->GetDesignGlyphMetrics(&glyphIndex, 1, &glyphMetrics, FALSE))) {
                    emHeight = static_cast<float>(glyphMetrics.verticalOriginY - glyphMetrics.topSideBearing)
                        / static_cast<float>(fontMetrics.designUnitsPerEm);
                }
                pFace->Release();
            }
            pFont->Release();
        }
        pFontFamily->Release();
    }
    pCollection->Release();
    return emHeight;
}

} // namespace spotcloud::render
