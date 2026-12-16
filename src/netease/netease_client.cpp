#include "netease_client.h"
#include "winhttp_utils.h"
#include "crypto.h"
#include "utils/string_utils.h"
#include "utils/emoji_mapper.h"

#include <windows.h>
#include <winhttp.h>

#include <nlohmann/json.hpp>
#include <array>

namespace spotcloud::netease {

namespace {

constexpr const wchar_t* kNetEaseHost = L"music.163.com";
constexpr INTERNET_PORT kNetEasePort = INTERNET_DEFAULT_HTTPS_PORT;

constexpr const wchar_t* kUserAgent =
    L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/125.0.0.0 Safari/537.36";

// Accept-Encoding pairs with WINHTTP_OPTION_DECOMPRESSION set on the session handle: the
// server then replies gzip-encoded (~8x smaller on the wire) and WinHTTP hands back the
// already-decoded body. Kept explicit so compression does not depend on WinHTTP injecting
// the header on our behalf.
constexpr const wchar_t* kHardenedHeaders =
    L"Accept: application/json, text/plain, */*\r\n"
    L"Accept-Language: zh-CN,zh;q=0.9,en;q=0.8\r\n"
    L"Accept-Encoding: gzip\r\n"
    L"Referer: https://music.163.com/\r\n"
    L"Cookie: os=pc; appver=3.1.17.204416; osver=Microsoft-Windows-10-Professional-build-19045-64bit; "
    L"channel=netease; __remember_me=true; _ntes_nuid=4c9a78129b0f1a4e5238bc91d4e06211; "
    L"MUSIC_A=; MUSIC_U=;\r\n";

constexpr const wchar_t* kPostContentType =
    L"Content-Type: application/x-www-form-urlencoded\r\n";

// Execute external curl.exe process with pipes as fallback defense
std::string ExecuteCurlFallback(const std::wstring& fullUrl) {
    HANDLE hReadPipe = nullptr;
    HANDLE hWritePipe = nullptr;

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;

    if (!::CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
        return {};
    }
    ::SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);

    // --compressed: negotiate and decode gzip, matching the WinHTTP decompression path
    std::wstring cmd = L"curl.exe -s -L --compressed \"" + fullUrl + L"\" "
                       L"-H \"User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36\" "
                       L"-H \"Referer: https://music.163.com/\" "
                       L"-H \"Cookie: os=pc; appver=3.1.17.204416; channel=netease; MUSIC_A=; MUSIC_U=;\"";

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.hStdOutput = hWritePipe;
    si.hStdError = hWritePipe;
    si.dwFlags |= STARTF_USESTDHANDLES;

    PROCESS_INFORMATION pi{};
    BOOL success = ::CreateProcessW(
        nullptr,
        cmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi
    );

    // Close write handle in parent so ReadFile terminates upon EOF
    ::CloseHandle(hWritePipe);

    if (!success) {
        ::CloseHandle(hReadPipe);
        return {};
    }

    std::string response;
    char buffer[4096];
    DWORD bytesRead = 0;
    while (::ReadFile(hReadPipe, buffer, sizeof(buffer), &bytesRead, nullptr) && bytesRead > 0) {
        response.append(buffer, bytesRead);
    }

    ::CloseHandle(hReadPipe);
    ::WaitForSingleObject(pi.hProcess, 5000);
    ::CloseHandle(pi.hProcess);
    ::CloseHandle(pi.hThread);

    return response;
}

// Parses a single CommentItem from JSON object
CommentItem ParseCommentItem(const nlohmann::json& c, int64_t parentCommentId = 0) {
    CommentItem item;
    item.commentId = c.value("commentId", int64_t(0));
    if (c.contains("user") && c["user"].is_object()) {
        const auto& u = c["user"];
        item.userName = spotcloud::utils::Utf8ToUtf16(u.value("nickname", ""));
        item.userAvatarUrl = u.value("avatarUrl", "");
    }
    item.content = spotcloud::utils::ReplaceNeteaseEmoticons(
        spotcloud::utils::Utf8ToUtf16(c.value("content", ""))
    );
    item.timeMs = c.value("time", int64_t(0));
    item.likedCount = c.value("likedCount", int32_t(0));
    item.liked = c.value("liked", false);

    if (c.contains("timeStr") && c["timeStr"].is_string()) {
        item.timeStr = spotcloud::utils::Utf8ToUtf16(c["timeStr"].get<std::string>());
    }

    if (c.contains("ipLocation") && c["ipLocation"].is_object()) {
        item.location = spotcloud::utils::Utf8ToUtf16(c["ipLocation"].value("location", ""));
    }

    if (c.contains("showFloorComment") && c["showFloorComment"].is_object()) {
        item.replyCount = c["showFloorComment"].value("replyCount", int32_t(0));
    } else {
        item.replyCount = c.value("replyCount", int32_t(0));
    }

    if (c.contains("beReplied") && c["beReplied"].is_array() && !c["beReplied"].empty()) {
        const auto& br = c["beReplied"][0];
        int64_t brCommentId = br.value("beRepliedCommentId", int64_t(0));
        int64_t pId = c.value("parentCommentId", int64_t(0));
        if (parentCommentId != 0) pId = parentCommentId;

        item.beRepliedCommentId = brCommentId;
        if (br.contains("user") && br["user"].is_object()) {
            std::wstring brUser = spotcloud::utils::Utf8ToUtf16(br["user"].value("nickname", ""));
            // If replying to another sub-comment (not the parent comment):
            if (brCommentId != 0 && (pId == 0 || brCommentId != pId)) {
                item.beRepliedUser = brUser;
            }
        }
    }
    return item;
}

} // anonymous namespace

// ---------------------------------------------------------------------------
// NeteaseClient::Impl
// ---------------------------------------------------------------------------

class NeteaseClient::Impl {
public:
    Impl() {
        m_session = OpenWinHttpSession(kUserAgent, 5000, 5000, 10000, true);
        if (m_session) {
            m_connect = ::WinHttpConnect(m_session, kNetEaseHost, kNetEasePort, 0);
        }
    }

    ~Impl() = default;

    // Helper: Execute HTTP GET via WinHTTP
    std::string HttpGet(const std::wstring& pathWithQuery) {
        return ExecuteWinHttpRequest(m_connect, L"GET", pathWithQuery, kHardenedHeaders);
    }

    // Helper: Execute Weapi POST via WinHTTP
    std::string HttpPostWeapi(const std::wstring& path, const std::string& plaintextJson) {
        if (!m_connect) {
            return {};
        }

        // Perform Weapi double AES + RSA encryption
        WeapiResult weapiRes = WeapiEncrypt(plaintextJson);
        std::string encodedParams = spotcloud::utils::UrlEncode(weapiRes.params);
        std::string encodedSecKey = spotcloud::utils::UrlEncode(weapiRes.encSecKey);
        std::string postBody = "params=" + encodedParams + "&encSecKey=" + encodedSecKey;

        std::wstring mergedHeaders = std::wstring(kHardenedHeaders) + kPostContentType;
        return ExecuteWinHttpRequest(m_connect, L"POST", path, mergedHeaders.c_str(), &postBody);
    }

private:
    ScopedHInternet m_session;
    ScopedHInternet m_connect;
};

// ---------------------------------------------------------------------------
// NeteaseClient Public Methods
// ---------------------------------------------------------------------------

NeteaseClient::NeteaseClient() : m_impl(std::make_unique<Impl>()) {}
NeteaseClient::~NeteaseClient() = default;
NeteaseClient::NeteaseClient(NeteaseClient&&) noexcept = default;
NeteaseClient& NeteaseClient::operator=(NeteaseClient&&) noexcept = default;

std::vector<CandidateSong> NeteaseClient::SearchSongs(const std::wstring& keyword, int limit) {
    if (keyword.empty()) {
        return {};
    }

    std::wstring simplifiedKw = spotcloud::utils::ToSimplifiedChinese(keyword);
    std::string utf8Kw = spotcloud::utils::Utf16ToUtf8(simplifiedKw);
    std::string encodedKw = spotcloud::utils::UrlEncode(utf8Kw);
    std::wstring path = L"/api/cloudsearch/pc?s=" + spotcloud::utils::Utf8ToUtf16(encodedKw) +
                        L"&type=1&offset=0&limit=" + std::to_wstring(limit);

    std::string body = m_impl->HttpGet(path);

    // Anti-spider barrier check (-462) or network failure: trigger curl.exe fallback
    if (body.empty() || body.find("\"code\":-462") != std::string::npos) {
        std::wstring fullUrl = L"https://music.163.com" + path;
        body = ExecuteCurlFallback(fullUrl);
    }

    if (body.empty()) {
        return {};
    }

    std::vector<CandidateSong> results;
    try {
        nlohmann::json j = nlohmann::json::parse(body);
        if (j.value("code", 0) != 200 || !j.contains("result") || !j["result"].contains("songs")) {
            return {};
        }

        const auto& songsArray = j["result"]["songs"];
        if (!songsArray.is_array()) {
            return {};
        }

        for (const auto& s : songsArray) {
            CandidateSong song;
            song.id = s.value("id", int64_t(0));
            song.name = spotcloud::utils::ToSimplifiedChinese(
                spotcloud::utils::Utf8ToUtf16(s.value("name", "")));
            song.durationMs = s.value("dt", int64_t(0));

            // Artist string joined by commas
            if (s.contains("ar") && s["ar"].is_array()) {
                std::wstring artists;
                for (size_t i = 0; i < s["ar"].size(); ++i) {
                    if (i > 0) artists += L", ";
                    artists += spotcloud::utils::ToSimplifiedChinese(
                        spotcloud::utils::Utf8ToUtf16(s["ar"][i].value("name", "")));
                }
                song.artists = std::move(artists);
            }

            // Album name and cover image URL
            if (s.contains("al") && s["al"].is_object()) {
                song.album = spotcloud::utils::ToSimplifiedChinese(
                    spotcloud::utils::Utf8ToUtf16(s["al"].value("name", "")));
                song.picUrl = s["al"].value("picUrl", "");
            }

            results.push_back(std::move(song));
        }
    } catch (const std::exception&) {
        return {};
    }

    return results;
}

std::vector<CommentItem> NeteaseClient::GetHotComments(int64_t songId, int limit, int offset) {
    if (songId <= 0) {
        return {};
    }

    std::wstring path = L"/weapi/v1/resource/hotcomments/R_SO_4_" + std::to_wstring(songId);
    nlohmann::json payload = {
        {"rid", "R_SO_4_" + std::to_string(songId)},
        {"limit", limit},
        {"offset", offset},
        {"beforeTime", 0},
        {"csrf_token", ""}
    };

    std::string body = m_impl->HttpPostWeapi(path, payload.dump());
    if (body.empty()) {
        return {};
    }

    std::vector<CommentItem> comments;
    try {
        nlohmann::json j = nlohmann::json::parse(body);
        if (j.value("code", 0) != 200 || !j.contains("hotComments") || !j["hotComments"].is_array()) {
            return {};
        }

        for (const auto& c : j["hotComments"]) {
            comments.push_back(ParseCommentItem(c));
        }
    } catch (const std::exception&) {
        return {};
    }

    return comments;
}

CommentsPage NeteaseClient::GetLatestComments(int64_t songId, int limit, int offset) {
    CommentsPage page;
    if (songId <= 0) {
        return page;
    }

    std::wstring path = L"/weapi/v1/resource/comments/R_SO_4_" + std::to_wstring(songId);
    nlohmann::json payload = {
        {"rid", "R_SO_4_" + std::to_string(songId)},
        {"limit", limit},
        {"offset", offset},
        {"beforeTime", 0},
        {"csrf_token", ""}
    };

    std::string body = m_impl->HttpPostWeapi(path, payload.dump());
    if (body.empty()) {
        return page;
    }

    try {
        nlohmann::json j = nlohmann::json::parse(body);
        if (j.value("code", 0) != 200 || !j.contains("comments") || !j["comments"].is_array()) {
            return page;
        }

        // "total" is the thread's overall comment count, not this page's size; "more" flags
        // whether further pages exist.
        page.totalCount = j.value("total", 0);
        page.hasMore = j.value("more", false);

        for (const auto& c : j["comments"]) {
            page.comments.push_back(ParseCommentItem(c));
        }
    } catch (const std::exception&) {
        return CommentsPage{};
    }

    return page;
}

FloorCommentsResult NeteaseClient::GetFloorComments(
    int64_t songId,
    int64_t parentCommentId,
    int64_t cursorTime,
    int limit
) {
    FloorCommentsResult result;
    if (songId <= 0 || parentCommentId <= 0) {
        return result;
    }

    std::wstring path = L"/weapi/resource/comment/floor/get";
    nlohmann::json payload = {
        {"parentCommentId", parentCommentId},
        {"threadId", "R_SO_4_" + std::to_string(songId)},
        {"time", cursorTime},
        {"limit", limit},
        {"csrf_token", ""}
    };

    std::string body = m_impl->HttpPostWeapi(path, payload.dump());
    if (body.empty()) {
        return result;
    }

    try {
        nlohmann::json j = nlohmann::json::parse(body);
        if (j.value("code", 0) != 200 || !j.contains("data") || !j["data"].is_object()) {
            return result;
        }

        const auto& d = j["data"];
        result.totalCount = d.value("totalCount", int32_t(0));
        result.hasMore = d.value("hasMore", false);
        result.nextTime = d.value("time", int64_t(-1));

        if (d.contains("comments") && d["comments"].is_array()) {
            for (const auto& c : d["comments"]) {
                result.comments.push_back(ParseCommentItem(c, parentCommentId));
            }
        }
    } catch (const std::exception&) {
        return result;
    }

    return result;
}

LyricsData NeteaseClient::GetLyric(int64_t songId) {
    LyricsData result;
    if (songId <= 0) {
        return result;
    }

    // Request both line-synced (lv) and syllable-synced (yv) lyrics from NetEase.
    std::wstring path = L"/weapi/song/lyric";
    nlohmann::json payload = {
        {"id", songId},
        {"os", "pc"},
        {"lv", -1},
        {"kv", -1},
        {"tv", -1},
        {"rv", -1},
        {"yv", -1},
        {"csrf_token", ""}
    };

    std::string body = m_impl->HttpPostWeapi(path, payload.dump());
    if (body.empty()) {
        return result;
    }

    try {
        nlohmann::json j = nlohmann::json::parse(body);
        if (j.value("code", 0) != 200) {
            return result;
        }
        if (j.value("nolyric", false) || j.value("uncollected", false)) {
            return result;
        }

        if (j.contains("yrc") && j["yrc"].is_object()) {
            const std::string yrcText = j["yrc"].value("lyric", "");
            if (!yrcText.empty()) {
                LyricsData parsed = ParseYrc(yrcText);
                if (parsed.valid) {
                    return parsed;
                }
            }
        }

        if (j.contains("lrc") && j["lrc"].is_object()) {
            const std::string lrcText = j["lrc"].value("lyric", "");
            if (!lrcText.empty()) {
                LyricsData parsed = ParseLrc(lrcText);
                if (parsed.valid) {
                    return parsed;
                }
            }
        }
    } catch (const std::exception&) {
        return LyricsData{};
    }

    return result;
}

} // namespace spotcloud::netease
