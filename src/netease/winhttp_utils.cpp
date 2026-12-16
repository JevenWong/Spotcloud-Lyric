#include "winhttp_utils.h"
#include "utils/string_utils.h"

namespace spotcloud::netease {

namespace {

ScopedHInternet SendWinHttpRequest(
    HINTERNET hConnect,
    const wchar_t* verb,
    const std::wstring& path,
    const wchar_t* headers,
    const std::string* postBody,
    bool secure
) {
    if (!hConnect) {
        return {};
    }

    ScopedHInternet hRequest(::WinHttpOpenRequest(
        hConnect,
        verb,
        path.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        secure ? WINHTTP_FLAG_SECURE : 0
    ));
    if (!hRequest) {
        return {};
    }

    if (headers) {
        ::WinHttpAddRequestHeaders(
            hRequest,
            headers,
            static_cast<DWORD>(-1L),
            WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE
        );
    }

    LPVOID bodyPtr = postBody ? const_cast<char*>(postBody->data()) : WINHTTP_NO_REQUEST_DATA;
    DWORD bodyLen = postBody ? static_cast<DWORD>(postBody->size()) : 0;

    if (!::WinHttpSendRequest(
            hRequest,
            WINHTTP_NO_ADDITIONAL_HEADERS,
            0,
            bodyPtr,
            bodyLen,
            bodyLen,
            0) ||
        !::WinHttpReceiveResponse(hRequest, nullptr)) {
        return {};
    }

    return hRequest;
}

} // namespace

ScopedHInternet OpenWinHttpSession(
    const wchar_t* userAgent,
    DWORD connectTimeoutMs,
    DWORD sendTimeoutMs,
    DWORD receiveTimeoutMs,
    bool enableDecompression
) {
    ScopedHInternet session(::WinHttpOpen(
        userAgent,
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    ));
    if (!session) {
        return {};
    }

    ::WinHttpSetTimeouts(
        session,
        static_cast<int>(connectTimeoutMs),
        static_cast<int>(connectTimeoutMs),
        static_cast<int>(sendTimeoutMs),
        static_cast<int>(receiveTimeoutMs)
    );

    if (enableDecompression) {
        // Available since Windows 8.1; if the option is rejected requests stay uncompressed.
        DWORD decompressionFlags = WINHTTP_DECOMPRESSION_FLAG_ALL;
        ::WinHttpSetOption(
            session,
            WINHTTP_OPTION_DECOMPRESSION,
            &decompressionFlags,
            sizeof(decompressionFlags)
        );
    }

    return session;
}

std::string ExecuteWinHttpRequest(
    HINTERNET hConnect,
    const wchar_t* verb,
    const std::wstring& path,
    const wchar_t* headers,
    const std::string* postBody,
    bool secure
) {
    ScopedHInternet hRequest = SendWinHttpRequest(hConnect, verb, path, headers, postBody, secure);
    if (!hRequest) {
        return {};
    }
    return ReadWinHttpBody<std::string>(hRequest);
}

std::vector<uint8_t> DownloadWinHttpUrlBytes(
    HINTERNET hSession,
    const std::string& url,
    size_t maxBytes
) {
    if (!hSession || url.empty()) {
        return {};
    }

    const std::wstring wUrl = spotcloud::utils::Utf8ToWide(url);
    if (wUrl.empty()) {
        return {};
    }

    URL_COMPONENTS urlComp{};
    urlComp.dwStructSize = sizeof(urlComp);
    urlComp.dwHostNameLength = 1;
    urlComp.dwUrlPathLength = 1;

    if (!::WinHttpCrackUrl(wUrl.c_str(), static_cast<DWORD>(wUrl.length()), 0, &urlComp)) {
        return {};
    }

    if (urlComp.nScheme != INTERNET_SCHEME_HTTP && urlComp.nScheme != INTERNET_SCHEME_HTTPS) {
        return {};
    }

    if (!urlComp.lpszHostName || urlComp.dwHostNameLength == 0) {
        return {};
    }

    const std::wstring host(urlComp.lpszHostName, urlComp.dwHostNameLength);
    const std::wstring path = (urlComp.lpszUrlPath && urlComp.dwUrlPathLength > 0)
                                  ? std::wstring(urlComp.lpszUrlPath, urlComp.dwUrlPathLength)
                                  : std::wstring(L"/");

    ScopedHInternet hConnect(::WinHttpConnect(hSession, host.c_str(), urlComp.nPort, 0));
    if (!hConnect) {
        return {};
    }

    ScopedHInternet hRequest = SendWinHttpRequest(
        hConnect,
        L"GET",
        path,
        nullptr,
        nullptr,
        urlComp.nScheme == INTERNET_SCHEME_HTTPS
    );
    if (!hRequest) {
        return {};
    }

    const DWORD statusCode = QueryWinHttpStatusCode(hRequest);
    if (statusCode != 0 && (statusCode < 200 || statusCode >= 300)) {
        return {};
    }

    return ReadWinHttpBody<std::vector<uint8_t>>(hRequest, maxBytes);
}

} // namespace spotcloud::netease
