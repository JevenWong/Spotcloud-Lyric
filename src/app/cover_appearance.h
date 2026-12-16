#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "app/async_tasks.h"
#include "render/album_palette.h"
#include "render/d2d_renderer.h"
#include "render/ui_components.h"
#include "smtc/cover_detector.h"

namespace spotcloud::app {

// Song-title colour until the cover palette provides a usable primary hue.
inline constexpr D2D1_COLOR_F kDefaultTitleColor{ 1.0f, 1.0f, 1.0f, 1.0f };
// Accent fallback (white) used when a cover has no usable hue.
inline constexpr D2D1_COLOR_F kDefaultAccentColor{ 1.0f, 1.0f, 1.0f, 1.0f };
// Comment text in the regular scheme (and the fallback when no colorful palette is available).
inline constexpr D2D1_COLOR_F kDefaultCommentColor{ 1.0f, 1.0f, 1.0f, 1.0f };

// Result of the colorD search, posted back from a worker thread because the exhaustive search in
// utils/color_palette.cpp walks a dense OKLCH grid. Comment text is fixed white; only the panel
// colour is carried here.
struct ColorfulPalettePayload {
    uint64_t requestSeq = 0;
    std::wstring trackKey;
    std::string hexA;
    std::string hexB;
    bool valid = false;
    D2D1_COLOR_F colorD{};
};

// Manages album cover decoding, cover palette extraction/caching, placeholder detection,
// and async Colorful-scheme panel colour generation.
class CoverAppearanceManager {
public:
    // Decodes cover bytes into renderCtx.coverBitmap (using ImageCache) and updates cover palette colors.
    void ApplyCoverBytes(
        const std::vector<uint8_t>& bytes,
        uint32_t coverDecodeSize,
        spotcloud::render::D2DRenderer& renderer,
        spotcloud::render::D2DRenderContext& renderCtx,
        spotcloud::render::RenderState& renderState
    );

    // Re-extracts colorA/colorB from the cached cover bytes when switching from Regular to
    // Colorful; Regular never runs palette extraction.
    void EnsureCoverPaletteForColorful(
        spotcloud::render::D2DRenderer& renderer,
        spotcloud::render::RenderState& renderState
    );

    // Resolves renderState.panelColor for the active scheme (comment text stays white). The Colorful
    // scheme runs palette::generate() on a worker thread when the current cover pair is not cached.
    void RefreshColorSchemeColors(
        spotcloud::render::RenderState& renderState,
        const std::wstring& trackKey,
        HWND hwnd,
        const AsyncTaskDispatcher& dispatcher
    );

    // Applies an async ColorfulPalettePayload if still current; returns true if a re-render is needed.
    [[nodiscard]] bool HandleColorfulPalette(
        std::unique_ptr<ColorfulPalettePayload> payload,
        spotcloud::render::RenderState& renderState,
        const std::wstring& currentTrackKey
    );

    void InvalidatePendingPalette() noexcept { ++m_colorRequestSeq; }
    void ClearLastCoverBytes() noexcept { m_lastCoverBytes.clear(); }

    [[nodiscard]] const std::vector<uint8_t>& LastCoverBytes() const noexcept { return m_lastCoverBytes; }
    [[nodiscard]] bool IsPlaceholderCover(const std::vector<uint8_t>& bytes) const;

private:
    spotcloud::render::AlbumPalette LookupOrExtractPalette(
        const std::string& coverKey,
        const std::vector<uint8_t>& bytes,
        spotcloud::render::D2DRenderer& renderer
    );

    // Colorful scheme: request generation counter (stale results are dropped) plus a one-entry
    // cache for the current cover pair, so reopening the scheme does not re-run the search.
    uint64_t m_colorRequestSeq = 0;
    struct ColorfulPaletteCache {
        std::string hexA;
        std::string hexB;
        D2D1_COLOR_F colorD{};
        bool valid = false;
    };
    ColorfulPaletteCache m_colorfulCache;

    // Last cover/thumbnail bytes. Kept so switching from Regular to Colorful can extract A/B
    // on demand without doing any color extraction while Regular is active.
    std::vector<uint8_t> m_lastCoverBytes;
    std::unordered_map<std::string, spotcloud::render::AlbumPalette> m_coverPaletteCache;
    spotcloud::smtc::CoverPlaceholderDetector m_coverDetector;
};

} // namespace spotcloud::app
