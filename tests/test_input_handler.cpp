#include <iostream>
#include <optional>
#include <string>
#include <vector>
#include <windows.h>

#include "app/app_state.h"
#include "app/async_tasks.h"
#include "app/input_handler.h"
#include "render/ui_components.h"
#include "render/ui_geometry.h"
#include "smtc/smtc_controller.h"
#include "window/window.h"

namespace {

int g_testsRun = 0;
int g_testsPassed = 0;
int g_testsFailed = 0;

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

spotcloud::netease::CommentItem MakeComment(int64_t id, const std::wstring& user, const std::wstring& content) {
    spotcloud::netease::CommentItem item;
    item.commentId = id;
    item.userName = user;
    item.content = content;
    return item;
}

struct TestHarness {
    spotcloud::app::AppState state;
    spotcloud::window::NativeWindow window;
    spotcloud::render::D2DRenderContext renderCtx;
    spotcloud::smtc::SmtcController smtcController;
    spotcloud::app::AsyncTaskDispatcher asyncTasks;

    int renderCount = 0;
    int updateLayoutCount = 0;
    int syncHeightCount = 0;
    int nextCount = 0;
    int prevCount = 0;
    int restartDwellCount = 0;
    int stopDwellCount = 0;
    int markMarqueeCount = 0;
    int scheduleTimerCount = 0;
    int cancelTimerCount = 0;
    bool timerArmed = false;

    spotcloud::app::InputHandler handler;

    TestHarness()
        : handler(spotcloud::app::InputHandler::Host{
              state,
              window,
              renderCtx,
              smtcController,
              asyncTasks,
              [this]() { ++renderCount; },
              [this]() { ++updateLayoutCount; },
              [this]() { ++syncHeightCount; },
              [this]() { ++nextCount; },
              [this]() { ++prevCount; },
              [this]() { ++restartDwellCount; },
              [this]() { ++stopDwellCount; },
              [this]() { ++markMarqueeCount; },
              [this]() { ++scheduleTimerCount; timerArmed = true; },
              [this]() { ++cancelTimerCount; timerArmed = false; }
          }) {
        state.render.windowWidth = spotcloud::render::kWindowWidth;
        state.render.windowHeight = spotcloud::render::kCollapsedOneCommentHeight;
        state.render.isExpanded = false;
        state.render.viewMode = spotcloud::window::ViewMode::CollapsedCapsule;
        window.SetExpanded(false);
        asyncTasks.Cancel();
    }
};

bool TestCollapsedDoubleClickOpensActiveHotComment() {
    TestHarness h;
    h.state.render.hotComments = {
        MakeComment(101, L"Alice", L"First hot comment"),
        MakeComment(202, L"Bob", L"Second hot comment"),
    };
    h.state.render.allComments = {
        MakeComment(303, L"Carol", L"Latest comment"),
    };
    h.state.render.activeCommentIndex = 1;

    const bool handled = h.handler.HandleDoubleClick(POINT{ 120, 100 });
    TEST_ASSERT(handled, "Double-click on collapsed comment area should return true");
    TEST_ASSERT(h.state.render.isExpanded, "Panel must be expanded");
    TEST_ASSERT(h.window.IsExpanded(), "NativeWindow must be marked expanded");
    TEST_ASSERT(h.state.render.isSubCommentsOpen, "Sub-comments drawer must be open");
    TEST_ASSERT(h.state.render.viewMode == spotcloud::window::ViewMode::SubCommentsDrawer,
                "RenderState viewMode must be SubCommentsDrawer");
    TEST_ASSERT(h.window.GetViewMode() == spotcloud::window::ViewMode::SubCommentsDrawer,
                "NativeWindow viewMode must be SubCommentsDrawer");
    TEST_ASSERT(h.state.render.activeParentComment.has_value(),
                "activeParentComment must be populated");
    TEST_ASSERT(h.state.render.activeParentComment->commentId == 202,
                "activeParentComment must match active hot comment index 1");
    TEST_ASSERT(h.state.render.loadingSubComments, "loadingSubComments must be true");
    TEST_ASSERT(h.stopDwellCount == 1, "stopCarouselDwell must be called once");
    TEST_ASSERT(h.syncHeightCount == 1, "syncWindowHeight must be called once");
    TEST_ASSERT(h.renderCount == 1, "renderAndPresent must be called once");
    return true;
}

bool TestCollapsedDoubleClickFallsBackToAllComments() {
    TestHarness h;
    h.state.render.hotComments.clear();
    h.state.render.allComments = {
        MakeComment(303, L"Carol", L"Latest comment 0"),
        MakeComment(404, L"Dave", L"Latest comment 1"),
    };
    h.state.render.activeCommentIndex = 2; // wraps modulo 2 -> index 0

    const bool handled = h.handler.HandleDoubleClick(POINT{ 320, 100 });
    TEST_ASSERT(handled, "Double-click should succeed using allComments fallback");
    TEST_ASSERT(h.state.render.isSubCommentsOpen, "Sub-comments drawer must open");
    TEST_ASSERT(h.state.render.activeParentComment.has_value(),
                "activeParentComment must be populated");
    TEST_ASSERT(h.state.render.activeParentComment->commentId == 303,
                "Wrapped index 2 mod 2 must select allComments[0]");
    return true;
}

bool TestCollapsedDoubleClickNoOpsWhenLoadingEmptyModalOrOutsideArea() {
    // 1. Loading state
    {
        TestHarness h;
        h.state.render.hotComments = { MakeComment(101, L"Alice", L"Comment") };
        h.state.render.isLoading = true;
        TEST_ASSERT(!h.handler.HandleDoubleClick(POINT{ 120, 100 }),
                    "Double-click while loading must return false");
        TEST_ASSERT(!h.state.render.isExpanded, "Loading double-click must not expand");
        TEST_ASSERT(!h.state.render.isSubCommentsOpen, "Loading double-click must not open sub-comments");
    }

    // 2. Both hotComments and allComments empty
    {
        TestHarness h;
        TEST_ASSERT(!h.handler.HandleDoubleClick(POINT{ 120, 100 }),
                    "Double-click with empty comment lists must return false");
        TEST_ASSERT(!h.state.render.isExpanded, "Empty double-click must not expand");
        TEST_ASSERT(!h.state.render.isSubCommentsOpen, "Empty double-click must not open sub-comments");
    }

    // 3. Candidate modal open
    {
        TestHarness h;
        h.state.render.hotComments = { MakeComment(101, L"Alice", L"Comment") };
        h.state.render.isCandidateModalOpen = true;
        TEST_ASSERT(!h.handler.HandleDoubleClick(POINT{ 120, 100 }),
                    "Double-click while candidate modal is open must return false");
        TEST_ASSERT(!h.state.render.isSubCommentsOpen, "Modal open must block sub-comments entry");
    }

    // 4. Header / outer margin outside comment display area
    {
        TestHarness h;
        h.state.render.hotComments = { MakeComment(101, L"Alice", L"Comment") };
        TEST_ASSERT(!h.handler.HandleDoubleClick(POINT{ 120, 50 }),
                    "Double-click in header area (y < 65, not title/cover) must return false");
        TEST_ASSERT(!h.handler.HandleDoubleClick(POINT{ 3, 100 }),
                    "Double-click in left padding (x < 7) must return false");
        TEST_ASSERT(!h.state.render.isExpanded, "Outside-area double-click must not expand");
    }

    return true;
}

bool TestDeferredSingleClickAndDoubleClickCancel() {
    // 1. Single-click left half defers prevComment until FlushPendingCapsuleClick
    {
        TestHarness h;
        h.state.render.hotComments = {
            MakeComment(101, L"Alice", L"First"),
            MakeComment(202, L"Bob", L"Second"),
        };

        h.handler.HandleLeftButtonDown(POINT{ 120, 100 });
        TEST_ASSERT(h.scheduleTimerCount == 1 && h.timerArmed,
                    "Collapsed left click must schedule pending click timer");
        TEST_ASSERT(h.prevCount == 0 && h.nextCount == 0,
                    "Collapsed click must not immediately step comments");

        h.handler.FlushPendingCapsuleClick();
        TEST_ASSERT(h.prevCount == 1 && h.nextCount == 0,
                    "FlushPendingCapsuleClick after left click must invoke prevComment once");
    }

    // 2. Single-click right half followed by double-click cancels pending nextComment
    {
        TestHarness h;
        h.state.render.hotComments = {
            MakeComment(101, L"Alice", L"First"),
            MakeComment(202, L"Bob", L"Second"),
        };
        h.state.render.activeCommentIndex = 0;

        h.handler.HandleLeftButtonDown(POINT{ 320, 100 });
        TEST_ASSERT(h.timerArmed, "First click arms capsule timer");
        TEST_ASSERT(h.nextCount == 0, "First click must not step before double-click window");

        const bool handled = h.handler.HandleDoubleClick(POINT{ 320, 100 });
        TEST_ASSERT(handled, "Double-click must succeed");
        TEST_ASSERT(!h.timerArmed && h.cancelTimerCount >= 1,
                    "Double-click must cancel pending capsule click timer");
        TEST_ASSERT(h.state.render.activeParentComment.has_value() &&
                    h.state.render.activeParentComment->commentId == 101,
                    "Sub-comments must open for original comment 101 without stepping");

        h.handler.FlushPendingCapsuleClick();
        TEST_ASSERT(h.nextCount == 0 && h.prevCount == 0,
                    "Flushing after double-click cancellation must be a no-op");
    }

    return true;
}

bool TestHeaderButtonAndCollapseCancelAndCleanup() {
    // 1. Clicking expand button cancels pending capsule click timer
    {
        TestHarness h;
        h.state.render.hotComments = { MakeComment(101, L"Alice", L"First") };

        h.handler.HandleLeftButtonDown(POINT{ 320, 100 });
        TEST_ASSERT(h.timerArmed, "Capsule click arms timer");

        const POINT expandPt = {
            (spotcloud::render::kRectExpandCollapseBtn.left + spotcloud::render::kRectExpandCollapseBtn.right) / 2,
            (spotcloud::render::kRectExpandCollapseBtn.top + spotcloud::render::kRectExpandCollapseBtn.bottom) / 2
        };
        h.handler.HandleLeftButtonDown(expandPt);
        TEST_ASSERT(!h.timerArmed, "Clicking expand button must cancel pending capsule click timer");
        h.handler.FlushPendingCapsuleClick();
        TEST_ASSERT(h.nextCount == 0 && h.prevCount == 0,
                    "Pending click must not fire after expand button click");
    }

    // 2. Collapsing from SubCommentsDrawer resets isSubCommentsOpen cleanly
    {
        TestHarness h;
        h.state.render.hotComments = { MakeComment(101, L"Alice", L"First") };

        TEST_ASSERT(h.handler.HandleDoubleClick(POINT{ 120, 100 }),
                    "Enter SubCommentsDrawer from collapsed mode");
        TEST_ASSERT(h.state.render.isExpanded && h.state.render.isSubCommentsOpen,
                    "Must be in SubCommentsDrawer");

        const POINT collapsePt = {
            (spotcloud::render::kRectExpandCollapseBtn.left + spotcloud::render::kRectExpandCollapseBtn.right) / 2,
            (spotcloud::render::kRectExpandCollapseBtn.top + spotcloud::render::kRectExpandCollapseBtn.bottom) / 2
        };
        h.handler.HandleLeftButtonDown(collapsePt);
        TEST_ASSERT(!h.state.render.isExpanded, "Panel must collapse");
        TEST_ASSERT(!h.window.IsExpanded(), "Window must collapse");
        TEST_ASSERT(!h.state.render.isSubCommentsOpen,
                    "Collapsing from SubCommentsDrawer must clear isSubCommentsOpen");
        TEST_ASSERT(h.state.render.viewMode == spotcloud::window::ViewMode::CollapsedCapsule,
                    "ViewMode must return to CollapsedCapsule");
    }

    return true;
}

} // namespace

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << " SpotCloud Native - InputHandler Tests  " << std::endl;
    std::cout << "========================================" << std::endl;

    RUN_TEST(TestCollapsedDoubleClickOpensActiveHotComment);
    RUN_TEST(TestCollapsedDoubleClickFallsBackToAllComments);
    RUN_TEST(TestCollapsedDoubleClickNoOpsWhenLoadingEmptyModalOrOutsideArea);
    RUN_TEST(TestDeferredSingleClickAndDoubleClickCancel);
    RUN_TEST(TestHeaderButtonAndCollapseCancelAndCleanup);

    std::cout << "========================================" << std::endl;
    std::cout << " Results: " << g_testsPassed << "/" << g_testsRun << " passed";
    if (g_testsFailed > 0) {
        std::cout << " (" << g_testsFailed << " failed)";
    }
    std::cout << std::endl;
    std::cout << "========================================" << std::endl;

    return (g_testsFailed == 0) ? 0 : 1;
}
