#include "render/ui_internal.h"
#include "render/image_cache.h"
#include <algorithm>
#include <cmath>
#include <cwchar>

namespace spotcloud::render {

namespace {

// Shared empty-state prompt when a song has no comments at all.
constexpr wchar_t kEmptyNoCommentsMsg[] = L"众爱卿为何一言不发 ?";
constexpr UINT32 kEmptyNoCommentsMsgLen =
    static_cast<UINT32>((sizeof(kEmptyNoCommentsMsg) / sizeof(kEmptyNoCommentsMsg[0])) - 1);

[[nodiscard]] D2D1_ROUNDED_RECT TabPillShape(const RECT& pill) {
    return D2D1_ROUNDED_RECT{
        D2D1::RectF(
            static_cast<float>(pill.left),
            static_cast<float>(pill.top),
            static_cast<float>(pill.right),
            static_cast<float>(pill.bottom)
        ),
        12.0f,
        12.0f
    };
}

[[nodiscard]] float TabPillCenterY(const RECT& pill) noexcept {
    return (static_cast<float>(pill.top) + static_cast<float>(pill.bottom)) * 0.5f;
}

// Label box: the pill's full height with a centred paragraph.
[[nodiscard]] D2D1_RECT_F TabLabelRect(const CommentTabLayout& tab) {
    return D2D1::RectF(
        tab.labelLeft,
        static_cast<float>(tab.pill.top),
        static_cast<float>(tab.pill.right),
        static_cast<float>(tab.pill.bottom)
    );
}

// Shared comment card fill + hover border used in expanded comment lists and sub-comment replies.
void DrawCommentCardSurface(
    const D2DRenderContext& ctx,
    const RenderState& state,
    const VisibleCommentCard& card,
    float winW
) {
    const bool regularScheme = (state.colorScheme == ColorScheme::Regular);
    const D2D1_ROUNDED_RECT cardRect = {
        D2D1::RectF(kPaddingX, card.yTop, winW - kPaddingX, card.yTop + card.height),
        8.0f,
        8.0f
    };
    const bool isCardHover = ::PtInRect(&card.hitRect, state.mousePos);
    if (regularScheme) {
        ctx.target->FillRoundedRectangle(cardRect, ctx.brushCommentCardBg);
        ctx.target->DrawRoundedRectangle(cardRect,
            isCardHover ? ctx.brushSpotifyGreen : ctx.brushCommentBorder,
            1.0f);
    } else if (isCardHover) {
        ctx.target->DrawRoundedRectangle(cardRect, ctx.brushTitleText, 1.0f);
    }
}

// Shared right-aligned heart icon + like digits. Returns the left edge of the heart badge
// (or rightEdge when likedCount <= 0).
float DrawRightAlignedLikeCount(
    const D2DRenderContext& ctx,
    int32_t likedCount,
    float rightEdge,
    float centerY,
    float textTop,
    float textBottom
) {
    if (likedCount <= 0) return rightEdge;
    const std::wstring likesStr = std::to_wstring(likedCount);
    const float likesTextW = static_cast<float>(likesStr.length()) * kBadgeDigitAdvance;
    const float likesTextLeft = rightEdge - likesTextW;
    const float heartCenterX = likesTextLeft - 9.0f;
    DrawCachedHeart(ctx, ctx.brushLikeIcon, D2D1::Point2F(heartCenterX, centerY), 11.0f);
    const D2D1_RECT_F likeRect = D2D1::RectF(likesTextLeft, textTop, rightEdge + 10.0f, textBottom);
    DrawLikeCount(ctx, likesStr, likeRect, ctx.brushLikeCount);
    return heartCenterX - 5.5f;
}

// Shared end-of-list footer rendered below the last comment / reply card.
void DrawListEndFooter(const D2DRenderContext& ctx, float yCursor, float winW) {
    const D2D1_RECT_F endRect = D2D1::RectF(kPaddingX, yCursor + 2.0f, winW - kPaddingX, yCursor + 22.0f);
    DrawTextAligned(ctx, L"已加载全部评论", 7, ctx.formatEmptyState, endRect, ctx.brushUserName);
}

// Draws the "<time>   <region>" meta run with independent colours for the two parts. Used where
// the meta row is not combined with a user name (pinned parent card, sub-comment cards).
void DrawTimeRegionMetaText(
    const D2DRenderContext& ctx,
    const std::wstring& timeText,
    const std::wstring& location,
    const D2D1_RECT_F& rect,
    DWRITE_TEXT_ALIGNMENT alignment
) {
    if (!ctx.target || !ctx.dwriteFactory || !ctx.formatMeta) return;

    std::wstring text = timeText;
    if (!location.empty()) {
        if (!text.empty()) {
            text += L"   ";
        }
        text += location;
    }
    if (text.empty()) return;

    const D2D1_RECT_F aligned = SnapTextRect(rect, ctx.textSnapMode, ctx.dpiScale);
    IDWriteTextLayout* pLayout = nullptr;
    if (SUCCEEDED(ctx.dwriteFactory->CreateTextLayout(
            text.c_str(),
            static_cast<UINT32>(text.length()),
            ctx.formatMeta,
            aligned.right - aligned.left,
            aligned.bottom - aligned.top,
            &pLayout)) && pLayout) {
        pLayout->SetTextAlignment(alignment);
        ctx.target->DrawTextLayout(
            D2D1::Point2F(aligned.left, aligned.top), pLayout, ctx.brushAccentText,
            D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        pLayout->Release();
    }
}

// Applies the panel surface colour: the scheme's RGB at the active tray preset's opacity.
// Rewritten unconditionally every frame, so switching presets or schemes always converges.
void ApplyPanelAppearance(const D2DRenderContext& ctx, const RenderState& state) {
    if (ctx.brushGlassBg) {
        ctx.brushGlassBg->SetColor(PanelColorForLevel(state.panelColor, state.transparencyLevel));
    }
}

} // namespace

// Draws text with the context's TextSnapMode applied to the rect origin only.
// Width and height are preserved exactly, so text layout width, wrapping and
// trimming behavior are never altered by the alignment strategy.
// Mode None (default) forwards the original float rect unchanged.
void DrawTextAligned(
    const D2DRenderContext& ctx,
    const wchar_t* text,
    UINT32 textLength,
    IDWriteTextFormat* format,
    const D2D1_RECT_F& rect,
    ID2D1Brush* brush
) {
    if (!ctx.target) return;
    D2D1_RECT_F alignedRect = SnapTextRect(rect, ctx.textSnapMode, ctx.dpiScale);
    ctx.target->DrawText(text, textLength, format, alignedRect, brush, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
}

// Like-count digits in the Meta style (11 px Medium), matching adjacent timestamps & metadata.
void DrawLikeCount(
    const D2DRenderContext& ctx,
    const std::wstring& digits,
    const D2D1_RECT_F& rect,
    ID2D1Brush* brush
) {
    const UINT32 length = static_cast<UINT32>(digits.length());
    if (!ctx.target || length == 0) return;
    DrawTextAligned(ctx, digits.c_str(), length, ctx.formatMeta, rect, brush);
}

void DrawResizeHandle(const D2DRenderContext& ctx, const RenderState& state) {
    const float handleY = static_cast<float>(state.windowHeight) - 5.0f;
    D2D1_ROUNDED_RECT handlePill = {
        D2D1::RectF(
            (static_cast<float>(state.windowWidth) - kResizeIndicatorWidth) * 0.5f,
            handleY,
            (static_cast<float>(state.windowWidth) + kResizeIndicatorWidth) * 0.5f,
            handleY + kResizeIndicatorHeight
        ),
        1.0f,
        1.0f
    };
    const bool regularScheme = (state.colorScheme == ColorScheme::Regular);
    ctx.target->FillRoundedRectangle(handlePill,
        regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText);
}

void DrawFrostedGlassCard(const D2DRenderContext& ctx, const RenderState& state) {
    if (!ctx.target) return;

    const bool isLocked = state.isLocked; // Locked/unlocked share the same edge treatment.
    (void)isLocked;
    const bool blurEnabled = state.glassBlurEnabled;

    const float w = static_cast<float>(state.windowWidth);
    const float h = static_cast<float>(state.windowHeight);

    // Single flat panel colour (base RGB at the active tray preset's opacity), no gradient.
    ID2D1Brush* fill = ctx.brushGlassBg;

    // Two shapes, matching the window configuration:
    //  - acrylic on  -> fill the whole rectangle; the window's own rounding supplies the outline,
    //                  so the outermost pixel stays one colour (a rounded card left a pale rim
    //                  where its antialiased edge met the acrylic tint).
    //  - acrylic off -> no tint exists, so the card draws its own rounded outline and gets a
    //                  proper antialiased arc back.
    if (blurEnabled) {
        ctx.target->FillRectangle(D2D1::RectF(0.0f, 0.0f, w, h), fill);
    } else {
        const D2D1_ROUNDED_RECT panel = {
            D2D1::RectF(0.0f, 0.0f, w, h),
            kWindowCornerRadius,
            kWindowCornerRadius
        };
        ctx.target->FillRoundedRectangle(panel, fill);
    }
}

void DrawMarqueeText(
    const D2DRenderContext& ctx,
    const std::wstring& text,
    IDWriteTextFormat* format,
    const D2D1_RECT_F& bounds,
    ID2D1Brush* brush,
    double timeSec,
    DWRITE_TEXT_ALIGNMENT defaultAlignment,
    bool* pNeedsAnimation,
    float trailingMargin
) {
    if (!ctx.target || !ctx.dwriteFactory || !format || text.empty()) return;

    const float containerWidth = bounds.right - bounds.left;
    const float containerHeight = bounds.bottom - bounds.top;
    if (containerWidth <= 0.0f || containerHeight <= 0.0f) return;

    IDWriteTextLayout* pLayout = nullptr;
    float textWidth = 0.0f;

    // Reuse cached immutable IDWriteTextLayout across 30 FPS marquee ticks / repaints.
    for (size_t i = 0; i < ctx.marqueeCache.size(); ++i) {
        const auto& e = ctx.marqueeCache[i];
        if (e.format == format &&
            e.containerWidth == containerWidth &&
            e.alignment == defaultAlignment &&
            e.trailingMargin == trailingMargin &&
            e.text == text) {
            pLayout = e.layout;
            textWidth = e.textWidth;
            break;
        }
    }

    if (!pLayout) {
        HRESULT hr = ctx.dwriteFactory->CreateTextLayout(
            text.c_str(),
            static_cast<UINT32>(text.length()),
            format,
            10000.0f,
            containerHeight,
            &pLayout
        );
        if (FAILED(hr) || !pLayout) return;

        pLayout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        pLayout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        DWRITE_TRIMMING noTrimming = { DWRITE_TRIMMING_GRANULARITY_NONE, 0, 0 };
        pLayout->SetTrimming(&noTrimming, nullptr);
        pLayout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        DWRITE_TEXT_METRICS metrics = {};
        pLayout->GetMetrics(&metrics);
        textWidth = metrics.width;

        if (textWidth <= containerWidth) {
            float effectiveWidth = containerWidth;
            if (defaultAlignment == DWRITE_TEXT_ALIGNMENT_TRAILING) {
                effectiveWidth -= trailingMargin;
            }
            if (effectiveWidth < 0.0f) effectiveWidth = 0.0f;
            pLayout->SetMaxWidth(effectiveWidth);
            pLayout->SetTextAlignment(defaultAlignment);
        } else {
            pLayout->SetMaxWidth(textWidth + 10.0f);
        }

        constexpr size_t kMaxMarqueeCacheEntries = 32;
        if (ctx.marqueeCache.size() >= kMaxMarqueeCacheEntries) {
            if (ctx.marqueeCache.front().layout) {
                ctx.marqueeCache.front().layout->Release();
            }
            ctx.marqueeCache.erase(ctx.marqueeCache.begin());
        }
        ctx.marqueeCache.push_back(D2DRenderContext::MarqueeLayoutCacheEntry{
            format, text, containerWidth, defaultAlignment, trailingMargin, pLayout, textWidth
        });
    }

    if (textWidth <= containerWidth) {
        D2D1_POINT_2F origin = D2D1::Point2F(bounds.left, bounds.top);
        ctx.target->DrawTextLayout(origin, pLayout, brush, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        return;
    }

    if (pNeedsAnimation) {
        *pNeedsAnimation = true;
    }

    constexpr float kGap = 40.0f;
    constexpr float kSpeed = 30.0f;
    constexpr double kPauseSec = 1.8;
    const double scrollDistance = static_cast<double>(textWidth + kGap);
    const double scrollDuration = scrollDistance / kSpeed;
    const double cycleDuration = kPauseSec + scrollDuration;

    double timeInCycle = fmod(timeSec, cycleDuration);
    if (timeInCycle < 0.0) timeInCycle += cycleDuration;

    float scrollOffset = 0.0f;
    if (timeInCycle >= kPauseSec) {
        scrollOffset = static_cast<float>((timeInCycle - kPauseSec) * kSpeed);
    }

    ctx.target->PushAxisAlignedClip(bounds, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    const float x1 = bounds.left - scrollOffset;
    ctx.target->DrawTextLayout(D2D1::Point2F(x1, bounds.top), pLayout, brush, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);

    const float x2 = x1 + textWidth + kGap;
    if (x2 < bounds.right) {
        ctx.target->DrawTextLayout(D2D1::Point2F(x2, bounds.top), pLayout, brush, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    }

    ctx.target->PopAxisAlignedClip();
}

void DrawTopHeader(const D2DRenderContext& ctx, const RenderState& state) {
    if (!ctx.target) return;

    POINT pt = state.mousePos;
    const bool regularScheme = (state.colorScheme == ColorScheme::Regular);

    // 1. Cover Art (56x56, rounded like the panel corners)
    D2D1_ROUNDED_RECT coverRect = {
        D2D1::RectF(kCoverX, kCoverY, kCoverX + kCoverSize, kCoverY + kCoverSize),
        kCoverCornerRadius,
        kCoverCornerRadius
    };
    if (ctx.coverBitmap) {
        const D2D1_RECT_F destRect = D2D1::RectF(kCoverX, kCoverY, kCoverX + kCoverSize, kCoverY + kCoverSize);
        if (ctx.coverBitmapBrush) {
            const D2D1_SIZE_F bitmapSize = ctx.coverBitmap->GetSize();
            if (bitmapSize.width > 0.0f && bitmapSize.height > 0.0f) {
                const float scaleX = kCoverSize / bitmapSize.width;
                const float scaleY = kCoverSize / bitmapSize.height;
                ctx.coverBitmapBrush->SetTransform(
                    D2D1::Matrix3x2F::Scale(scaleX, scaleY) *
                    D2D1::Matrix3x2F::Translation(destRect.left, destRect.top)
                );
                ctx.target->FillRoundedRectangle(coverRect, ctx.coverBitmapBrush);
            }
        } else {
            ImageCache::DrawRoundedImage(
                ctx.target,
                ctx.coverBitmap,
                destRect,
                kCoverCornerRadius
            );
        }
    } else {
        ctx.target->FillRoundedRectangle(coverRect, ctx.brushCardBg);
        DrawIconMusic(ctx.target, ctx.brushSpotifyGreen, D2D1::Point2F(kCoverX + kCoverSize * 0.5f, kCoverY + kCoverSize * 0.5f), 22.0f, ctx.strokeStyleRound);
    }
    ctx.target->DrawRoundedRectangle(coverRect, ctx.brushBorderSubtle, 1.0f);

    // 2. Lyric Line (unified lyric layout regardless of whether lyrics exist)
    constexpr const wchar_t* kNoLyricsFallbackText = L"🎷🪈🎸🎺🪗🪇🎻🥁🪘";
    std::wstring lyricText;
    if (state.lyricState == RenderState::LyricLoadState::Available &&
        state.currentLyricLine >= 0 &&
        state.currentLyricLine < static_cast<int>(state.currentLyrics.lines.size())) {
        lyricText = state.currentLyrics.lines[static_cast<size_t>(state.currentLyricLine)].text;
    } else if (state.lyricState == RenderState::LyricLoadState::Loading ||
               state.lyricState == RenderState::LyricLoadState::Unavailable) {
        lyricText = kNoLyricsFallbackText;
    }

    ID2D1Brush* subtitleBrush = regularScheme ? ctx.brushUserName : ctx.brushAccentText;
    IDWriteTextFormat* subtitleFormat = ctx.formatLyric ? ctx.formatLyric : ctx.formatArtistAlbum;

    const D2D1_RECT_F lyricRect = D2D1::RectF(
        kTextContainerX,
        kArtistAlbumY,
        kLyricContainerRight,
        kArtistAlbumY + kArtistAlbumHeight
    );
    DrawMarqueeText(
        ctx,
        lyricText,
        subtitleFormat,
        lyricRect,
        subtitleBrush,
        state.lyricMarqueeTimeSec,
        DWRITE_TEXT_ALIGNMENT_CENTER,
        &state.hasMarqueeText,
        0.0f
    );

    // 3. Dynamic Centered Song Title (already normalized to Simplified Chinese by OnSmtcUpdate)
    // Always show "歌曲 - 歌手" in the centered title row while the lower row shows lyrics or fallback icons.
    std::wstring title = state.track.title.empty()
        ? L"未检测到播放曲目"
        : state.track.title;
    if (!state.track.title.empty() && !state.track.artist.empty()) {
        title += L" - " + state.track.artist;
    }

    const D2D1_RECT_F titleRect = D2D1::RectF(
        kTextContainerX,
        kTitleY,
        kTextContainerRight,
        kTitleY + kTitleHeight
    );

    DrawMarqueeText(
        ctx,
        title,
        ctx.formatTitle,
        titleRect,
        ctx.brushTitleText,
        state.marqueeTimeSec,
        DWRITE_TEXT_ALIGNMENT_CENTER,
        &state.hasMarqueeText
    );

    // 4. (Header divider removed: the panel reads as one continuous surface now.)

    // 5. Right-side Controls
    if (regularScheme) {
        // Border around the three playback buttons, matching the comment cards.
        D2D1_ROUNDED_RECT playCtlBorder = {
            D2D1::RectF(
                static_cast<float>(kRectPlayCtlPill.left),
                static_cast<float>(kRectPlayCtlPill.top),
                static_cast<float>(kRectPlayCtlPill.right),
                static_cast<float>(kRectPlayCtlPill.bottom)
            ),
            kControlsPillRadius,
            kControlsPillRadius
        };
        const bool playGroupHover = ::PtInRect(&kRectPlayCtlPill, pt);
        ctx.target->DrawRoundedRectangle(playCtlBorder,
            playGroupHover ? ctx.brushSpotifyGreen : ctx.brushBorderSubtle, 1.0f);
    }

    const float controlCenterY =
        (static_cast<float>(kRectPlayCtlPill.top) + static_cast<float>(kRectPlayCtlPill.bottom)) * 0.5f;

    // Prev Button
    RECT rcPrev = { 282, kRectPlayCtlPill.top + 2, 302, kRectPlayCtlPill.bottom - 2 };
    bool isPrevHover = ::PtInRect(&rcPrev, pt);
    if (isPrevHover) {
        ctx.target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(292.0f, controlCenterY), 10.0f, 10.0f), ctx.brushHoverLight);
    }
    DrawCachedPrev(ctx, ctx.brushTitleText, D2D1::Point2F(292.0f, controlCenterY), 10.0f);

    // Play / Pause Button
    RECT rcPlay = { 306, kRectPlayCtlPill.top + 1, 328, kRectPlayCtlPill.bottom - 1 };
    bool isPlayHover = ::PtInRect(&rcPlay, pt);
    if (isPlayHover) {
        ctx.target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(317.0f, controlCenterY), 11.0f, 11.0f), ctx.brushHoverLight);
    }
    if (state.track.isPlaying) {
        DrawIconPause(ctx.target,
                      regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText,
                      D2D1::Point2F(317.0f, controlCenterY), 11.0f, ctx.strokeStyleRound);
    } else {
        DrawCachedPlay(ctx,
                       regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText,
                       D2D1::Point2F(317.5f, controlCenterY), 11.0f);
    }

    // Next Button
    RECT rcNext = { 332, kRectPlayCtlPill.top + 2, 352, kRectPlayCtlPill.bottom - 2 };
    bool isNextHover = ::PtInRect(&rcNext, pt);
    if (isNextHover) {
        ctx.target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(342.0f, controlCenterY), 10.0f, 10.0f), ctx.brushHoverLight);
    }
    DrawCachedNext(ctx, ctx.brushTitleText, D2D1::Point2F(342.0f, controlCenterY), 10.0f);

    // Switch Candidate ("换源") [360, 9, 410, 33]
    const bool isCandHover = ::PtInRect(&kRectCandidateSwitchBtn, pt);
    D2D1_ROUNDED_RECT candRect = {
        D2D1::RectF(
            static_cast<float>(kRectCandidateSwitchBtn.left),
            static_cast<float>(kRectCandidateSwitchBtn.top),
            static_cast<float>(kRectCandidateSwitchBtn.right),
            static_cast<float>(kRectCandidateSwitchBtn.bottom)
        ),
        kControlBtnRadius,
        kControlBtnRadius
    };
    if (isCandHover) {
        ctx.target->FillRoundedRectangle(candRect, ctx.brushHoverLight);
    }
    if (regularScheme) {
        ctx.target->DrawRoundedRectangle(candRect,
            isCandHover ? ctx.brushSpotifyGreen : ctx.brushBorderSubtle, 1.0f);
    }
    DrawCachedShuffle(ctx,
                      regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText,
                      D2D1::Point2F(371.0f, controlCenterY), 11.0f);
    D2D1_RECT_F candTextRect = D2D1::RectF(
        380.0f,
        static_cast<float>(kRectCandidateSwitchBtn.top) + 4.0f,
        406.0f,
        static_cast<float>(kRectCandidateSwitchBtn.bottom) - 4.0f);
    DrawTextAligned(ctx, L"换源", 2, ctx.formatBadge, candTextRect, ctx.brushTitleText);

    // Pin Button [419, 12, 443, 36]. The icon is centred from the same rect as the hover mask so
    // it can never drift sideways inside the background.
    D2D1_ROUNDED_RECT pinRect = {
        D2D1::RectF(
            static_cast<float>(kRectPinButton.left),
            static_cast<float>(kRectPinButton.top),
            static_cast<float>(kRectPinButton.right),
            static_cast<float>(kRectPinButton.bottom)
        ),
        kControlBtnRadius,
        kControlBtnRadius
    };
    const float pinCenterX =
        (static_cast<float>(kRectPinButton.left) + static_cast<float>(kRectPinButton.right)) * 0.5f;
    const float pinCenterY =
        (static_cast<float>(kRectPinButton.top) + static_cast<float>(kRectPinButton.bottom)) * 0.5f;
    bool isPinHover = ::PtInRect(&kRectPinButton, pt);
    if (state.isLocked) {
        ctx.target->FillRoundedRectangle(pinRect, ctx.brushOrangeBadgeBg);
        ctx.target->DrawRoundedRectangle(pinRect,
            regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText, 1.0f);
        DrawCachedPin(ctx,
                      regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText,
                      D2D1::Point2F(pinCenterX, pinCenterY), 13.0f, true);
    } else {
        if (isPinHover) {
            ctx.target->FillRoundedRectangle(pinRect, ctx.brushHoverLight);
        }
        DrawCachedPin(ctx,
                      regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText,
                      D2D1::Point2F(pinCenterX, pinCenterY), 13.0f, false);
    }

    // Expand / Collapse Chevron [448, 12, 472, 36]
    D2D1_ROUNDED_RECT expRect = {
        D2D1::RectF(
            static_cast<float>(kRectExpandCollapseBtn.left),
            static_cast<float>(kRectExpandCollapseBtn.top),
            static_cast<float>(kRectExpandCollapseBtn.right),
            static_cast<float>(kRectExpandCollapseBtn.bottom)
        ),
        kControlBtnRadius,
        kControlBtnRadius
    };
    const float expCenterX =
        (static_cast<float>(kRectExpandCollapseBtn.left) + static_cast<float>(kRectExpandCollapseBtn.right)) * 0.5f;
    const float expCenterY =
        (static_cast<float>(kRectExpandCollapseBtn.top) + static_cast<float>(kRectExpandCollapseBtn.bottom)) * 0.5f;
    bool isExpHover = ::PtInRect(&kRectExpandCollapseBtn, pt);
    if (isExpHover) {
        ctx.target->FillRoundedRectangle(expRect, ctx.brushHoverLight);
    }
    if (state.isExpanded) {
        DrawIconChevronUp(ctx.target, ctx.brushTitleText, D2D1::Point2F(expCenterX, expCenterY), 14.0f, ctx.strokeStyleRound);
    } else {
        DrawIconChevronDown(ctx.target, ctx.brushTitleText, D2D1::Point2F(expCenterX, expCenterY), 14.0f, ctx.strokeStyleRound);
    }
}

void DrawCapsuleBar(const D2DRenderContext& ctx, const RenderState& state) {
    if (!ctx.target) return;

    float winW = static_cast<float>(state.windowWidth);
    float winH = static_cast<float>(state.windowHeight);

    // Height centered between album cover bottom (65px) and panel bottom edge (winH), offset -5px
    D2D1_RECT_F promptRect = D2D1::RectF(
        kPaddingX,
        60.0f,
        winW - kPaddingX,
        winH - 5.0f
    );

    if (state.isLoading) {
        return;
    }

    if (state.hotComments.empty() && state.allComments.empty()) {
        DrawTextAligned(ctx,
            kEmptyNoCommentsMsg,
            kEmptyNoCommentsMsgLen,
            ctx.formatEmptyState,
            promptRect,
            ctx.brushUserName
        );
        return;
    }

    const auto& list = !state.hotComments.empty() ? state.hotComments : state.allComments;
    const auto& comment = list[state.activeCommentIndex % list.size()];

    // Quoted Comment Content
    std::wstring quoted = L"“" + comment.content + L"”";

    // Dynamic right-aligned Bottom Meta ("用户名 时间 地区 点赞"), shifted down by 2px further (+4px total)
    float metaBottom = winH - kPaddingBottomCollapsed + 4.0f;
    float metaTop = metaBottom - 20.0f;
    // Optical vertical centring: with equal geometric gaps the glyphs still read as top-heavy
    // because the meta row's line box insets more than the body's, so the quote is nudged down.
    // The nudge borrows from the gap below instead of growing the window, so the content box
    // bottom follows it; stopping at metaTop - gap cut the bottom off the last text line.
    float contentTop = kCapsuleContentTop + kCapsuleTextOpticalOffset;
    float contentBottom = std::max(contentTop, metaTop - kCapsuleContentGap + kCapsuleTextOpticalOffset);

    D2D1_RECT_F contentRect = D2D1::RectF(
        kPaddingX + 6.0f,
        contentTop,
        winW - kPaddingX - 6.0f,
        contentBottom
    );

    ctx.target->PushAxisAlignedClip(contentRect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    // A comment that fits on one line is centred horizontally; wrapped comments stay left aligned
    // so every line still starts on the same edge.
    IDWriteTextFormat* collapsedCommentFormat =
        ctx.formatCollapsedComment ? ctx.formatCollapsedComment : ctx.formatCommentBody;
    bool drewLayout = false;
    if (ctx.dwriteFactory && collapsedCommentFormat && !quoted.empty()) {
        IDWriteTextLayout* pLayout = nullptr;
        if (SUCCEEDED(ctx.dwriteFactory->CreateTextLayout(
                quoted.c_str(),
                static_cast<UINT32>(quoted.length()),
                collapsedCommentFormat,
                contentRect.right - contentRect.left,
                contentRect.bottom - contentRect.top,
                &pLayout)) && pLayout) {
            DWRITE_TEXT_METRICS metrics = {};
            if (SUCCEEDED(pLayout->GetMetrics(&metrics)) && metrics.lineCount <= 1) {
                pLayout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            }
            ctx.target->DrawTextLayout(
                D2D1::Point2F(contentRect.left, contentRect.top), pLayout, ctx.brushCommentText,
                D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
            pLayout->Release();
            drewLayout = true;
        }
    }
    if (!drewLayout) {
        DrawTextAligned(ctx,
            quoted.c_str(),
            static_cast<UINT32>(quoted.length()),
            collapsedCommentFormat,
            contentRect,
            ctx.brushCommentText
        );
    }
    ctx.target->PopAxisAlignedClip();

    // Dynamic right-aligned Bottom Meta
    float metaRight = winW - kPaddingX - 6.0f;

    // 1. Likes (no pill in either scheme)
    const float badgeLeft = DrawRightAlignedLikeCount(
        ctx, comment.likedCount, metaRight, metaTop + 10.0f, metaTop + 2.0f, metaBottom - 2.0f);

    // 2. User tag + comment time + region, right-aligned as one group next to the like badge.
    // Rendering them as a single trailing-aligned run closes the empty gap a leading-aligned
    // user name used to leave between the name and the badge.
    std::wstring userTag = L"@" + comment.userName;
    const std::wstring& timeText = GetCachedFormattedTime(comment);
    std::wstring regionText = comment.location;
    std::wstring metaTail = timeText;
    if (!regionText.empty()) {
        // Short-only comments have no timestamp, so only add the gap when the time is there.
        if (!metaTail.empty()) {
            metaTail += L"  ";
        }
        metaTail += regionText;
    }
    std::wstring metaText = userTag;
    if (!metaTail.empty()) {
        const std::wstring spacer = L"   "; // ~9 px gap at the 11 px Meta size
        metaText += spacer + metaTail;
    }

    const float metaLeft = kPaddingX + 6.0f;
    const float metaTextRight = (comment.likedCount > 0) ? (badgeLeft - 10.0f) : metaRight;
    if (ctx.dwriteFactory && ctx.formatMeta && metaTextRight > metaLeft) {
        IDWriteTextLayout* pLayout = nullptr;
        if (SUCCEEDED(ctx.dwriteFactory->CreateTextLayout(
                metaText.c_str(),
                static_cast<UINT32>(metaText.length()),
                ctx.formatMeta,
                metaTextRight - metaLeft,
                // Use the same 16 px box as the like badge so time/region and the like count
                // share one vertical centre (the badge rect spans metaTop+2 .. metaBottom-2).
                metaBottom - (metaTop + 4.0f),
                &pLayout)) && pLayout) {
            pLayout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            pLayout->SetFontSize(12.0f, DWRITE_TEXT_RANGE{ 0, static_cast<UINT32>(userTag.length()) });
            pLayout->SetDrawingEffect(ctx.brushUserName,
                DWRITE_TEXT_RANGE{ 0, static_cast<UINT32>(userTag.length()) });
            D2D1_RECT_F metaClip = D2D1::RectF(metaLeft, metaTop, metaRight, metaBottom);
            ctx.target->PushAxisAlignedClip(metaClip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            ctx.target->DrawTextLayout(
                D2D1::Point2F(metaLeft, metaTop + 2.0f), pLayout, ctx.brushAccentText,
                D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
            ctx.target->PopAxisAlignedClip();
            pLayout->Release();
        }
    }
}

void DrawExpandedCard(const D2DRenderContext& ctx, const RenderState& state) {
    if (!ctx.target) return;

    // 1. Hot Comments Tab (Flame)
    const bool regularScheme = (state.colorScheme == ColorScheme::Regular);
    const CommentTabLayout hotTab = LayoutHotTab(ctx);
    if (state.commentTab == RenderState::CommentTab::Hot) {
        if (regularScheme) {
            // Regular: orange 16% pill with an Orange400 outline.
            ctx.target->FillRoundedRectangle(TabPillShape(hotTab.pill), ctx.brushOrangeBadgeBg);
            ctx.target->DrawRoundedRectangle(TabPillShape(hotTab.pill), ctx.brushOrange400, 1.0f);
        } else {
            // Colorful: neutral selection surface.
            ctx.target->FillRoundedRectangle(TabPillShape(hotTab.pill), ctx.brushCardHoverBg);
            ctx.target->DrawRoundedRectangle(TabPillShape(hotTab.pill), ctx.brushBorderSubtle, 1.0f);
        }
    }
    DrawCachedFlame(
        ctx, regularScheme ? ctx.brushOrange400 : ctx.brushTitleText,
        D2D1::Point2F(hotTab.iconCenterX, TabPillCenterY(hotTab.pill) + kTabFlameIconOpticalOffsetY),
        kTabPillIconSize
    );
    DrawTextAligned(ctx, kHotTabLabel, kHotTabLabelLen, ctx.formatTab, TabLabelRect(hotTab),
                    regularScheme ? ctx.brushOrange400 : ctx.brushTitleText);

    // Latest Comments Tab (MessageCircle)
    const CommentTabLayout latestTab = LayoutLatestTab(ctx, state.totalComments);
    if (state.commentTab == RenderState::CommentTab::Latest) {
        if (regularScheme) {
            ctx.target->FillRoundedRectangle(TabPillShape(latestTab.pill), ctx.brushCardHoverBg);
            ctx.target->DrawRoundedRectangle(TabPillShape(latestTab.pill), ctx.brushSpotifyGreen, 1.0f);
        } else {
            ctx.target->FillRoundedRectangle(TabPillShape(latestTab.pill), ctx.brushCardHoverBg);
            ctx.target->DrawRoundedRectangle(TabPillShape(latestTab.pill), ctx.brushBorderSubtle, 1.0f);
        }
    }
    DrawCachedMessageCircle(
        ctx, regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText,
        D2D1::Point2F(latestTab.iconCenterX, TabPillCenterY(latestTab.pill)),
        kTabPillIconSize
    );
    std::wstring latestTitle = BuildLatestTabTitle(state.totalComments);
    DrawTextAligned(ctx, latestTitle.c_str(), static_cast<UINT32>(latestTitle.length()), ctx.formatTab, TabLabelRect(latestTab),
                    regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText);

    // 2. Comments List or Empty State
    const auto& list = (state.commentTab == RenderState::CommentTab::Hot) ? state.hotComments : state.allComments;
    if (list.empty()) {
        float winW = static_cast<float>(state.windowWidth);
        float winH = static_cast<float>(state.windowHeight);
        // Height centered between "精彩热评" tab bottom (97px) and panel bottom edge (winH), offset -10px (raised by 5px total)
        D2D1_RECT_F emptyCardRect = D2D1::RectF(
            kPaddingX,
            84.0f,
            winW - kPaddingX,
            winH - 13.0f
        );
        const wchar_t* emptyMsg = state.isLoading
            ? L"评论正在赶来，稍安勿躁 ..."
            : ((state.commentTab == RenderState::CommentTab::Hot)
                ? (state.allComments.empty() ? kEmptyNoCommentsMsg : L"神评还未出现，看看 “全部评论” 吧 ~")
                : kEmptyNoCommentsMsg);
        DrawTextAligned(ctx, emptyMsg, static_cast<UINT32>(wcslen(emptyMsg)), ctx.formatEmptyState, emptyCardRect, ctx.brushUserName);
    } else {
        const float winW = static_cast<float>(state.windowWidth);
        const float viewportTop = kExpandedListTop;
        const float viewportBottom = static_cast<float>(state.windowHeight) - kResizeHandleHeight;

        // 1. Clip comment list to viewport area (top expanded by 2px so first card's 1px stroke is not clipped)
        D2D1_RECT_F viewportClip = D2D1::RectF(0.0f, viewportTop - 2.0f, winW, viewportBottom);
        ctx.target->PushAxisAlignedClip(viewportClip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

        float yCursor = viewportTop;
        const auto visibleCards = CollectVisibleExpandedCards(ctx, state, &yCursor);
        for (const auto& card : visibleCards) {
            const auto& item = list[card.index];
            const float cardTop = card.yTop;
            const float cardH = card.height;

            DrawCommentCardSurface(ctx, state, card, winW);

            // User name + comment time + region, laid out as one run so the gaps are exact:
            // orange "@name", a fixed spacer, the timestamp, then the region.
            std::wstring user = L"@" + item.userName;
            const std::wstring& timeText = GetCachedFormattedTime(item);
            std::wstring regionText = item.location;
            std::wstring metaText = timeText;
            if (!regionText.empty()) {
                // Spacing only separates the region from the timestamp (no "来自" wording).
                if (!metaText.empty()) {
                    metaText += L"   ";
                }
                metaText += regionText;
            }
            std::wstring headerText = user;
            if (!metaText.empty()) {
                const std::wstring spacer = L"    "; // 4 spaces ≈ 12 px gap at the 11 px Meta size
                headerText += spacer + metaText;
            }

            const float headerLeft = kPaddingX + 10.0f;
            // Stop short of the like count if present so a long name never runs into it.
            const float headerRight = (item.likedCount > 0)
                ? (winW - kPaddingX - 64.0f)
                : (winW - kPaddingX - 10.0f);
            const D2D1_RECT_F headerRect = D2D1::RectF(headerLeft, cardTop + 5.0f, headerRight, cardTop + 20.0f);

            if (ctx.dwriteFactory && ctx.formatMeta && !headerText.empty()) {
                IDWriteTextLayout* pLayout = nullptr;
                if (SUCCEEDED(ctx.dwriteFactory->CreateTextLayout(
                        headerText.c_str(),
                        static_cast<UINT32>(headerText.length()),
                        ctx.formatMeta,
                        headerRight - headerLeft,
                        headerRect.bottom - headerRect.top,
                        &pLayout)) && pLayout) {
                    pLayout->SetDrawingEffect(ctx.brushUserName,
                        DWRITE_TEXT_RANGE{ 0, static_cast<UINT32>(user.length()) });
                    ctx.target->PushAxisAlignedClip(headerRect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                    ctx.target->DrawTextLayout(
                        D2D1::Point2F(headerLeft, headerRect.top), pLayout, ctx.brushAccentText,
                        D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
                    ctx.target->PopAxisAlignedClip();
                    pLayout->Release();
                }
            }

            // Like count: icon and number right-aligned as one group, ~3 px apart (only if likedCount > 0)
            DrawRightAlignedLikeCount(
                ctx, item.likedCount, winW - kPaddingX - 10.0f,
                cardTop + 12.5f, cardTop + 5.0f, cardTop + 20.0f);

            // Comment text
            float textTop = cardTop + 22.0f;
            float textBottom = cardTop + cardH - 6.0f;
            D2D1_RECT_F cRect = D2D1::RectF(kPaddingX + 10.0f, textTop, winW - kPaddingX - 10.0f, textBottom);
            ctx.target->PushAxisAlignedClip(cRect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            DrawTextAligned(ctx, item.content.c_str(), static_cast<UINT32>(item.content.length()), ctx.formatCommentBody, cRect, ctx.brushCommentText);
            ctx.target->PopAxisAlignedClip();
        }

        // Bottom status footer: only show "已加载全部评论" once all comments have loaded
        if (!list.empty()) {
            bool hasMore = (state.commentTab == RenderState::CommentTab::Hot)
                ? state.hotCommentsHasMore
                : state.allCommentsHasMore;
            if (!hasMore) {
                DrawListEndFooter(ctx, yCursor, winW);
            }
        }

        ctx.target->PopAxisAlignedClip();
    }

    // 3. Bottom Resize Indicator Handle (expanded mode only)
    DrawResizeHandle(ctx, state);
}

void DrawSubCommentsDrawer(const D2DRenderContext& ctx, const RenderState& state) {
    if (!ctx.target) return;

    const float winW = static_cast<float>(state.windowWidth);
    const bool regularScheme = (state.colorScheme == ColorScheme::Regular);

    // No opaque backdrop: the drawer sits on the same panel surface and uses the same layout grid
    // as the hot / latest tabs (tab row at y 73..97, list starting at kExpandedListTop).

    // Back button, styled and positioned like a tab
    D2D1_ROUNDED_RECT backBtnRect = {
        D2D1::RectF(
            static_cast<float>(kRectDrawerBackBtn.left),
            static_cast<float>(kRectDrawerBackBtn.top),
            static_cast<float>(kRectDrawerBackBtn.right),
            static_cast<float>(kRectDrawerBackBtn.bottom)
        ),
        12.0f,
        12.0f
    };
    const bool isBackHover = ::PtInRect(&kRectDrawerBackBtn, state.mousePos);
    ctx.target->FillRoundedRectangle(backBtnRect, isBackHover ? ctx.brushCardHoverBg : ctx.brushPillBg);
    if (isBackHover) {
        ctx.target->DrawRoundedRectangle(backBtnRect, ctx.brushBorderSubtle, 1.0f);
    }
    ID2D1Brush* backBrush;
    if (regularScheme) {
        backBrush = isBackHover ? ctx.brushSpotifyGreen : ctx.brushCommentText;
    } else {
        backBrush = isBackHover ? ctx.brushTitleText : ctx.brushCommentText;
    }
    DrawIconChevronLeft(ctx.target, backBrush,
                        D2D1::Point2F(18.0f, 85.0f), 10.0f, ctx.strokeStyleRound);
    D2D1_RECT_F backTextRect = D2D1::RectF(
        27.0f,
        static_cast<float>(kRectDrawerBackBtn.top),
        static_cast<float>(kRectDrawerBackBtn.right),
        static_cast<float>(kRectDrawerBackBtn.bottom)
    );
    DrawTextAligned(ctx, L"返回主评论", 5, ctx.formatTab, backTextRect, backBrush);

    // Pinned Parent Comment, aligned with the comment list of the other two tabs
    float parentBottom = kExpandedListTop + 48.0f;
    if (state.activeParentComment) {
        const float pCardH = CalculatePinnedParentCardHeight(ctx, *state.activeParentComment, winW);
        parentBottom = kExpandedListTop + pCardH;

        D2D1_ROUNDED_RECT parentCard = {
            D2D1::RectF(kPaddingX, kExpandedListTop, winW - kPaddingX, parentBottom),
            10.0f,
            10.0f
        };
        if (regularScheme) {
            ctx.target->FillRoundedRectangle(parentCard, ctx.brushCommentCardBg);
            ctx.target->DrawRoundedRectangle(parentCard, ctx.brushSpotifyGreen, 1.0f);
        } else {
            ctx.target->DrawRoundedRectangle(parentCard, ctx.brushTitleText, 1.0f);
        }

        std::wstring pUser = L"@" + state.activeParentComment->userName + L" (原评论)";
        D2D1_RECT_F pURect = D2D1::RectF(kPaddingX + 10.0f, kExpandedListTop + 4.0f, 300.0f, kExpandedListTop + 20.0f);
        DrawTextAligned(ctx, pUser.c_str(), static_cast<UINT32>(pUser.length()), ctx.formatMeta, pURect, ctx.brushUserName);

        const float metaY = parentBottom - 20.0f;

        D2D1_RECT_F pCRect = D2D1::RectF(kPaddingX + 10.0f, kExpandedListTop + 22.0f, winW - kPaddingX - 10.0f, metaY - 2.0f);
        ctx.target->PushAxisAlignedClip(pCRect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        DrawTextAligned(ctx,
            state.activeParentComment->content.c_str(),
            static_cast<UINT32>(state.activeParentComment->content.length()),
            ctx.formatCommentBody,
            pCRect,
            ctx.brushCommentText
        );
        ctx.target->PopAxisAlignedClip();

        // Meta row: timestamp, then region, then the like count on the right.
        const float parentMetaRight = (state.activeParentComment->likedCount > 0)
            ? (winW - kPaddingX - 70.0f)
            : (winW - kPaddingX - 10.0f);
        D2D1_RECT_F pMetaRect = D2D1::RectF(kPaddingX + 10.0f, metaY, parentMetaRight, metaY + 16.0f);
        DrawTimeRegionMetaText(
            ctx,
            GetCachedFormattedTime(*state.activeParentComment),
            state.activeParentComment->location,
            pMetaRect,
            DWRITE_TEXT_ALIGNMENT_LEADING);
        DrawRightAlignedLikeCount(
            ctx, state.activeParentComment->likedCount, winW - kPaddingX - 10.0f,
            metaY + 8.0f, metaY, metaY + 16.0f);
    }

    // Sub-comments list
    if (state.subComments.empty()) {
        if (state.loadingSubComments) {
            float winH = static_cast<float>(state.windowHeight);
            // Height centered between "返回主评论" tab bottom (97px) and panel bottom edge (winH), offset -10px (raised by 5px total)
            D2D1_RECT_F promptRect = D2D1::RectF(
                kPaddingX,
                84.0f,
                winW - kPaddingX,
                winH - 13.0f
            );
            const wchar_t* loadingMsg = L"评论正在赶来，稍安勿躁 ...";
            DrawTextAligned(ctx, loadingMsg, static_cast<UINT32>(wcslen(loadingMsg)),
                            ctx.formatEmptyState, promptRect, ctx.brushUserName);
        } else {
            // When sub-comments has 0 replies, the pinned parent comment is the only comment.
            // "已加载全部评论" sits right beneath this last comment with the exact same gap.
            DrawListEndFooter(ctx, parentBottom + kSubCommentCardGap, winW);
        }
    } else {
        const float listTop = parentBottom + 8.0f;
        const float maxBottom = static_cast<float>(state.windowHeight) - kPaddingBottomExpanded;

        D2D1_RECT_F subClip = D2D1::RectF(0.0f, listTop - 2.0f, winW, maxBottom);
        ctx.target->PushAxisAlignedClip(subClip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

        float yCursor = listTop;
        const auto visibleCards = CollectVisibleSubCommentCards(ctx, state, &yCursor);
        for (const auto& card : visibleCards) {
            const auto& sc = state.subComments[card.index];
            const float cardTop = card.yTop;
            const float subCardH = card.height;

            DrawCommentCardSurface(ctx, state, card, winW);

            // Clip inner card
            D2D1_RECT_F cardClip = D2D1::RectF(kPaddingX + 2.0f, cardTop + 2.0f, winW - kPaddingX - 2.0f, cardTop + subCardH - 2.0f);
            ctx.target->PushAxisAlignedClip(cardClip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

            float textInnerW = winW - 2.0f * (kPaddingX + 10.0f);
            if (textInnerW <= 0.0f) textInnerW = 446.0f;

            // 1. Construct text string according to Figure 2 (normal vs red-box sub-of-sub)
            std::wstring fullText;
            UINT32 userLen = static_cast<UINT32>(sc.userName.length());
            UINT32 prefixLen = 0;
            UINT32 targetStart = 0;
            UINT32 targetLen = 0;
            UINT32 suffixLen = 0;
            UINT32 contentStart = 0;
            UINT32 contentLen = static_cast<UINT32>(sc.content.length());

            bool isSubOfSub = !sc.beRepliedUser.empty();
            if (isSubOfSub) {
                std::wstring prefix = L" 回复 ";
                std::wstring suffix = L" : ";
                fullText = sc.userName + prefix + sc.beRepliedUser + suffix + sc.content;
                prefixLen = static_cast<UINT32>(prefix.length());
                targetStart = userLen + prefixLen;
                targetLen = static_cast<UINT32>(sc.beRepliedUser.length());
                suffixLen = static_cast<UINT32>(suffix.length());
                contentStart = targetStart + targetLen + suffixLen;
            } else {
                std::wstring colon = L" : ";
                fullText = sc.userName + colon + sc.content;
                prefixLen = static_cast<UINT32>(colon.length());
                contentStart = userLen + prefixLen;
            }

            float textH = 18.0f;
            if (ctx.dwriteFactory && ctx.formatCommentBody && !fullText.empty()) {
                IDWriteTextLayout* pLayout = nullptr;
                if (SUCCEEDED(ctx.dwriteFactory->CreateTextLayout(
                    fullText.c_str(),
                    static_cast<UINT32>(fullText.length()),
                    ctx.formatCommentBody,
                    textInnerW,
                    10000.0f,
                    &pLayout
                )) && pLayout) {
                    // Set ranges colors and font sizes (username 11px Medium, content 12px Medium)
                    pLayout->SetFontSize(11.0f, { 0, userLen });
                    pLayout->SetDrawingEffect(ctx.brushUserName, { 0, userLen });

                    if (isSubOfSub) {
                        pLayout->SetDrawingEffect(ctx.brushCommentText, { userLen, prefixLen });
                        pLayout->SetFontSize(11.0f, { targetStart, targetLen });
                        pLayout->SetDrawingEffect(ctx.brushUserName, { targetStart, targetLen });
                        pLayout->SetDrawingEffect(ctx.brushCommentText, { targetStart + targetLen, suffixLen });
                    } else {
                        pLayout->SetDrawingEffect(ctx.brushCommentText, { userLen, prefixLen });
                    }

                    pLayout->SetDrawingEffect(ctx.brushCommentText, { contentStart, contentLen });

                    DWRITE_TEXT_METRICS metrics = {};
                    if (SUCCEEDED(pLayout->GetMetrics(&metrics))) {
                        textH = metrics.height;
                    }

                    D2D1_POINT_2F textOrigin = D2D1::Point2F(kPaddingX + 10.0f, cardTop + 8.0f);
                    ctx.target->DrawTextLayout(textOrigin, pLayout, ctx.brushCommentText,
                                               D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
                    pLayout->Release();
                }
            }

            // 2. Meta Line (Time and Location) below text
            float metaY = cardTop + 8.0f + textH + 4.0f;
            const float subMetaRight = (sc.likedCount > 0)
                ? (winW - kPaddingX - 70.0f)
                : (winW - kPaddingX - 10.0f);
            D2D1_RECT_F metaRect = D2D1::RectF(kPaddingX + 10.0f, metaY, subMetaRight, metaY + 16.0f);
            DrawTimeRegionMetaText(
                ctx, GetCachedFormattedTime(sc), sc.location, metaRect, DWRITE_TEXT_ALIGNMENT_LEADING);

            // 3. Like count on the right of the meta line (icon + number ~3 px apart)
            DrawRightAlignedLikeCount(
                ctx, sc.likedCount, winW - kPaddingX - 10.0f,
                metaY + 8.0f, metaY, metaY + 16.0f);

            ctx.target->PopAxisAlignedClip();
        }

        // Bottom status footer: only show "已加载全部评论" once all replies have loaded
        if (!state.subCommentsHasMore) {
            DrawListEndFooter(ctx, yCursor, winW);
        }

        ctx.target->PopAxisAlignedClip();
    }

    // Bottom resize indicator, same as the main expanded card
    DrawResizeHandle(ctx, state);
}

void DrawCandidateModal(const D2DRenderContext& ctx, const RenderState& state) {
    if (!ctx.target) return;

    const bool regularScheme = (state.colorScheme == ColorScheme::Regular);
    const float w = static_cast<float>(state.windowWidth);
    const float listTop = kCandidateListTop;
    const float listBottom = listTop + CandidateViewportHeight(state.windowHeight);

    // Header shuffle icon and title match playback and pin controls' color
    ID2D1Brush* headerBrush = regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText;

    // Line 1 (Song name & duration/diff): in regular mode match comment color (brushCommentText); in colorful mode match cover primary color (brushTitleText)
    ID2D1Brush* songNameBrush = regularScheme ? ctx.brushCommentText : ctx.brushTitleText;

    // Line 2 ("歌手 • 专辑"): in regular mode matches comment color (brushCommentText); in colorful mode matches cover accent color (brushAccentText)
    ID2D1Brush* candidateSubBrush = regularScheme ? ctx.brushCommentText : ctx.brushAccentText;

    // Close button: in regular mode matches "换源、固定" (brushSpotifyGreen, green); in colorful mode matches cover primary color (brushTitleText)
    ID2D1Brush* closeBrush = regularScheme ? ctx.brushSpotifyGreen : ctx.brushTitleText;

    // Header sits on the same top edge as the comment tabs, on the shared panel surface.
    // Shuffle icon left-aligns with candidate song name (rc.left + padX = kPaddingX + 20.0f = 27.0f).
    const float padX = 10.0f;
    const float songNameLeft = static_cast<float>(kPaddingX + 10.0f) + padX;
    const float iconSize = 12.0f;
    const float iconCenterX = songNameLeft + iconSize * 0.5f;

    DrawCachedShuffle(ctx, headerBrush,
                      D2D1::Point2F(iconCenterX, kCandidatePanelTop + 16.0f), iconSize);
    const float titleLeft = songNameLeft + iconSize + 6.0f;
    D2D1_RECT_F titleRect = D2D1::RectF(
        titleLeft,
        kCandidatePanelTop + 6.0f,
        w - kPaddingX - 40.0f,
        kCandidatePanelTop + 26.0f);
    DrawTextAligned(ctx, L"选择匹配版本", 6, ctx.formatTab, titleRect, headerBrush);

    const RECT rcClose = CandidateCloseRect(state.windowWidth);
    const bool isCloseHover = ::PtInRect(&rcClose, state.mousePos);
    if (isCloseHover) {
        D2D1_ROUNDED_RECT closeBg = {
            D2D1::RectF(static_cast<float>(rcClose.left), static_cast<float>(rcClose.top),
                        static_cast<float>(rcClose.right), static_cast<float>(rcClose.bottom)),
            kControlBtnRadius,
            kControlBtnRadius
        };
        ctx.target->FillRoundedRectangle(closeBg, ctx.brushHoverLight);
    }
    DrawIconClose(ctx.target, closeBrush,
                  D2D1::Point2F((rcClose.left + rcClose.right) * 0.5f,
                                (rcClose.top + rcClose.bottom) * 0.5f),
                  12.0f, ctx.strokeStyleRound);

    if (state.candidates.empty()) {
        float winH = static_cast<float>(state.windowHeight);
        D2D1_RECT_F emptyRect = D2D1::RectF(
            kPaddingX, listTop - 5.0f, w - kPaddingX, winH - 5.0f);
        const wchar_t* noCand = L"未找到相关候选曲目";
        DrawTextAligned(ctx, noCand, static_cast<UINT32>(wcslen(noCand)),
                        ctx.formatEmptyState, emptyRect, ctx.brushUserName);
        DrawResizeHandle(ctx, state);
        return;
    }

    // Scrollable list: exactly kCandidateVisibleRows rows are visible at a time.
    ctx.target->PushAxisAlignedClip(
        D2D1::RectF(kPaddingX - 2.0f, listTop - 2.0f, w - kPaddingX + 2.0f, listBottom),
        D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    for (size_t i = 0; i < state.candidates.size(); ++i) {
        const RECT rc = CandidateRowRect(i, state.candidateScrollOffset, state.windowWidth);
        if (rc.bottom < listTop || rc.top > listBottom) {
            continue;
        }

        const bool isHover = ::PtInRect(&rc, state.mousePos);

        const float rcLeft = static_cast<float>(rc.left);
        const float rcRight = static_cast<float>(rc.right);
        const float rcTop = static_cast<float>(rc.top);
        const float rcBottom = static_cast<float>(rc.bottom);

        D2D1_ROUNDED_RECT row = {
            D2D1::RectF(rcLeft, rcTop, rcRight, rcBottom),
            8.0f,
            8.0f
        };

        // Every candidate card shares the exact same background and border style as comment cards
        if (regularScheme) {
            ctx.target->FillRoundedRectangle(row, ctx.brushCommentCardBg);
            ctx.target->DrawRoundedRectangle(row,
                isHover ? ctx.brushSpotifyGreen : ctx.brushCommentBorder,
                1.0f);
        } else {
            if (isHover) {
                ctx.target->DrawRoundedRectangle(row, ctx.brushTitleText, 1.0f);
            }
        }

        const float line1Top = rcTop + 4.0f;
        const float line1Bottom = rcTop + 20.0f;

        // Duration and error diff: e.g. "3:09 (误差 +6s)"
        const int durSec = static_cast<int>(state.candidates[i].durationMs / 1000);
        const int m = durSec / 60;
        const int s = durSec % 60;
        wchar_t timeBuf[16];
        swprintf_s(timeBuf, L"%d:%02d", m, s);

        std::wstring diffStr = timeBuf;
        if (state.track.durationMs > 0) {
            const int trackSec = static_cast<int>(state.track.durationMs / 1000);
            const int diff = durSec - trackSec;
            if (diff > 0) {
                diffStr += L" (误差 +" + std::to_wstring(diff) + L"s)";
            } else if (diff < 0) {
                diffStr += L" (误差 -" + std::to_wstring(-diff) + L"s)";
            } else {
                diffStr += L" (误差 0s)";
            }
        }

        const float diffW = 140.0f;
        D2D1_RECT_F diffRect = D2D1::RectF(
            rcRight - padX - diffW, line1Top,
            rcRight - padX, line1Bottom);

        // Draw duration and error diff right-aligned on Line 1 with songNameBrush
        bool drewDiff = false;
        if (ctx.dwriteFactory && ctx.formatMeta && !diffStr.empty()) {
            IDWriteTextLayout* pLayout = nullptr;
            if (SUCCEEDED(ctx.dwriteFactory->CreateTextLayout(
                    diffStr.c_str(),
                    static_cast<UINT32>(diffStr.length()),
                    ctx.formatMeta,
                    diffRect.right - diffRect.left,
                    diffRect.bottom - diffRect.top,
                    &pLayout)) && pLayout) {
                pLayout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                pLayout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                pLayout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                ctx.target->DrawTextLayout(
                    D2D1::Point2F(diffRect.left, diffRect.top), pLayout, songNameBrush,
                    D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
                pLayout->Release();
                drewDiff = true;
            }
        }
        if (!drewDiff) {
            DrawTextAligned(ctx, diffStr.c_str(), static_cast<UINT32>(diffStr.length()),
                            ctx.formatMeta, diffRect, songNameBrush);
        }

        // Line 1 Left: Song Name (Marquee auto-scrolling when overflowing)
        D2D1_RECT_F songNameRect = D2D1::RectF(
            rcLeft + padX, line1Top,
            rcRight - padX - diffW - 6.0f, line1Bottom);
        DrawMarqueeText(
            ctx,
            state.candidates[i].name,
            ctx.formatCommentBody,
            songNameRect,
            songNameBrush,
            state.marqueeTimeSec,
            DWRITE_TEXT_ALIGNMENT_LEADING,
            &state.hasMarqueeText
        );

        // Line 2 Center: "歌手 • 专辑" (Marquee auto-scrolling when overflowing)
        std::wstring sub = state.candidates[i].artists;
        if (!state.candidates[i].album.empty()) {
            sub += L" • " + state.candidates[i].album;
        }

        const float line2Top = rcTop + 21.0f;
        const float line2Bottom = rcTop + 36.0f;
        D2D1_RECT_F subRect = D2D1::RectF(
            rcLeft + padX, line2Top,
            rcRight - padX, line2Bottom);
        DrawMarqueeText(
            ctx,
            sub,
            ctx.formatMeta,
            subRect,
            candidateSubBrush,
            state.marqueeTimeSec,
            DWRITE_TEXT_ALIGNMENT_CENTER,
            &state.hasMarqueeText
        );
    }

    ctx.target->PopAxisAlignedClip();
    DrawResizeHandle(ctx, state);
}

void RenderFullFrame(const D2DRenderContext& ctx, const RenderState& state) {
    if (!ctx.target) return;

    const bool regular = (state.colorScheme == ColorScheme::Regular);

    // 0. Apply the active preset's panel colour/opacity before any drawing (brushes mutate).
    ApplyPanelAppearance(ctx, state);
    // Regular uses fixed Zinc/white tokens; Colorful follows the cover-derived title/accent.
    if (ctx.brushTitleText) {
        ctx.brushTitleText->SetColor(regular ? kRegularTitleColor : state.titleColor);
    }
    if (ctx.brushArtistAlbumText) {
        ctx.brushArtistAlbumText->SetColor(regular
            ? RegularArtistColorForLevel(state.transparencyLevel)
            : state.titleColor);
    }
    // Accent text (time, region).
    if (ctx.brushAccentText) {
        ctx.brushAccentText->SetColor(regular
            ? RegularMetaColorForLevel(state.transparencyLevel)
            : state.accentColor);
    }
    // Comment user names: Orange400 in regular, cover accent in colorful.
    if (ctx.brushUserName) {
        ctx.brushUserName->SetColor(regular ? kRegularUserNameColor : state.accentColor);
    }
    if (ctx.brushCommentBorder) {
        ctx.brushCommentBorder->SetColor(D2D1_COLOR_F{
            1.0f, 1.0f, 1.0f,
            regular ? RegularCommentBorderAlphaForLevel(state.transparencyLevel) : 0.0f
        });
    }
    if (ctx.brushCommentCardBg) {
        ctx.brushCommentCardBg->SetColor(regular
            ? RegularCommentCardColorForLevel(state.transparencyLevel)
            : D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 0.0f });
    }
    // Comment body text: white in both schemes; only the panel follows the colorful palette.
    if (ctx.brushCommentText) {
        ctx.brushCommentText->SetColor(state.commentColor);
    }
    // Likes: fixed RGB(210,60,51) in regular, cover accent in colorful.
    const D2D1_COLOR_F likeColor = regular ? kLikeColor : state.accentColor;
    if (ctx.brushLikeIcon) {
        ctx.brushLikeIcon->SetColor(likeColor);
    }
    if (ctx.brushLikeCount) {
        ctx.brushLikeCount->SetColor(likeColor);
    }

    // 1. Frosted glass card background
    DrawFrostedGlassCard(ctx, state);

    // 2. Top Header (50/50 split)
    DrawTopHeader(ctx, state);

    // 3. Main Body
    if (!state.isExpanded) {
        DrawCapsuleBar(ctx, state);
    } else if (state.isCandidateModalOpen) {
        DrawCandidateModal(ctx, state);
    } else if (state.isSubCommentsOpen) {
        DrawSubCommentsDrawer(ctx, state);
    } else {
        DrawExpandedCard(ctx, state);
    }
}

} // namespace spotcloud::render
