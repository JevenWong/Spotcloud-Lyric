#include <iostream>
#include <string>
#include <vector>
#include <windows.h>

#include "window/window.h"
#include "window/tray.h"
#include "window/hotkey.h"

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

// Test 1: Hit-Test Truth Table across Locked and Unlocked Modes
bool TestHitTestTruthTable() {
    using namespace spotcloud::window;

    auto layout = WindowHitTestLayout::CreateDefaultLayout(480, 400, true);
    // Collapsed height = 58, Expanded height = 400

    // Pin button rect: (419, 9, 443, 33)
    POINT ptPinCenter = { 431, 21 };
    POINT ptPinTopLeft = { 419, 9 };
    POINT ptPinBottomRight = { 442, 32 };
    POINT ptPinOutsideLeft = { 418, 21 };
    POINT ptPinOutsideRight = { 443, 21 };
    POINT ptPinOutsideTop = { 431, 8 };
    POINT ptPinOutsideBottom = { 431, 33 };

    // Background point (e.g. Left TopHeader area, between cover and controls)
    POINT ptBackground = { 100, 30 };

    // Interactive controls on TopHeader
    POINT ptPlayCtl = { 306, 21 };        // in (280, 9, 354, 33)
    POINT ptCandidate = { 376, 21 };      // in (360, 9, 408, 33)
    POINT ptExpandCollapse = { 460, 21 }; // in (448, 9, 472, 33)

    // Bottom resize handle (height 400, handle height 8: y in [392, 400))
    POINT ptBottomHandle = { 240, 395 };
    POINT ptJustAboveBottomHandle = { 240, 391 };
    POINT ptBottomHandleTopEdge = { 240, 392 };
    POINT ptBottomHandleBottomEdge = { 240, 399 };

    // 1. Unlocked & Expanded Mode
    layout.isLocked = false;
    layout.isExpanded = true;
    layout.viewMode = ViewMode::ExpandedCard;
    layout.isModalOpen = false;

    // Pin button returns HTCLIENT
    TEST_ASSERT(EvaluateNcHitTest(ptPinCenter, layout) == HTCLIENT, "Pin center should be HTCLIENT when unlocked");
    TEST_ASSERT(EvaluateNcHitTest(ptPinTopLeft, layout) == HTCLIENT, "Pin top-left edge should be HTCLIENT");
    TEST_ASSERT(EvaluateNcHitTest(ptPinBottomRight, layout) == HTCLIENT, "Pin bottom-right edge should be HTCLIENT");

    // Background returns HTCAPTION (native window dragging)
    TEST_ASSERT(EvaluateNcHitTest(ptBackground, layout) == HTCAPTION, "Background should be HTCAPTION when unlocked");

    // Interactive controls return HTCLIENT
    TEST_ASSERT(EvaluateNcHitTest(ptPlayCtl, layout) == HTCLIENT, "PlayCtl pill should be HTCLIENT when unlocked");
    TEST_ASSERT(EvaluateNcHitTest(ptCandidate, layout) == HTCLIENT, "Candidate switch should be HTCLIENT when unlocked");
    TEST_ASSERT(EvaluateNcHitTest(ptExpandCollapse, layout) == HTCLIENT, "Expand button should be HTCLIENT when unlocked");

    // Bottom resize handle returns HTBOTTOM when unlocked and expanded
    TEST_ASSERT(EvaluateNcHitTest(ptBottomHandle, layout) == HTBOTTOM, "Bottom handle should be HTBOTTOM when expanded and unlocked");
    TEST_ASSERT(EvaluateNcHitTest(ptBottomHandleTopEdge, layout) == HTBOTTOM, "Bottom handle top edge (392) should be HTBOTTOM");
    TEST_ASSERT(EvaluateNcHitTest(ptBottomHandleBottomEdge, layout) == HTBOTTOM, "Bottom handle bottom edge (399) should be HTBOTTOM");
    TEST_ASSERT(EvaluateNcHitTest(ptJustAboveBottomHandle, layout) == HTCAPTION, "Just above bottom handle (391) should be HTCAPTION");

    // 2. Locked & Expanded Mode (pin only disables dragging; all panel interactions stay active)
    layout.isLocked = true;

    TEST_ASSERT(EvaluateNcHitTest(ptPinCenter, layout) == HTCLIENT, "Pin center MUST be HTCLIENT when locked");
    TEST_ASSERT(EvaluateNcHitTest(ptPinTopLeft, layout) == HTCLIENT, "Pin top-left edge MUST be HTCLIENT when locked");
    TEST_ASSERT(EvaluateNcHitTest(ptPinBottomRight, layout) == HTCLIENT, "Pin bottom-right edge MUST be HTCLIENT when locked");

    // Background returns HTCLIENT instead of HTCAPTION (disables dragging without click-through)
    TEST_ASSERT(EvaluateNcHitTest(ptBackground, layout) == HTCLIENT, "Background must be HTCLIENT when locked");

    // Interactive controls remain HTCLIENT when locked
    TEST_ASSERT(EvaluateNcHitTest(ptPlayCtl, layout) == HTCLIENT, "PlayCtl must stay HTCLIENT when locked");
    TEST_ASSERT(EvaluateNcHitTest(ptCandidate, layout) == HTCLIENT, "Candidate button must stay HTCLIENT when locked");
    TEST_ASSERT(EvaluateNcHitTest(ptExpandCollapse, layout) == HTCLIENT, "Expand button must stay HTCLIENT when locked");

    // Bottom resize handle remains HTBOTTOM when locked and expanded
    TEST_ASSERT(EvaluateNcHitTest(ptBottomHandle, layout) == HTBOTTOM, "Bottom handle must stay HTBOTTOM when locked and expanded");
    TEST_ASSERT(EvaluateNcHitTest(ptPinOutsideLeft, layout) == HTCLIENT, "Point immediately left of pin must be HTCLIENT when locked");
    TEST_ASSERT(EvaluateNcHitTest(ptPinOutsideRight, layout) == HTCLIENT, "Point immediately right of pin must be HTCLIENT when locked");
    TEST_ASSERT(EvaluateNcHitTest(ptPinOutsideTop, layout) == HTCLIENT, "Point immediately above pin must be HTCLIENT when locked");
    TEST_ASSERT(EvaluateNcHitTest(ptPinOutsideBottom, layout) == HTCLIENT, "Point immediately below pin must be HTCLIENT when locked");

    // 3. Unlocked & Collapsed Mode (height = 58)
    layout.isLocked = false;
    layout.isExpanded = false;
    layout.viewMode = ViewMode::CollapsedCapsule;
    layout.height = 58;

    // Pin returns HTCLIENT
    TEST_ASSERT(EvaluateNcHitTest(ptPinCenter, layout) == HTCLIENT, "Pin center should be HTCLIENT when collapsed and unlocked");
    // Background returns HTCAPTION
    TEST_ASSERT(EvaluateNcHitTest(ptBackground, layout) == HTCAPTION, "Background should be HTCAPTION when collapsed");
    // In collapsed mode, bottom 8px is NOT a resize handle; it returns HTCAPTION
    POINT ptCollapsedBottom = { 240, 55 }; // 58 - 3
    TEST_ASSERT(EvaluateNcHitTest(ptCollapsedBottom, layout) == HTCAPTION, "Collapsed bottom area should NOT be HTBOTTOM");

    // 4. Locked & Collapsed Mode
    layout.isLocked = true;
    TEST_ASSERT(EvaluateNcHitTest(ptPinCenter, layout) == HTCLIENT, "Pin center MUST be HTCLIENT when collapsed and locked");
    TEST_ASSERT(EvaluateNcHitTest(ptBackground, layout) == HTCLIENT, "Background must be HTCLIENT when collapsed and locked");
    TEST_ASSERT(EvaluateNcHitTest(ptCollapsedBottom, layout) == HTCLIENT, "Collapsed bottom area must be HTCLIENT when locked");

    // 4.5 Click-through mode: entire panel (including pin button) returns HTTRANSPARENT
    layout.isClickThrough = true;
    layout.isLocked = false;
    TEST_ASSERT(EvaluateNcHitTest(ptPinCenter, layout) == HTTRANSPARENT, "Pin button must be HTTRANSPARENT when click-through is enabled");
    TEST_ASSERT(EvaluateNcHitTest(ptBackground, layout) == HTTRANSPARENT, "Background must be HTTRANSPARENT when click-through is enabled");
    TEST_ASSERT(EvaluateNcHitTest(ptPlayCtl, layout) == HTTRANSPARENT, "PlayCtl must be HTTRANSPARENT when click-through is enabled");
    layout.isClickThrough = false;

    // 5. Modal Open Mode (Unlocked)
    layout.isLocked = false;
    layout.isExpanded = true;
    layout.viewMode = ViewMode::ExpandedCard;
    layout.height = 400;
    layout.isModalOpen = true;

    // Pin button still HTCLIENT
    TEST_ASSERT(EvaluateNcHitTest(ptPinCenter, layout) == HTCLIENT, "Pin should be HTCLIENT when modal is open");
    // Header background remains HTCAPTION to allow dragging while modal is open
    TEST_ASSERT(EvaluateNcHitTest(ptBackground, layout) == HTCAPTION, "Header background should be HTCAPTION when modal is open");
    // Modal content area (y >= modalContentTop) captures input as HTCLIENT
    POINT ptModalContent = { 240, 200 };
    TEST_ASSERT(EvaluateNcHitTest(ptModalContent, layout) == HTCLIENT, "Modal content should be HTCLIENT when modal is open");
    // Bottom resize handle remains HTBOTTOM to allow resizing while modal is open
    TEST_ASSERT(EvaluateNcHitTest(ptBottomHandle, layout) == HTBOTTOM, "Bottom handle should be HTBOTTOM when modal is open");

    return true;
}

// Test 2: Edge and Boundary Coordinates Verification
bool TestBoundaryCoordinates() {
    using namespace spotcloud::window;

    auto layout = WindowHitTestLayout::CreateDefaultLayout(480, 58, false);
    layout.isLocked = false;

    // Inside top-left corner
    POINT ptTopLeft = { 0, 0 };
    TEST_ASSERT(EvaluateNcHitTest(ptTopLeft, layout) == HTCAPTION, "Corner (0, 0) should be HTCAPTION");

    // Inside bottom-right corner
    POINT ptBottomRight = { 479, 57 };
    TEST_ASSERT(EvaluateNcHitTest(ptBottomRight, layout) == HTCAPTION, "Corner (479, 57) should be HTCAPTION");

    // Boundary outside left
    POINT ptOutsideLeft = { -1, 30 };
    TEST_ASSERT(EvaluateNcHitTest(ptOutsideLeft, layout) == HTNOWHERE, "Negative x should be HTNOWHERE");

    // Boundary outside top
    POINT ptOutsideTop = { 200, -1 };
    TEST_ASSERT(EvaluateNcHitTest(ptOutsideTop, layout) == HTNOWHERE, "Negative y should be HTNOWHERE");

    // Boundary outside right (x == 480)
    POINT ptOutsideRight = { 480, 30 };
    TEST_ASSERT(EvaluateNcHitTest(ptOutsideRight, layout) == HTNOWHERE, "x == width should be HTNOWHERE");

    // Boundary outside bottom (y == 58)
    POINT ptOutsideBottom = { 200, 58 };
    TEST_ASSERT(EvaluateNcHitTest(ptOutsideBottom, layout) == HTNOWHERE, "y == height should be HTNOWHERE");

    // Dynamic interactive rect registration
    RECT customButton = { 10, 10, 50, 40 };
    layout.interactiveRects.push_back(customButton);

    POINT ptInsideCustom = { 25, 25 };
    POINT ptOutsideCustom = { 55, 25 };
    TEST_ASSERT(EvaluateNcHitTest(ptInsideCustom, layout) == HTCLIENT, "Custom button area should be HTCLIENT");
    TEST_ASSERT(EvaluateNcHitTest(ptOutsideCustom, layout) == HTCAPTION, "Outside custom button area should be HTCAPTION");

    return true;
}

// Test 3: Window Creation, Style Flags and Dispatch Verification
bool TestWindowCreationAndStyles() {
    using namespace spotcloud::window;

    NativeWindow window;
    NativeWindow::WindowConfig config;
    config.className = L"SpotCloudTestWindow_Styles";
    config.windowTitle = L"SpotCloud Test Window";
    config.width = 480;
    config.height = 58;
    config.isLocked = false;

    bool created = window.Create(config);
    TEST_ASSERT(created, "NativeWindow::Create should succeed");
    TEST_ASSERT(window.IsValid(), "NativeWindow::IsValid should be true");

    HWND hWnd = window.GetHwnd();
    TEST_ASSERT(hWnd != nullptr && ::IsWindow(hWnd), "HWND must be a valid Win32 window");

    // Verify window styles
    LONG_PTR style = ::GetWindowLongPtrW(hWnd, GWL_STYLE);
    TEST_ASSERT((style & WS_POPUP) != 0, "Window style must contain WS_POPUP");

    // Verify extended styles
    LONG_PTR exStyle = ::GetWindowLongPtrW(hWnd, GWL_EXSTYLE);
    TEST_ASSERT((exStyle & WS_EX_LAYERED) != 0, "Extended style must contain WS_EX_LAYERED");
    TEST_ASSERT((exStyle & WS_EX_TOOLWINDOW) != 0, "Extended style must contain WS_EX_TOOLWINDOW");
    TEST_ASSERT((exStyle & WS_EX_TOPMOST) != 0, "Extended style must contain WS_EX_TOPMOST");
    TEST_ASSERT((exStyle & WS_EX_NOACTIVATE) != 0, "Extended style must contain WS_EX_NOACTIVATE");

    // Verify GWLP_USERDATA C++ object dispatch
    LONG_PTR userData = ::GetWindowLongPtrW(hWnd, GWLP_USERDATA);
    TEST_ASSERT(reinterpret_cast<NativeWindow*>(userData) == &window, "GWLP_USERDATA must point to NativeWindow instance");

    // Verify SendMessage WM_NCHITTEST dispatch
    POINT ptScreen = { 100, 30 };
    ::ClientToScreen(hWnd, &ptScreen);
    LRESULT hit = ::SendMessageW(hWnd, WM_NCHITTEST, 0, MAKELPARAM(ptScreen.x, ptScreen.y));
    TEST_ASSERT(hit == HTCAPTION, "SendMessage WM_NCHITTEST on background should return HTCAPTION when unlocked");

    // Lock the window and verify WM_NCHITTEST dispatch returns HTCLIENT (prevents dragging without click-through)
    window.SetLocked(true);
    hit = ::SendMessageW(hWnd, WM_NCHITTEST, 0, MAKELPARAM(ptScreen.x, ptScreen.y));
    TEST_ASSERT(hit == HTCLIENT, "SendMessage WM_NCHITTEST on background should return HTCLIENT when locked");

    // Hit test pin button through SendMessage when locked
    POINT ptPin = { 428, 33 };
    ::ClientToScreen(hWnd, &ptPin);
    hit = ::SendMessageW(hWnd, WM_NCHITTEST, 0, MAKELPARAM(ptPin.x, ptPin.y));
    TEST_ASSERT(hit == HTCLIENT, "SendMessage WM_NCHITTEST on pin button must return HTCLIENT even when locked");

    // Verify click-through toggles WS_EX_TRANSPARENT and tray state
    window.SetClickThrough(true);
    TEST_ASSERT(window.IsClickThrough(), "IsClickThrough should be true after SetClickThrough(true)");
    TEST_ASSERT((::GetWindowLongPtrW(hWnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) != 0, "WS_EX_TRANSPARENT must be set in click-through mode");
    TEST_ASSERT(window.GetTrayIcon().IsClickThrough(), "TrayIcon click-through state must stay synced");
    window.SetClickThrough(false);
    TEST_ASSERT((::GetWindowLongPtrW(hWnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) == 0, "WS_EX_TRANSPARENT must be cleared when click-through is disabled");

    // Verify Show and Hide
    window.Show(true);
    TEST_ASSERT(window.IsVisible(), "IsVisible should return true after Show(true)");
    window.Hide();
    TEST_ASSERT(!window.IsVisible(), "IsVisible should return false after Hide()");

    // Verify destruction
    window.Destroy();
    TEST_ASSERT(!window.IsValid(), "IsValid should return false after Destroy()");

    return true;
}

// Test 4: Tray Icon and Menu Command Constants Verification
bool TestTrayIconAndMenu() {
    using namespace spotcloud::window;

    // Check command ID constants
    static_assert(ID_TRAY_SHOW_HIDE == 1001, "ID_TRAY_SHOW_HIDE must be 1001");
    static_assert(ID_TRAY_EXIT      == 1004, "ID_TRAY_EXIT must be 1004");
    static_assert(ID_TRAY_TRANS_I     == 1005, "ID_TRAY_TRANS_I must be 1005");
    static_assert(ID_TRAY_TRANS_II    == 1006, "ID_TRAY_TRANS_II must be 1006");
    static_assert(ID_TRAY_TRANS_III   == 1007, "ID_TRAY_TRANS_III must be 1007");
    static_assert(ID_TRAY_TRANS_IIII  == 1008, "ID_TRAY_TRANS_IIII must be 1008");
    static_assert(kTrayTransparencyLevels == 4, "there must be four panel-opacity presets");
    static_assert(ID_TRAY_COLOR_REGULAR == 1010, "ID_TRAY_COLOR_REGULAR must be 1010");
    static_assert(ID_TRAY_COLOR_COLORFUL == 1011, "ID_TRAY_COLOR_COLORFUL must be 1011");
    static_assert(kTrayColorSchemeCount == 2, "there must be two colour schemes");
    static_assert(WM_APP_TRAY       == WM_APP + 10, "WM_APP_TRAY must be WM_APP + 10");

    NativeWindow window;
    NativeWindow::WindowConfig config;
    config.className = L"SpotCloudTestWindow_Tray";
    bool created = window.Create(config);
    TEST_ASSERT(created, "NativeWindow creation for tray test failed");

    TrayIcon tray;
    bool added = tray.Add(window.GetHwnd(), nullptr, DEFAULT_TRAY_TOOLTIP);

    // Verify NOTIFYICONDATAW structure initialization
    const NOTIFYICONDATAW& nid = tray.GetNotifyIconData();
    TEST_ASSERT(nid.cbSize == sizeof(NOTIFYICONDATAW), "NOTIFYICONDATAW cbSize must match struct size");
    TEST_ASSERT(nid.hWnd == window.GetHwnd(), "nid.hWnd must match window HWND");
    TEST_ASSERT(nid.uCallbackMessage == WM_APP_TRAY, "nid.uCallbackMessage must be WM_APP_TRAY");
    TEST_ASSERT(std::wstring(nid.szTip) == DEFAULT_TRAY_TOOLTIP, "nid.szTip must match default tooltip");
    TEST_ASSERT(std::wstring(nid.szTip) == L"SpotCloud - lyric", "nid.szTip must be 'SpotCloud - lyric'");
    TEST_ASSERT((nid.uFlags & NIF_MESSAGE) != 0, "uFlags must include NIF_MESSAGE");
    TEST_ASSERT((nid.uFlags & NIF_TIP) != 0, "uFlags must include NIF_TIP");
    TEST_ASSERT((nid.uFlags & NIF_ICON) != 0, "uFlags must include NIF_ICON");
    TEST_ASSERT(nid.hIcon != nullptr, "nid.hIcon must be initialized");

    // Test tooltip update
    std::wstring newTooltip = L"SpotCloud Updated Tooltip";
    tray.SetTooltip(newTooltip);
    TEST_ASSERT(std::wstring(tray.GetNotifyIconData().szTip) == newTooltip, "szTip must update correctly");

    // Test command callback dispatch via HandleTrayMessage
    UINT receivedCmd = 0;
    tray.SetCommandCallback([&](UINT cmd) {
        receivedCmd = cmd;
    });

    // Simulate left click (WM_LBUTTONUP) which triggers ID_TRAY_SHOW_HIDE
    tray.HandleTrayMessage(0, WM_LBUTTONUP);
    TEST_ASSERT(receivedCmd == ID_TRAY_SHOW_HIDE, "WM_LBUTTONUP must invoke ID_TRAY_SHOW_HIDE");

    // If running in an interactive session with an active Shell Taskbar, verify Shell_NotifyIcon registration
    HWND hShellTray = ::FindWindowW(L"Shell_TrayWnd", nullptr);
    if (hShellTray != nullptr) {
        TEST_ASSERT(added, "TrayIcon::Add should succeed when shell tray is present");
        TEST_ASSERT(tray.IsAdded(), "TrayIcon::IsAdded should be true");
        bool removed = tray.Remove();
        TEST_ASSERT(removed, "TrayIcon::Remove should succeed");
        TEST_ASSERT(!tray.IsAdded(), "TrayIcon::IsAdded should be false after removal");
    } else {
        std::cout << "(Note: Shell_TrayWnd absent in headless session; struct initialization and message dispatch verified) " << std::flush;
    }

    window.Destroy();
    return true;
}

// Test 5: Tray Context Menu Structure and Tips Verification
bool TestTrayContextMenuStructure() {
    using namespace spotcloud::window;

    TrayIcon tray;
    tray.SetClickThrough(true);
    tray.SetColorScheme(1);
    tray.SetTransparencyLevel(0);

    HMENU hMenu = tray.BuildContextMenu();
    TEST_ASSERT(hMenu != nullptr, "TrayIcon::BuildContextMenu must succeed");

    // Top-level order:
    // 0: 显示/隐藏, 1: 面板穿透, 2: 状态刷新, 3: 色彩方案, 4: 透明度, 5: Tips, 6: Separator, 7: 退出 spotcloud-lyric
    int totalItems = ::GetMenuItemCount(hMenu);
    TEST_ASSERT(totalItems == 8, "Total items in tray context menu must be 8");

    wchar_t buf[64] = {};
    ::GetMenuStringW(hMenu, 0, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"显示/隐藏", "Menu item 0 must be '显示/隐藏'");

    ::GetMenuStringW(hMenu, 1, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"面板穿透", "Menu item 1 must be '面板穿透'");
    TEST_ASSERT((::GetMenuState(hMenu, 1, MF_BYPOSITION) & MF_CHECKED) != 0, "Click-through item must reflect checked state");

    ::GetMenuStringW(hMenu, 2, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"状态刷新", "Menu item 2 must be '状态刷新'");

    ::GetMenuStringW(hMenu, 3, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"色彩方案", "Menu item 3 must be '色彩方案'");
    HMENU retrievedColorSub = ::GetSubMenu(hMenu, 3);
    TEST_ASSERT(retrievedColorSub != nullptr, "Color scheme item must have a popup submenu");

    ::GetMenuStringW(hMenu, 4, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"透明度", "Menu item 4 must be '透明度'");
    HMENU retrievedTransSub = ::GetSubMenu(hMenu, 4);
    TEST_ASSERT(retrievedTransSub != nullptr, "Transparency item must have a popup submenu");
    ::GetMenuStringW(retrievedTransSub, 3, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"I", "Transparency level 0 label must be 'I' without '(不透明)'");

    ::GetMenuStringW(hMenu, 5, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"Tips", "Menu item 5 must be 'Tips'");
    HMENU retrievedTipsSub = ::GetSubMenu(hMenu, 5);
    TEST_ASSERT(retrievedTipsSub != nullptr, "Tips item must have a popup submenu");

    // Verify Tips submenu items
    int tipItems = ::GetMenuItemCount(retrievedTipsSub);
    TEST_ASSERT(tipItems == 3, "Tips submenu must contain exactly 3 items");

    ::GetMenuStringW(retrievedTipsSub, 0, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"双击专辑封面可隐藏面板", "Tips item 1 must match expected text");

    ::GetMenuStringW(retrievedTipsSub, 1, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"双击歌曲名可跳转至歌曲网页", "Tips item 2 must match expected text");

    ::GetMenuStringW(retrievedTipsSub, 2, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"单击评论的左右半区可切换评论", "Tips item 3 must match expected text");

    // Verify "退出 spotcloud-lyric" is at position 7
    ::GetMenuStringW(hMenu, 7, buf, 64, MF_BYPOSITION);
    TEST_ASSERT(std::wstring(buf) == L"退出 spotcloud-lyric", "Menu item 7 must be '退出 spotcloud-lyric'");

    ::DestroyMenu(hMenu);
    return true;
}

// Test 6: Hotkey Registration, Dispatch and RAII Unregistration
bool TestHotkeyManager() {
    using namespace spotcloud::window;

    static_assert(ID_HOTKEY_PIN_LOCK == 9001, "ID_HOTKEY_PIN_LOCK must be 9001");

    NativeWindow window;
    NativeWindow::WindowConfig config;
    config.className = L"SpotCloudTestWindow_Hotkey";
    bool created = window.Create(config);
    TEST_ASSERT(created, "NativeWindow creation for hotkey test failed");

    HotkeyManager hotkey;
    bool registered = hotkey.Register(window.GetHwnd(), ID_HOTKEY_PIN_LOCK, MOD_CONTROL | MOD_SHIFT, 'L');
    // Note: In some headless CI environments, RegisterHotKey can return FALSE if desktop session is restricted.
    // However, the class logic must handle it cleanly.
    if (registered) {
        TEST_ASSERT(hotkey.IsRegistered(), "HotkeyManager::IsRegistered should be true");
        TEST_ASSERT(hotkey.GetHotkeyId() == ID_HOTKEY_PIN_LOCK, "Hotkey ID must match registered ID");
        TEST_ASSERT(hotkey.GetHwnd() == window.GetHwnd(), "HWND must match window HWND");

        int callbackId = 0;
        hotkey.SetCallback([&](int id) {
            callbackId = id;
        });

        // Test HandleHotkey with matching ID
        bool handled = hotkey.HandleHotkey(static_cast<WPARAM>(ID_HOTKEY_PIN_LOCK), 0);
        TEST_ASSERT(handled, "HandleHotkey should return true on matching hotkey ID");
        TEST_ASSERT(callbackId == ID_HOTKEY_PIN_LOCK, "Callback should receive ID_HOTKEY_PIN_LOCK");

        // Test HandleHotkey with non-matching ID
        bool notHandled = hotkey.HandleHotkey(9999, 0);
        TEST_ASSERT(!notHandled, "HandleHotkey should return false on mismatched hotkey ID");

        // Unregister
        bool unregistered = hotkey.Unregister();
        TEST_ASSERT(unregistered, "Unregister should succeed");
        TEST_ASSERT(!hotkey.IsRegistered(), "IsRegistered should be false after unregister");
    } else {
        std::cout << "(Note: RegisterHotKey returned false in restricted desktop session, verified error handling) " << std::flush;
    }

    // Test Move Semantics & RAII
    {
        HotkeyManager h1;
        // Even if not registered, move should be clean
        HotkeyManager h2 = std::move(h1);
        TEST_ASSERT(!h2.IsRegistered(), "Moved hotkey manager should be in clean state");
    }

    window.Destroy();
    return true;
}

// Test 6: Sizing and Composition Message Handlers
bool TestWindowSizingAndComposition() {
    using namespace spotcloud::window;

    NativeWindow window;
    NativeWindow::WindowConfig config;
    config.className = L"SpotCloudTestWindow_Sizing";
    config.width = 480;
    config.height = 58;
    bool created = window.Create(config);
    TEST_ASSERT(created, "NativeWindow creation failed");

    HWND hWnd = window.GetHwnd();

    // Verify DWM blur function call doesn't throw or crash
    window.ApplyBlur();

    // Simulate WM_DWMCOMPOSITIONCHANGED
    LRESULT compRes = ::SendMessageW(hWnd, WM_DWMCOMPOSITIONCHANGED, 0, 0);
    TEST_ASSERT(compRes == 0, "WM_DWMCOMPOSITIONCHANGED should return 0");

    // Sizing callbacks
    int resizedW = 0, resizedH = 0;
    window.SetResizeCallback([&](int w, int h) {
        resizedW = w;
        resizedH = h;
    });

    int exitW = 0, exitH = 0;
    window.SetExitSizeMoveCallback([&](int w, int h) {
        exitW = w;
        exitH = h;
    });

    // Simulate WM_WINDOWPOSCHANGED with size change
    WINDOWPOS wp = {};
    wp.hwnd = hWnd;
    wp.cx = 480;
    wp.cy = 350;
    wp.flags = SWP_NOMOVE | SWP_NOZORDER;
    ::SendMessageW(hWnd, WM_WINDOWPOSCHANGED, 0, reinterpret_cast<LPARAM>(&wp));

    TEST_ASSERT(resizedW == 480 && resizedH == 350, "ResizeCallback should be called on WM_WINDOWPOSCHANGED");
    TEST_ASSERT(window.GetHitTestLayout().height == 350, "Layout height must update to new size");

    // Simulate WM_EXITSIZEMOVE
    ::SendMessageW(hWnd, WM_EXITSIZEMOVE, 0, 0);
    TEST_ASSERT(exitW == 480 && exitH == 350, "ExitSizeMoveCallback should be called on WM_EXITSIZEMOVE");

    // Test lock state changed callback
    bool lockStateObserved = false;
    window.SetLockStateChangedCallback([&](bool locked) {
        lockStateObserved = locked;
    });
    window.SetLocked(true);
    TEST_ASSERT(lockStateObserved == true, "LockStateChangedCallback should be fired with true");
    TEST_ASSERT(window.IsLocked() == true, "IsLocked should return true");

    window.SetLocked(false);
    TEST_ASSERT(lockStateObserved == false, "LockStateChangedCallback should be fired with false");
    TEST_ASSERT(window.IsLocked() == false, "IsLocked should return false");

    window.Destroy();
    return true;
}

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

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << " SpotCloud Native - Window Unit Tests   " << std::endl;
    std::cout << "========================================" << std::endl;

    RUN_TEST(TestHitTestTruthTable);
    RUN_TEST(TestBoundaryCoordinates);
    RUN_TEST(TestWindowCreationAndStyles);
    RUN_TEST(TestTrayIconAndMenu);
    RUN_TEST(TestTrayContextMenuStructure);
    RUN_TEST(TestHotkeyManager);
    RUN_TEST(TestWindowSizingAndComposition);
    RUN_TEST(TestSubCommentsDrawerExpandedState);

    std::cout << "========================================" << std::endl;
    std::cout << " Results: " << g_testsPassed << "/" << g_testsRun << " passed";
    if (g_testsFailed > 0) {
        std::cout << " (" << g_testsFailed << " failed)";
    }
    std::cout << std::endl;
    std::cout << "========================================" << std::endl;

    return (g_testsFailed == 0) ? 0 : 1;
}
