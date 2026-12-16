#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dxgiformat.h>
#include <memory>

#include "render/safe_dib_section.h"
#include "render/font_manager.h"
#include "render/image_cache.h"

namespace spotcloud::render {

class D2DRenderer {
public:
    D2DRenderer();
    ~D2DRenderer();

    // Non-copyable
    D2DRenderer(const D2DRenderer&) = delete;
    D2DRenderer& operator=(const D2DRenderer&) = delete;

    // Movable
    D2DRenderer(D2DRenderer&& other) noexcept;
    D2DRenderer& operator=(D2DRenderer&& other) noexcept;

    // Initializes D2D software target, screen DC, SafeDIBSection (480x800), fonts, and image cache
    bool Initialize(int maxWidth = 480, int maxHeight = 800);
    void Shutdown() noexcept;

    // Begins render pass bound to sub-rectangle [0, 0, activeWidth, activeHeight] (in DIP)
    bool BeginDraw(int activeWidth, int activeHeight, float dpiScale = 0.0f);

    // Completes render pass and handles D2DERR_RECREATE_TARGET recovery
    HRESULT EndDraw();

    // Atomically presents DIBSection surface to DWM via UpdateLayeredWindow
    bool Present(HWND hwnd, int x, int y, int width, int height, BYTE alpha = 255);

    // Re-creates device-dependent resources upon D2DERR_RECREATE_TARGET
    bool RecreateDeviceResources();

    // Increments whenever the underlying ID2D1DCRenderTarget is created or recreated
    [[nodiscard]] uint64_t GetTargetGeneration() const noexcept { return m_targetGeneration; }

    // DPI management
    void SetDpi(float dpiX, float dpiY);
    [[nodiscard]] float GetDpiX() const noexcept { return m_dpiX; }
    [[nodiscard]] float GetDpiY() const noexcept { return m_dpiY; }
    [[nodiscard]] float GetDpiScale() const noexcept { return m_dpiX / 96.0f; }

    // Ensures physical pixel backing buffer capacity
    bool EnsureBufferSize(int physicalWidth, int physicalHeight);

    // Direct accessors
    [[nodiscard]] ID2D1Factory* GetFactory() const noexcept { return m_pD2DFactory; }
    [[nodiscard]] ID2D1DCRenderTarget* GetRenderTarget() const noexcept { return m_pDCRenderTarget; }
    [[nodiscard]] ID2D1StrokeStyle* GetRoundStrokeStyle() const noexcept { return m_pRoundStrokeStyle; }
    [[nodiscard]] SafeDIBSection& GetDIBSection() noexcept { return m_safeDIB; }
    [[nodiscard]] const SafeDIBSection& GetDIBSection() const noexcept { return m_safeDIB; }
    [[nodiscard]] FontManager& GetFontManager() noexcept { return m_fontManager; }
    [[nodiscard]] ImageCache& GetImageCache() noexcept { return m_imageCache; }
    [[nodiscard]] int GetCurrentWidth() const noexcept { return m_currentWidth; }
    [[nodiscard]] int GetCurrentHeight() const noexcept { return m_currentHeight; }

private:
    void ReleaseDeviceResources() noexcept;

    ID2D1Factory* m_pD2DFactory = nullptr;
    ID2D1DCRenderTarget* m_pDCRenderTarget = nullptr;
    ID2D1StrokeStyle* m_pRoundStrokeStyle = nullptr;
    HDC m_hdcScreen = nullptr;
    SafeDIBSection m_safeDIB;
    FontManager m_fontManager;
    ImageCache m_imageCache;

    int m_maxWidth = 480;
    int m_maxHeight = 800;
    int m_currentWidth = 0;
    int m_currentHeight = 0;

    float m_dpiX = 96.0f;
    float m_dpiY = 96.0f;
    int m_currentPhysWidth = 0;
    int m_currentPhysHeight = 0;
    int m_currentDipWidth = 0;
    int m_currentDipHeight = 0;
    uint64_t m_targetGeneration = 0;
};

} // namespace spotcloud::render
