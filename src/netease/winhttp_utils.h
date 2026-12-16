#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace spotcloud::netease {

// RAII wrapper for WinHTTP HINTERNET handles
struct ScopedHInternet {
    HINTERNET handle = nullptr;

    ScopedHInternet(HINTERNET h = nullptr) noexcept : handle(h) {}
    ~ScopedHInternet() { Reset(); }

    ScopedHInternet(const ScopedHInternet&) = delete;
    ScopedHInternet& operator=(const ScopedHInternet&) = delete;

    ScopedHInternet(ScopedHInternet&& other) noexcept : handle(other.handle) {
        other.handle = nullptr;
    }

    ScopedHInternet& operator=(ScopedHInternet&& other) noexcept {
        if (this != &other) {
            Reset();
            handle = other.handle;
            other.handle = nullptr;
        }
        return *this;
    }

    void Reset(HINTERNET h = nullptr) noexcept {
        if (handle) {
            ::WinHttpCloseHandle(handle);
        }
        handle = h;
    }

    [[nodiscard]] operator HINTERNET() const noexcept { return handle; }
    [[nodiscard]] explicit operator bool() const noexcept { return handle != nullptr; }
};

[[nodiscard]] inline DWORD QueryWinHttpStatusCode(HINTERNET hRequest) noexcept {
    DWORD statusCode = 0;
    DWORD size = sizeof(statusCode);
    if (!::WinHttpQueryHeaders(
            hRequest,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &size,
            WINHTTP_NO_HEADER_INDEX)) {
        return 0;
    }
    return statusCode;
}

template <typename ByteContainer>
[[nodiscard]] inline ByteContainer ReadWinHttpBody(
    HINTERNET hRequest,
    size_t maxBytes = 16 * 1024 * 1024
) {
    ByteContainer response;
    DWORD bytesAvailable = 0;
    while (::WinHttpQueryDataAvailable(hRequest, &bytesAvailable) && bytesAvailable > 0) {
        if (bytesAvailable > maxBytes || response.size() > maxBytes - bytesAvailable) {
            break;
        }
        const size_t curSize = response.size();
        response.resize(curSize + bytesAvailable);
        DWORD bytesRead = 0;
        if (::WinHttpReadData(hRequest, response.data() + curSize, bytesAvailable, &bytesRead) && bytesRead > 0) {
            response.resize(curSize + bytesRead);
        } else {
            response.resize(curSize);
            break;
        }
    }
    return response;
}

// Open a WinHTTP session with default proxy, explicit timeouts, and optional gzip/deflate decompression.
[[nodiscard]] ScopedHInternet OpenWinHttpSession(
    const wchar_t* userAgent,
    DWORD connectTimeoutMs,
    DWORD sendTimeoutMs,
    DWORD receiveTimeoutMs,
    bool enableDecompression = true
);

// Execute an HTTP/HTTPS request on an existing WinHTTP connection handle and return the response body.
[[nodiscard]] std::string ExecuteWinHttpRequest(
    HINTERNET hConnect,
    const wchar_t* verb,
    const std::wstring& path,
    const wchar_t* headers,
    const std::string* postBody = nullptr,
    bool secure = true
);

// Download raw bytes from a UTF-8 HTTP/HTTPS URL on an existing WinHTTP session, enforcing a 2xx status when available.
[[nodiscard]] std::vector<uint8_t> DownloadWinHttpUrlBytes(
    HINTERNET hSession,
    const std::string& url,
    size_t maxBytes = 8 * 1024 * 1024
);

} // namespace spotcloud::netease
