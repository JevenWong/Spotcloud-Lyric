#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>
#include <optional>

#include "smtc/track_info.h"
#include "netease/song_matcher.h"
#include "netease/lyric_data.h"
#include "netease/netease_client.h"
#include "window/window.h"
#include "render/ui_geometry.h"
#include "render/font_manager.h"

namespace spotcloud::render {

// Panel surface and like colours are fixed; the tray preset only changes the panel's opacity.
// The opacity table follows the tray submenu "面板透明度": I..IIII map 1:1 to the entries below,
// from fully opaque (I) to the most transparent preset (IIII).
inline constexpr int kTransparencyLevelCount = 4;
inline constexpr int kDefaultTransparencyLevel = 2; // III (0.500)
inline constexpr std::array<float, kTransparencyLevelCount> kPanelOpacityByLevel = {
    1.000f, // I
    0.800f, // II
    0.500f, // III
    0.200f, // IIII
};
inline constexpr D2D1_COLOR_F kPanelBaseColor{
    17.0f / 255.0f, 17.0f / 255.0f, 20.0f / 255.0f, 1.0f
};
inline constexpr D2D1_COLOR_F kLikeColor{
    210.0f / 255.0f, 60.0f / 255.0f, 51.0f / 255.0f, 1.0f
}; // Regular-scheme like colour; Colorful uses the cover accent.

// Fixed tokens used by the "常规" scheme.
inline constexpr D2D1_COLOR_F kRegularTitleColor{ 1.0f, 1.0f, 1.0f, 1.0f };          // #FFFFFF
inline constexpr D2D1_COLOR_F kRegularArtistColor{ 161.0f / 255.0f, 161.0f / 255.0f, 170.0f / 255.0f, 1.0f }; // Zinc400 #A1A1AA
inline constexpr D2D1_COLOR_F kRegularAuthorColor{ 212.0f / 255.0f, 212.0f / 255.0f, 216.0f / 255.0f, 1.0f }; // Zinc300 #D4D4D8
inline constexpr D2D1_COLOR_F kRegularUserNameColor{ 251.0f / 255.0f, 146.0f / 255.0f, 60.0f / 255.0f, 1.0f };   // Orange400 #FB923C

// Panel fill for one tray preset: the base RGB with that preset's opacity.
[[nodiscard]] inline constexpr D2D1_COLOR_F PanelColorForLevel(
    const D2D1_COLOR_F& base, int level
) noexcept {
    const int index = (level >= 0 && level < kTransparencyLevelCount)
        ? level : kDefaultTransparencyLevel;
    return D2D1_COLOR_F{
        base.r,
        base.g,
        base.b,
        kPanelOpacityByLevel[static_cast<std::size_t>(index)]
    };
}

// 0.0 at fully opaque (I) .. 1.0 at the most transparent preset (IIII). Regular uses this to
// lighten secondary text and comment borders as the panel gets more transparent.
[[nodiscard]] inline constexpr float PanelTransparencyProgress(int level) noexcept {
    const int index = (level >= 0 && level < kTransparencyLevelCount)
        ? level : kDefaultTransparencyLevel;
    const float alpha = kPanelOpacityByLevel[static_cast<std::size_t>(index)];
    constexpr float mostTransparent = kPanelOpacityByLevel[kTransparencyLevelCount - 1];
    return (1.0f - alpha) / (1.0f - mostTransparent);
}

[[nodiscard]] inline constexpr D2D1_COLOR_F BlendTowardWhite(
    const D2D1_COLOR_F& from, float amount
) noexcept {
    return D2D1_COLOR_F{
        from.r + (1.0f - from.r) * amount,
        from.g + (1.0f - from.g) * amount,
        from.b + (1.0f - from.b) * amount,
        1.0f
    };
}

[[nodiscard]] inline constexpr D2D1_COLOR_F RegularArtistColorForLevel(int level) noexcept {
    return BlendTowardWhite(kRegularArtistColor, PanelTransparencyProgress(level));
}

[[nodiscard]] inline constexpr D2D1_COLOR_F RegularMetaColorForLevel(int level) noexcept {
    return BlendTowardWhite(kRegularAuthorColor, PanelTransparencyProgress(level));
}

// White comment-card border: white 7% at opaque, up to 20% at the most transparent preset.
[[nodiscard]] inline constexpr float RegularCommentBorderAlphaForLevel(int level) noexcept {
    return 0.07f + 0.13f * PanelTransparencyProgress(level);
}

// Comment-card fill: white 5% when opaque, darkening to black 18% as the panel becomes
// transparent. The fill never changes on hover.
[[nodiscard]] inline constexpr D2D1_COLOR_F RegularCommentCardColorForLevel(int level) noexcept {
    const float t = PanelTransparencyProgress(level);
    return D2D1_COLOR_F{
        1.0f - t, 1.0f - t, 1.0f - t, 0.05f + 0.13f * t
    };
}

// Which colour scheme drives the panel background. "Regular" keeps the fixed panel colour;
// "Colorful" (多彩) uses colorD from the album palette algorithm. Comment text stays white.
enum class ColorScheme {
    Regular = 0,
    Colorful = 1
};

// Text snapping modes for rasterization alignment
enum class TextSnapMode {
    None = 0,          // Raw floating point coordinates (original behavior)
    DipGrid = 1,       // Snap top-left origin to integer DIP grid
    PhysicalPixel = 2  // Snap top-left origin to physical pixel grid in DIP space: round(pos * dpiScale) / dpiScale
};

// Aligns text rectangle according to TextSnapMode while preserving exact width and height
inline D2D1_RECT_F SnapTextRect(const D2D1_RECT_F& rc, TextSnapMode mode, float dpiScale = 1.0f) noexcept {
    if (mode == TextSnapMode::None) {
        return rc;
    }
    float width = rc.right - rc.left;
    float height = rc.bottom - rc.top;
    float x = rc.left;
    float y = rc.top;

    if (mode == TextSnapMode::DipGrid) {
        x = std::floor(x + 0.5f);
        y = std::floor(y + 0.5f);
    } else if (mode == TextSnapMode::PhysicalPixel && dpiScale > 0.0f) {
        x = std::round(x * dpiScale) / dpiScale;
        y = std::round(y * dpiScale) / dpiScale;
    }

    return D2D1::RectF(x, y, x + width, y + height);
}

// Font size at which a glyph that is `emHeight` ems tall covers a whole number of device pixels
// at `dpiScale`. The text pipeline snaps the baseline but never grid-fits outlines, so at
// fractional scales a glyph of nominal size ends with a partially covered top row; a whole-pixel
// height makes its top and bottom rows both solid. Falls back to nominalSize when the fitted
// size would differ by more than 8 % or the inputs are unusable.
[[nodiscard]] inline float FitFontSizeToDevicePixels(float emHeight, float nominalSize, float dpiScale) noexcept {
    const float emToDevicePixel = emHeight * dpiScale; // device pixels per DIP of font size
    if (emHeight <= 0.0f || dpiScale <= 0.0f || nominalSize <= 0.0f) {
        return nominalSize;
    }
    const float fitted = std::round(nominalSize * emToDevicePixel) / emToDevicePixel;
    return (std::abs(fitted / nominalSize - 1.0f) <= 0.08f) ? fitted : nominalSize;
}

// Render state representing UI input snapshot
struct RenderState {
    spotcloud::smtc::TrackInfo track;
    // Cover-derived colour for the song title. White until a cover palette with a usable hue
    // arrives; reset when the track changes.
    D2D1_COLOR_F titleColor{ 1.0f, 1.0f, 1.0f, 1.0f };
    // Second cover colour (the accent), used by usernames and the comment meta row. White when
    // the cover has no usable hue.
    D2D1_COLOR_F accentColor{ 1.0f, 1.0f, 1.0f, 1.0f };
    // True once the current cover yields a usable primary/accent pair. The Colorful scheme needs
    // it as colorA/colorB input; without it the regular palette stays in place.
    bool coverPaletteValid = false;
    ColorScheme colorScheme = ColorScheme::Regular;
    // Panel background RGB (its opacity still comes from transparencyLevel) and comment-body text
    // colour. Regular: kPanelBaseColor + white. Colorful: colorD + white.
    D2D1_COLOR_F panelColor = kPanelBaseColor;
    D2D1_COLOR_F commentColor{ 1.0f, 1.0f, 1.0f, 1.0f };
    std::optional<spotcloud::netease::CandidateSong> matchedSong;
    std::vector<spotcloud::netease::CandidateSong> candidates;
    std::vector<spotcloud::netease::CommentItem> hotComments;
    std::vector<spotcloud::netease::CommentItem> allComments;
    int32_t totalComments = 0;
    size_t activeCommentIndex = 0;

    enum class CommentTab { Hot, Latest } commentTab = CommentTab::Hot;
    spotcloud::window::ViewMode viewMode = spotcloud::window::ViewMode::CollapsedCapsule;

    bool isExpanded = false;
    bool isLocked = false;
    bool isCandidateModalOpen = false;
    bool isSubCommentsOpen = false;

    std::optional<spotcloud::netease::CommentItem> activeParentComment;
    std::vector<spotcloud::netease::CommentItem> subComments;
    int32_t subCommentsTotal = 0;
    bool subCommentsHasMore = false;
    int64_t subCommentsNextTime = -1; // Floor pagination cursor (previous page's nextTime)

    int expandedPanelHeight = 400;
    int windowWidth = 480;
    int windowHeight = 58;

    bool isLoading = false;
    bool loadingSubComments = false;
    bool loadingMoreSubComments = false;
    bool loadingMoreComments = false;
    bool hotCommentsHasMore = true;
    bool allCommentsHasMore = true;

    float titleWidth = 0.0f;
    float artistWidth = 0.0f;

    // True when the window uses the system acrylic material: the panel then fills the whole
    // window rectangle and DWM's window rounding supplies the outline. Without it the card draws
    // its own rounded outline.
    bool glassBlurEnabled = true;

    // Active tray preset index (0 = I .. 3 = IIII). Selects the panel's opacity from
    // kPanelOpacityByLevel; every other colour is fixed.
    int transparencyLevel = kDefaultTransparencyLevel;

    // Candidate ("换源") panel scroll offset in pixels.
    float candidateScrollOffset = 0.0f;

    // Scroll state for expanded views
    float scrollOffsetHot = 0.0f;
    float scrollOffsetLatest = 0.0f;
    float scrollOffsetSub = 0.0f;

    [[nodiscard]] float GetActiveScrollOffset() const noexcept {
        if (isSubCommentsOpen) return scrollOffsetSub;
        return (commentTab == CommentTab::Hot) ? scrollOffsetHot : scrollOffsetLatest;
    }

    [[nodiscard]] float& GetActiveScrollOffset() noexcept {
        if (isSubCommentsOpen) return scrollOffsetSub;
        return (commentTab == CommentTab::Hot) ? scrollOffsetHot : scrollOffsetLatest;
    }

    // Hover & interaction state
    POINT mousePos = { -1, -1 };

    // Time in seconds for marquee text horizontal scrolling
    double marqueeTimeSec = 0.0;
    // Time in seconds since the active lyric line became current (resets marquee pause per line)
    double lyricMarqueeTimeSec = 0.0;
    // Set to true by renderer when any text is currently overflowing and scrolling
    mutable bool hasMarqueeText = false;

    // Synchronized lyrics for the matched NetEase song
    enum class LyricLoadState {
        Unavailable = 0, // No track, video, or confirmed no lyrics -> artist - album layout
        Loading = 1,     // Track switched; lyrics fetch in flight -> lyric layout with notes placeholder
        Available = 2    // Valid lyrics loaded -> lyric layout with synchronized lines
    };
    LyricLoadState lyricState = LyricLoadState::Unavailable;
    spotcloud::netease::LyricsData currentLyrics;
    int currentLyricLine = -1;
};

// Direct2D Render Context bundling shared resources
struct D2DRenderContext {
    ID2D1DCRenderTarget* target = nullptr;
    IDWriteFactory* dwriteFactory = nullptr;
    ID2D1Factory* d2dFactory = nullptr;
    ID2D1StrokeStyle* strokeStyleRound = nullptr;

    // Brushes
    ID2D1SolidColorBrush* brushTextWhite = nullptr;
    ID2D1SolidColorBrush* brushTitleText = nullptr;
    ID2D1SolidColorBrush* brushTextZinc300 = nullptr;
    ID2D1SolidColorBrush* brushTextZinc400 = nullptr;
    ID2D1SolidColorBrush* brushTextZinc500 = nullptr;
    // Like icon/count; colour is set per scheme in RenderFullFrame.
    ID2D1SolidColorBrush* brushArtistAlbumText = nullptr;
    ID2D1SolidColorBrush* brushSpotifyGreen = nullptr;
    ID2D1SolidColorBrush* brushOrange400 = nullptr;
    ID2D1SolidColorBrush* brushOrangeBadgeBg = nullptr;
    // Cover-accent brush (time, region) plus the fixed like colours.
    ID2D1SolidColorBrush* brushAccentText = nullptr;
    // Comment user names: Orange400 in the regular scheme, cover accent in colorful.
    ID2D1SolidColorBrush* brushUserName = nullptr;
    ID2D1SolidColorBrush* brushLikeIcon = nullptr;
    ID2D1SolidColorBrush* brushLikeCount = nullptr;
    // Comment body text; stays white in both schemes.
    ID2D1SolidColorBrush* brushCommentText = nullptr;
    ID2D1SolidColorBrush* brushCardBg = nullptr;
    ID2D1SolidColorBrush* brushCardHoverBg = nullptr;
    // Regular-scheme comment-card fill; it darkens as the panel becomes transparent.
    ID2D1SolidColorBrush* brushCommentCardBg = nullptr;
    // White border for regular-scheme comment cards; alpha rises with panel transparency.
    ID2D1SolidColorBrush* brushCommentBorder = nullptr;
    ID2D1SolidColorBrush* brushGlassBg = nullptr;
    ID2D1SolidColorBrush* brushBorder = nullptr;
    ID2D1SolidColorBrush* brushBorderSubtle = nullptr;
    ID2D1SolidColorBrush* brushPillBg = nullptr;
    ID2D1SolidColorBrush* brushModalOverlay = nullptr;
    ID2D1SolidColorBrush* brushModalBg = nullptr;
    ID2D1SolidColorBrush* brushErrorRed = nullptr;
    ID2D1SolidColorBrush* brushHoverLight = nullptr;

    // Text Formats
    IDWriteTextFormat* formatTitle = nullptr;
    IDWriteTextFormat* formatArtistAlbum = nullptr;
    IDWriteTextFormat* formatLyric = nullptr;
    IDWriteTextFormat* formatCollapsedComment = nullptr;
    IDWriteTextFormat* formatCommentBody = nullptr;
    IDWriteTextFormat* formatMeta = nullptr;
    IDWriteTextFormat* formatBadge = nullptr;
    IDWriteTextFormat* formatTab = nullptr;
    IDWriteTextFormat* formatEmptyState = nullptr;

    // Digit "0" height / em size of formatBadge (FontManager::GetDigitEmHeight), used to fit the
    // like-count digits to whole device pixels. 0 = unavailable.
    float badgeDigitEmHeight = 0.0f;

    // Bitmap Cache lookup (owned COM references)
    ID2D1Bitmap* coverBitmap = nullptr;
    ID2D1BitmapBrush* coverBitmapBrush = nullptr;

    // Pre-built Lucide 24x24 unit geometries (built once when d2dFactory is provided)
    ID2D1PathGeometry* iconGeoPlay = nullptr;
    ID2D1PathGeometry* iconGeoPrev = nullptr;
    ID2D1PathGeometry* iconGeoNext = nullptr;
    ID2D1PathGeometry* iconGeoPinLocked = nullptr;
    ID2D1PathGeometry* iconGeoPinUnlocked = nullptr;
    ID2D1PathGeometry* iconGeoShuffle = nullptr;
    ID2D1PathGeometry* iconGeoFlame = nullptr;
    ID2D1PathGeometry* iconGeoMessageCircle = nullptr;
    ID2D1PathGeometry* iconGeoHeart = nullptr;

    // Per-context layout caches (released in ReleaseD2DRenderContext)
    struct MarqueeLayoutCacheEntry {
        IDWriteTextFormat* format = nullptr;
        std::wstring text;
        float containerWidth = 0.0f;
        DWRITE_TEXT_ALIGNMENT alignment = DWRITE_TEXT_ALIGNMENT_LEADING;
        float trailingMargin = 0.0f;
        IDWriteTextLayout* layout = nullptr;
        float textWidth = 0.0f;
    };
    mutable std::vector<MarqueeLayoutCacheEntry> marqueeCache;
    mutable IDWriteTextFormat* cachedTabFormat = nullptr;
    mutable float cachedHotTabIconCenterX = 0.0f;
    mutable float cachedHotTabLabelLeft = 0.0f;
    mutable LONG cachedHotTabRight = 0;
    mutable bool cachedHotTabValid = false;
    mutable int32_t cachedLatestTotalComments = -1;
    mutable float cachedLatestTabIconCenterX = 0.0f;
    mutable float cachedLatestTabLabelLeft = 0.0f;
    mutable LONG cachedLatestTabRight = 0;
    mutable bool cachedLatestTabValid = false;

    // Text snapping and DPI state
    // Default None preserves the original float-coordinate drawing baseline;
    // DipGrid / PhysicalPixel are runtime-switchable test modes (see SnapTextRect).
    TextSnapMode textSnapMode = TextSnapMode::None;
    float dpiScale = 1.0f;
};

// Initializes all brushes and formats into context
bool CreateD2DRenderContext(
    ID2D1DCRenderTarget* target,
    ID2D1Factory* d2dFactory,
    ID2D1StrokeStyle* roundStrokeStyle,
    FontManager& fonts,
    D2DRenderContext& outCtx
);

bool CreateD2DRenderContext(
    ID2D1DCRenderTarget* target,
    FontManager& fonts,
    D2DRenderContext& outCtx
);

// Releases all created brushes in context
void ReleaseD2DRenderContext(D2DRenderContext& ctx) noexcept;

// Replaces ctx.coverBitmap (and updates ctx.coverBitmapBrush) with proper COM refcounting
void SetRenderContextCoverBitmap(D2DRenderContext& ctx, ID2D1Bitmap* bitmap) noexcept;

// UI Component Drawing Functions
// Draws the panel surface. Shape comes from the render state (glassBlurEnabled picks full-rect vs
// rounded outline); the fill is state.panelColor at the active tray preset's opacity.
void DrawFrostedGlassCard(const D2DRenderContext& ctx, const RenderState& state);

void DrawTopHeader(const D2DRenderContext& ctx, const RenderState& state);

void DrawCapsuleBar(const D2DRenderContext& ctx, const RenderState& state);

// Calculates the dynamic window height for collapsed capsule mode based on active comment metrics
[[nodiscard]] int CalculateCollapsedHeight(const D2DRenderContext& ctx, const RenderState& state);

void DrawExpandedCard(const D2DRenderContext& ctx, const RenderState& state);

// Horizontal layout of one comment tab pill, derived from its measured label.
struct CommentTabLayout {
    RECT pill;                // Border and hit-test rectangle.
    float iconCenterX = 0.0f; // Centre of the 12 px icon box.
    float labelLeft = 0.0f;   // Where the label's advance starts.
};

// Lays out the hot-comments tab ("精彩热评"), anchored at kRectTabHot.
[[nodiscard]] CommentTabLayout LayoutHotTab(const D2DRenderContext& ctx);

// Lays out the latest-comments tab ("全部评论 (N)"), anchored at kRectTabLatest and sized to
// the live comment count.
[[nodiscard]] CommentTabLayout LayoutLatestTab(const D2DRenderContext& ctx, int32_t totalComments);

// Calculates the dynamic card height for an expanded comment card based on text content
[[nodiscard]] float CalculateExpandedCardHeight(
    const D2DRenderContext& ctx,
    const std::wstring& content,
    float windowWidth
);

// Cached overload for CommentItem (avoids re-measuring unchanged comments across frames/scrolls)
[[nodiscard]] float CalculateExpandedCardHeight(
    const D2DRenderContext& ctx,
    const spotcloud::netease::CommentItem& item,
    float windowWidth
);

// Calculates the dynamic card height for a sub-comment card based on content, reply state and meta line
[[nodiscard]] float CalculateSubCommentCardHeight(
    const D2DRenderContext& ctx,
    const spotcloud::netease::CommentItem& item,
    float windowWidth
);

// Calculates total content height of a list of comments
[[nodiscard]] float CalculateExpandedTotalHeight(
    const D2DRenderContext& ctx,
    const std::vector<spotcloud::netease::CommentItem>& list,
    float windowWidth
);

// Calculates maximum scroll distance for current expanded view
[[nodiscard]] float CalculateExpandedMaxScroll(
    const D2DRenderContext& ctx,
    const RenderState& state
);

// Geometry and index of a comment card intersecting the visible list viewport
struct VisibleCommentCard {
    size_t index = 0;
    RECT hitRect{};
    float yTop = 0.0f;
    float height = 0.0f;
};

// Collects visible main-list comment cards for the active tab (optionally returning the trailing yCursor)
[[nodiscard]] std::vector<VisibleCommentCard> CollectVisibleExpandedCards(
    const D2DRenderContext& ctx,
    const RenderState& state,
    float* outNextY = nullptr
);

// Collects visible sub-comment cards below the pinned parent card (optionally returning the trailing yCursor)
[[nodiscard]] std::vector<VisibleCommentCard> CollectVisibleSubCommentCards(
    const D2DRenderContext& ctx,
    const RenderState& state,
    float* outNextY = nullptr
);

// Calculates the pinned parent card height in the sub-comments drawer
[[nodiscard]] float CalculatePinnedParentCardHeight(
    const D2DRenderContext& ctx,
    const spotcloud::netease::CommentItem& item,
    float windowWidth
);

void DrawSubCommentsDrawer(const D2DRenderContext& ctx, const RenderState& state);

void DrawCandidateModal(const D2DRenderContext& ctx, const RenderState& state);

// Renders text with automatic horizontal marquee scrolling when text exceeds bounds
void DrawMarqueeText(
    const D2DRenderContext& ctx,
    const std::wstring& text,
    IDWriteTextFormat* format,
    const D2D1_RECT_F& bounds,
    ID2D1Brush* brush,
    double timeSec,
    DWRITE_TEXT_ALIGNMENT defaultAlignment = DWRITE_TEXT_ALIGNMENT_LEADING,
    bool* pNeedsAnimation = nullptr,
    float trailingMargin = 0.0f
);

// Complete frame renderer dispatching all views according to RenderState
void RenderFullFrame(const D2DRenderContext& ctx, const RenderState& state);

// Vector Icon Drawing Helpers (Lucide SVG high-fidelity vector curves)
void DrawIconPlay(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconPause(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconPrev(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconNext(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconPin(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, bool isLocked, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconShuffle(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconChevronDown(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconChevronUp(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconChevronLeft(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconFlame(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconMessageCircle(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconThumbsUp(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconHeart(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconClose(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconSearch(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);
void DrawIconMusic(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle = nullptr);

} // namespace spotcloud::render
