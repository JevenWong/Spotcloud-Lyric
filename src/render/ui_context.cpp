#include "render/ui_components.h"
#include "utils/raii.h"

namespace spotcloud::render {

namespace {

template <typename BuildFn>
ID2D1PathGeometry* CreateUnitPathGeometry(ID2D1Factory* factory, BuildFn&& build) {
    if (!factory) return nullptr;
    ID2D1PathGeometry* geo = nullptr;
    if (FAILED(factory->CreatePathGeometry(&geo)) || !geo) {
        return nullptr;
    }
    ID2D1GeometrySink* sink = nullptr;
    if (SUCCEEDED(geo->Open(&sink)) && sink) {
        build(sink);
        sink->Close();
        sink->Release();
        return geo;
    }
    geo->Release();
    return nullptr;
}

struct BrushSpec {
    ID2D1SolidColorBrush* D2DRenderContext::* member;
    D2D1_COLOR_F color;
};

constexpr BrushSpec kBrushSpecs[] = {
    { &D2DRenderContext::brushTextWhite,       { 1.0f, 1.0f, 1.0f, 1.0f } },
    { &D2DRenderContext::brushTitleText,       { 1.0f, 1.0f, 1.0f, 1.0f } },
    { &D2DRenderContext::brushTextZinc300,     { 0.83f, 0.83f, 0.85f, 1.0f } }, // #D4D4D8
    { &D2DRenderContext::brushTextZinc400,     { 184.0f / 255.0f, 184.0f / 255.0f, 192.0f / 255.0f, 1.0f } }, // 次级文字 (RGB: 184, 184, 192)
    { &D2DRenderContext::brushTextZinc500,     { 148.0f / 255.0f, 148.0f / 255.0f, 158.0f / 255.0f, 1.0f } }, // 辅助文字 (RGB: 148, 148, 158)
    // Fixed colours; the panel's opacity is re-applied every frame by ApplyPanelAppearance().
    { &D2DRenderContext::brushArtistAlbumText, { 1.0f, 1.0f, 1.0f, 1.0f } },
    { &D2DRenderContext::brushSpotifyGreen,    { 0.114f, 0.725f, 0.329f, 1.0f } }, // #1DB954
    { &D2DRenderContext::brushOrange400,       { 0.984f, 0.573f, 0.235f, 1.0f } }, // #FB923C
    { &D2DRenderContext::brushOrangeBadgeBg,   { 0.984f, 0.573f, 0.235f, 0.16f } },
    { &D2DRenderContext::brushAccentText,      { 1.0f, 1.0f, 1.0f, 1.0f } },
    { &D2DRenderContext::brushUserName,        { 1.0f, 1.0f, 1.0f, 1.0f } },
    { &D2DRenderContext::brushLikeIcon,        kLikeColor },
    { &D2DRenderContext::brushLikeCount,       kLikeColor },
    { &D2DRenderContext::brushCommentText,     { 1.0f, 1.0f, 1.0f, 1.0f } },
    { &D2DRenderContext::brushCardBg,          { 1.0f, 1.0f, 1.0f, 0.05f } },
    { &D2DRenderContext::brushCardHoverBg,     { 1.0f, 1.0f, 1.0f, 0.10f } },
    { &D2DRenderContext::brushCommentCardBg,   { 1.0f, 1.0f, 1.0f, 0.05f } },
    { &D2DRenderContext::brushCommentBorder,   { 1.0f, 1.0f, 1.0f, 0.07f } },
    { &D2DRenderContext::brushGlassBg,         PanelColorForLevel(kPanelBaseColor, kDefaultTransparencyLevel) },
    { &D2DRenderContext::brushBorder,          { 1.0f, 1.0f, 1.0f, 0.14f } },
    { &D2DRenderContext::brushBorderSubtle,    { 1.0f, 1.0f, 1.0f, 0.07f } },
    { &D2DRenderContext::brushPillBg,          { 1.0f, 1.0f, 1.0f, 0.06f } },
    { &D2DRenderContext::brushModalOverlay,    { 0.0f, 0.0f, 0.0f, 0.60f } },
    { &D2DRenderContext::brushModalBg,         { 0.094f, 0.094f, 0.106f, 0.95f } },
    { &D2DRenderContext::brushErrorRed,        { 0.937f, 0.267f, 0.267f, 1.0f } }, // #EF4444
    { &D2DRenderContext::brushHoverLight,      { 1.0f, 1.0f, 1.0f, 0.16f } },
};

constexpr ID2D1PathGeometry* D2DRenderContext::* kIconGeometryMembers[] = {
    &D2DRenderContext::iconGeoPlay,
    &D2DRenderContext::iconGeoPrev,
    &D2DRenderContext::iconGeoNext,
    &D2DRenderContext::iconGeoPinLocked,
    &D2DRenderContext::iconGeoPinUnlocked,
    &D2DRenderContext::iconGeoShuffle,
    &D2DRenderContext::iconGeoFlame,
    &D2DRenderContext::iconGeoMessageCircle,
    &D2DRenderContext::iconGeoHeart,
};

} // namespace

bool CreateD2DRenderContext(
    ID2D1DCRenderTarget* target,
    ID2D1Factory* d2dFactory,
    ID2D1StrokeStyle* roundStrokeStyle,
    FontManager& fonts,
    D2DRenderContext& outCtx
) {
    if (!target) return false;

    outCtx.target = target;
    outCtx.d2dFactory = d2dFactory;
    outCtx.strokeStyleRound = roundStrokeStyle;
    outCtx.dwriteFactory = fonts.GetFactory();

    // Text Formats
    outCtx.formatTitle = fonts.GetFormat(TextStyle::Title);
    outCtx.formatArtistAlbum = fonts.GetFormat(TextStyle::ArtistAlbum);
    outCtx.formatLyric = fonts.GetFormat(TextStyle::Lyric);
    outCtx.formatCollapsedComment = fonts.GetFormat(TextStyle::CollapsedComment);
    outCtx.formatCommentBody = fonts.GetFormat(TextStyle::CommentBody);
    outCtx.formatMeta = fonts.GetFormat(TextStyle::Meta);
    outCtx.formatBadge = fonts.GetFormat(TextStyle::Badge);
    outCtx.formatTab = fonts.GetFormat(TextStyle::Tab);
    outCtx.formatEmptyState = fonts.GetFormat(TextStyle::EmptyState);
    outCtx.badgeDigitEmHeight = 0.0f;

    if (d2dFactory) {
        outCtx.iconGeoPlay = CreateUnitPathGeometry(d2dFactory, [](ID2D1GeometrySink* sink) {
            sink->BeginFigure(D2D1::Point2F(6.0f, 5.5f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(18.5f, 12.0f));
            sink->AddLine(D2D1::Point2F(6.0f, 18.5f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        outCtx.iconGeoPrev = CreateUnitPathGeometry(d2dFactory, [](ID2D1GeometrySink* sink) {
            sink->BeginFigure(D2D1::Point2F(18.5f, 5.5f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(7.5f, 12.0f));
            sink->AddLine(D2D1::Point2F(18.5f, 18.5f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        outCtx.iconGeoNext = CreateUnitPathGeometry(d2dFactory, [](ID2D1GeometrySink* sink) {
            sink->BeginFigure(D2D1::Point2F(5.5f, 5.5f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(16.5f, 12.0f));
            sink->AddLine(D2D1::Point2F(5.5f, 18.5f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        auto buildPin = [](ID2D1GeometrySink* sink, bool locked) {
            sink->BeginFigure(D2D1::Point2F(9.0f, 3.0f), locked ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(15.0f, 3.0f));
            sink->AddLine(D2D1::Point2F(15.0f, 6.0f));
            sink->AddLine(D2D1::Point2F(14.0f, 10.0f));
            sink->AddLine(D2D1::Point2F(18.0f, 13.0f));
            sink->AddLine(D2D1::Point2F(18.0f, 16.0f));
            sink->AddLine(D2D1::Point2F(6.0f, 16.0f));
            sink->AddLine(D2D1::Point2F(6.0f, 13.0f));
            sink->AddLine(D2D1::Point2F(10.0f, 10.0f));
            sink->AddLine(D2D1::Point2F(9.0f, 6.0f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        };
        outCtx.iconGeoPinLocked = CreateUnitPathGeometry(d2dFactory, [&](ID2D1GeometrySink* s) { buildPin(s, true); });
        outCtx.iconGeoPinUnlocked = CreateUnitPathGeometry(d2dFactory, [&](ID2D1GeometrySink* s) { buildPin(s, false); });
        outCtx.iconGeoShuffle = CreateUnitPathGeometry(d2dFactory, [](ID2D1GeometrySink* sink) {
            sink->BeginFigure(D2D1::Point2F(2.0f, 18.0f), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(5.0f, 18.0f));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(9.0f, 18.0f), D2D1::Point2F(13.0f, 6.0f), D2D1::Point2F(17.0f, 6.0f)));
            sink->AddLine(D2D1::Point2F(22.0f, 6.0f));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);

            sink->BeginFigure(D2D1::Point2F(2.0f, 6.0f), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(5.0f, 6.0f));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(7.5f, 6.0f), D2D1::Point2F(9.0f, 8.0f), D2D1::Point2F(10.0f, 9.5f)));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);

            sink->BeginFigure(D2D1::Point2F(14.0f, 14.5f), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(15.0f, 16.0f), D2D1::Point2F(16.5f, 18.0f), D2D1::Point2F(19.0f, 18.0f)));
            sink->AddLine(D2D1::Point2F(22.0f, 18.0f));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
        });
        outCtx.iconGeoFlame = CreateUnitPathGeometry(d2dFactory, [](ID2D1GeometrySink* sink) {
            sink->BeginFigure(D2D1::Point2F(12.0f, 3.0f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(13.0f, 7.0f), D2D1::Point2F(16.0f, 9.5f)));
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(19.0f, 12.0f), D2D1::Point2F(19.0f, 15.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(19.0f, 19.0f), D2D1::Point2F(5.0f, 19.0f), D2D1::Point2F(5.0f, 15.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(5.0f, 13.5f), D2D1::Point2F(5.5f, 12.5f), D2D1::Point2F(6.0f, 12.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(8.5f, 12.0f), D2D1::Point2F(10.0f, 12.5f), D2D1::Point2F(11.0f, 12.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(11.0f, 10.0f), D2D1::Point2F(9.5f, 9.0f), D2D1::Point2F(9.5f, 7.0f)));
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(9.5f, 5.0f), D2D1::Point2F(12.0f, 3.0f)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        outCtx.iconGeoMessageCircle = CreateUnitPathGeometry(d2dFactory, [](ID2D1GeometrySink* sink) {
            sink->BeginFigure(D2D1::Point2F(3.0f, 16.3f), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(2.0f, 21.0f));
            sink->AddLine(D2D1::Point2F(6.5f, 20.0f));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(8.2f, 21.5f), D2D1::Point2F(10.1f, 21.5f), D2D1::Point2F(12.0f, 21.5f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(17.2f, 21.5f), D2D1::Point2F(21.5f, 17.2f), D2D1::Point2F(21.5f, 12.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(21.5f, 6.8f), D2D1::Point2F(17.2f, 2.5f), D2D1::Point2F(12.0f, 2.5f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(6.8f, 2.5f), D2D1::Point2F(2.5f, 6.8f), D2D1::Point2F(2.5f, 12.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(2.5f, 13.5f), D2D1::Point2F(2.8f, 15.0f), D2D1::Point2F(3.0f, 16.3f)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        outCtx.iconGeoHeart = CreateUnitPathGeometry(d2dFactory, [](ID2D1GeometrySink* sink) {
            sink->BeginFigure(D2D1::Point2F(12.0f, 7.6f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(9.6f, 5.0f), D2D1::Point2F(6.6f, 4.0f), D2D1::Point2F(4.6f, 5.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(2.9f, 5.8f), D2D1::Point2F(2.0f, 7.2f), D2D1::Point2F(2.0f, 9.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(2.0f, 12.0f), D2D1::Point2F(5.0f, 15.0f), D2D1::Point2F(12.0f, 21.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(19.0f, 15.0f), D2D1::Point2F(22.0f, 12.0f), D2D1::Point2F(22.0f, 9.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(22.0f, 7.2f), D2D1::Point2F(21.1f, 5.8f), D2D1::Point2F(19.4f, 5.0f)));
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(17.4f, 4.0f), D2D1::Point2F(14.4f, 5.0f), D2D1::Point2F(12.0f, 7.6f)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
    }

    // Solid Brushes
    for (const auto& spec : kBrushSpecs) {
        target->CreateSolidColorBrush(spec.color, &(outCtx.*(spec.member)));
    }

    return true;
}

bool CreateD2DRenderContext(
    ID2D1DCRenderTarget* target,
    FontManager& fonts,
    D2DRenderContext& outCtx
) {
    return CreateD2DRenderContext(target, nullptr, nullptr, fonts, outCtx);
}

void ReleaseD2DRenderContext(D2DRenderContext& ctx) noexcept {
    for (const auto& spec : kBrushSpecs) {
        spotcloud::utils::SafeRelease(ctx.*(spec.member));
    }

    spotcloud::utils::SafeRelease(ctx.coverBitmapBrush);
    spotcloud::utils::SafeRelease(ctx.coverBitmap);

    for (auto member : kIconGeometryMembers) {
        spotcloud::utils::SafeRelease(ctx.*member);
    }

    for (auto& entry : ctx.marqueeCache) {
        spotcloud::utils::SafeRelease(entry.layout);
    }
    ctx.marqueeCache.clear();
    ctx.cachedTabFormat = nullptr;
    ctx.cachedHotTabValid = false;
    ctx.cachedLatestTabValid = false;

    ctx.target = nullptr;
    ctx.dwriteFactory = nullptr;
    ctx.d2dFactory = nullptr;
    ctx.strokeStyleRound = nullptr;
}

void SetRenderContextCoverBitmap(D2DRenderContext& ctx, ID2D1Bitmap* bitmap) noexcept {
    spotcloud::utils::SafeRelease(ctx.coverBitmapBrush);
    if (bitmap) {
        bitmap->AddRef();
    }
    spotcloud::utils::SafeRelease(ctx.coverBitmap);
    ctx.coverBitmap = bitmap;

    if (ctx.coverBitmap && ctx.target) {
        D2D1_BITMAP_BRUSH_PROPERTIES brushProps = D2D1::BitmapBrushProperties(
            D2D1_EXTEND_MODE_CLAMP,
            D2D1_EXTEND_MODE_CLAMP,
            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
        );
        ctx.target->CreateBitmapBrush(ctx.coverBitmap, brushProps, &ctx.coverBitmapBrush);
    }
}

} // namespace spotcloud::render
