#include "render/d2d_renderer.h"
#include <utility>

namespace spotcloud::render {

D2DRenderer::D2DRenderer() = default;

D2DRenderer::~D2DRenderer() {
    Shutdown();
}

D2DRenderer::D2DRenderer(D2DRenderer&& other) noexcept {
    m_pD2DFactory = other.m_pD2DFactory;
    m_pDCRenderTarget = other.m_pDCRenderTarget;
    m_pRoundStrokeStyle = other.m_pRoundStrokeStyle;
    m_hdcScreen = other.m_hdcScreen;
    m_safeDIB = std::move(other.m_safeDIB);
    m_fontManager = std::move(other.m_fontManager);
    m_imageCache = std::move(other.m_imageCache);
    m_maxWidth = other.m_maxWidth;
    m_maxHeight = other.m_maxHeight;
    m_currentWidth = other.m_currentWidth;
    m_currentHeight = other.m_currentHeight;
    m_dpiX = other.m_dpiX;
    m_dpiY = other.m_dpiY;
    m_currentPhysWidth = other.m_currentPhysWidth;
    m_currentPhysHeight = other.m_currentPhysHeight;
    m_currentDipWidth = other.m_currentDipWidth;
    m_currentDipHeight = other.m_currentDipHeight;
    m_targetGeneration = other.m_targetGeneration;

    other.m_pD2DFactory = nullptr;
    other.m_pDCRenderTarget = nullptr;
    other.m_pRoundStrokeStyle = nullptr;
    other.m_hdcScreen = nullptr;
}

D2DRenderer& D2DRenderer::operator=(D2DRenderer&& other) noexcept {
    if (this != &other) {
        Shutdown();

        m_pD2DFactory = other.m_pD2DFactory;
        m_pDCRenderTarget = other.m_pDCRenderTarget;
        m_pRoundStrokeStyle = other.m_pRoundStrokeStyle;
        m_hdcScreen = other.m_hdcScreen;
        m_safeDIB = std::move(other.m_safeDIB);
        m_fontManager = std::move(other.m_fontManager);
        m_imageCache = std::move(other.m_imageCache);
        m_maxWidth = other.m_maxWidth;
        m_maxHeight = other.m_maxHeight;
        m_currentWidth = other.m_currentWidth;
        m_currentHeight = other.m_currentHeight;
        m_dpiX = other.m_dpiX;
        m_dpiY = other.m_dpiY;
        m_currentPhysWidth = other.m_currentPhysWidth;
        m_currentPhysHeight = other.m_currentPhysHeight;
        m_currentDipWidth = other.m_currentDipWidth;
        m_currentDipHeight = other.m_currentDipHeight;
        m_targetGeneration = other.m_targetGeneration;

        other.m_pD2DFactory = nullptr;
        other.m_pDCRenderTarget = nullptr;
        other.m_pRoundStrokeStyle = nullptr;
        other.m_hdcScreen = nullptr;
    }
    return *this;
}

bool D2DRenderer::Initialize(int maxWidth, int maxHeight) {
    Shutdown();

    m_maxWidth = (maxWidth > 0) ? maxWidth : 480;
    m_maxHeight = (maxHeight > 0) ? maxHeight : 800;

    m_hdcScreen = ::GetDC(nullptr);
    if (!m_hdcScreen) {
        return false;
    }

    if (!m_safeDIB.Allocate(m_hdcScreen, m_maxWidth, m_maxHeight)) {
        ReleaseDeviceResources();
        return false;
    }

    HRESULT hr = ::D2D1CreateFactory(
        D2D1_FACTORY_TYPE_SINGLE_THREADED,
        __uuidof(ID2D1Factory),
        reinterpret_cast<void**>(&m_pD2DFactory)
    );
    if (FAILED(hr) || !m_pD2DFactory) {
        ReleaseDeviceResources();
        return false;
    }

    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        0.0f,
        0.0f,
        D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE
    );

    hr = m_pD2DFactory->CreateDCRenderTarget(&props, &m_pDCRenderTarget);
    if (FAILED(hr) || !m_pDCRenderTarget) {
        ReleaseDeviceResources();
        return false;
    }

    m_pDCRenderTarget->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    m_pDCRenderTarget->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    if (!m_fontManager.Initialize()) {
        ReleaseDeviceResources();
        return false;
    }

    // Create standard rounded stroke style for smooth vector icons
    D2D1_STROKE_STYLE_PROPERTIES strokeProps = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND,
        D2D1_CAP_STYLE_ROUND,
        D2D1_CAP_STYLE_ROUND,
        D2D1_LINE_JOIN_ROUND,
        10.0f,
        D2D1_DASH_STYLE_SOLID,
        0.0f
    );
    m_pD2DFactory->CreateStrokeStyle(&strokeProps, nullptr, 0, &m_pRoundStrokeStyle);
    ++m_targetGeneration;

    return true;
}

void D2DRenderer::Shutdown() noexcept {
    ReleaseDeviceResources();
    m_fontManager.Shutdown();
    m_imageCache.Shutdown();
    m_safeDIB.Release();
}

void D2DRenderer::ReleaseDeviceResources() noexcept {
    if (m_pRoundStrokeStyle) {
        m_pRoundStrokeStyle->Release();
        m_pRoundStrokeStyle = nullptr;
    }
    if (m_pDCRenderTarget) {
        m_pDCRenderTarget->Release();
        m_pDCRenderTarget = nullptr;
    }
    if (m_pD2DFactory) {
        m_pD2DFactory->Release();
        m_pD2DFactory = nullptr;
    }
    if (m_hdcScreen) {
        ::ReleaseDC(nullptr, m_hdcScreen);
        m_hdcScreen = nullptr;
    }
}

void D2DRenderer::SetDpi(float dpiX, float dpiY) {
    if (dpiX > 0.0f && dpiY > 0.0f) {
        m_dpiX = dpiX;
        m_dpiY = dpiY;
        if (m_pDCRenderTarget) {
            m_pDCRenderTarget->SetDpi(m_dpiX, m_dpiY);
        }
    }
}

bool D2DRenderer::EnsureBufferSize(int physicalWidth, int physicalHeight) {
    if (physicalWidth <= 0 || physicalHeight <= 0) {
        return false;
    }
    if (m_safeDIB.IsValid() && m_safeDIB.GetWidth() >= physicalWidth && m_safeDIB.GetHeight() >= physicalHeight) {
        return true;
    }
    int newWidth = std::max(m_maxWidth, physicalWidth);
    int newHeight = std::max(m_maxHeight, physicalHeight);

    if (!m_safeDIB.Allocate(m_hdcScreen, newWidth, newHeight)) {
        return false;
    }
    m_maxWidth = newWidth;
    m_maxHeight = newHeight;
    m_currentWidth = 0;
    m_currentHeight = 0;
    return true;
}

bool D2DRenderer::RecreateDeviceResources() {
    if (m_pDCRenderTarget) {
        m_pDCRenderTarget->Release();
        m_pDCRenderTarget = nullptr;
    }

    m_currentWidth = 0;
    m_currentHeight = 0;
    m_imageCache.PurgeAll();

    if (!m_pD2DFactory) {
        HRESULT hr = ::D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED,
            __uuidof(ID2D1Factory),
            reinterpret_cast<void**>(&m_pD2DFactory)
        );
        if (FAILED(hr) || !m_pD2DFactory) {
            return false;
        }
    }

    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        0.0f,
        0.0f,
        D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE
    );

    HRESULT hr = m_pD2DFactory->CreateDCRenderTarget(&props, &m_pDCRenderTarget);
    if (SUCCEEDED(hr) && m_pDCRenderTarget) {
        m_pDCRenderTarget->SetDpi(m_dpiX, m_dpiY);
        m_pDCRenderTarget->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        m_pDCRenderTarget->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        ++m_targetGeneration;
        return true;
    }
    return false;
}

bool D2DRenderer::BeginDraw(int activeWidth, int activeHeight, float dpiScale) {
    if (!m_pDCRenderTarget || !m_safeDIB.IsValid()) {
        return false;
    }

    if (activeWidth <= 0) activeWidth = 480;
    if (activeHeight <= 0) activeHeight = 58;

    if (dpiScale > 0.0f) {
        float targetDpi = dpiScale * 96.0f;
        if (std::abs(m_dpiX - targetDpi) > 0.01f || std::abs(m_dpiY - targetDpi) > 0.01f) {
            SetDpi(targetDpi, targetDpi);
        }
    }

    float scaleX = m_dpiX / 96.0f;
    float scaleY = m_dpiY / 96.0f;
    int physWidth = static_cast<int>(std::round(activeWidth * scaleX));
    int physHeight = static_cast<int>(std::round(activeHeight * scaleY));

    EnsureBufferSize(physWidth, physHeight);

    if (m_currentWidth != physWidth || m_currentHeight != physHeight) {
        RECT subRect = { 0, 0, physWidth, physHeight };
        HRESULT hr = m_pDCRenderTarget->BindDC(m_safeDIB.GetDC(), &subRect);
        if (FAILED(hr)) {
            return false;
        }
        m_currentWidth = physWidth;
        m_currentHeight = physHeight;
    }

    m_currentPhysWidth = physWidth;
    m_currentPhysHeight = physHeight;
    m_currentDipWidth = activeWidth;
    m_currentDipHeight = activeHeight;

    m_pDCRenderTarget->BeginDraw();
    // Use Identity transform so Direct2D DPI handles scaling without double-scaling
    m_pDCRenderTarget->SetTransform(D2D1::Matrix3x2F::Identity());
    m_pDCRenderTarget->SetDpi(m_dpiX, m_dpiY);
    m_pDCRenderTarget->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    m_pDCRenderTarget->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    m_pDCRenderTarget->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));

    return true;
}

HRESULT D2DRenderer::EndDraw() {
    if (!m_pDCRenderTarget) {
        return E_FAIL;
    }

    HRESULT hr = m_pDCRenderTarget->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        RecreateDeviceResources();
    }
    return hr;
}

bool D2DRenderer::Present(HWND hwnd, int x, int y, int width, int height, BYTE alpha) {
    if (!hwnd || !m_safeDIB.IsValid() || !m_hdcScreen) {
        return false;
    }

    // Determine physical width and height: if width/height match DIP, scale to physical
    int physW = (width == m_currentDipWidth && m_currentPhysWidth > 0) ? m_currentPhysWidth : width;
    int physH = (height == m_currentDipHeight && m_currentPhysHeight > 0) ? m_currentPhysHeight : height;

    POINT ptDst = { x, y };
    SIZE sizeDst = { physW, physH };
    POINT ptSrc = { 0, 0 };
    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.BlendFlags = 0;
    blend.SourceConstantAlpha = alpha;
    blend.AlphaFormat = AC_SRC_ALPHA;

    BOOL ok = ::UpdateLayeredWindow(
        hwnd,
        m_hdcScreen,
        &ptDst,
        &sizeDst,
        m_safeDIB.GetDC(),
        &ptSrc,
        0,
        &blend,
        ULW_ALPHA
    );

    return (ok != FALSE);
}

} // namespace spotcloud::render
