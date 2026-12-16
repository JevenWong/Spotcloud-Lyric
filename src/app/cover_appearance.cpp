#include "app/cover_appearance.h"

#include "utils/color_palette.h"
#include "window/window.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace spotcloud::app {

namespace {

int ColorByte(float value) {
    return static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

// "#RRGGBB" for the palette algorithm's string interface.
std::string ColorToHex(const D2D1_COLOR_F& color) {
    char buffer[8] = {};
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X",
                  ColorByte(color.r), ColorByte(color.g), ColorByte(color.b));
    return std::string(buffer);
}

bool HexToColor(const std::string& hex, D2D1_COLOR_F& out) {
    if (hex.size() != 7 || hex[0] != '#') {
        return false;
    }
    auto nibble = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        return -1;
    };
    int channels[3] = {};
    for (int i = 0; i < 3; ++i) {
        const int high = nibble(hex[1 + i * 2]);
        const int low = nibble(hex[2 + i * 2]);
        if (high < 0 || low < 0) {
            return false;
        }
        channels[i] = high * 16 + low;
    }
    out = D2D1_COLOR_F{
        static_cast<float>(channels[0]) / 255.0f,
        static_cast<float>(channels[1]) / 255.0f,
        static_cast<float>(channels[2]) / 255.0f,
        1.0f
    };
    return true;
}

std::string MakeCoverCacheKey(const std::vector<uint8_t>& bytes) {
    const uint64_t hash = spotcloud::smtc::ComputeCoverFnv1a64(bytes.data(), bytes.size());
    char buf[48] = {};
    std::snprintf(buf, sizeof(buf), "%zu:%016llx", bytes.size(), static_cast<unsigned long long>(hash));
    return std::string(buf);
}

} // namespace

bool CoverAppearanceManager::IsPlaceholderCover(const std::vector<uint8_t>& bytes) const {
    return m_coverDetector.IsPlaceholder(bytes);
}

spotcloud::render::AlbumPalette CoverAppearanceManager::LookupOrExtractPalette(
    const std::string& coverKey,
    const std::vector<uint8_t>& bytes,
    spotcloud::render::D2DRenderer& renderer
) {
    if (auto pit = m_coverPaletteCache.find(coverKey); pit != m_coverPaletteCache.end()) {
        return pit->second;
    }

    spotcloud::render::AlbumPalette palette;
    if (SUCCEEDED(renderer.GetImageCache().LoadBitmapFromMemory(
            renderer.GetRenderTarget(),
            bytes.data(), bytes.size(),
            56, 56, nullptr, &palette))) {
        if (m_coverPaletteCache.size() >= spotcloud::render::ImageCache::kDefaultCapacity) {
            m_coverPaletteCache.clear();
        }
        m_coverPaletteCache[coverKey] = palette;
    }
    return palette;
}

void CoverAppearanceManager::ApplyCoverBytes(
    const std::vector<uint8_t>& bytes,
    uint32_t coverDecodeSize,
    spotcloud::render::D2DRenderer& renderer,
    spotcloud::render::D2DRenderContext& renderCtx,
    spotcloud::render::RenderState& renderState
) {
    if (bytes.empty()) {
        m_lastCoverBytes.clear();
        spotcloud::render::SetRenderContextCoverBitmap(renderCtx, nullptr);
        renderState.titleColor = kDefaultTitleColor;
        renderState.accentColor = kDefaultAccentColor;
        renderState.coverPaletteValid = false;
        return;
    }

    if (&m_lastCoverBytes != &bytes) {
        m_lastCoverBytes = bytes;
    }
    const bool wantPalette = (renderState.colorScheme == spotcloud::render::ColorScheme::Colorful);
    const std::string coverKey = MakeCoverCacheKey(bytes);

    auto applyPalette = [&renderState](const spotcloud::render::AlbumPalette& palette) {
        renderState.titleColor = palette.valid ? palette.primary : kDefaultTitleColor;
        renderState.accentColor = palette.valid ? palette.accent : kDefaultAccentColor;
        renderState.coverPaletteValid = palette.valid;
    };

    if (auto cachedBmp = renderer.GetImageCache().Get(coverKey)) {
        spotcloud::render::SetRenderContextCoverBitmap(renderCtx, cachedBmp.Get());
        if (wantPalette) {
            applyPalette(LookupOrExtractPalette(coverKey, bytes, renderer));
        } else {
            renderState.titleColor = kDefaultTitleColor;
            renderState.accentColor = kDefaultAccentColor;
            renderState.coverPaletteValid = false;
        }
        return;
    }

    ID2D1Bitmap* pBmp = nullptr;
    spotcloud::render::AlbumPalette palette;
    const HRESULT hr = renderer.GetImageCache().LoadBitmapFromMemory(
        renderer.GetRenderTarget(),
        bytes.data(),
        bytes.size(),
        coverDecodeSize, coverDecodeSize,
        &pBmp,
        wantPalette ? &palette : nullptr
    );
    if (SUCCEEDED(hr) && pBmp) {
        renderer.GetImageCache().Put(coverKey, pBmp);
        spotcloud::render::SetRenderContextCoverBitmap(renderCtx, pBmp);
        pBmp->Release();
        if (wantPalette) {
            if (m_coverPaletteCache.size() >= spotcloud::render::ImageCache::kDefaultCapacity) {
                m_coverPaletteCache.clear();
            }
            m_coverPaletteCache[coverKey] = palette;
        }
        applyPalette(palette);
    } else {
        spotcloud::render::SetRenderContextCoverBitmap(renderCtx, nullptr);
        renderState.titleColor = kDefaultTitleColor;
        renderState.accentColor = kDefaultAccentColor;
        renderState.coverPaletteValid = false;
    }
}

void CoverAppearanceManager::EnsureCoverPaletteForColorful(
    spotcloud::render::D2DRenderer& renderer,
    spotcloud::render::RenderState& renderState
) {
    if (renderState.coverPaletteValid || m_lastCoverBytes.empty()) {
        return;
    }

    const std::string coverKey = MakeCoverCacheKey(m_lastCoverBytes);
    const spotcloud::render::AlbumPalette palette = LookupOrExtractPalette(coverKey, m_lastCoverBytes, renderer);
    if (palette.valid) {
        renderState.titleColor = palette.primary;
        renderState.accentColor = palette.accent;
        renderState.coverPaletteValid = true;
    }
}

void CoverAppearanceManager::RefreshColorSchemeColors(
    spotcloud::render::RenderState& renderState,
    const std::wstring& trackKey,
    HWND hwnd,
    const AsyncTaskDispatcher& dispatcher
) {
    namespace render = spotcloud::render;

    // Regular scheme, or a cover without a usable primary/accent pair: fixed panel + white text.
    if (renderState.colorScheme != render::ColorScheme::Colorful ||
        !renderState.coverPaletteValid) {
        ++m_colorRequestSeq; // No in-flight result may paint colors for this state
        renderState.panelColor = render::kPanelBaseColor;
        renderState.commentColor = kDefaultCommentColor;
        return;
    }

    // colorA = cover primary (already tuned for text), colorB = cover accent.
    const std::string hexA = ColorToHex(renderState.titleColor);
    const std::string hexB = ColorToHex(renderState.accentColor);

    if (m_colorfulCache.valid &&
        m_colorfulCache.hexA == hexA && m_colorfulCache.hexB == hexB) {
        renderState.panelColor = m_colorfulCache.colorD;
        renderState.commentColor = kDefaultCommentColor;
        return;
    }

    // The search in utils/color_palette.cpp walks a dense OKLCH grid, so keep it off the UI
    // thread. requestSeq + trackKey discard results for superseded tracks/schemes.
    const uint64_t seq = ++m_colorRequestSeq;
    const bool launched = dispatcher.LaunchDetached(
        [hwnd, seq, trackKey, hexA, hexB](const AsyncTaskDispatcher::AsyncContext& ctx) {
            // The algorithm fixes comment text to white and derives the panel from A, B + white.
            palette::Config cfg;
            const auto generated = palette::generate(hexA, hexB, cfg);
            if (ctx.cancelled.load()) return;

            auto payload = std::make_unique<ColorfulPalettePayload>();
            payload->requestSeq = seq;
            payload->trackKey = trackKey;
            payload->hexA = hexA;
            payload->hexB = hexB;
            if (generated && HexToColor(generated->colorD, payload->colorD)) {
                payload->valid = true;
            }

            PostAppPayload(hwnd, spotcloud::window::WM_APP_COLOR_PALETTE, std::move(payload));
        });
    if (!launched) {
        // Thread creation failed: stay on the regular colours rather than showing stale ones.
        renderState.panelColor = render::kPanelBaseColor;
        renderState.commentColor = kDefaultCommentColor;
    }
}

bool CoverAppearanceManager::HandleColorfulPalette(
    std::unique_ptr<ColorfulPalettePayload> payload,
    spotcloud::render::RenderState& renderState,
    const std::wstring& currentTrackKey
) {
    if (!payload) {
        return false;
    }
    if (payload->requestSeq != m_colorRequestSeq) {
        return false; // A newer request (track or scheme change) superseded this one
    }
    if (renderState.colorScheme != spotcloud::render::ColorScheme::Colorful) {
        return false;
    }
    if (payload->trackKey != currentTrackKey) {
        return false;
    }

    if (!payload->valid) {
        renderState.panelColor = spotcloud::render::kPanelBaseColor;
        renderState.commentColor = kDefaultCommentColor;
        return true;
    }

    m_colorfulCache.hexA = payload->hexA;
    m_colorfulCache.hexB = payload->hexB;
    m_colorfulCache.colorD = payload->colorD;
    m_colorfulCache.valid = true;

    renderState.panelColor = payload->colorD;
    renderState.commentColor = kDefaultCommentColor;
    return true;
}

} // namespace spotcloud::app
