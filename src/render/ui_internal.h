#pragma once

#include "render/ui_components.h"

namespace spotcloud::render {

// Reserved vertical space for the "loading more" / "no more" footer below a scrollable list.
inline constexpr float kListFooterHeight = 26.0f;

// Advance width of one digit in the 11 px Meta format (Segoe UI / YaHei UI Medium).
inline constexpr float kBadgeDigitAdvance = 6.5f;

// Hot tab label shared by the pill measurement and its draw site.
inline constexpr wchar_t kHotTabLabel[] = L"精彩热评";
inline constexpr UINT32 kHotTabLabelLen =
    static_cast<UINT32>((sizeof(kHotTabLabel) / sizeof(kHotTabLabel[0])) - 1);

[[nodiscard]] inline std::wstring BuildLatestTabTitle(int32_t totalComments) {
    return L"全部评论 (" + std::to_wstring(totalComments) + L")";
}

// Formatting & cached timestamp helpers (ui_layout.cpp)
[[nodiscard]] std::wstring FormatCommentTimeAndLocation(
    int64_t timeMs,
    const std::wstring& timeStr,
    const std::wstring& location
);

[[nodiscard]] const std::wstring& GetCachedFormattedTime(const spotcloud::netease::CommentItem& item);

// Text & shared chrome drawing helpers (ui_components.cpp)
void DrawTextAligned(
    const D2DRenderContext& ctx,
    const wchar_t* text,
    UINT32 textLength,
    IDWriteTextFormat* format,
    const D2D1_RECT_F& rect,
    ID2D1Brush* brush
);

void DrawLikeCount(
    const D2DRenderContext& ctx,
    const std::wstring& digits,
    const D2D1_RECT_F& rect,
    ID2D1Brush* brush
);

void DrawResizeHandle(const D2DRenderContext& ctx, const RenderState& state);

// Cached icon dispatchers (ui_icons.cpp)
void DrawCachedPlay(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size);
void DrawCachedPrev(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size);
void DrawCachedNext(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size);
void DrawCachedPin(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size, bool isLocked);
void DrawCachedShuffle(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size);
void DrawCachedFlame(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size);
void DrawCachedMessageCircle(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size);
void DrawCachedHeart(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size);

} // namespace spotcloud::render
