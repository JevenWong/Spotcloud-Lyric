#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <algorithm>
#include <cstdint>

namespace spotcloud::render {

// Global Widget Dimensions
constexpr int kWindowWidth = 480;
constexpr int kCollapsedHeightMin = 58;
constexpr int kCollapsedHeightDefault = 58;
constexpr int kExpandedHeightDefault = 400;
constexpr int kExpandedHeightMax = 800;

// Maximum pre-allocated buffer dimensions (zero-reallocation resize pipeline)
constexpr int kMaxRenderWidth = 480;
constexpr int kMaxRenderHeight = 800;

// Window Insets & Corner Radius
constexpr float kPaddingX = 7.0f;
constexpr float kPaddingTop = 7.0f;
constexpr float kPaddingBottomCollapsed = 10.0f;
constexpr float kPaddingBottomExpanded = 14.0f;
constexpr float kWindowCornerRadius = 16.0f;
constexpr float kInnerWidth = kWindowWidth - 2.0f * kPaddingX; // 466.0f

// TopHeader Geometries (Height: 56px, Y: 7..63)
constexpr float kTopHeaderY = 7.0f;
constexpr float kTopHeaderHeight = 56.0f;
constexpr float kTopHeaderSplitWidth = 233.0f; // Exact 50/50 midpoint of 466px

// Collapsed capsule: where the comment text block starts, relative to the window top.
constexpr float kCapsuleContentTop = 77.0f;

// Gap between the header block (album cover bottom) and the comment text. The bottom meta row
// reuses the same gap below the text so the capsule breathes evenly top and bottom.
constexpr float kCapsuleContentGap = kCapsuleContentTop - (kTopHeaderY + kTopHeaderHeight);

// The meta row's line box insets more than the comment body's, so equal geometric gaps still read
// as top-heavy. Nudging the quote down by half that difference centres the visible glyphs.
constexpr float kCapsuleTextOpticalOffset = 3.0f;

// Collapsed panel baseline height for a single comment or empty/loading state:
// header + content offset + one 13-DIP line (ceil(13 * 1.4) = 19) + gap + meta row + bottom padding
constexpr int kCollapsedOneCommentHeight =
    static_cast<int>(kCapsuleContentTop + 19.0f + kCapsuleContentGap + 20.0f + kPaddingBottomCollapsed);

// Expanded panel minimum height: equals the single-comment collapsed panel height (140px)
constexpr int kExpandedHeightMin = kCollapsedOneCommentHeight;

// Vertical gap between comment cards in the expanded panel (and between floor replies).
// Two thirds of the original 10 px.
constexpr float kCommentCardGap = 20.0f / 3.0f;
constexpr float kSubCommentCardGap = 20.0f / 3.0f;

// Left 50% (0..233px inner, 7..240px window-relative)
constexpr float kCoverX = 9.0f;
constexpr float kCoverY = 9.0f;
constexpr float kCoverSize = 56.0f;
constexpr float kCoverCornerRadius = 5.0f;
constexpr float kCoverMarginRight = 12.0f;
constexpr float kCoverFootprint = kCoverSize + kCoverMarginRight; // 68.0f

constexpr float kTextContainerX = kCoverX + kCoverFootprint; // 77.0f

// Previous track button & icon geometries in top header
constexpr float kPrevIconCenterX = 292.0f;
constexpr float kPrevIconSize = 10.0f;
constexpr float kPrevIconLeft = kPrevIconCenterX - (kPrevIconSize * 0.5f); // 287.0f

// Symmetrical text container: gap between text container right edge and "上一首" icon left edge
// equals gap between text container left edge and album cover right edge (kCoverMarginRight = 12.0f).
constexpr float kTextContainerLeftGap = kTextContainerX - (kCoverX + kCoverSize); // 12.0f
constexpr float kTextContainerRight = kPrevIconLeft - kTextContainerLeftGap;       // 287.0f - 12.0f = 275.0f
constexpr float kTextContainerWidth = kTextContainerRight - kTextContainerX;       // 275.0f - 77.0f = 198.0f

constexpr float kTitleY = 10.0f;
constexpr float kTitleHeight = 22.0f;
constexpr float kArtistAlbumY = 41.0f;
constexpr float kArtistAlbumHeight = 22.0f;

// Header interaction rectangles (Album Cover & Song Title)
constexpr RECT kRectCoverArt  = { static_cast<LONG>(kCoverX), static_cast<LONG>(kCoverY),
                                  static_cast<LONG>(kCoverX + kCoverSize), static_cast<LONG>(kCoverY + kCoverSize) }; // { 9, 9, 65, 65 }
constexpr RECT kRectSongTitle = { static_cast<LONG>(kTextContainerX - 5.0f), static_cast<LONG>(kTopHeaderY),
                                  static_cast<LONG>(kTextContainerRight), static_cast<LONG>(kArtistAlbumY - 5.0f) };

// Right 50% Unified Controls (233..466px inner, 240..473px window-relative)
// Horizontally aligned with Song Title (center Y: 21.0f, span: 9..33)
// Exact match to src/window/window.h WindowHitTestLayout
constexpr RECT kRectPlayCtlPill        = { 280, 9, 354, 33 }; // 74x24, r12
constexpr RECT kRectCandidateSwitchBtn = { 360, 9, 410, 33 }; // 50x24, r8
constexpr RECT kRectPinButton          = { 419, 9, 443, 33 }; // 24x24, r8; centre x = 431 (icon)
constexpr RECT kRectExpandCollapseBtn  = { 448, 9, 472, 33 }; // 24x24, r8

// When synchronized lyrics are active, the lyric line expands rightward up to the left edge of
// the expand/collapse button; when lyrics are absent, artist - album stays within kTextContainerRight.
constexpr float kLyricContainerRight   = static_cast<float>(kRectExpandCollapseBtn.left);

constexpr float kControlsPillRadius = 12.0f;
constexpr float kControlBtnRadius = 8.0f;

// PlayCtl sub-button rectangles
constexpr RECT kRectPlayCtlPrev  = { 280, 9, 304, 33 };
constexpr RECT kRectPlayCtlPlay  = { 304, 9, 330, 33 };
constexpr RECT kRectPlayCtlNext  = { 330, 9, 354, 33 };

// Resize Handle (bottom 8px)
constexpr int kResizeHandleHeight = 8;
constexpr float kResizeIndicatorWidth = 40.0f;
constexpr float kResizeIndicatorHeight = 2.0f;

// Tabs Row (ExpandedCard: y = 73..97). kRectTabHot anchors the row (left edge + vertical span)
// and doubles as the fallback pill when DirectWrite measurement is unavailable; live pills are
// laid out by LayoutHotTab / LayoutLatestTab to fit their content.
// The row is shifted 3 px right so the flame's ink starts at x = 17, the same left edge as the
// comment body text (kPaddingX + 10).
constexpr RECT kRectTabHot    = { 10, 73, 100, 97 };   // 90x24
constexpr RECT kRectTabLatest = { 108, 73, 258, 97 };  // 150x24 (fallback only)

// Tab pill horizontal structure. Distances are taken to the visible ink so the icon+label block
// reads equidistant from both pill borders whatever the "全部评论 (N)" digit count: the icon's
// ink sits kTabPillOuterInset from the left border, the label kTabPillIconLabelGap after the
// icon's ink, and the right border kTabPillOuterInset after the label's advance.
constexpr float kTabPillOuterInset = 7.0f;
constexpr float kTabPillIconSize = 12.0f;
constexpr float kTabPillIconLabelGap = 4.0f;

// Each icon is drawn in a kTabPillIconSize box but its ink is narrower, symmetrically: the
// Lucide 24-unit path extent plus half of the 1.4 stroke, scaled to the 12 px tab size.
constexpr float kFlameIconInkInset = 2.15f;        // flame x 5..19      -> (5.0 - 0.7) / 2
constexpr float kMessageCircleIconInkInset = 0.9f; // message circle x 2.5..21.5 -> (2.5 - 0.7) / 2

// Optical offset from the pill centreline for the flame. Its ink spans y 3..18 of its 24-unit
// box (flattened bulb), i.e. 0.75 px above the box centre at the tab size, so it is nudged down
// to share the label's horizontal centre. The label box is the pill's full height with a centred
// paragraph, which already centres its glyph body.
constexpr float kTabFlameIconOpticalOffsetY = 0.75f;

// Sub-comment drawer: the back button occupies the tab row, and the list starts where the hot /
// latest comment list starts, so all three views share the same layout.
constexpr RECT kRectDrawerBackBtn = { 7, 73, 99, 97 };
constexpr float kExpandedListTop = 105.0f;

// Candidate ("换源") panel: replaces the tab / comment body below the album art. Its top edge
// matches the tab row, and its list runs all the way to the panel bottom; the number of visible
// rows follows the current panel height.
constexpr float kCandidatePanelTop = 73.0f;
constexpr float kCandidateListTop = kExpandedListTop; // 105
constexpr float kCandidateRowHeight = 40.0f;
constexpr float kCandidateRowPitch = 44.0f;
constexpr int kCandidateFetchLimit = 15;

[[nodiscard]] inline float CandidateViewportHeight(int windowHeight) noexcept {
    return std::max(0.0f, static_cast<float>(windowHeight) - kCandidateListTop);
}

[[nodiscard]] inline float CandidateMaxScroll(size_t count, int windowHeight) noexcept {
    const float content = static_cast<float>(count) * kCandidateRowPitch;
    return std::max(0.0f, content - CandidateViewportHeight(windowHeight));
}

[[nodiscard]] inline RECT CandidateRowRect(size_t index, float scroll, int windowWidth) noexcept {
    const float top = kCandidateListTop - scroll + static_cast<float>(index) * kCandidateRowPitch;
    return RECT{
        static_cast<LONG>(kPaddingX + 10.0f),
        static_cast<LONG>(top),
        static_cast<LONG>(static_cast<float>(windowWidth) - kPaddingX - 10.0f),
        static_cast<LONG>(top + kCandidateRowHeight)
    };
}

[[nodiscard]] inline RECT CandidateCloseRect(int windowWidth) noexcept {
    const LONG right = static_cast<LONG>(static_cast<float>(windowWidth) - kPaddingX - 2.0f);
    const LONG left = right - 26;
    const LONG top = static_cast<LONG>(kCandidatePanelTop + 4.0f);
    return RECT{ left, top, right, top + 26 };
}

// Dynamic Title Centering Algorithm
// Centers song title between album cover center and artist block center
[[nodiscard]] inline float CalculateDynamicTitleLeft(
    float coverCenterInText,       // Cover center relative to text container (-37.0f)
    float artistCenterInText,      // Artist midpoint relative to text container
    float titleWidth,              // Natural width measured via DirectWrite
    float textContainerWidth = 165.0f
) noexcept {
    if (titleWidth <= 0.0f || titleWidth >= textContainerWidth) {
        return 0.0f; // Truncate from left margin with ellipsis
    }
    float targetCenter = (coverCenterInText + artistCenterInText) * 0.5f;
    float idealLeft = targetCenter - (titleWidth * 0.5f);
    return std::clamp(idealLeft, 0.0f, textContainerWidth - titleWidth);
}

// Global inner coordinate version: computes title left in inner coordinates [0..466]
[[nodiscard]] inline float CalculateTitleInnerLeft(float artistWidth, float titleWidth) noexcept {
    if (titleWidth >= kTextContainerWidth || titleWidth <= 0.0f) {
        return 68.0f;
    }
    float targetCenter = 130.5f - (artistWidth * 0.25f);
    float idealLeft = targetCenter - (titleWidth * 0.5f);
    const float innerRight = kTextContainerRight - kPaddingX;
    return std::clamp(idealLeft, 68.0f, innerRight - titleWidth);
}

} // namespace spotcloud::render
