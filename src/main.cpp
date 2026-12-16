#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>

#include "app/app_controller.h"

int WINAPI wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR lpCmdLine,
    _In_ int nShowCmd) {

    (void)hPrevInstance;
    (void)lpCmdLine;

    // 0. Enable Per-Monitor V2 DPI Awareness
    // Prevents Windows DWM from applying blurry bilinear bitmap upscaling on High-DPI screens
    HMODULE hUser32 = ::GetModuleHandleW(L"user32.dll");
    if (hUser32) {
        using PFN_SetProcessDpiAwarenessContext = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        auto pfnSetContext = reinterpret_cast<PFN_SetProcessDpiAwarenessContext>(
            ::GetProcAddress(hUser32, "SetProcessDpiAwarenessContext"));
        if (pfnSetContext) {
            pfnSetContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        }
    }

    // 1. Single Instance Guard
    HANDLE hMutex = ::CreateMutexW(nullptr, TRUE, L"SpotCloudLyricSingleInstanceMutex");
    if (::GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND hWndExisting = ::FindWindowW(L"SpotCloudLyricWindowClass", nullptr);
        if (hWndExisting) {
            ::ShowWindow(hWndExisting, SW_SHOWNOACTIVATE);
            ::SetForegroundWindow(hWndExisting);
        }
        if (hMutex) {
            ::CloseHandle(hMutex);
        }
        return 0;
    }

    // 2. Initialize COM (Apartment Threaded for Win32 GUI, Shell & WIC)
    HRESULT hr = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(hr)) {
        if (hMutex) {
            ::ReleaseMutex(hMutex);
            ::CloseHandle(hMutex);
        }
        return 1;
    }

    // 3. Run Application
    int exitCode = 0;
    {
        spotcloud::app::AppController app;
        if (app.Initialize(hInstance, nShowCmd)) {
            exitCode = app.Run();
        } else {
            exitCode = 1;
        }
    }

    // 4. Cleanup
    ::CoUninitialize();

    if (hMutex) {
        ::ReleaseMutex(hMutex);
        ::CloseHandle(hMutex);
    }

    return exitCode;
}

// Fallback main for console builds
int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    return wWinMain(::GetModuleHandleW(nullptr), nullptr, ::GetCommandLineW(), SW_SHOWDEFAULT);
}
