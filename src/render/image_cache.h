#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <d2d1.h>
#include <wrl/client.h>
#include <string>
#include <vector>
#include <list>
#include <unordered_map>
#include <mutex>
#include <cstdint>

#include "render/album_palette.h"

namespace spotcloud::render {

class ImageCache {
public:
    static constexpr size_t kDefaultCapacity = 64;

    explicit ImageCache(size_t capacity = kDefaultCapacity);
    ~ImageCache();

    // Non-copyable
    ImageCache(const ImageCache&) = delete;
    ImageCache& operator=(const ImageCache&) = delete;

    // Movable
    ImageCache(ImageCache&& other) noexcept;
    ImageCache& operator=(ImageCache&& other) noexcept;

    bool Initialize();
    void Shutdown() noexcept;

    [[nodiscard]] IWICImagingFactory* GetWicFactory() const noexcept { return m_pWicFactory; }

    // Decodes memory buffer (JPEG/PNG/WebP/BMP) and creates ID2D1Bitmap on target.
    // When outPalette is non-null it also extracts the cover's primary/accent colours from the
    // already-scaled 56x56 pixels (no extra decode). ppBitmap may be null for a palette-only pass.
    HRESULT LoadBitmapFromMemory(
        ID2D1RenderTarget* pRenderTarget,
        const uint8_t* pData,
        size_t dataSize,
        uint32_t targetWidth,
        uint32_t targetHeight,
        ID2D1Bitmap** ppBitmap,
        AlbumPalette* outPalette = nullptr
    );

    // Queries or inserts bitmap into LRU cache (thread-safe, returns safe owning COM reference)
    [[nodiscard]] Microsoft::WRL::ComPtr<ID2D1Bitmap> Get(const std::string& key) const;
    void Put(const std::string& key, ID2D1Bitmap* pBitmap);

    // Purges all cached bitmaps (mandatory on D2DERR_RECREATE_TARGET or shutdown)
    void PurgeAll() noexcept;

    [[nodiscard]] size_t GetCount() const noexcept;
    [[nodiscard]] size_t GetCapacity() const noexcept { return m_capacity; }

    // Direct2D helper: draws rounded image using bitmap brush
    static void DrawRoundedImage(
        ID2D1RenderTarget* pRenderTarget,
        ID2D1Bitmap* pBitmap,
        const D2D1_RECT_F& destRect,
        float cornerRadius
    );

    static void DrawRoundedImage(
        ID2D1RenderTarget* pRenderTarget,
        const Microsoft::WRL::ComPtr<ID2D1Bitmap>& pBitmap,
        const D2D1_RECT_F& destRect,
        float cornerRadius
    ) {
        DrawRoundedImage(pRenderTarget, pBitmap.Get(), destRect, cornerRadius);
    }

private:
    struct CacheItem {
        std::string key;
        Microsoft::WRL::ComPtr<ID2D1Bitmap> pBitmap;
    };

    void ReleaseResources() noexcept;

    IWICImagingFactory* m_pWicFactory = nullptr;
    size_t m_capacity;
    mutable std::mutex m_mutex;
    mutable std::list<CacheItem> m_lruList;
    mutable std::unordered_map<std::string, std::list<CacheItem>::iterator> m_cacheMap;
};

} // namespace spotcloud::render
