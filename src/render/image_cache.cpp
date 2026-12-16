#include "render/image_cache.h"
#include <d2d1helper.h>
#include <utility>

namespace spotcloud::render {

ImageCache::ImageCache(size_t capacity)
    : m_capacity(capacity > 0 ? capacity : kDefaultCapacity) {
}

ImageCache::~ImageCache() {
    Shutdown();
}

ImageCache::ImageCache(ImageCache&& other) noexcept {
    std::lock_guard<std::mutex> lock(other.m_mutex);
    m_pWicFactory = other.m_pWicFactory;
    m_capacity = other.m_capacity;
    m_lruList = std::move(other.m_lruList);
    m_cacheMap = std::move(other.m_cacheMap);

    other.m_pWicFactory = nullptr;
}

ImageCache& ImageCache::operator=(ImageCache&& other) noexcept {
    if (this != &other) {
        Shutdown();

        std::scoped_lock lock(m_mutex, other.m_mutex);
        m_pWicFactory = other.m_pWicFactory;
        m_capacity = other.m_capacity;
        m_lruList = std::move(other.m_lruList);
        m_cacheMap = std::move(other.m_cacheMap);

        other.m_pWicFactory = nullptr;
    }
    return *this;
}

bool ImageCache::Initialize() {
    if (m_pWicFactory) {
        return true;
    }

    HRESULT hr = ::CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&m_pWicFactory)
    );

    if (hr == CO_E_NOTINITIALIZED) {
        ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        hr = ::CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&m_pWicFactory)
        );
    }

    return SUCCEEDED(hr) && m_pWicFactory != nullptr;
}

void ImageCache::Shutdown() noexcept {
    PurgeAll();
    ReleaseResources();
}

void ImageCache::ReleaseResources() noexcept {
    if (m_pWicFactory) {
        m_pWicFactory->Release();
        m_pWicFactory = nullptr;
    }
}

HRESULT ImageCache::LoadBitmapFromMemory(
    ID2D1RenderTarget* pRenderTarget,
    const uint8_t* pData,
    size_t dataSize,
    uint32_t targetWidth,
    uint32_t targetHeight,
    ID2D1Bitmap** ppBitmap,
    AlbumPalette* outPalette
) {
    if (!pRenderTarget || !pData || dataSize == 0) {
        return E_INVALIDARG;
    }
    if (ppBitmap) {
        *ppBitmap = nullptr;
    }
    if (outPalette) {
        *outPalette = AlbumPalette{};
    }

    if (!m_pWicFactory) {
        if (!Initialize()) {
            return E_FAIL;
        }
    }

    IWICStream* pStream = nullptr;
    HRESULT hr = m_pWicFactory->CreateStream(&pStream);
    if (FAILED(hr)) return hr;

    hr = pStream->InitializeFromMemory(
        const_cast<BYTE*>(reinterpret_cast<const BYTE*>(pData)),
        static_cast<DWORD>(dataSize)
    );
    if (FAILED(hr)) {
        pStream->Release();
        return hr;
    }

    IWICBitmapDecoder* pDecoder = nullptr;
    hr = m_pWicFactory->CreateDecoderFromStream(
        pStream,
        nullptr,
        WICDecodeMetadataCacheOnDemand,
        &pDecoder
    );
    if (FAILED(hr)) {
        pStream->Release();
        return hr;
    }

    IWICBitmapFrameDecode* pFrame = nullptr;
    hr = pDecoder->GetFrame(0, &pFrame);
    if (FAILED(hr)) {
        pDecoder->Release();
        pStream->Release();
        return hr;
    }

    IWICBitmapSource* pFinalSource = pFrame;
    IWICBitmapScaler* pScaler = nullptr;

    if (targetWidth > 0 && targetHeight > 0) {
        UINT origW = 0, origH = 0;
        pFrame->GetSize(&origW, &origH);
        if (origW != targetWidth || origH != targetHeight) {
            hr = m_pWicFactory->CreateBitmapScaler(&pScaler);
            if (SUCCEEDED(hr)) {
                hr = pScaler->Initialize(pFrame, targetWidth, targetHeight, WICBitmapInterpolationModeFant);
                if (SUCCEEDED(hr)) {
                    pFinalSource = pScaler;
                }
            }
        }
    }

    IWICFormatConverter* pConverter = nullptr;
    hr = m_pWicFactory->CreateFormatConverter(&pConverter);
    if (SUCCEEDED(hr)) {
        hr = pConverter->Initialize(
            pFinalSource,
            GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0f,
            WICBitmapPaletteTypeMedianCut
        );
        if (SUCCEEDED(hr)) {
            // Pull the scaled pixels while they are already on the CPU: no second decode and no
            // D2D readback (ID2D1Bitmap has no Map in D2D 1.0).
            if (outPalette) {
                UINT paletteW = 0, paletteH = 0;
                if (SUCCEEDED(pConverter->GetSize(&paletteW, &paletteH)) &&
                    paletteW > 0 && paletteH > 0) {
                    std::vector<uint8_t> pixels(
                        static_cast<size_t>(paletteW) * paletteH * 4);
                    const UINT stride = paletteW * 4;
                    if (SUCCEEDED(pConverter->CopyPixels(
                            nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data()))) {
                        *outPalette = ExtractAlbumPalette(pixels.data(), paletteW, paletteH);
                    }
                }
            }
            if (ppBitmap) {
                hr = pRenderTarget->CreateBitmapFromWicBitmap(pConverter, nullptr, ppBitmap);
            }
        }
        pConverter->Release();
    }

    if (pScaler) {
        pScaler->Release();
    }
    pFrame->Release();
    pDecoder->Release();
    pStream->Release();

    return hr;
}

Microsoft::WRL::ComPtr<ID2D1Bitmap> ImageCache::Get(const std::string& key) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_cacheMap.find(key);
    if (it == m_cacheMap.end()) {
        return nullptr;
    }

    // Move accessed item to MRU position (front of list)
    m_lruList.splice(m_lruList.begin(), m_lruList, it->second);
    return it->second->pBitmap;
}

void ImageCache::Put(const std::string& key, ID2D1Bitmap* pBitmap) {
    if (key.empty() || !pBitmap) {
        return;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_cacheMap.find(key);
    if (it != m_cacheMap.end()) {
        // Already exists: update bitmap reference and move to front
        if (it->second->pBitmap.Get() != pBitmap) {
            it->second->pBitmap = pBitmap;
        }
        m_lruList.splice(m_lruList.begin(), m_lruList, it->second);
        return;
    }

    // Check capacity and evict oldest if necessary
    if (m_lruList.size() >= m_capacity) {
        auto oldest = m_lruList.end();
        --oldest;
        m_cacheMap.erase(oldest->key);
        m_lruList.pop_back();
    }

    // Insert new item at front
    m_lruList.push_front({ key, Microsoft::WRL::ComPtr<ID2D1Bitmap>(pBitmap) });
    m_cacheMap[key] = m_lruList.begin();
}

void ImageCache::PurgeAll() noexcept {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_lruList.clear();
    m_cacheMap.clear();
}

size_t ImageCache::GetCount() const noexcept {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_lruList.size();
}

void ImageCache::DrawRoundedImage(
    ID2D1RenderTarget* pRenderTarget,
    ID2D1Bitmap* pBitmap,
    const D2D1_RECT_F& destRect,
    float cornerRadius
) {
    if (!pRenderTarget || !pBitmap) {
        return;
    }

    D2D1_BITMAP_BRUSH_PROPERTIES brushProps = D2D1::BitmapBrushProperties(
        D2D1_EXTEND_MODE_CLAMP,
        D2D1_EXTEND_MODE_CLAMP,
        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
    );

    ID2D1BitmapBrush* pBrush = nullptr;
    HRESULT hr = pRenderTarget->CreateBitmapBrush(pBitmap, brushProps, &pBrush);
    if (SUCCEEDED(hr) && pBrush) {
        D2D1_SIZE_F bitmapSize = pBitmap->GetSize();
        if (bitmapSize.width > 0.0f && bitmapSize.height > 0.0f) {
            float destW = destRect.right - destRect.left;
            float destH = destRect.bottom - destRect.top;
            float scaleX = destW / bitmapSize.width;
            float scaleY = destH / bitmapSize.height;

            pBrush->SetTransform(
                D2D1::Matrix3x2F::Scale(scaleX, scaleY) *
                D2D1::Matrix3x2F::Translation(destRect.left, destRect.top)
            );

            D2D1_ROUNDED_RECT roundedRect = { destRect, cornerRadius, cornerRadius };
            pRenderTarget->FillRoundedRectangle(roundedRect, pBrush);
        }
        pBrush->Release();
    }
}

} // namespace spotcloud::render
