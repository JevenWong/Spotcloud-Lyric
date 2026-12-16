#include <iostream>
#include <string>
#include <vector>
#include <chrono>
#include <cmath>
#include <windows.h>
#include <psapi.h>
#include <d2d1.h>
#include <dwrite.h>

#include "render/safe_dib_section.h"
#include "render/d2d_renderer.h"
#include "render/font_manager.h"
#include "render/image_cache.h"
#include "render/ui_geometry.h"
#include "render/animation.h"
#include "render/ui_components.h"

#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "ole32.lib")

static int g_testsRun = 0;
static int g_testsPassed = 0;
static int g_testsFailed = 0;

#define TEST_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "  [FAIL] Line " << __LINE__ << ": " << (msg) \
                      << " (assertion: " #cond ")" << std::endl; \
            return false; \
        } \
    } while (0)

#define RUN_TEST(testFunc) \
    do { \
        ++g_testsRun; \
        std::cout << "[RUN] " << #testFunc << "... " << std::flush; \
        if (testFunc()) { \
            ++g_testsPassed; \
            std::cout << "[PASS]" << std::endl; \
        } else { \
            ++g_testsFailed; \
            std::cout << "[FAILED]" << std::endl; \
        } \
    } while (0)

// Test 1: SafeDIBSection RAII - 1000 Resize Cycles with 0 GDI Handle Leaks
bool TestSafeDIBSectionRAIILeaking() {
    using namespace spotcloud::render;

    HDC hdcScreen = ::GetDC(nullptr);
    TEST_ASSERT(hdcScreen != nullptr, "Screen DC must be valid");

    // Warm up GDI allocations
    {
        SafeDIBSection warmup;
        warmup.Allocate(hdcScreen, 480, 58);
    }

    DWORD initialGdiHandles = ::GetGuiResources(::GetCurrentProcess(), GR_GDIOBJECTS);

    // Run 1000 dynamic resize cycles simulating continuous rapid resizing
    for (int i = 0; i < 1000; ++i) {
        SafeDIBSection dib;
        int w = 480;
        int h = 58 + (i % 742); // 58px to 799px
        bool ok = dib.Allocate(hdcScreen, w, h);
        TEST_ASSERT(ok, "SafeDIBSection allocation failed");
        TEST_ASSERT(dib.GetDC() != nullptr, "DIB DC must be valid");
        TEST_ASSERT(dib.GetBitmap() != nullptr, "DIB Bitmap must be valid");
        TEST_ASSERT(dib.GetBits() != nullptr, "DIB Bits pointer must be valid");
    }

    DWORD finalGdiHandles = ::GetGuiResources(::GetCurrentProcess(), GR_GDIOBJECTS);
    ::ReleaseDC(nullptr, hdcScreen);

    std::cout << "\n  [GDI] Initial handles: " << initialGdiHandles
              << ", Final handles: " << finalGdiHandles
              << ", Delta: " << (finalGdiHandles - initialGdiHandles) << " " << std::flush;

    // GDI handle count delta must be exactly 0
    TEST_ASSERT(finalGdiHandles == initialGdiHandles,
                "GDI handle leak detected! Delta: " + std::to_string(finalGdiHandles - initialGdiHandles));

    // Release temporary allocation working set from 1000 allocations
    ::EmptyWorkingSet(::GetCurrentProcess());
    return true;
}

// Test 2: Frame render latency benchmark: average frame render time across 100 frames (< 0.5 ms)
bool TestD2DSoftwareDCRenderPerformance() {
    using namespace spotcloud::render;

    D2DRenderer renderer;
    bool ok = renderer.Initialize(kMaxRenderWidth, kMaxRenderHeight);
    TEST_ASSERT(ok, "Renderer initialization failed");

    D2DRenderContext ctx;
    ok = CreateD2DRenderContext(renderer.GetRenderTarget(), renderer.GetFontManager(), ctx);
    TEST_ASSERT(ok, "CreateD2DRenderContext failed");

    // Populate realistic RenderState
    RenderState state;
    state.track.title = L"周杰伦 - 晴天 (Live 2024 【重制版】)";
    state.track.artist = L"周杰伦";
    state.track.album = L"叶惠美";
    state.track.durationMs = 269000;
    state.track.isPlaying = true;
    state.windowWidth = 480;
    state.titleWidth = 100.0f;
    state.artistWidth = 80.0f;

    for (int i = 0; i < 15; ++i) {
        spotcloud::netease::CommentItem c;
        c.commentId = 1000 + i;
        c.userName = L"云村听友_" + std::to_wstring(i);
        c.content = L"故事的小黄花，从出生那年就飘着。童年的荡秋千，随记忆一直晃到现在。";
        c.likedCount = 42800 - i * 120;
        state.hotComments.push_back(c);
        state.allComments.push_back(c);
    }
    state.totalComments = static_cast<int32_t>(state.allComments.size());

    LARGE_INTEGER freq, tStart, tEnd;
    QueryPerformanceFrequency(&freq);

    // Warm-up 10 frames
    for (int i = 0; i < 10; ++i) {
        renderer.BeginDraw(480, 58);
        DrawFrostedGlassCard(ctx, state);
        DrawTopHeader(ctx, state);
        renderer.EndDraw();
    }

    // Benchmark Collapsed State (480x58) across 100 frames
    QueryPerformanceCounter(&tStart);
    for (int i = 0; i < 100; ++i) {
        renderer.BeginDraw(480, 58);
        DrawFrostedGlassCard(ctx, state);
        renderer.EndDraw();
    }
    QueryPerformanceCounter(&tEnd);

    double collapsedMs = static_cast<double>(tEnd.QuadPart - tStart.QuadPart) * 1000.0 / (freq.QuadPart * 100.0);
    std::cout << "\n  [Perf] Collapsed (480x58) 100 frames Avg Latency: " << collapsedMs << " ms (Target: < 0.5 ms) " << std::flush;
    TEST_ASSERT(collapsedMs < 0.5, "Collapsed frame render latency exceeded 0.5 ms");

    // Warm-up Expanded
    for (int i = 0; i < 10; ++i) {
        renderer.BeginDraw(480, 400);
        renderer.EndDraw();
    }

    // Benchmark Expanded State (480x400) across 100 frames
    QueryPerformanceCounter(&tStart);
    for (int i = 0; i < 100; ++i) {
        renderer.BeginDraw(480, 400);
        renderer.EndDraw();
    }
    QueryPerformanceCounter(&tEnd);

    double expandedMs = static_cast<double>(tEnd.QuadPart - tStart.QuadPart) * 1000.0 / (freq.QuadPart * 100.0);
    std::cout << "\n  [Perf] Expanded (480x400) 100 frames Avg Latency: " << expandedMs << " ms (Target: < 0.5 ms) " << std::flush;
    TEST_ASSERT(expandedMs < 0.5, "Expanded frame render latency exceeded 0.5 ms");

    ReleaseD2DRenderContext(ctx);
    renderer.Shutdown();
    return true;
}

// Test 3: Process Working Set Memory Footprint (< 20 MB)
bool TestWorkingSetMemoryFootprint() {
    using namespace spotcloud::render;

    // Flush any temporary residual test pages from previous test allocations
    ::EmptyWorkingSet(::GetCurrentProcess());

    // Initialize renderer and render a frame to establish realistic active working set
    D2DRenderer renderer;
    renderer.Initialize(kMaxRenderWidth, kMaxRenderHeight);

    D2DRenderContext ctx;
    CreateD2DRenderContext(renderer.GetRenderTarget(), renderer.GetFontManager(), ctx);

    RenderState state;
    state.track.title = L"周杰伦 - 晴天";
    state.track.artist = L"周杰伦";
    state.windowWidth = 480;
    state.windowHeight = 58;

    renderer.BeginDraw(480, 58);
    RenderFullFrame(ctx, state);
    renderer.EndDraw();

    PROCESS_MEMORY_COUNTERS_EX pmc = {};
    BOOL ok = ::GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc));
    TEST_ASSERT(ok, "GetProcessMemoryInfo failed");

    double wsMB = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    std::cout << "\n  [Memory] Active Working Set: " << wsMB << " MB (Target: < 20.0 MB) " << std::flush;
    TEST_ASSERT(wsMB < 20.0, "Active working set memory exceeded 20.0 MB limit");

    // Test EmptyWorkingSet trimming
    ::EmptyWorkingSet(::GetCurrentProcess());
    ::GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc));
    double trimmedMB = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    std::cout << "\n  [Memory] Trimmed Working Set: " << trimmedMB << " MB (Target: < 5.0 MB) " << std::flush;
    TEST_ASSERT(trimmedMB < 5.0, "Trimmed working set memory exceeded limit");

    ReleaseD2DRenderContext(ctx);
    renderer.Shutdown();
    return true;
}

// Test 4: Adaptive Carousel Delay Formula Verification
bool TestAdaptiveCarouselTimingFormula() {
    using namespace spotcloud::render;

    // 0 characters -> floor 4500 ms
    TEST_ASSERT(CalculateCarouselDelayMs(0) == 4500, "0 chars should yield 4500 ms");

    // 10 characters -> 4500 + 10 * 80 = 5300 ms
    TEST_ASSERT(CalculateCarouselDelayMs(10) == 5300, "10 chars should yield 5300 ms");

    // 50 characters -> 4500 + 50 * 80 = 8500 ms
    TEST_ASSERT(CalculateCarouselDelayMs(50) == 8500, "50 chars should yield 8500 ms");

    // 131 characters -> 4500 + 131 * 80 = 14980 ms
    TEST_ASSERT(CalculateCarouselDelayMs(131) == 14980, "131 chars should yield 14980 ms");

    // 132 characters -> 4500 + 132 * 80 = 15060 -> clamped to 15000 ms ceiling
    TEST_ASSERT(CalculateCarouselDelayMs(132) == 15000, "132 chars should clamp to 15000 ms");

    // 500 characters -> clamped to 15000 ms ceiling
    TEST_ASSERT(CalculateCarouselDelayMs(500) == 15000, "500 chars should clamp to 15000 ms");

    return true;
}

// Test 5: Easing Interpolation Calculations
bool TestEasingInterpolationCalculations() {
    using namespace spotcloud::render;

    // Boundary checks
    TEST_ASSERT(EaseOutCubic(0.0f) == 0.0f, "EaseOutCubic(0) must be 0.0");
    TEST_ASSERT(EaseOutCubic(1.0f) == 1.0f, "EaseOutCubic(1) must be 1.0");
    TEST_ASSERT(EaseOutCubic(-0.5f) == 0.0f, "Negative t must clamp to 0.0");
    TEST_ASSERT(EaseOutCubic(1.5f) == 1.0f, "t > 1.0 must clamp to 1.0");

    // Midpoint: f(0.5) = 1 - (0.5)^3 = 1 - 0.125 = 0.875
    float mid = EaseOutCubic(0.5f);
    TEST_ASSERT(std::abs(mid - 0.875f) < 0.0001f, "EaseOutCubic(0.5) must be 0.875");

    // Strict monotonicity check
    float prev = 0.0f;
    for (int i = 1; i <= 100; ++i) {
        float t = static_cast<float>(i) / 100.0f;
        float curr = EaseOutCubic(t);
        TEST_ASSERT(curr > prev, "EaseOutCubic must be strictly monotonically increasing");
        prev = curr;
    }

    // Height Interpolation: 58 -> 400
    int h0 = Interpolate(58, 400, 0.0f);
    int hMid = Interpolate(58, 400, 0.5f);
    int h1 = Interpolate(58, 400, 1.0f);
    TEST_ASSERT(h0 == 58, "Start height must be 58");
    TEST_ASSERT(hMid == 357, "Midpoint height should be 58 + 342 * 0.875 = 357");
    TEST_ASSERT(h1 == 400, "End height must be 400");

    // AnimationController lifecycle test
    AnimationController anim;
    TEST_ASSERT(!anim.IsActive(), "Initial controller must not be active");
    anim.Start(58.0f, 400.0f, 200);
    TEST_ASSERT(anim.IsActive(), "Controller must be active after start");
    TEST_ASSERT(anim.GetCurrentValue() == 58.0f, "Initial value must be 58.0");

    anim.Finish();
    TEST_ASSERT(!anim.IsActive(), "Controller must be inactive after finish");
    TEST_ASSERT(anim.GetCurrentValue() == 400.0f, "Final value must be 400.0");
    TEST_ASSERT(anim.GetProgress() == 1.0f, "Final progress must be 1.0");

    return true;
}

// Test 6: ImageCache LRU Eviction and Purge
bool TestImageCacheLRUAndPurge() {
    using namespace spotcloud::render;

    ImageCache cache(64);
    TEST_ASSERT(cache.GetCapacity() == 64, "Cache capacity must be 64");
    TEST_ASSERT(cache.GetCount() == 0, "Initial count must be 0");

    D2DRenderer renderer;
    renderer.Initialize(480, 58);
    auto* rt = renderer.GetRenderTarget();
    TEST_ASSERT(rt != nullptr, "Render target must be valid");

    // Create 70 bitmaps and put into cache
    std::vector<ID2D1Bitmap*> createdBitmaps;
    for (int i = 0; i < 70; ++i) {
        D2D1_SIZE_U size = { 16, 16 };
        D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)
        );
        ID2D1Bitmap* pBmp = nullptr;
        std::vector<uint32_t> pixels(16 * 16, 0xFF00FF00); // Green
        HRESULT hr = rt->CreateBitmap(size, pixels.data(), 16 * 4, props, &pBmp);
        TEST_ASSERT(SUCCEEDED(hr) && pBmp != nullptr, "Failed to create test bitmap");
        createdBitmaps.push_back(pBmp);

        cache.Put("item_" + std::to_string(i), pBmp);
        pBmp->Release(); // cache holds a ref
    }

    // Cache count must be strictly capped at 64
    TEST_ASSERT(cache.GetCount() == 64, "Cache count must not exceed 64");

    // Oldest items (0..5) should have been evicted
    TEST_ASSERT(cache.Get("item_0") == nullptr, "item_0 should have been evicted");
    TEST_ASSERT(cache.Get("item_5") == nullptr, "item_5 should have been evicted");

    // Recent items (6..69) should still be in cache
    TEST_ASSERT(cache.Get("item_69") != nullptr, "item_69 should be present in cache");

    // Test PurgeAll
    cache.PurgeAll();
    TEST_ASSERT(cache.GetCount() == 0, "PurgeAll should clear cache");
    TEST_ASSERT(cache.Get("item_69") == nullptr, "item_69 should be null after purge");

    renderer.Shutdown();
    return true;
}

bool TestDynamicCollapsedHeightAndParagraphAlignment() {
    using namespace spotcloud::render;

    FontManager fonts;
    TEST_ASSERT(fonts.Initialize(), "FontManager must initialize");

    auto* titleFormat = fonts.GetFormat(TextStyle::Title);
    TEST_ASSERT(titleFormat != nullptr, "Title format must exist");
    TEST_ASSERT(titleFormat->GetFontSize() == 15.0f, "Title font size must be 15.0f DIP");

    auto* lyricFormat = fonts.GetFormat(TextStyle::Lyric);
    TEST_ASSERT(lyricFormat != nullptr, "Lyric format must exist");
    TEST_ASSERT(lyricFormat->GetFontSize() == 13.0f, "Lyric font size must be 13.0f DIP");

    auto* artistAlbumFormat = fonts.GetFormat(TextStyle::ArtistAlbum);
    TEST_ASSERT(artistAlbumFormat != nullptr, "ArtistAlbum format must exist");
    TEST_ASSERT(artistAlbumFormat->GetFontSize() == 12.0f, "ArtistAlbum font size must remain 12.0f DIP");

    auto* collapsedCommentFormat = fonts.GetFormat(TextStyle::CollapsedComment);
    TEST_ASSERT(collapsedCommentFormat != nullptr, "CollapsedComment format must exist");
    TEST_ASSERT(collapsedCommentFormat->GetFontSize() == 13.0f, "CollapsedComment font size must be 13.0f DIP");
    TEST_ASSERT(collapsedCommentFormat->GetParagraphAlignment() == DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
                "CollapsedComment paragraph alignment must be NEAR (top-aligned)");

    auto* commentFormat = fonts.GetFormat(TextStyle::CommentBody);
    TEST_ASSERT(commentFormat != nullptr, "CommentBody format must exist");
    TEST_ASSERT(commentFormat->GetFontSize() == 12.0f, "Expanded CommentBody font size must remain 12.0f DIP");
    // Verify paragraph alignment is NEAR (top-aligned) to prevent overflowing upwards into album cover
    TEST_ASSERT(commentFormat->GetParagraphAlignment() == DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
                "CommentBody paragraph alignment must be NEAR (top-aligned)");

    D2DRenderer renderer;
    renderer.Initialize(480, 58);
    auto* rt = renderer.GetRenderTarget();
    TEST_ASSERT(rt != nullptr, "Render target must be valid");

    D2DRenderContext ctx;
    TEST_ASSERT(CreateD2DRenderContext(rt, fonts, ctx), "CreateD2DRenderContext must succeed");

    RenderState state;
    state.windowWidth = 480;
    state.windowHeight = 158;

    // 1. Loading state -> matches one-comment baseline height
    state.isLoading = true;
    TEST_ASSERT(CalculateCollapsedHeight(ctx, state) == kCollapsedOneCommentHeight,
                "Loading state collapsed height must match one-comment baseline height");

    // 2. Empty comments -> matches one-comment baseline height
    state.isLoading = false;
    state.hotComments.clear();
    state.allComments.clear();
    TEST_ASSERT(CalculateCollapsedHeight(ctx, state) == kCollapsedOneCommentHeight,
                "Empty comments collapsed height must match one-comment baseline height");

    // 3. Short comment (1 line) -> baseline height derived from the content offset
    spotcloud::netease::CommentItem shortItem;
    shortItem.content = L"短评内容";
    shortItem.userName = L"TestUser";
    shortItem.likedCount = 42;
    state.hotComments.push_back(shortItem);
    state.activeCommentIndex = 0;
    int shortH = CalculateCollapsedHeight(ctx, state);
    TEST_ASSERT(shortH == kCollapsedOneCommentHeight,
                "One-line capsule should hug: content offset + one line + meta row");
    TEST_ASSERT(shortH < 158, "One-line capsule must not reserve the old 3-line block");

    // 4. Long multi-line comment -> should automatically elongate (> baseline)
    spotcloud::netease::CommentItem longItem;
    longItem.content = L"这是一条非常非常长的精彩热评内容，用来模拟网易云音乐中用户写下的一段深刻动人的长故事。通常这种长评论可能会占据很多行，如果不进行动态拉长并且段落对齐方式错误，就会向上溢出覆盖到专辑封面与歌曲标题。现在系统能够自动测量布局高度，并自适应拉长整个窗口展示区。";
    longItem.userName = L"StoryTeller";
    longItem.likedCount = 9999;
    state.hotComments.push_back(longItem);
    state.activeCommentIndex = 1;

    int longH = CalculateCollapsedHeight(ctx, state);
    TEST_ASSERT(longH > shortH, "Long comment height must automatically elongate beyond the short height");

    // 4b. A very long comment must render completely; no fixed maximum may clip it.
    spotcloud::netease::CommentItem hugeItem = longItem;
    for (int i = 0; i < 4; ++i) {
        hugeItem.content += longItem.content;
    }
    state.hotComments.push_back(hugeItem);
    state.activeCommentIndex = state.hotComments.size() - 1;
    const int hugeH = CalculateCollapsedHeight(ctx, state);
    TEST_ASSERT(hugeH > 280, "Very long comment must grow past the old 280px maximum");
    TEST_ASSERT(hugeH > longH, "Very long comment must be taller than the merely long comment");

    // Render frame with elongated height to ensure clipping and drawing succeed without errors
    state.windowHeight = hugeH;
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    DrawCapsuleBar(ctx, state);
    renderer.EndDraw();
    state.activeCommentIndex = 1;

    // 5. Test ExpandedCard dynamic card heights
    float shortCardH = CalculateExpandedCardHeight(ctx, shortItem.content, 480.0f);
    TEST_ASSERT(shortCardH == 50.0f, "Short comment expanded card height should default to 50.0f");

    float longCardH = CalculateExpandedCardHeight(ctx, longItem.content, 480.0f);
    TEST_ASSERT(longCardH > 50.0f, "Long comment expanded card height must be greater than 50.0f");

    const float hugeCardH = CalculateExpandedCardHeight(ctx, hugeItem.content, 480.0f);
    TEST_ASSERT(hugeCardH > 220.0f,
                "Very long expanded comment must grow past the old 220px maximum");
    const float hugeSubCardH = CalculateSubCommentCardHeight(ctx, hugeItem, 480.0f);
    TEST_ASSERT(hugeSubCardH > 260.0f,
                "Very long sub-comment must grow past the old 260px maximum");

    // Render expanded card frame to ensure dynamic card layout and clipping succeed without errors
    state.isExpanded = true;
    state.windowHeight = 400;
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    DrawExpandedCard(ctx, state);
    renderer.EndDraw();

    // 6. Test scrolling & scrollbar calculation
    // Add 10 more comments so total height comfortably exceeds 400px window viewport
    for (int i = 0; i < 10; ++i) {
        spotcloud::netease::CommentItem item;
        item.content = L"测试滑动评论 #" + std::to_wstring(i) + L"：音乐不仅是音符的流淌，更是心灵深处情绪的共鸣。";
        item.userName = L"User" + std::to_wstring(i);
        item.likedCount = i * 10;
        state.hotComments.push_back(item);
    }

    float totalH = CalculateExpandedTotalHeight(ctx, state.hotComments, 480.0f);
    TEST_ASSERT(totalH > 400.0f, "Total height of 12 comments must exceed 400px");

    float maxScroll = CalculateExpandedMaxScroll(ctx, state);
    TEST_ASSERT(maxScroll > 0.0f, "Max scroll distance must be positive when content exceeds viewport");

    // Test scrolling down and rendering with scrollbar
    state.scrollOffsetHot = 100.0f;
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    DrawExpandedCard(ctx, state);
    renderer.EndDraw();

    // Test infinite scroll incremental append (simulate 10 more comments arriving)
    float initialMaxScroll = maxScroll;
    for (int i = 10; i < 20; ++i) {
        spotcloud::netease::CommentItem item;
        item.content = L"追加分页评论 #" + std::to_wstring(i) + L"：晴天里的故事一直在继续。";
        item.userName = L"AppendUser" + std::to_wstring(i);
        item.likedCount = i * 5;
        state.hotComments.push_back(item);
    }
    float updatedMaxScroll = CalculateExpandedMaxScroll(ctx, state);
    TEST_ASSERT(updatedMaxScroll > initialMaxScroll, "Max scroll distance must grow after appending 10 comments");

    // Verify loading and end-of-list footer rendering
    state.loadingMoreComments = true;
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    DrawExpandedCard(ctx, state);
    renderer.EndDraw();

    state.loadingMoreComments = false;
    state.hotCommentsHasMore = false;
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    DrawExpandedCard(ctx, state);
    renderer.EndDraw();

    ReleaseD2DRenderContext(ctx);
    renderer.Shutdown();
    fonts.Shutdown();
    return true;
}

bool TestSubCommentsDrawerRendering() {
    spotcloud::render::FontManager fonts;
    TEST_ASSERT(fonts.Initialize(), "FontManager must initialize");

    spotcloud::render::D2DRenderer renderer;
    TEST_ASSERT(renderer.Initialize(), "D2DRenderer must initialize");

    spotcloud::render::D2DRenderContext ctx;
    TEST_ASSERT(CreateD2DRenderContext(renderer.GetRenderTarget(), fonts, ctx), "Context must initialize");

    spotcloud::render::RenderState state;
    state.windowWidth = 480;
    state.windowHeight = 400;
    state.isExpanded = true;
    state.isSubCommentsOpen = true;

    // Parent comment
    spotcloud::netease::CommentItem parent;
    parent.commentId = 1000;
    parent.userName = L"TaylorSwift中国歌迷会";
    parent.content = L"我一直希望我的歌曲，可以放声歌唱。是的TayTay你做到了";
    state.activeParentComment = parent;

    // 1. Normal sub-comment (replying to main comment)
    spotcloud::netease::CommentItem sub1;
    sub1.commentId = 2001;
    sub1.userName = L"什么是条小海带";
    sub1.content = L"请问这篇在哪里可以看哇？搜不到";
    sub1.timeMs = 1712329020000;
    sub1.location = L"重庆";
    sub1.likedCount = 12;
    state.subComments.push_back(sub1);

    // 2. Sub-of-sub comment (replying to another sub-comment, red box style)
    spotcloud::netease::CommentItem sub2;
    sub2.commentId = 2002;
    sub2.userName = L"齐耳";
    sub2.beRepliedUser = L"呢你这儿";
    sub2.beRepliedCommentId = 2000;
    sub2.content = L"可这会儿扶苏都没了啊，难道有倒叙吗";
    sub2.timeMs = 1712308920000;
    sub2.location = L"浙江";
    sub2.likedCount = 5;
    state.subComments.push_back(sub2);

    float h1 = CalculateSubCommentCardHeight(ctx, sub1, 480.0f);
    TEST_ASSERT(h1 >= 48.0f, "SubComment card height must be valid");

    float h2 = CalculateSubCommentCardHeight(ctx, sub2, 480.0f);
    TEST_ASSERT(h2 >= 48.0f, "Sub-of-sub comment card height must be valid");

    float maxScroll = CalculateExpandedMaxScroll(ctx, state);
    (void)maxScroll;

    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    DrawSubCommentsDrawer(ctx, state);
    renderer.EndDraw();

    ReleaseD2DRenderContext(ctx);
    renderer.Shutdown();
    fonts.Shutdown();
    return true;
}

// Test 9: the tray preset only changes panel opacity; the like colour is fixed
bool TestPerLevelAppearanceConfig() {
    using namespace spotcloud::render;

    static_assert(kTransparencyLevelCount == 4, "there must be four panel-opacity presets");
    static_assert(kPanelOpacityByLevel[0] == 1.000f, "preset I must be fully opaque");
    static_assert(kPanelOpacityByLevel[1] == 0.800f, "preset II must be 0.800");
    static_assert(kPanelOpacityByLevel[2] == 0.500f, "preset III must be 0.500");
    static_assert(kPanelOpacityByLevel[3] == 0.200f, "preset IIII must be 0.200");
    TEST_ASSERT(std::abs(kPanelBaseColor.r - 17.0f / 255.0f) < 0.0001f &&
                std::abs(kPanelBaseColor.g - 17.0f / 255.0f) < 0.0001f &&
                std::abs(kPanelBaseColor.b - 20.0f / 255.0f) < 0.0001f,
                "panel base colour must be (17, 17, 20)");
    TEST_ASSERT(std::abs(kLikeColor.r - 210.0f / 255.0f) < 0.0001f &&
                std::abs(kLikeColor.g - 60.0f / 255.0f) < 0.0001f &&
                std::abs(kLikeColor.b - 51.0f / 255.0f) < 0.0001f,
                "like colour must be (210, 60, 51)");

    D2DRenderer renderer;
    TEST_ASSERT(renderer.Initialize(kMaxRenderWidth, kMaxRenderHeight), "Renderer initialization failed");

    D2DRenderContext ctx;
    TEST_ASSERT(CreateD2DRenderContext(renderer.GetRenderTarget(), renderer.GetFontManager(), ctx),
                "CreateD2DRenderContext failed");

    RenderState state;
    state.windowWidth = 480;
    state.windowHeight = 158;
    spotcloud::netease::CommentItem item;
    item.userName = L"TestUser";
    item.content = L"一条用于渲染的测试评论";
    item.timeMs = 1712329020000; // 2024-04-05 21:37 local
    item.location = L"重庆";
    state.hotComments.push_back(item);
    state.allComments.push_back(item);

    auto solidColor = [](ID2D1SolidColorBrush* brush) {
        D2D1_COLOR_F color = {};
        if (brush) color = brush->GetColor();
        return color;
    };
    auto colorEquals = [](const D2D1_COLOR_F& a, const D2D1_COLOR_F& b) {
        return std::abs(a.r - b.r) < 0.002f && std::abs(a.g - b.g) < 0.002f &&
               std::abs(a.b - b.b) < 0.002f && std::abs(a.a - b.a) < 0.002f;
    };

    state.colorScheme = ColorScheme::Regular;
    for (int level = 0; level < kTransparencyLevelCount; ++level) {
        state.transparencyLevel = level;
        renderer.BeginDraw(state.windowWidth, state.windowHeight);
        RenderFullFrame(ctx, state);
        renderer.EndDraw();

        const D2D1_COLOR_F panel = solidColor(ctx.brushGlassBg);
        TEST_ASSERT(colorEquals(panel, PanelColorForLevel(kPanelBaseColor, level)),
                    "panel colour must use the base RGB at this preset's opacity");
        TEST_ASSERT(std::abs(panel.a - kPanelOpacityByLevel[level]) < 0.0005f,
                    "panel alpha must match the tray preset table");
        TEST_ASSERT(colorEquals(solidColor(ctx.brushLikeIcon), kLikeColor),
                    "regular like icon must be RGB(210,60,51)");
        TEST_ASSERT(colorEquals(solidColor(ctx.brushLikeCount), kLikeColor),
                    "regular like count must be RGB(210,60,51)");
        TEST_ASSERT(colorEquals(solidColor(ctx.brushTitleText), kRegularTitleColor),
                    "regular title must be white");
        TEST_ASSERT(colorEquals(solidColor(ctx.brushArtistAlbumText),
                                RegularArtistColorForLevel(level)),
                    "regular artist-album must lighten with transparency");
        TEST_ASSERT(colorEquals(solidColor(ctx.brushAccentText),
                                RegularMetaColorForLevel(level)),
                    "regular time/region must lighten with transparency");
        TEST_ASSERT(std::abs(solidColor(ctx.brushCommentBorder).a -
                             RegularCommentBorderAlphaForLevel(level)) < 0.0005f,
                    "regular comment border must brighten with transparency");
        TEST_ASSERT(colorEquals(solidColor(ctx.brushCommentCardBg),
                                RegularCommentCardColorForLevel(level)),
                    "regular comment card must darken with transparency");
        TEST_ASSERT(colorEquals(solidColor(ctx.brushUserName), kRegularUserNameColor),
                    "regular user name must be Orange400");
    }

    // Out-of-range level must fall back to the default preset, not read past the table.
    state.transparencyLevel = 99;
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    RenderFullFrame(ctx, state);
    renderer.EndDraw();
    TEST_ASSERT(colorEquals(solidColor(ctx.brushGlassBg),
                            PanelColorForLevel(kPanelBaseColor, kDefaultTransparencyLevel)),
                "invalid level must fall back to the default preset");

    // The colorful scheme follows the cover palette in RenderState.
    state.colorScheme = ColorScheme::Colorful;
    state.transparencyLevel = 1;
    state.titleColor = D2D1_COLOR_F{ 0.20f, 0.70f, 0.30f, 1.0f };
    state.accentColor = D2D1_COLOR_F{ 0.90f, 0.35f, 0.20f, 1.0f };
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    RenderFullFrame(ctx, state);
    renderer.EndDraw();
    TEST_ASSERT(colorEquals(solidColor(ctx.brushTitleText), state.titleColor),
                "title colour must follow the cover palette");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushArtistAlbumText), state.titleColor),
                "artist-album colour must share the title's primary colour");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushAccentText), state.accentColor),
                "accent text must follow the cover accent colour");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushUserName), state.accentColor),
                "colorful user name must follow the cover accent colour");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushLikeIcon), state.accentColor),
                "colorful like icon must use the cover accent");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushLikeCount), state.accentColor),
                "colorful like count must use the cover accent");

    // Colorful scheme: panel = colorD, comments stay white, title/accent keep colorA/colorB.
    state.colorScheme = ColorScheme::Colorful;
    state.panelColor = D2D1_COLOR_F{ 0.10f, 0.20f, 0.30f, 1.0f };
    state.commentColor = D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, 1.0f };
    state.transparencyLevel = 2;
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    RenderFullFrame(ctx, state);
    renderer.EndDraw();
    TEST_ASSERT(colorEquals(solidColor(ctx.brushGlassBg),
                            PanelColorForLevel(state.panelColor, 2)),
                "colorful scheme must use colorD for the panel");
    TEST_ASSERT(std::abs(solidColor(ctx.brushGlassBg).a - kPanelOpacityByLevel[2]) < 0.0005f,
                "colorful panel must keep the tray opacity");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushCommentText), state.commentColor),
                "colorful scheme must keep comment text white");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushTitleText), state.titleColor),
                "colorful scheme must keep colorA for the title");

    // Back to the regular scheme: fixed panel colour and white comment text.
    state.colorScheme = ColorScheme::Regular;
    state.panelColor = kPanelBaseColor;
    state.commentColor = D2D1_COLOR_F{ 1.0f, 1.0f, 1.0f, 1.0f };
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    RenderFullFrame(ctx, state);
    renderer.EndDraw();
    TEST_ASSERT(colorEquals(solidColor(ctx.brushGlassBg),
                            PanelColorForLevel(kPanelBaseColor, 2)),
                "regular scheme must restore the fixed panel colour");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushCommentText), state.commentColor),
                "regular scheme must restore white comment text");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushTitleText), kRegularTitleColor),
                "regular scheme must restore the white title");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushArtistAlbumText),
                            RegularArtistColorForLevel(state.transparencyLevel)),
                "regular scheme must restore the level-dependent artist-album colour");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushAccentText),
                            RegularMetaColorForLevel(state.transparencyLevel)),
                "regular scheme must restore the level-dependent time/region colour");
    TEST_ASSERT(colorEquals(solidColor(ctx.brushLikeIcon), kLikeColor),
                "regular scheme must restore RGB(210,60,51) likes");

    ReleaseD2DRenderContext(ctx);
    renderer.Shutdown();
    return true;
}

// Test 10: cover palette extraction picks the dominant hue and rejects grey art
bool TestAlbumPaletteExtraction() {
    using namespace spotcloud::render;

    const uint32_t width = 56;
    const uint32_t height = 56;
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4);
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const size_t i = (static_cast<size_t>(y) * width + x) * 4;
            const bool red = x < (width * 7 / 10);
            pixels[i + 0] = red ? 0 : 255;   // B
            pixels[i + 1] = 0;               // G
            pixels[i + 2] = red ? 255 : 0;   // R
            pixels[i + 3] = 255;             // A
        }
    }

    const AlbumPalette palette = ExtractAlbumPalette(pixels.data(), width, height);
    TEST_ASSERT(palette.valid, "a vivid cover must produce a palette");
    TEST_ASSERT(palette.primary.r > palette.primary.b, "primary must follow the dominant red");
    TEST_ASSERT(palette.accent.b > palette.accent.r, "accent must be the distant blue");

    std::vector<uint8_t> grey(pixels.size(), 128);
    for (size_t i = 3; i < grey.size(); i += 4) {
        grey[i] = 255;
    }
    const AlbumPalette greyPalette = ExtractAlbumPalette(grey.data(), width, height);
    TEST_ASSERT(!greyPalette.valid, "a grey cover must fall back instead of inventing a hue");
    return true;
}

bool TestMarqueeTextScrolling() {
    using namespace spotcloud::render;

    FontManager fonts;
    TEST_ASSERT(fonts.Initialize(), "FontManager must initialize");

    D2DRenderer renderer;
    TEST_ASSERT(renderer.Initialize(), "D2DRenderer must initialize");

    D2DRenderContext ctx;
    TEST_ASSERT(CreateD2DRenderContext(renderer.GetRenderTarget(), fonts, ctx), "Context must initialize");

    // 0. Test symmetrical header text container boundaries
    static_assert(kTextContainerLeftGap == (kPrevIconLeft - kTextContainerRight),
        "Right gap to Prev icon must equal left gap to album cover");
    static_assert(kTextContainerRight == 275.0f, "kTextContainerRight must be 275.0f");
    static_assert(kTextContainerWidth == 198.0f, "kTextContainerWidth must be 198.0f");
    TEST_ASSERT((kPrevIconLeft - kTextContainerRight) == (kTextContainerX - (kCoverX + kCoverSize)),
        "Text container gaps must be symmetrical");

    // 0b. Test expanded minimum height matches single-comment collapsed height
    static_assert(kExpandedHeightMin == kCollapsedOneCommentHeight,
        "Expanded panel minimum height must equal single-comment collapsed height");
    TEST_ASSERT(kExpandedHeightMin == kCollapsedOneCommentHeight,
        "Expanded panel minimum height must equal single-comment collapsed height");

    // 1. Test short text within bounds: should NOT request animation
    D2D1_RECT_F bounds = D2D1::RectF(0.0f, 0.0f, 200.0f, 22.0f);
    bool needsAnim = false;
    renderer.BeginDraw(480, 400);
    DrawMarqueeText(ctx, L"短标题", ctx.formatTitle, bounds, ctx.brushTitleText, 0.0, DWRITE_TEXT_ALIGNMENT_LEADING, &needsAnim);
    renderer.EndDraw();
    TEST_ASSERT(!needsAnim, "Short text fitting within bounds must not trigger marquee animation");

    // 1b. Test short artistAlbum text with trailing alignment format: must NOT trigger marquee animation
    needsAnim = false;
    renderer.BeginDraw(480, 400);
    DrawMarqueeText(ctx, L"周杰伦 - 范特西", ctx.formatArtistAlbum, bounds, ctx.brushArtistAlbumText, 0.0, DWRITE_TEXT_ALIGNMENT_TRAILING, &needsAnim, 5.0f);
    renderer.EndDraw();
    TEST_ASSERT(!needsAnim, "Short artist-album with trailing alignment must not trigger marquee animation");

    // 2. Test long text exceeding bounds: MUST request animation
    needsAnim = false;
    renderer.BeginDraw(480, 400);
    std::wstring longTitle = L"这是一个非常非常非常非常非常非常长的歌曲标题，超出了显示区域";
    DrawMarqueeText(ctx, longTitle, ctx.formatTitle, bounds, ctx.brushTitleText, 0.0, DWRITE_TEXT_ALIGNMENT_LEADING, &needsAnim);
    renderer.EndDraw();
    TEST_ASSERT(needsAnim, "Long text exceeding bounds must trigger marquee animation");

    // 2b. Test long artistAlbum text with trailing alignment format: MUST request animation
    needsAnim = false;
    renderer.BeginDraw(480, 400);
    std::wstring longArtist = L"超长歌手名字集合 - 超长专辑全名记录典藏版，超出了显示区域的边界";
    DrawMarqueeText(ctx, longArtist, ctx.formatArtistAlbum, bounds, ctx.brushArtistAlbumText, 0.0, DWRITE_TEXT_ALIGNMENT_TRAILING, &needsAnim);
    renderer.EndDraw();
    TEST_ASSERT(needsAnim, "Long artist-album with trailing alignment must trigger marquee animation");

    // 3. Test TopHeader rendering with normal (non-overflowing) track: hasMarqueeText must be false
    RenderState normalState;
    normalState.windowWidth = 480;
    normalState.windowHeight = 400;
    normalState.track.title = L"晴天";
    normalState.track.artist = L"周杰伦";
    normalState.track.album = L"叶惠美";
    normalState.hasMarqueeText = false;
    renderer.BeginDraw(normalState.windowWidth, normalState.windowHeight);
    DrawTopHeader(ctx, normalState);
    renderer.EndDraw();
    TEST_ASSERT(!normalState.hasMarqueeText, "TopHeader with short track must not trigger marquee");

    // 3b. Test TopHeader rendering with long title and artistAlbum at time 0.0 and time 3.5
    RenderState state;
    state.windowWidth = 480;
    state.windowHeight = 400;
    state.track.title = L"超长播放曲目名称 - 特别纪念豪华重制版 (Live at Wembley Stadium)";
    state.track.artist = L"超长歌手名字集合与合作音乐家团队";
    state.track.album = L"超长专辑全名记录典藏版";
    state.marqueeTimeSec = 0.0;
    state.hasMarqueeText = false;

    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    DrawTopHeader(ctx, state);
    renderer.EndDraw();
    TEST_ASSERT(state.hasMarqueeText, "TopHeader with overflowing text must set hasMarqueeText");

    // Render again with advanced time to verify scrolling frames render without crash or leaks
    state.marqueeTimeSec = 3.5;
    state.hasMarqueeText = false;
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    DrawTopHeader(ctx, state);
    renderer.EndDraw();
    TEST_ASSERT(state.hasMarqueeText, "TopHeader animated frame must continue reporting hasMarqueeText");

    // 4. Test CandidateModal candidate row with long title and artist
    state.isExpanded = true;
    state.isCandidateModalOpen = true;
    spotcloud::netease::CandidateSong cand;
    cand.id = 12345;
    cand.name = L"这是一个超长的候选歌曲名字 (Remix Extended Version 2026)";
    cand.artists = L"非常长的歌手名字与合作歌手团队名称";
    cand.album = L"候选歌曲的超长专辑名字全称";
    cand.durationMs = 240000;
    state.candidates.push_back(cand);

    state.marqueeTimeSec = 2.0;
    state.hasMarqueeText = false;
    renderer.BeginDraw(state.windowWidth, state.windowHeight);
    DrawCandidateModal(ctx, state);
    renderer.EndDraw();
    TEST_ASSERT(state.hasMarqueeText, "CandidateModal with overflowing candidate name must trigger marquee");

    ReleaseD2DRenderContext(ctx);
    renderer.Shutdown();
    fonts.Shutdown();
    return true;
}

bool TestVisibleCommentHitGeometry() {
    using namespace spotcloud::render;

    FontManager fonts;
    TEST_ASSERT(fonts.Initialize(), "FontManager must initialize");

    D2DRenderer renderer;
    TEST_ASSERT(renderer.Initialize(kMaxRenderWidth, kMaxRenderHeight), "D2DRenderer must initialize");

    D2DRenderContext ctx;
    TEST_ASSERT(CreateD2DRenderContext(renderer.GetRenderTarget(), fonts, ctx), "CreateD2DRenderContext must succeed");

    RenderState state;
    state.isExpanded = true;
    state.windowWidth = 480;
    state.windowHeight = 240;

    for (int i = 0; i < 5; ++i) {
        spotcloud::netease::CommentItem c;
        c.commentId = 5000 + i;
        c.userName = L"HitTestUser_" + std::to_wstring(i);
        c.content = L"短评几何测试 #" + std::to_wstring(i);
        c.likedCount = 10 + i;
        state.hotComments.push_back(c);
    }

    const float viewportTop = kExpandedListTop;
    const float viewportBottom = static_cast<float>(state.windowHeight - kResizeHandleHeight);

    const auto visible0 = CollectVisibleExpandedCards(ctx, state);
    TEST_ASSERT(!visible0.empty(), "Visible expanded cards must not be empty");
    TEST_ASSERT(visible0.size() < state.hotComments.size(), "240px viewport must clip off-screen cards");

    for (size_t k = 0; k < visible0.size(); ++k) {
        const auto& card = visible0[k];
        TEST_ASSERT(card.yTop + card.height >= viewportTop, "Card must intersect viewport top");
        TEST_ASSERT(card.yTop <= viewportBottom, "Card must start at or above viewport bottom");
        TEST_ASSERT(card.hitRect.left < card.hitRect.right && card.hitRect.top < card.hitRect.bottom,
                    "Visible card hitRect must be non-empty");
        TEST_ASSERT(card.hitRect.top >= static_cast<LONG>(viewportTop) &&
                    card.hitRect.bottom <= static_cast<LONG>(viewportBottom),
                    "Visible card hitRect must be clipped to viewport");
        if (k > 0) {
            TEST_ASSERT(card.yTop > visible0[k - 1].yTop, "Visible card yTop must be strictly monotonic");
        }
    }

    // Scroll down past the first card
    const float firstCardH = CalculateExpandedCardHeight(ctx, state.hotComments[0], 480.0f);
    const float scrollBy = firstCardH + kCommentCardGap + 4.0f;
    state.scrollOffsetHot = scrollBy;

    const auto visibleScrolled = CollectVisibleExpandedCards(ctx, state);
    TEST_ASSERT(!visibleScrolled.empty(), "Scrolled visible cards must not be empty");
    TEST_ASSERT(visibleScrolled.front().index > 0, "Scrolling past first card must omit index 0");
    TEST_ASSERT(visibleScrolled.front().index == 1, "Index 1 should now be the first visible card");
    TEST_ASSERT(visible0.size() > 1 && visible0[1].index == 1, "Baseline must contain index 1");
    TEST_ASSERT(std::abs((visible0[1].yTop - scrollBy) - visibleScrolled.front().yTop) < 0.01f,
                "Subsequent yTop must shift upward by scrollOffsetHot");

    // Boundary touch: scrolling by exact firstCardH puts card 0 bottom right on viewportTop
    state.scrollOffsetHot = firstCardH;
    const auto visibleBoundary = CollectVisibleExpandedCards(ctx, state);
    TEST_ASSERT(!visibleBoundary.empty() && visibleBoundary.front().index == 1,
                "Card whose bottom touches viewportTop exactly must be omitted");
    for (const auto& card : visibleBoundary) {
        TEST_ASSERT(card.hitRect.top < card.hitRect.bottom,
                    "Boundary-scrolled visible card hitRect must remain non-empty");
    }

    // Sub-comment drawer hit geometry
    state.isSubCommentsOpen = true;
    state.windowHeight = 320;
    spotcloud::netease::CommentItem parent;
    parent.commentId = 9000;
    parent.userName = L"ParentUser";
    parent.content = L"父评论内容";
    state.activeParentComment = parent;

    for (int i = 0; i < 3; ++i) {
        spotcloud::netease::CommentItem sc;
        sc.commentId = 9100 + i;
        sc.userName = L"SubUser_" + std::to_wstring(i);
        sc.content = L"楼层回复 #" + std::to_wstring(i);
        sc.likedCount = i + 1;
        state.subComments.push_back(sc);
    }

    const float subListTop = kExpandedListTop + CalculatePinnedParentCardHeight(ctx, *state.activeParentComment, 480.0f) + 8.0f;
    const float subViewportBottom = static_cast<float>(state.windowHeight) - kPaddingBottomExpanded;
    const auto visibleSub = CollectVisibleSubCommentCards(ctx, state);
    TEST_ASSERT(visibleSub.size() >= 2, "At 320px height at least 2 sub-comments must be visible");
    for (size_t k = 0; k < visibleSub.size(); ++k) {
        const auto& scCard = visibleSub[k];
        TEST_ASSERT(scCard.yTop >= subListTop, "Sub-comment card must be below pinned parent card");
        TEST_ASSERT(scCard.yTop <= subViewportBottom, "Sub-comment card must start within viewport");
        TEST_ASSERT(scCard.hitRect.left < scCard.hitRect.right && scCard.hitRect.top < scCard.hitRect.bottom,
                    "Sub-comment hitRect must be non-empty");
        TEST_ASSERT(scCard.hitRect.top >= static_cast<LONG>(subListTop) &&
                    scCard.hitRect.bottom <= static_cast<LONG>(subViewportBottom),
                    "Sub-comment hitRect must be clipped to sub-comment viewport");
        if (k > 0) {
            TEST_ASSERT(scCard.yTop > visibleSub[k - 1].yTop, "Sub-comment yTop must be strictly monotonic");
        }
    }

    ReleaseD2DRenderContext(ctx);
    renderer.Shutdown();
    fonts.Shutdown();
    return true;
}

int main() {
    ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    std::cout << "======================================================" << std::endl;
    std::cout << " SpotCloud Native - Milestone M5 Render & Mem Tests   " << std::endl;
    std::cout << "======================================================" << std::endl;

    RUN_TEST(TestSafeDIBSectionRAIILeaking);
    RUN_TEST(TestD2DSoftwareDCRenderPerformance);
    RUN_TEST(TestWorkingSetMemoryFootprint);
    RUN_TEST(TestAdaptiveCarouselTimingFormula);
    RUN_TEST(TestEasingInterpolationCalculations);
    RUN_TEST(TestImageCacheLRUAndPurge);
    RUN_TEST(TestDynamicCollapsedHeightAndParagraphAlignment);
    RUN_TEST(TestSubCommentsDrawerRendering);
    RUN_TEST(TestPerLevelAppearanceConfig);
    RUN_TEST(TestAlbumPaletteExtraction);
    RUN_TEST(TestMarqueeTextScrolling);
    RUN_TEST(TestVisibleCommentHitGeometry);

    std::cout << "\n------------------------------------------------------" << std::endl;
    std::cout << "Test Summary: " << g_testsPassed << "/" << g_testsRun << " Passed, "
              << g_testsFailed << " Failed." << std::endl;
    std::cout << "======================================================" << std::endl;

    ::CoUninitialize();
    return (g_testsFailed == 0) ? 0 : 1;
}





