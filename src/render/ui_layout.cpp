#include "render/ui_internal.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <cwchar>

namespace spotcloud::render {

namespace {

// Lays out one tab pill from its anchor rect (left edge + vertical span) and its label. The
// icon is positioned from its ink inset; the pill's right edge follows the label's measured
// advance and stays at the anchor's when DirectWrite measurement is unavailable.
[[nodiscard]] CommentTabLayout LayoutCommentTab(
    const D2DRenderContext& ctx,
    const wchar_t* text,
    UINT32 textLength,
    float iconInkInset,
    const RECT& anchor
) {
    CommentTabLayout layout;
    layout.pill = anchor;

    // Icon ink flush with the outer inset, so the icon box overhangs it by the ink inset.
    layout.iconCenterX = static_cast<float>(anchor.left) + kTabPillOuterInset + (kTabPillIconSize * 0.5f) - iconInkInset;
    const float iconInkRight = layout.iconCenterX + (kTabPillIconSize * 0.5f) - iconInkInset;
    layout.labelLeft = iconInkRight + kTabPillIconLabelGap;

    if (ctx.dwriteFactory && ctx.formatTab && text && textLength > 0) {
        IDWriteTextLayout* pLayout = nullptr;
        HRESULT hr = ctx.dwriteFactory->CreateTextLayout(
            text, textLength, ctx.formatTab, 400.0f, 24.0f, &pLayout
        );
        if (SUCCEEDED(hr) && pLayout) {
            DWRITE_TEXT_METRICS metrics = {};
            pLayout->GetMetrics(&metrics);
            pLayout->Release();
            if (metrics.widthIncludingTrailingWhitespace > 0.0f) {
                const float right = layout.labelLeft + metrics.widthIncludingTrailingWhitespace + kTabPillOuterInset;
                layout.pill.right = static_cast<LONG>(right + 0.5f);
            }
        }
    }
    return layout;
}

[[nodiscard]] float CalculateSubCommentsTotalHeight(
    const D2DRenderContext& ctx,
    const std::vector<spotcloud::netease::CommentItem>& subComments,
    float windowWidth
) {
    float subTotalH = 0.0f;
    for (const auto& sc : subComments) {
        subTotalH += CalculateSubCommentCardHeight(ctx, sc, windowWidth) + kSubCommentCardGap;
    }
    subTotalH += kListFooterHeight; // Footer row: "loading more replies" / "all replies loaded"
    return subTotalH;
}

template <typename MeasureHeightFn>
[[nodiscard]] std::vector<VisibleCommentCard> CollectVisibleCardsInViewport(
    const std::vector<spotcloud::netease::CommentItem>& list,
    float winW,
    float viewportTop,
    float viewportBottom,
    float scrollOffset,
    float cardGap,
    MeasureHeightFn&& measureHeight,
    float* outNextY
) {
    std::vector<VisibleCommentCard> visible;
    float yCursor = viewportTop - scrollOffset;

    for (size_t i = 0; i < list.size(); ++i) {
        const float cardH = measureHeight(list[i]);

        // Skip cards scrolled completely above (or touching) the viewport top
        if (yCursor + cardH <= viewportTop) {
            yCursor += cardH + cardGap;
            continue;
        }

        // Stop if card starts at or below the viewport bottom
        if (yCursor >= viewportBottom) {
            break;
        }

        const LONG hitTop = static_cast<LONG>(std::max(yCursor, viewportTop));
        const LONG hitBottom = static_cast<LONG>(std::min(yCursor + cardH, viewportBottom));
        if (hitBottom <= hitTop) {
            yCursor += cardH + cardGap;
            continue;
        }

        VisibleCommentCard card;
        card.index = i;
        card.yTop = yCursor;
        card.height = cardH;
        card.hitRect = RECT{
            static_cast<LONG>(kPaddingX),
            hitTop,
            static_cast<LONG>(winW - kPaddingX),
            hitBottom
        };
        visible.push_back(card);

        yCursor += cardH + cardGap;
    }

    if (outNextY) {
        *outNextY = yCursor;
    }
    return visible;
}

} // namespace

std::wstring FormatCommentTimeAndLocation(
    int64_t timeMs,
    const std::wstring& timeStr,
    const std::wstring& location
) {
    std::wstring timeFormatted;
    if (timeMs > 0) {
        std::time_t sec = static_cast<std::time_t>(timeMs / 1000);
        std::tm tmVal = {};
        localtime_s(&tmVal, &sec);
        wchar_t buf[64];
        // Short zero-padded format: "26-04-05 17:22" (year-month-day hour:minute)
        swprintf_s(buf, L"%02d-%02d-%02d %02d:%02d",
            (tmVal.tm_year + 1900) % 100,
            tmVal.tm_mon + 1,
            tmVal.tm_mday,
            tmVal.tm_hour,
            tmVal.tm_min
        );
        timeFormatted = buf;
    } else if (!timeStr.empty()) {
        timeFormatted = timeStr;
    }

    if (!location.empty()) {
        // Region follows the timestamp separated by spacing only (no "来自" wording).
        if (!timeFormatted.empty()) {
            return timeFormatted + L"   " + location;
        }
        return location;
    }
    return timeFormatted;
}

const std::wstring& GetCachedFormattedTime(const spotcloud::netease::CommentItem& item) {
    if (!item.cachedTimeValid || item.cachedTimeMs != item.timeMs || item.cachedTimeStr != item.timeStr) {
        item.cachedFormattedTime = FormatCommentTimeAndLocation(item.timeMs, item.timeStr, L"");
        item.cachedTimeMs = item.timeMs;
        item.cachedTimeStr = item.timeStr;
        item.cachedTimeValid = true;
    }
    return item.cachedFormattedTime;
}

int CalculateCollapsedHeight(const D2DRenderContext& ctx, const RenderState& state) {
    if (state.isLoading) {
        return kCollapsedOneCommentHeight;
    }
    if (state.hotComments.empty() && state.allComments.empty()) {
        return kCollapsedOneCommentHeight;
    }

    const auto& list = !state.hotComments.empty() ? state.hotComments : state.allComments;
    if (list.empty()) {
        return kCollapsedOneCommentHeight;
    }

    const auto& comment = list[state.activeCommentIndex % list.size()];
    std::wstring quoted = L"“" + comment.content + L"”";

    float winW = static_cast<float>(state.windowWidth > 0 ? state.windowWidth : kWindowWidth);
    float textW = winW - 2.0f * (kPaddingX + 6.0f);
    if (textW <= 0.0f) textW = 454.0f;

    IDWriteTextFormat* collapsedCommentFormat =
        ctx.formatCollapsedComment ? ctx.formatCollapsedComment : ctx.formatCommentBody;
    float textHeight = 19.0f; // One 13-DIP line; the capsule hugs the comment instead of reserving 3 lines
    if (ctx.dwriteFactory && collapsedCommentFormat && !quoted.empty()) {
        IDWriteTextLayout* pLayout = nullptr;
        if (SUCCEEDED(ctx.dwriteFactory->CreateTextLayout(
            quoted.c_str(),
            static_cast<UINT32>(quoted.length()),
            collapsedCommentFormat,
            textW,
            10000.0f,
            &pLayout
        )) && pLayout) {
            DWRITE_TEXT_METRICS metrics = {};
            if (SUCCEEDED(pLayout->GetMetrics(&metrics))) {
                textHeight = metrics.height;
            }
            pLayout->Release();
        }
    }

    const float contentHeight = std::max(19.0f, textHeight);
    const float totalH = kCapsuleContentTop + contentHeight + kCapsuleContentGap + 20.0f + kPaddingBottomCollapsed;
    const int calculatedH = static_cast<int>(std::ceil(totalH));

    // Floor = exactly one line tall (header + one line + meta row + paddings), so a one-line
    // comment produces a compact capsule instead of leaving a large empty block underneath.
    // A very long comment must stay fully visible: only the one-line floor is enforced, there is
    // deliberately no upper height cap.
    return std::max(calculatedH, kCollapsedOneCommentHeight);
}

float CalculateExpandedCardHeight(
    const D2DRenderContext& ctx,
    const std::wstring& content,
    float windowWidth
) {
    float winW = (windowWidth > 0.0f) ? windowWidth : static_cast<float>(kWindowWidth);
    float textW = winW - 2.0f * (kPaddingX + 10.0f); // 10px inner padding on each side
    if (textW <= 0.0f) textW = 446.0f;

    float textHeight = 18.0f; // Baseline 1-line
    if (ctx.dwriteFactory && ctx.formatCommentBody && !content.empty()) {
        IDWriteTextLayout* pLayout = nullptr;
        if (SUCCEEDED(ctx.dwriteFactory->CreateTextLayout(
            content.c_str(),
            static_cast<UINT32>(content.length()),
            ctx.formatCommentBody,
            textW,
            10000.0f,
            &pLayout
        )) && pLayout) {
            DWRITE_TEXT_METRICS metrics = {};
            if (SUCCEEDED(pLayout->GetMetrics(&metrics))) {
                textHeight = metrics.height;
            }
            pLayout->Release();
        }
    }

    // 24px header (avatar/user name + like count) + textHeight + 8px bottom padding
    float cardHeight = 24.0f + textHeight + 8.0f;
    // No upper cap: the expanded list scrolls, so a long comment can render at its full height.
    return std::max(cardHeight, 50.0f);
}

float CalculateExpandedCardHeight(
    const D2DRenderContext& ctx,
    const spotcloud::netease::CommentItem& item,
    float windowWidth
) {
    const float winW = (windowWidth > 0.0f) ? windowWidth : static_cast<float>(kWindowWidth);
    const bool canCache = (ctx.dwriteFactory != nullptr && ctx.formatCommentBody != nullptr);
    if (canCache &&
        item.cachedExpandedWidth == winW &&
        item.cachedExpandedHeight > 0.0f &&
        item.cachedExpandedContentLen == item.content.size()) {
        return item.cachedExpandedHeight;
    }

    const float h = CalculateExpandedCardHeight(ctx, item.content, winW);
    if (canCache) {
        item.cachedExpandedWidth = winW;
        item.cachedExpandedHeight = h;
        item.cachedExpandedContentLen = item.content.size();
    }
    return h;
}

float CalculateSubCommentCardHeight(
    const D2DRenderContext& ctx,
    const spotcloud::netease::CommentItem& item,
    float windowWidth
) {
    float winW = (windowWidth > 0.0f) ? windowWidth : static_cast<float>(kWindowWidth);
    const bool canCache = (ctx.dwriteFactory != nullptr && ctx.formatCommentBody != nullptr);
    if (canCache &&
        item.cachedSubWidth == winW &&
        item.cachedSubHeight > 0.0f &&
        item.cachedSubContentLen == item.content.size()) {
        return item.cachedSubHeight;
    }

    float textW = winW - 2.0f * (kPaddingX + 10.0f);
    if (textW <= 0.0f) textW = 446.0f;

    std::wstring fullText;
    UINT32 userLen = static_cast<UINT32>(item.userName.length());
    UINT32 targetStart = 0;
    UINT32 targetLen = 0;
    bool isSubOfSub = !item.beRepliedUser.empty();
    if (isSubOfSub) {
        std::wstring prefix = L" 回复 ";
        std::wstring suffix = L" : ";
        fullText = item.userName + prefix + item.beRepliedUser + suffix + item.content;
        targetStart = userLen + static_cast<UINT32>(prefix.length());
        targetLen = static_cast<UINT32>(item.beRepliedUser.length());
    } else {
        std::wstring colon = L" : ";
        fullText = item.userName + colon + item.content;
    }

    float textH = 18.0f;
    if (ctx.dwriteFactory && ctx.formatCommentBody && !fullText.empty()) {
        IDWriteTextLayout* pLayout = nullptr;
        if (SUCCEEDED(ctx.dwriteFactory->CreateTextLayout(
            fullText.c_str(),
            static_cast<UINT32>(fullText.length()),
            ctx.formatCommentBody,
            textW,
            10000.0f,
            &pLayout
        )) && pLayout) {
            pLayout->SetFontSize(11.0f, { 0, userLen });
            if (isSubOfSub) {
                pLayout->SetFontSize(11.0f, { targetStart, targetLen });
            }
            DWRITE_TEXT_METRICS metrics = {};
            if (SUCCEEDED(pLayout->GetMetrics(&metrics))) {
                textH = metrics.height;
            }
            pLayout->Release();
        }
    }

    // 8px top padding + textH + 4px gap + 16px meta line + 8px bottom padding = textH + 36px
    float totalH = std::max(textH + 36.0f, 48.0f);
    if (canCache) {
        item.cachedSubWidth = winW;
        item.cachedSubHeight = totalH;
        item.cachedSubContentLen = item.content.size();
    }
    return totalH;
}

// Pinned parent card in the floor drawer: the comment block plus one extra row for the
// timestamp, region and like count. Shared by the drawer and the scroll-range calculation so
// both agree on the card height.
float CalculatePinnedParentCardHeight(
    const D2DRenderContext& ctx,
    const spotcloud::netease::CommentItem& item,
    float windowWidth
) {
    const float base = std::max(
        CalculateExpandedCardHeight(ctx, item, windowWidth), 48.0f);
    return base + 18.0f;
}

float CalculateExpandedTotalHeight(
    const D2DRenderContext& ctx,
    const std::vector<spotcloud::netease::CommentItem>& list,
    float windowWidth
) {
    if (list.empty()) return 0.0f;
    float total = 0.0f;
    for (size_t i = 0; i < list.size(); ++i) {
        float h = CalculateExpandedCardHeight(ctx, list[i], windowWidth);
        total += h + kCommentCardGap;
    }
    total += kListFooterHeight;
    return total;
}

float CalculateExpandedMaxScroll(
    const D2DRenderContext& ctx,
    const RenderState& state
) {
    float winW = static_cast<float>(state.windowWidth);
    float winH = static_cast<float>(state.windowHeight);

    if (state.isSubCommentsOpen) {
        if (!state.activeParentComment) return 0.0f;
        float pCardH = CalculatePinnedParentCardHeight(ctx, *state.activeParentComment, winW);
        float listTop = kExpandedListTop + pCardH + 8.0f;
        float viewportBottom = winH - kPaddingBottomExpanded;
        float viewportH = std::max(0.0f, viewportBottom - listTop);

        float subTotalH = CalculateSubCommentsTotalHeight(ctx, state.subComments, winW);
        return std::max(0.0f, subTotalH - viewportH);
    }

    const auto& list = (state.commentTab == RenderState::CommentTab::Hot) ? state.hotComments : state.allComments;
    if (list.empty()) return 0.0f;

    float viewportTop = kExpandedListTop;
    float viewportBottom = winH - static_cast<float>(kResizeHandleHeight);
    float viewportH = std::max(0.0f, viewportBottom - viewportTop);

    float totalH = CalculateExpandedTotalHeight(ctx, list, winW);
    return std::max(0.0f, totalH - viewportH);
}

std::vector<VisibleCommentCard> CollectVisibleExpandedCards(
    const D2DRenderContext& ctx,
    const RenderState& state,
    float* outNextY
) {
    const auto& list = (state.commentTab == RenderState::CommentTab::Hot) ? state.hotComments : state.allComments;
    const float viewportTop = kExpandedListTop;
    if (list.empty()) {
        if (outNextY) *outNextY = viewportTop;
        return {};
    }

    const float winW = static_cast<float>(state.windowWidth);
    const float viewportBottom = static_cast<float>(state.windowHeight) - static_cast<float>(kResizeHandleHeight);
    const float viewportH = std::max(0.0f, viewportBottom - viewportTop);

    const float totalH = CalculateExpandedTotalHeight(ctx, list, winW);
    const float maxScroll = std::max(0.0f, totalH - viewportH);
    const float scrollOffset = std::clamp(state.GetActiveScrollOffset(), 0.0f, maxScroll);

    return CollectVisibleCardsInViewport(
        list,
        winW,
        viewportTop,
        viewportBottom,
        scrollOffset,
        kCommentCardGap,
        [&](const spotcloud::netease::CommentItem& item) {
            return CalculateExpandedCardHeight(ctx, item, winW);
        },
        outNextY
    );
}

std::vector<VisibleCommentCard> CollectVisibleSubCommentCards(
    const D2DRenderContext& ctx,
    const RenderState& state,
    float* outNextY
) {
    const float winW = static_cast<float>(state.windowWidth);
    float parentBottom = kExpandedListTop + 48.0f;
    if (state.activeParentComment) {
        const float pCardH = CalculatePinnedParentCardHeight(ctx, *state.activeParentComment, winW);
        parentBottom = kExpandedListTop + pCardH;
    }

    if (state.subComments.empty()) {
        if (outNextY) *outNextY = parentBottom + kSubCommentCardGap;
        return {};
    }

    const float listTop = parentBottom + 8.0f;
    const float maxBottom = static_cast<float>(state.windowHeight) - kPaddingBottomExpanded;
    const float viewportH = std::max(0.0f, maxBottom - listTop);

    const float subTotalH = CalculateSubCommentsTotalHeight(ctx, state.subComments, winW);
    const float maxScroll = std::max(0.0f, subTotalH - viewportH);
    const float scrollOffset = std::clamp(state.scrollOffsetSub, 0.0f, maxScroll);

    return CollectVisibleCardsInViewport(
        state.subComments,
        winW,
        listTop,
        maxBottom,
        scrollOffset,
        kSubCommentCardGap,
        [&](const spotcloud::netease::CommentItem& item) {
            return CalculateSubCommentCardHeight(ctx, item, winW);
        },
        outNextY
    );
}

CommentTabLayout LayoutHotTab(const D2DRenderContext& ctx) {
    if (ctx.dwriteFactory && ctx.formatTab &&
        ctx.cachedHotTabValid && ctx.cachedTabFormat == ctx.formatTab) {
        CommentTabLayout cached;
        cached.pill = RECT{ kRectTabHot.left, kRectTabHot.top, ctx.cachedHotTabRight, kRectTabHot.bottom };
        cached.iconCenterX = ctx.cachedHotTabIconCenterX;
        cached.labelLeft = ctx.cachedHotTabLabelLeft;
        return cached;
    }
    CommentTabLayout layout = LayoutCommentTab(ctx, kHotTabLabel, kHotTabLabelLen, kFlameIconInkInset, kRectTabHot);
    if (ctx.dwriteFactory && ctx.formatTab) {
        ctx.cachedTabFormat = ctx.formatTab;
        ctx.cachedHotTabIconCenterX = layout.iconCenterX;
        ctx.cachedHotTabLabelLeft = layout.labelLeft;
        ctx.cachedHotTabRight = layout.pill.right;
        ctx.cachedHotTabValid = true;
    }
    return layout;
}

CommentTabLayout LayoutLatestTab(const D2DRenderContext& ctx, int32_t totalComments) {
    if (ctx.dwriteFactory && ctx.formatTab &&
        ctx.cachedLatestTabValid && ctx.cachedTabFormat == ctx.formatTab &&
        ctx.cachedLatestTotalComments == totalComments) {
        CommentTabLayout cached;
        cached.pill = RECT{ kRectTabLatest.left, kRectTabLatest.top, ctx.cachedLatestTabRight, kRectTabLatest.bottom };
        cached.iconCenterX = ctx.cachedLatestTabIconCenterX;
        cached.labelLeft = ctx.cachedLatestTabLabelLeft;
        return cached;
    }
    const std::wstring title = BuildLatestTabTitle(totalComments);
    CommentTabLayout layout = LayoutCommentTab(
        ctx, title.c_str(), static_cast<UINT32>(title.length()), kMessageCircleIconInkInset, kRectTabLatest
    );
    if (ctx.dwriteFactory && ctx.formatTab) {
        ctx.cachedTabFormat = ctx.formatTab;
        ctx.cachedLatestTotalComments = totalComments;
        ctx.cachedLatestTabIconCenterX = layout.iconCenterX;
        ctx.cachedLatestTabLabelLeft = layout.labelLeft;
        ctx.cachedLatestTabRight = layout.pill.right;
        ctx.cachedLatestTabValid = true;
    }
    return layout;
}

} // namespace spotcloud::render
