#include "render/ui_internal.h"

namespace spotcloud::render {

namespace {

void DrawUnitIconGeometry(
    ID2D1RenderTarget* rt,
    ID2D1PathGeometry* geo,
    ID2D1Brush* brush,
    D2D1_POINT_2F center,
    float size,
    bool fill,
    bool stroke,
    float strokeWidth,
    ID2D1StrokeStyle* strokeStyle
) {
    if (!rt || !geo || !brush || size <= 0.0f) return;
    const float s = size / 24.0f;
    const float ox = center.x - size * 0.5f;
    const float oy = center.y - size * 0.5f;

    D2D1_MATRIX_3X2_F prevTransform;
    rt->GetTransform(&prevTransform);
    rt->SetTransform(
        D2D1::Matrix3x2F::Scale(s, s) *
        D2D1::Matrix3x2F::Translation(ox, oy) *
        prevTransform
    );
    if (fill) {
        rt->FillGeometry(geo, brush);
    }
    if (stroke) {
        rt->DrawGeometry(geo, brush, strokeWidth / s, strokeStyle);
    }
    rt->SetTransform(prevTransform);
}

} // namespace

void DrawCachedPlay(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size) {
    if (ctx.iconGeoPlay) {
        DrawUnitIconGeometry(ctx.target, ctx.iconGeoPlay, brush, center, size, true, true, 1.4f, ctx.strokeStyleRound);
    } else {
        DrawIconPlay(ctx.target, brush, center, size, ctx.strokeStyleRound);
    }
}

void DrawCachedPrev(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size) {
    if (ctx.iconGeoPrev && ctx.target && brush) {
        const float s = size / 24.0f;
        const float ox = center.x - size * 0.5f;
        const float oy = center.y - size * 0.5f;
        ctx.target->DrawLine(
            D2D1::Point2F(ox + 4.5f * s, oy + 5.5f * s),
            D2D1::Point2F(ox + 4.5f * s, oy + 18.5f * s),
            brush, 2.0f, ctx.strokeStyleRound);
        DrawUnitIconGeometry(ctx.target, ctx.iconGeoPrev, brush, center, size, true, true, 1.2f, ctx.strokeStyleRound);
    } else {
        DrawIconPrev(ctx.target, brush, center, size, ctx.strokeStyleRound);
    }
}

void DrawCachedNext(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size) {
    if (ctx.iconGeoNext && ctx.target && brush) {
        const float s = size / 24.0f;
        const float ox = center.x - size * 0.5f;
        const float oy = center.y - size * 0.5f;
        ctx.target->DrawLine(
            D2D1::Point2F(ox + 19.5f * s, oy + 5.5f * s),
            D2D1::Point2F(ox + 19.5f * s, oy + 18.5f * s),
            brush, 2.0f, ctx.strokeStyleRound);
        DrawUnitIconGeometry(ctx.target, ctx.iconGeoNext, brush, center, size, true, true, 1.2f, ctx.strokeStyleRound);
    } else {
        DrawIconNext(ctx.target, brush, center, size, ctx.strokeStyleRound);
    }
}

void DrawCachedPin(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size, bool isLocked) {
    ID2D1PathGeometry* geo = isLocked ? ctx.iconGeoPinLocked : ctx.iconGeoPinUnlocked;
    if (geo && ctx.target && brush) {
        const float s = size / 24.0f;
        const float ox = center.x - size * 0.5f;
        const float oy = center.y - size * 0.5f;
        ctx.target->DrawLine(
            D2D1::Point2F(ox + 12.0f * s, oy + 16.5f * s),
            D2D1::Point2F(ox + 12.0f * s, oy + 21.5f * s),
            brush, 1.5f, ctx.strokeStyleRound);
        DrawUnitIconGeometry(ctx.target, geo, brush, center, size, isLocked, true, 1.4f, ctx.strokeStyleRound);
    } else {
        DrawIconPin(ctx.target, brush, center, size, isLocked, ctx.strokeStyleRound);
    }
}

void DrawCachedShuffle(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size) {
    if (ctx.iconGeoShuffle && ctx.target && brush) {
        const float s = size / 24.0f;
        const float ox = center.x - size * 0.5f;
        const float oy = center.y - size * 0.5f;
        ctx.target->DrawLine(D2D1::Point2F(ox + 18.0f * s, oy + 2.0f * s), D2D1::Point2F(ox + 22.0f * s, oy + 6.0f * s), brush, 1.4f, ctx.strokeStyleRound);
        ctx.target->DrawLine(D2D1::Point2F(ox + 22.0f * s, oy + 6.0f * s), D2D1::Point2F(ox + 18.0f * s, oy + 10.0f * s), brush, 1.4f, ctx.strokeStyleRound);
        ctx.target->DrawLine(D2D1::Point2F(ox + 18.0f * s, oy + 14.0f * s), D2D1::Point2F(ox + 22.0f * s, oy + 18.0f * s), brush, 1.4f, ctx.strokeStyleRound);
        ctx.target->DrawLine(D2D1::Point2F(ox + 22.0f * s, oy + 18.0f * s), D2D1::Point2F(ox + 18.0f * s, oy + 22.0f * s), brush, 1.4f, ctx.strokeStyleRound);
        DrawUnitIconGeometry(ctx.target, ctx.iconGeoShuffle, brush, center, size, false, true, 1.4f, ctx.strokeStyleRound);
    } else {
        DrawIconShuffle(ctx.target, brush, center, size, ctx.strokeStyleRound);
    }
}

void DrawCachedFlame(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size) {
    if (ctx.iconGeoFlame) {
        DrawUnitIconGeometry(ctx.target, ctx.iconGeoFlame, brush, center, size, false, true, 1.4f, ctx.strokeStyleRound);
    } else {
        DrawIconFlame(ctx.target, brush, center, size, ctx.strokeStyleRound);
    }
}

void DrawCachedMessageCircle(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size) {
    if (ctx.iconGeoMessageCircle) {
        DrawUnitIconGeometry(ctx.target, ctx.iconGeoMessageCircle, brush, center, size, false, true, 1.4f, ctx.strokeStyleRound);
    } else {
        DrawIconMessageCircle(ctx.target, brush, center, size, ctx.strokeStyleRound);
    }
}

void DrawCachedHeart(const D2DRenderContext& ctx, ID2D1Brush* brush, D2D1_POINT_2F center, float size) {
    if (ctx.iconGeoHeart) {
        DrawUnitIconGeometry(ctx.target, ctx.iconGeoHeart, brush, center, size, true, false, 0.0f, nullptr);
    } else {
        DrawIconHeart(ctx.target, brush, center, size, ctx.strokeStyleRound);
    }
}

// Vector Icon Implementations (Lucide SVG high-fidelity vector paths)

void DrawIconPlay(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            // Lucide Play: M5 5a2 2 0 0 1 3.008-1.728l11.997 6.998a2 2 0 0 1 .003 3.458l-12 7A2 2 0 0 1 5 19z
            sink->BeginFigure(D2D1::Point2F(ox + 6.0f * s, oy + 5.5f * s), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(ox + 18.5f * s, oy + 12.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 6.0f * s, oy + 18.5f * s));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();

            rt->FillGeometry(geo, brush);
            rt->DrawGeometry(geo, brush, 1.4f, strokeStyle);
        }
        geo->Release();
    }
    factory->Release();
}

void DrawIconPause(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    (void)strokeStyle;
    if (!rt || !brush) return;
    float half = size * 0.5f;
    float barW = size * 0.28f;
    float gap = size * 0.14f;
    D2D1_ROUNDED_RECT bar1 = {
        D2D1::RectF(center.x - gap - barW, center.y - half, center.x - gap, center.y + half),
        1.5f,
        1.5f
    };
    D2D1_ROUNDED_RECT bar2 = {
        D2D1::RectF(center.x + gap, center.y - half, center.x + gap + barW, center.y + half),
        1.5f,
        1.5f
    };
    rt->FillRoundedRectangle(bar1, brush);
    rt->FillRoundedRectangle(bar2, brush);
}

void DrawIconPrev(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    // Vertical bar on left: M4 5v14
    rt->DrawLine(
        D2D1::Point2F(ox + 4.5f * s, oy + 5.5f * s),
        D2D1::Point2F(ox + 4.5f * s, oy + 18.5f * s),
        brush,
        2.0f,
        strokeStyle
    );

    // Triangle facing left: (18, 5) -> (7.5, 12) -> (18, 19)
    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            sink->BeginFigure(D2D1::Point2F(ox + 18.5f * s, oy + 5.5f * s), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(ox + 7.5f * s, oy + 12.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 18.5f * s, oy + 18.5f * s));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();

            rt->FillGeometry(geo, brush);
            rt->DrawGeometry(geo, brush, 1.2f, strokeStyle);
        }
        geo->Release();
    }
    factory->Release();
}

void DrawIconNext(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    // Vertical bar on right: M19.5 5v14
    rt->DrawLine(
        D2D1::Point2F(ox + 19.5f * s, oy + 5.5f * s),
        D2D1::Point2F(ox + 19.5f * s, oy + 18.5f * s),
        brush,
        2.0f,
        strokeStyle
    );

    // Triangle facing right: (5.5, 5.5) -> (16.5, 12) -> (5.5, 18.5)
    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            sink->BeginFigure(D2D1::Point2F(ox + 5.5f * s, oy + 5.5f * s), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(ox + 16.5f * s, oy + 12.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 5.5f * s, oy + 18.5f * s));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();

            rt->FillGeometry(geo, brush);
            rt->DrawGeometry(geo, brush, 1.2f, strokeStyle);
        }
        geo->Release();
    }
    factory->Release();
}

void DrawIconPin(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, bool isLocked, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    // Pin needle: M12 17v5
    rt->DrawLine(
        D2D1::Point2F(ox + 12.0f * s, oy + 16.5f * s),
        D2D1::Point2F(ox + 12.0f * s, oy + 21.5f * s),
        brush,
        1.5f,
        strokeStyle
    );

    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            sink->BeginFigure(D2D1::Point2F(ox + 9.0f * s, oy + 3.0f * s), isLocked ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(ox + 15.0f * s, oy + 3.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 15.0f * s, oy + 6.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 14.0f * s, oy + 10.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 18.0f * s, oy + 13.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 18.0f * s, oy + 16.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 6.0f * s, oy + 16.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 6.0f * s, oy + 13.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 10.0f * s, oy + 10.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 9.0f * s, oy + 6.0f * s));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();

            if (isLocked) {
                rt->FillGeometry(geo, brush);
            }
            rt->DrawGeometry(geo, brush, 1.4f, strokeStyle);
        }
        geo->Release();
    }
    factory->Release();
}

void DrawIconShuffle(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    // Top arrow: m18 2 4 4-4 4
    rt->DrawLine(D2D1::Point2F(ox + 18.0f * s, oy + 2.0f * s), D2D1::Point2F(ox + 22.0f * s, oy + 6.0f * s), brush, 1.4f, strokeStyle);
    rt->DrawLine(D2D1::Point2F(ox + 22.0f * s, oy + 6.0f * s), D2D1::Point2F(ox + 18.0f * s, oy + 10.0f * s), brush, 1.4f, strokeStyle);

    // Bottom arrow: m18 14 4 4-4 4
    rt->DrawLine(D2D1::Point2F(ox + 18.0f * s, oy + 14.0f * s), D2D1::Point2F(ox + 22.0f * s, oy + 18.0f * s), brush, 1.4f, strokeStyle);
    rt->DrawLine(D2D1::Point2F(ox + 22.0f * s, oy + 18.0f * s), D2D1::Point2F(ox + 18.0f * s, oy + 22.0f * s), brush, 1.4f, strokeStyle);

    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            // Path 1: (2, 18) -> (5, 18) -> (17, 6) -> (22, 6)
            sink->BeginFigure(D2D1::Point2F(ox + 2.0f * s, oy + 18.0f * s), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(ox + 5.0f * s, oy + 18.0f * s));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 9.0f * s, oy + 18.0f * s),
                D2D1::Point2F(ox + 13.0f * s, oy + 6.0f * s),
                D2D1::Point2F(ox + 17.0f * s, oy + 6.0f * s)
            ));
            sink->AddLine(D2D1::Point2F(ox + 22.0f * s, oy + 6.0f * s));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);

            // Path 2: (2, 6) -> (5, 6) -> (8, 9)
            sink->BeginFigure(D2D1::Point2F(ox + 2.0f * s, oy + 6.0f * s), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(ox + 5.0f * s, oy + 6.0f * s));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 7.5f * s, oy + 6.0f * s),
                D2D1::Point2F(ox + 9.0f * s, oy + 8.0f * s),
                D2D1::Point2F(ox + 10.0f * s, oy + 9.5f * s)
            ));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);

            // Path 3: (14, 14.5) -> (17, 18) -> (22, 18)
            sink->BeginFigure(D2D1::Point2F(ox + 14.0f * s, oy + 14.5f * s), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 15.0f * s, oy + 16.0f * s),
                D2D1::Point2F(ox + 16.5f * s, oy + 18.0f * s),
                D2D1::Point2F(ox + 19.0f * s, oy + 18.0f * s)
            ));
            sink->AddLine(D2D1::Point2F(ox + 22.0f * s, oy + 18.0f * s));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);

            sink->Close();
            sink->Release();

            rt->DrawGeometry(geo, brush, 1.4f, strokeStyle);
        }
        geo->Release();
    }
    factory->Release();
}

void DrawIconChevronDown(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    // m6 9 6 6 6-6
    rt->DrawLine(D2D1::Point2F(ox + 6.0f * s, oy + 9.0f * s), D2D1::Point2F(ox + 12.0f * s, oy + 15.0f * s), brush, 1.8f, strokeStyle);
    rt->DrawLine(D2D1::Point2F(ox + 12.0f * s, oy + 15.0f * s), D2D1::Point2F(ox + 18.0f * s, oy + 9.0f * s), brush, 1.8f, strokeStyle);
}

void DrawIconChevronUp(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    // m18 15-6-6-6 6
    rt->DrawLine(D2D1::Point2F(ox + 6.0f * s, oy + 15.0f * s), D2D1::Point2F(ox + 12.0f * s, oy + 9.0f * s), brush, 1.8f, strokeStyle);
    rt->DrawLine(D2D1::Point2F(ox + 12.0f * s, oy + 9.0f * s), D2D1::Point2F(ox + 18.0f * s, oy + 15.0f * s), brush, 1.8f, strokeStyle);
}

void DrawIconChevronLeft(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    // m15 18-6-6 6-6
    rt->DrawLine(D2D1::Point2F(ox + 15.0f * s, oy + 6.0f * s), D2D1::Point2F(ox + 9.0f * s, oy + 12.0f * s), brush, 1.8f, strokeStyle);
    rt->DrawLine(D2D1::Point2F(ox + 9.0f * s, oy + 12.0f * s), D2D1::Point2F(ox + 15.0f * s, oy + 18.0f * s), brush, 1.8f, strokeStyle);
}

void DrawIconFlame(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            // Lucide flame: M12 3q1 4 4 6.5t3 5.5a1 1 0 0 1-14 0 5 5 0 0 1 1-3 1 1 0 0 0 5 0c0-2-1.5-3-1.5-5q0-2 2.5-4
            sink->BeginFigure(D2D1::Point2F(ox + 12.0f * s, oy + 3.0f * s), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                D2D1::Point2F(ox + 13.0f * s, oy + 7.0f * s),
                D2D1::Point2F(ox + 16.0f * s, oy + 9.5f * s)
            ));
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                D2D1::Point2F(ox + 19.0f * s, oy + 12.0f * s),
                D2D1::Point2F(ox + 19.0f * s, oy + 15.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 19.0f * s, oy + 19.0f * s),
                D2D1::Point2F(ox + 5.0f * s, oy + 19.0f * s),
                D2D1::Point2F(ox + 5.0f * s, oy + 15.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 5.0f * s, oy + 13.5f * s),
                D2D1::Point2F(ox + 5.5f * s, oy + 12.5f * s),
                D2D1::Point2F(ox + 6.0f * s, oy + 12.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 8.5f * s, oy + 12.0f * s),
                D2D1::Point2F(ox + 10.0f * s, oy + 12.5f * s),
                D2D1::Point2F(ox + 11.0f * s, oy + 12.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 11.0f * s, oy + 10.0f * s),
                D2D1::Point2F(ox + 9.5f * s, oy + 9.0f * s),
                D2D1::Point2F(ox + 9.5f * s, oy + 7.0f * s)
            ));
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                D2D1::Point2F(ox + 9.5f * s, oy + 5.0f * s),
                D2D1::Point2F(ox + 12.0f * s, oy + 3.0f * s)
            ));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();

            rt->DrawGeometry(geo, brush, 1.4f, strokeStyle);
        }
        geo->Release();
    }
    factory->Release();
}

void DrawIconMessageCircle(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            // Lucide MessageCircle speech bubble
            sink->BeginFigure(D2D1::Point2F(ox + 3.0f * s, oy + 16.3f * s), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(ox + 2.0f * s, oy + 21.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 6.5f * s, oy + 20.0f * s));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 8.2f * s, oy + 21.5f * s),
                D2D1::Point2F(ox + 10.1f * s, oy + 21.5f * s),
                D2D1::Point2F(ox + 12.0f * s, oy + 21.5f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 17.2f * s, oy + 21.5f * s),
                D2D1::Point2F(ox + 21.5f * s, oy + 17.2f * s),
                D2D1::Point2F(ox + 21.5f * s, oy + 12.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 21.5f * s, oy + 6.8f * s),
                D2D1::Point2F(ox + 17.2f * s, oy + 2.5f * s),
                D2D1::Point2F(ox + 12.0f * s, oy + 2.5f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 6.8f * s, oy + 2.5f * s),
                D2D1::Point2F(ox + 2.5f * s, oy + 6.8f * s),
                D2D1::Point2F(ox + 2.5f * s, oy + 12.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 2.5f * s, oy + 13.5f * s),
                D2D1::Point2F(ox + 2.8f * s, oy + 15.0f * s),
                D2D1::Point2F(ox + 3.0f * s, oy + 16.3f * s)
            ));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();

            rt->DrawGeometry(geo, brush, 1.4f, strokeStyle);
        }
        geo->Release();
    }
    factory->Release();
}

void DrawIconThumbsUp(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    // Cuff line on left: M7 10v12
    rt->DrawLine(
        D2D1::Point2F(ox + 7.0f * s, oy + 10.0f * s),
        D2D1::Point2F(ox + 7.0f * s, oy + 21.0f * s),
        brush,
        1.4f,
        strokeStyle
    );

    // Main hand contour
    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            sink->BeginFigure(D2D1::Point2F(ox + 15.0f * s, oy + 5.88f * s), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(ox + 14.0f * s, oy + 10.0f * s));
            sink->AddLine(D2D1::Point2F(ox + 19.83f * s, oy + 10.0f * s));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 20.8f * s, oy + 10.0f * s),
                D2D1::Point2F(ox + 21.8f * s, oy + 11.2f * s),
                D2D1::Point2F(ox + 21.75f * s, oy + 12.56f * s)
            ));
            sink->AddLine(D2D1::Point2F(ox + 19.42f * s, oy + 20.56f * s));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 19.0f * s, oy + 21.6f * s),
                D2D1::Point2F(ox + 18.2f * s, oy + 22.0f * s),
                D2D1::Point2F(ox + 17.5f * s, oy + 22.0f * s)
            ));
            sink->AddLine(D2D1::Point2F(ox + 4.0f * s, oy + 22.0f * s));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 3.0f * s, oy + 22.0f * s),
                D2D1::Point2F(ox + 2.0f * s, oy + 21.0f * s),
                D2D1::Point2F(ox + 2.0f * s, oy + 20.0f * s)
            ));
            sink->AddLine(D2D1::Point2F(ox + 2.0f * s, oy + 12.0f * s));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 2.0f * s, oy + 11.0f * s),
                D2D1::Point2F(ox + 3.0f * s, oy + 10.0f * s),
                D2D1::Point2F(ox + 4.0f * s, oy + 10.0f * s)
            ));
            sink->AddLine(D2D1::Point2F(ox + 6.76f * s, oy + 10.0f * s));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 7.5f * s, oy + 10.0f * s),
                D2D1::Point2F(ox + 8.2f * s, oy + 9.5f * s),
                D2D1::Point2F(ox + 8.55f * s, oy + 8.89f * s)
            ));
            sink->AddLine(D2D1::Point2F(ox + 12.0f * s, oy + 2.0f * s));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 13.5f * s, oy + 2.0f * s),
                D2D1::Point2F(ox + 15.0f * s, oy + 3.8f * s),
                D2D1::Point2F(ox + 15.0f * s, oy + 5.88f * s)
            ));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();

            rt->DrawGeometry(geo, brush, 1.4f, strokeStyle);
        }
        geo->Release();
    }
    factory->Release();
}

void DrawIconHeart(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    (void)strokeStyle;
    if (!rt || !brush) return;

    const float s = size / 24.0f;
    const float ox = center.x - size * 0.5f;
    const float oy = center.y - size * 0.5f;

    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            sink->BeginFigure(D2D1::Point2F(ox + 12.0f * s, oy + 7.6f * s), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 9.6f * s, oy + 5.0f * s),
                D2D1::Point2F(ox + 6.6f * s, oy + 4.0f * s),
                D2D1::Point2F(ox + 4.6f * s, oy + 5.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 2.9f * s, oy + 5.8f * s),
                D2D1::Point2F(ox + 2.0f * s, oy + 7.2f * s),
                D2D1::Point2F(ox + 2.0f * s, oy + 9.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 2.0f * s, oy + 12.0f * s),
                D2D1::Point2F(ox + 5.0f * s, oy + 15.0f * s),
                D2D1::Point2F(ox + 12.0f * s, oy + 21.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 19.0f * s, oy + 15.0f * s),
                D2D1::Point2F(ox + 22.0f * s, oy + 12.0f * s),
                D2D1::Point2F(ox + 22.0f * s, oy + 9.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 22.0f * s, oy + 7.2f * s),
                D2D1::Point2F(ox + 21.1f * s, oy + 5.8f * s),
                D2D1::Point2F(ox + 19.4f * s, oy + 5.0f * s)
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(ox + 17.4f * s, oy + 4.0f * s),
                D2D1::Point2F(ox + 14.4f * s, oy + 5.0f * s),
                D2D1::Point2F(ox + 12.0f * s, oy + 7.6f * s)
            ));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();

            rt->FillGeometry(geo, brush);
        }
        geo->Release();
    }
    factory->Release();
}

void DrawIconClose(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float half = size * 0.35f;
    rt->DrawLine(D2D1::Point2F(center.x - half, center.y - half), D2D1::Point2F(center.x + half, center.y + half), brush, 1.6f, strokeStyle);
    rt->DrawLine(D2D1::Point2F(center.x + half, center.y - half), D2D1::Point2F(center.x - half, center.y + half), brush, 1.6f, strokeStyle);
}

void DrawIconSearch(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float r = size * 0.35f;
    D2D1_ELLIPSE ell = { D2D1::Point2F(center.x - 1.0f, center.y - 1.0f), r, r };
    rt->DrawEllipse(ell, brush, 1.4f, strokeStyle);
    rt->DrawLine(D2D1::Point2F(center.x + r * 0.7f, center.y + r * 0.7f), D2D1::Point2F(center.x + size * 0.5f, center.y + size * 0.5f), brush, 1.6f, strokeStyle);
}

void DrawIconMusic(ID2D1RenderTarget* rt, ID2D1Brush* brush, D2D1_POINT_2F center, float size, ID2D1StrokeStyle* strokeStyle) {
    if (!rt || !brush) return;
    float s = size / 24.0f;
    float ox = center.x - size * 0.5f;
    float oy = center.y - size * 0.5f;

    // Two music note circles
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(ox + 6.0f * s, oy + 18.0f * s), 2.5f * s, 2.5f * s), brush);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(ox + 18.0f * s, oy + 16.0f * s), 2.5f * s, 2.5f * s), brush);

    // Stems & Bridge
    rt->DrawLine(D2D1::Point2F(ox + 8.5f * s, oy + 18.0f * s), D2D1::Point2F(ox + 8.5f * s, oy + 5.0f * s), brush, 1.5f, strokeStyle);
    rt->DrawLine(D2D1::Point2F(ox + 20.5f * s, oy + 16.0f * s), D2D1::Point2F(ox + 20.5f * s, oy + 3.0f * s), brush, 1.5f, strokeStyle);
    rt->DrawLine(D2D1::Point2F(ox + 8.5f * s, oy + 5.0f * s), D2D1::Point2F(ox + 20.5f * s, oy + 3.0f * s), brush, 1.8f, strokeStyle);
}

} // namespace spotcloud::render
