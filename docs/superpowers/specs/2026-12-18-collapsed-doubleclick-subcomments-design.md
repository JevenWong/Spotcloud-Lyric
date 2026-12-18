# Collapsed Capsule Double-Click to Sub-Comments Design

## Intent
Allow users to double-click the comment display area in the collapsed capsule (`!isExpanded && pt.y >= 65`) to expand the panel and jump directly into that comment's sub-comments (floor) drawer, without having to expand the panel and locate the comment first.

## Goals, Non-Goals, Anti-Goals
- **Goals:**
  - Double-clicking the collapsed comment display area opens the sub-comments drawer for the currently visible comment (the active item in `hotComments`, or `allComments` when `hotComments` is empty).
  - Keep single-click left/right half comment navigation working cleanly without flicker, wrong-comment entry, or mid-click window height jumps.
  - Keep window expanded state, resize handle hit-testing, carousel dwell timer, and collapse/back buttons consistent when entering `SubCommentsDrawer` directly from collapsed mode.
- **Non-Goals:**
  - No changes to expanded-mode single-click behavior, tray Tips text, or keyboard/hotkey bindings.
  - Clicking "返回主评论" in the sub-comments drawer continues to return to the expanded main comments view (`ExpandedCard`), matching its label (our call; adjustable if preferred).
- **Anti-Goals:**
  - Double-clicking when `isCandidateModalOpen`, `isLoading`, or when both `hotComments` and `allComments` are empty must be a safe no-op (must not expand an empty drawer).

## Approaches Considered
1. **Approach A — Deferred single-click with Win32 one-shot timer (Selected):**
   - On first `WM_LBUTTONDOWN` in the collapsed comment area, record the click direction (`Prev` / `Next`) and start a one-shot timer (`GetDoubleClickTime()` ms, or cancelled immediately on `WM_LBUTTONDBLCLK`).
   - If the timer expires without a double-click, execute `PrevComment()` / `NextComment()`. If `WM_LBUTTONDBLCLK` arrives first, cancel the pending click timer and open sub-comments for the untouched active comment.
   - *Trade-off:* Zero visual flicker, no height jump between click 1 and click 2, and always opens the exact comment the user saw; adds `GetDoubleClickTime()` latency to single-click comment stepping.
2. **Approach B — Immediate single-click switch + rollback on double-click:**
   - Switch immediately on click 1 while stashing the previous comment, and restore on double-click.
   - *Trade-off:* Zero single-click latency, but causes visible flash and can shrink a tall multi-line capsule before click 2 arrives, causing click 2 near the bottom to miss the window.

## Design Summary
1. **Window ViewMode alignment (`src/window/window.cpp`):**
   - In `NativeWindow::SetViewMode`, set `m_layout.isExpanded = (mode != ViewMode::CollapsedCapsule);` so `SubCommentsDrawer` is consistently recognized as an expanded mode.
   - In `EvaluateNcHitTest`, update `isExpandedMode` to include `layout.viewMode == ViewMode::SubCommentsDrawer` (matching its existing comment).
2. **Shared sub-comments opener & double-click handling (`src/app/input_handler.h`, `src/app/input_handler.cpp`):**
   - Extract a shared helper `OpenSubComments(const spotcloud::netease::CommentItem& comment)` used by both expanded-card clicks and collapsed-capsule double-clicks. If `!render.isExpanded`, it expands the window/state, stops the carousel dwell timer, and syncs the window height before opening `SubCommentsDrawer` and fetching sub-comments.
   - In `HandleDoubleClick`, when `!render.isExpanded && pt.y >= 65` (and not loading / list non-empty), cancel any pending capsule click timer and call `OpenSubComments` with the currently displayed comment.
   - In `HandleLeftButtonDown` (collapsed area `pt.y >= 65`), when not loading and list non-empty, schedule the deferred `Prev` / `Next` action via the host timer callbacks instead of stepping immediately.
   - When collapsing via `kRectExpandCollapseBtn` while `isSubCommentsOpen` is true, clear `isSubCommentsOpen` (or keep view state consistent) so re-expanding behaves cleanly.
3. **One-shot click timer wiring (`src/app/app_controller.h`, `src/app/app_controller.cpp`):**
   - Add a dedicated one-shot Win32 timer (`kCapsuleClickTimerId = 1005`, delay `::GetDoubleClickTime()`) and cancel it on double-click, track switch (`OnSmtcUpdate`), or `Exit()`.

## What's Left to the Builder
- Add/update unit tests covering `SetViewMode(SubCommentsDrawer)` and `EvaluateNcHitTest` in `tests/test_window.cpp`, plus verify build and test suite pass.
