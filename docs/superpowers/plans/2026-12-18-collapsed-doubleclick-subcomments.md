# Collapsed Capsule Double-Click to Sub-Comments Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Allow double-clicking the collapsed capsule's comment display area to expand the panel and open that comment's sub-comments drawer directly, while preventing the first click from prematurely switching comments.

**Architecture:** Align `NativeWindow::SetViewMode` and `EvaluateNcHitTest` so `SubCommentsDrawer` is treated consistently as an expanded mode. Extract a shared `OpenSubComments` helper in `InputHandler` used by both expanded-card clicks and collapsed-capsule double-clicks, and defer collapsed single-click Prev/Next navigation with a one-shot Win32 timer (`GetDoubleClickTime()`) wired through `AppController`.

**Tech Stack:** C++20, Win32 API (`WM_LBUTTONDOWN`, `WM_LBUTTONDBLCLK`, `SetTimer`/`KillTimer`, `GetDoubleClickTime`), Direct2D/DirectWrite, CMake + CTest.

**Spec:** [2026-12-18-collapsed-doubleclick-subcomments-design.md](../specs/2026-12-18-collapsed-doubleclick-subcomments-design.md)

## Global Constraints

- C++20 with MSVC `/W4 /permissive- /utf-8`, `UNICODE`, `_UNICODE`, `WIN32_LEAN_AND_MEAN`, `NOMINMAX`.
- Double-clicking when `isCandidateModalOpen`, `isLoading`, or when both `hotComments` and `allComments` are empty must be a safe no-op.
- Active comment selection in collapsed mode must match `DrawCapsuleBar`: `hotComments` if non-empty, otherwise `allComments`, indexed by `activeCommentIndex % list.size()`.
- Clicking "返回主评论" in `SubCommentsDrawer` continues to return to `ExpandedCard`.
- All existing CTest targets must continue to pass without regressions.

## Review Focus

- Double-clicking collapsed comment area while `isLoading == true` or both comment lists are empty -> returns `false`, stays collapsed, `isSubCommentsOpen == false`.
- Single-click followed by double-click on collapsed comment area -> pending single-click is cancelled before flushing, so `OpenSubComments` opens the original `activeCommentIndex`.
- Clicking a top-header button (e.g. expand/collapse or candidate switch) or switching tracks while a collapsed single-click timer is pending -> pending click is cancelled so no stale `PrevComment`/`NextComment` fires.
- Double-clicking collapsed comment area when `hotComments` is empty and `allComments` is populated -> opens sub-comments for `allComments[activeCommentIndex % allComments.size()]`.
- Clicking collapse (`kRectExpandCollapseBtn`) while in `SubCommentsDrawer` -> collapses to `CollapsedCapsule` and clears `isSubCommentsOpen` so re-expanding opens `ExpandedCard`.

---

### Task 1: Align `SubCommentsDrawer` Expanded State in `NativeWindow`

**Files:**
- Modify: `src/window/window.cpp:61-65,315-321`
- Test: `tests/test_window.cpp`

**Interfaces:**
- Produces: `NativeWindow::SetViewMode(ViewMode mode)` sets `m_layout.isExpanded = (mode != ViewMode::CollapsedCapsule)`; `EvaluateNcHitTest` treats `ViewMode::SubCommentsDrawer` as expanded mode for `HTBOTTOM`.

- [ ] **Step 1: Write the failing test in `tests/test_window.cpp`**

Add `TestSubCommentsDrawerExpandedState()` in `tests/test_window.cpp` (and register it with `RUN_TEST(TestSubCommentsDrawerExpandedState)` in `main`):

```cpp
bool TestSubCommentsDrawerExpandedState() {
    using namespace spotcloud::window;

    auto layout = WindowHitTestLayout::CreateDefaultLayout(480, 400, false);
    layout.viewMode = ViewMode::SubCommentsDrawer;
    layout.isExpanded = false;
    POINT ptBottomHandle = { 240, 395 };
    TEST_ASSERT(EvaluateNcHitTest(ptBottomHandle, layout) == HTBOTTOM,
                "Bottom resize handle must be HTBOTTOM in SubCommentsDrawer viewMode");

    NativeWindow window;
    NativeWindow::WindowConfig config;
    config.className = L"SpotCloudTestWindow_SubCommentsViewMode";
    TEST_ASSERT(window.Create(config), "NativeWindow creation failed");

    window.SetViewMode(ViewMode::SubCommentsDrawer);
    TEST_ASSERT(window.IsExpanded(), "SetViewMode(SubCommentsDrawer) must keep IsExpanded() true");

    window.SetViewMode(ViewMode::CollapsedCapsule);
    TEST_ASSERT(!window.IsExpanded(), "SetViewMode(CollapsedCapsule) must set IsExpanded() false");

    window.Destroy();
    return true;
}
```

- [ ] **Step 2: Run `test_window` to verify it fails**

Build & run:
```powershell
cmake --build build --config Debug --target test_window
.\build\Debug\test_window.exe
```
Expected: FAIL on `Bottom resize handle must be HTBOTTOM in SubCommentsDrawer viewMode` and `SetViewMode(SubCommentsDrawer) must keep IsExpanded() true`.

- [ ] **Step 3: Update `EvaluateNcHitTest` and `NativeWindow::SetViewMode` in `src/window/window.cpp`**

- In `EvaluateNcHitTest` (`src/window/window.cpp:62`), treat `layout.viewMode == ViewMode::ExpandedCard || layout.viewMode == ViewMode::SubCommentsDrawer` as expanded.
- In `NativeWindow::SetViewMode` (`src/window/window.cpp:317`), set `m_layout.isExpanded = (mode != ViewMode::CollapsedCapsule);`.

- [ ] **Step 4: Run `test_window` to verify it passes**

```powershell
cmake --build build --config Debug --target test_window
.\build\Debug\test_window.exe
```
Expected: All tests in `test_window` PASS.

- [ ] **Step 5: Commit**

```powershell
git add src/window/window.cpp tests/test_window.cpp
git commit -m "fix(window): treat SubCommentsDrawer as expanded in SetViewMode and hit-test"
```

---

### Task 2: Add Shared `OpenSubComments`, Collapsed Double-Click, and Deferred Single-Click in `InputHandler`

**Files:**
- Modify: `src/app/input_handler.h`
- Modify: `src/app/input_handler.cpp`
- Modify: `CMakeLists.txt`
- Create: `tests/test_input_handler.cpp`

**Interfaces:**
- Consumes: `NativeWindow::SetViewMode(ViewMode::SubCommentsDrawer)` and `NativeWindow::SetExpanded(bool)` from Task 1.
- Produces:
  - `InputHandler::Host` optional callbacks: `std::function<void()> scheduleCapsuleClickTimer;`, `std::function<void()> cancelCapsuleClickTimer;`
  - `void InputHandler::FlushPendingCapsuleClick();`
  - `void InputHandler::CancelPendingCapsuleClick();`
  - `bool InputHandler::HandleDoubleClick(POINT pt)` returning `true` when opening sub-comments from collapsed comment display area `{ 7, 65, render.windowWidth - 7, render.windowHeight }`.

- [ ] **Step 1: Write the failing test suite `tests/test_input_handler.cpp` and register `test_input_handler` in `CMakeLists.txt`**

Create `tests/test_input_handler.cpp` testing:
1. `TestCollapsedDoubleClickOpensActiveHotComment`: collapsed state with `hotComments` (2 items, `activeCommentIndex = 1`), double-click at `{ 100, 100 }` -> cancels pending click timer, calls `stopCarouselDwell`, sets `isExpanded = true`, `isSubCommentsOpen = true`, `viewMode == SubCommentsDrawer`, `activeParentComment->commentId == hotComments[1].commentId`, `loadingSubComments == true`, calls `syncWindowHeight` and `renderAndPresent`.
2. `TestCollapsedDoubleClickFallsBackToAllComments`: collapsed state with empty `hotComments` and non-empty `allComments`, double-click at `{ 300, 100 }` -> opens `allComments[0]`.
3. `TestCollapsedDoubleClickNoOpsWhenLoadingOrEmptyOrModal`: `isLoading == true`, empty lists, `isCandidateModalOpen == true`, and header click `y < 65` outside title/cover -> all return `false` and keep `isExpanded == false`, `isSubCommentsOpen == false`.
4. `TestDeferredSingleClickAndDoubleClickCancel`: single-click left half (`{ 100, 100 }`) schedules timer without calling `prevComment`; `FlushPendingCapsuleClick()` calls `prevComment` once; single-click right half (`{ 300, 100 }`) followed by `HandleDoubleClick({ 300, 100 })` cancels timer and `FlushPendingCapsuleClick()` afterward is a no-op (does NOT call `nextComment`).
5. `TestHeaderButtonAndCollapseCancelAndCleanup`: single-click schedules timer, clicking `kRectExpandCollapseBtn` cancels pending timer and expands; when in `SubCommentsDrawer`, clicking `kRectExpandCollapseBtn` sets `isExpanded = false`, `isSubCommentsOpen = false`, `viewMode == CollapsedCapsule`.

Register `test_input_handler` in `CMakeLists.txt` linking `src/app/input_handler.cpp`, `src/app/async_tasks.cpp`, `spotcloud_render`, `spotcloud_window`, `spotcloud_smtc`, `spotcloud_netease`, `spotcloud_foundation`, and the Win32 system libs used by `spotcloud`, plus `add_test(NAME test_input_handler COMMAND test_input_handler)`.

- [ ] **Step 2: Configure and run `test_input_handler` to verify it fails to compile/pass**

```powershell
cmake -B build
cmake --build build --config Debug --target test_input_handler
```
Expected: FAIL because `scheduleCapsuleClickTimer`, `cancelCapsuleClickTimer`, `FlushPendingCapsuleClick`, and `CancelPendingCapsuleClick` do not exist yet.

- [ ] **Step 3: Implement `InputHandler` changes in `src/app/input_handler.h` and `src/app/input_handler.cpp`**

- Add `scheduleCapsuleClickTimer` and `cancelCapsuleClickTimer` to `InputHandler::Host` in `src/app/input_handler.h`.
- Add `enum class PendingCapsuleClick { None, Prev, Next };`, `PendingCapsuleClick m_pendingCapsuleClick = PendingCapsuleClick::None;`, and private helper `void OpenSubComments(const spotcloud::netease::CommentItem& comment);`, plus public `void FlushPendingCapsuleClick();` and `void CancelPendingCapsuleClick();`.
- In `OpenSubComments`: capture `const bool wasCollapsed = !render.isExpanded;`. If `wasCollapsed`, set `window.SetExpanded(true)`, `render.isExpanded = true`, and call `m_host.stopCarouselDwell()` if set. Reset sub-comments state, assign `activeParentComment`, set `isSubCommentsOpen = true`, `loadingSubComments = true`, `SetViewMode(SubCommentsDrawer)`, start `StartFetchSubComments` if `matchedSong.has_value()`, call `syncWindowHeight()` when `wasCollapsed` else `updateLayoutGeometry()`, and call `renderAndPresent()`.
- Reuse `OpenSubComments(list[card.index])` in the expanded card click branch (`src/app/input_handler.cpp:241-259`).
- In `HandleDoubleClick`:
  - Call `CancelPendingCapsuleClick()` when `!render.isExpanded && !render.isCandidateModalOpen` on the comment area (or at entry to `HandleDoubleClick`).
  - After existing `kRectCoverArt` and `kRectSongTitle` checks, check `!render.isExpanded && !render.isLoading`: define `RECT rcCapsule = { 7, 65, render.windowWidth - 7, render.windowHeight };` and if `::PtInRect(&rcCapsule, pt)`, select `const auto& list = !render.hotComments.empty() ? render.hotComments : render.allComments;`. If `!list.empty()`, call `OpenSubComments(list[render.activeCommentIndex % list.size()])` and return `true`.
- In `HandleLeftButtonDown`:
  - Call `CancelPendingCapsuleClick()` at the start when `!render.isExpanded` (any new header/modal click cancels stale pending capsule navigation).
  - In `kRectExpandCollapseBtn` (`!nextExp` branch): if `render.isSubCommentsOpen`, call `ResetSubCommentsState(render)`.
  - In section 6 (`!render.isExpanded && pt.y >= 65`): only schedule if `!render.isLoading` and `(!render.hotComments.empty() || !render.allComments.empty())` and inside `[7, render.windowWidth - 7)`. Set `m_pendingCapsuleClick` to `Prev` or `Next` based on `pt.x < spotcloud::render::kWindowWidth / 2`. If `m_host.scheduleCapsuleClickTimer` is provided, call it; otherwise execute `prevComment`/`nextComment` immediately (defensive fallback).
- In `FlushPendingCapsuleClick()`: read and clear `m_pendingCapsuleClick`; if `m_host.state.render.isExpanded`, return without stepping; otherwise invoke `prevComment` or `nextComment`.
- In `CancelPendingCapsuleClick()`: reset `m_pendingCapsuleClick = PendingCapsuleClick::None` and call `m_host.cancelCapsuleClickTimer()` if set.

- [ ] **Step 4: Build and run `test_input_handler` to verify it passes**

```powershell
cmake --build build --config Debug --target test_input_handler
.\build\Debug\test_input_handler.exe
```
Expected: All tests in `test_input_handler` PASS.

- [ ] **Step 5: Commit**

```powershell
git add src/app/input_handler.h src/app/input_handler.cpp tests/test_input_handler.cpp CMakeLists.txt
git commit -m "feat(input): support double-clicking collapsed comment area to open sub-comments"
```

---

### Task 3: Wire Pending Capsule Click Timer in `AppController` & Run Full Verification

**Files:**
- Modify: `src/app/app_controller.h`
- Modify: `src/app/app_controller.cpp`

**Interfaces:**
- Consumes: `InputHandler::Host::scheduleCapsuleClickTimer`, `InputHandler::Host::cancelCapsuleClickTimer`, `InputHandler::FlushPendingCapsuleClick()`, `InputHandler::CancelPendingCapsuleClick()` from Task 2.

- [ ] **Step 1: Add timer ID and member handle in `src/app/app_controller.h` and `src/app/app_controller.cpp`**

- Define `constexpr UINT_PTR kCapsuleClickTimerId = 1005;` in `src/app/app_controller.cpp` (next after `LyricSyncController::kLyricTimerId = 1004`).
- Add `UINT_PTR m_capsuleClickTimerId = 0;` to `AppController` in `src/app/app_controller.h`.
- Pass `scheduleCapsuleClickTimer` and `cancelCapsuleClickTimer` in `AppController::AppController()`'s `InputHandler::Host` initializer:
  - `scheduleCapsuleClickTimer`: if `HWND hwnd = m_window.GetHwnd(); hwnd && ::IsWindow(hwnd)`, arm `m_capsuleClickTimerId = ::SetTimer(hwnd, kCapsuleClickTimerId, ::GetDoubleClickTime(), nullptr);`.
  - `cancelCapsuleClickTimer`: `StopTimer(m_window.GetHwnd(), m_capsuleClickTimerId);`.
- In `AppController::OnWindowMessage` under `case WM_TIMER:`:
  ```cpp
  if (wParam == kCapsuleClickTimerId) {
      StopTimer(m_window.GetHwnd(), m_capsuleClickTimerId);
      m_inputHandler.FlushPendingCapsuleClick();
      return 0;
  }
  ```
- Cancel any pending click (`m_inputHandler.CancelPendingCapsuleClick();`) in `AppController::OnSmtcUpdate` when switching to a new track, and `StopTimer(hwnd, m_capsuleClickTimerId);` in `AppController::Exit()`.

- [ ] **Step 2: Build the full project and run all CTest unit tests**

```powershell
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```
Expected: `spotcloud` (`spotcloud-lyric.exe`) and all test targets build cleanly with zero errors, and 100% of CTest tests PASS.

- [ ] **Step 3: Commit**

```powershell
git add src/app/app_controller.h src/app/app_controller.cpp
git commit -m "feat(app): wire deferred capsule click timer for double-click sub-comments"
```
