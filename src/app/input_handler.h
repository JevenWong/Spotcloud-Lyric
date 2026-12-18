#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <functional>

#include "app/app_state.h"
#include "app/async_tasks.h"
#include "render/ui_components.h"
#include "smtc/smtc_controller.h"
#include "window/window.h"

namespace spotcloud::app {

// Clears sub-comments drawer state and pagination cursors when switching songs,
// reloading comments, or switching candidate tracks.
void ResetSubCommentsState(spotcloud::render::RenderState& renderState);

// Routes pointer, wheel, hover, and link-open interactions from NativeWindow to AppState,
// SMTC controls, async fetches, and host controller actions.
class InputHandler {
public:
    struct Host {
        AppState& state;
        spotcloud::window::NativeWindow& window;
        const spotcloud::render::D2DRenderContext& renderCtx;
        spotcloud::smtc::SmtcController& smtcController;
        const AsyncTaskDispatcher& asyncTasks;

        std::function<void()> renderAndPresent;
        std::function<void()> updateLayoutGeometry;
        std::function<void()> syncWindowHeight;
        std::function<void()> nextComment;
        std::function<void()> prevComment;
        std::function<void()> restartCarouselDwell;
        std::function<void()> stopCarouselDwell;
        std::function<void()> markMarqueeStart;
        std::function<void()> scheduleCapsuleClickTimer;
        std::function<void()> cancelCapsuleClickTimer;
    };

    struct HoverKey {
        uint32_t headerMask = 0;
        int bodyKind = 0;   // 0 = none, 1 = card, 2 = subCard, 3 = backBtn, 4 = candRow, 5 = candClose
        int bodyIndex = -1;
        bool operator==(const HoverKey& other) const noexcept = default;
    };

    explicit InputHandler(Host host);

    // Converts a physical-pixel client point to DIP client space (hit-test / hover geometry is DIP)
    [[nodiscard]] POINT ClientPointToDip(POINT ptPhysical) const;

    void HandleLeftButtonDown(POINT pt);
    bool HandleDoubleClick(POINT pt);
    void FlushPendingCapsuleClick();
    void CancelPendingCapsuleClick();
    void HandleMouseWheel(short delta);
    void HandleMouseMove(POINT pt);
    void OpenNetEaseSongUrl() const;
    [[nodiscard]] HoverKey ComputeHoverKey(POINT pt) const;

private:
    enum class PendingCapsuleClick {
        None,
        Prev,
        Next
    };

    void OpenSubComments(const spotcloud::netease::CommentItem& comment);

    Host m_host;
    PendingCapsuleClick m_pendingCapsuleClick = PendingCapsuleClick::None;
};

} // namespace spotcloud::app
