#include "qqmusic_client.h"
#include "winhttp_utils.h"
#include "crypto.h"
#include "song_matcher.h"
#include "utils/string_utils.h"

#include <windows.h>
#include <winhttp.h>

#include <cstdlib>
#include <nlohmann/json.hpp>

namespace spotcloud::netease {

namespace {

constexpr const wchar_t* kSearchHost = L"u6.y.qq.com";
constexpr const wchar_t* kLyricHost = L"c.y.qq.com";

constexpr const wchar_t* kMobileUserAgent = L"QQMusic 20080508(android)";
constexpr const wchar_t* kBrowserUserAgent =
    L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/125.0.0.0 Safari/537.36";

constexpr const wchar_t* kMobileSearchHeaders =
    L"Accept: */*\r\n"
    L"Accept-Encoding: gzip\r\n"
    L"Content-Type: application/x-www-form-urlencoded\r\n";

constexpr const wchar_t* kDesktopSearchHeaders =
    L"Accept: application/json, text/plain, */*\r\n"
    L"Accept-Encoding: gzip\r\n"
    L"Content-Type: application/json\r\n"
    L"Referer: https://c.y.qq.com/\r\n";

constexpr const wchar_t* kLyricHeaders =
    L"Accept: application/json, text/plain, */*\r\n"
    L"Accept-Encoding: gzip\r\n"
    L"Referer: https://c.y.qq.com/\r\n";

std::string StripEmHighlight(std::string text) {
    auto eraseAll = [&text](std::string_view marker) {
        size_t pos = 0;
        while ((pos = text.find(marker, pos)) != std::string::npos) {
            text.erase(pos, marker.size());
        }
    };
    eraseAll("<em>");
    eraseAll("</em>");
    return text;
}

void AppendSongItem(const nlohmann::json& item, std::vector<QqMusicSong>& out) {
    if (!item.is_object()) {
        return;
    }

    std::string mid = item.value("mid", "");
    if (!mid.empty()) {
        QqMusicSong song;
        song.mid = std::move(mid);
        std::string rawName = item.value("name", "");
        if (rawName.empty()) {
            rawName = item.value("title", "");
        }
        song.name = spotcloud::utils::ToSimplifiedChinese(
            spotcloud::utils::Utf8ToUtf16(StripEmHighlight(std::move(rawName))));
        const int64_t intervalSec = item.value("interval", int64_t(0));
        song.durationMs = (intervalSec > 0) ? (intervalSec * 1000) : 0;

        if (item.contains("singer") && item["singer"].is_array()) {
            std::wstring artists;
            for (const auto& s : item["singer"]) {
                if (!s.is_object()) continue;
                std::string artistUtf8 = StripEmHighlight(s.value("name", ""));
                if (artistUtf8.empty()) continue;
                if (!artists.empty()) artists += L", ";
                artists += spotcloud::utils::ToSimplifiedChinese(spotcloud::utils::Utf8ToUtf16(artistUtf8));
            }
            song.artists = std::move(artists);
        }

        out.push_back(std::move(song));
    }

    if (item.contains("grp") && item["grp"].is_array()) {
        for (const auto& sub : item["grp"]) {
            AppendSongItem(sub, out);
        }
    }
}

std::vector<QqMusicSong> ParseSearchList(const nlohmann::json& arr, int limit) {
    std::vector<QqMusicSong> results;
    if (!arr.is_array()) {
        return results;
    }
    for (const auto& item : arr) {
        AppendSongItem(item, results);
        if (limit > 0 && static_cast<int>(results.size()) >= limit) {
            results.resize(static_cast<size_t>(limit));
            break;
        }
    }
    return results;
}

} // namespace

std::string DecodeHtmlEntitiesUtf8(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    size_t i = 0;
    while (i < input.size()) {
        if (input[i] == '&') {
            auto matchAndAdvance = [&](std::string_view entity, char replacement) -> bool {
                if (input.substr(i, entity.size()) == entity) {
                    out.push_back(replacement);
                    i += entity.size();
                    return true;
                }
                return false;
            };
            if (matchAndAdvance("&apos;", '\'') ||
                matchAndAdvance("&#39;", '\'') ||
                matchAndAdvance("&#x27;", '\'') ||
                matchAndAdvance("&quot;", '"') ||
                matchAndAdvance("&#34;", '"') ||
                matchAndAdvance("&amp;", '&') ||
                matchAndAdvance("&#38;", '&') ||
                matchAndAdvance("&lt;", '<') ||
                matchAndAdvance("&gt;", '>') ||
                matchAndAdvance("&nbsp;", ' ') ||
                matchAndAdvance("&#10;", '\n') ||
                matchAndAdvance("&#13;", '\r')) {
                continue;
            }
        }
        out.push_back(input[i]);
        ++i;
    }
    return out;
}

std::optional<QqMusicSong> SelectQqMusicMatch(
    const std::vector<QqMusicSong>& candidates,
    int64_t targetDurationMs,
    const std::wstring& targetTitle,
    const std::wstring& targetArtist
) {
    if (candidates.empty()) {
        return std::nullopt;
    }
    if (targetDurationMs > 0) {
        for (const auto& cand : candidates) {
            if (cand.durationMs > 0 &&
                std::llabs(cand.durationMs - targetDurationMs) < kMatchDurationToleranceMs &&
                SongMatchesTitleAndArtist(cand.name, cand.artists, targetTitle, targetArtist)) {
                return cand;
            }
        }
        return std::nullopt;
    }
    for (const auto& cand : candidates) {
        if (SongMatchesTitleAndArtist(cand.name, cand.artists, targetTitle, targetArtist)) {
            return cand;
        }
    }
    return std::nullopt;
}

class QqMusicClient::Impl {
public:
    Impl() {
        m_mobileSession = OpenWinHttpSession(kMobileUserAgent, 4000, 4000, 8000, true);
        if (m_mobileSession) {
            m_mobileSearchConnect = ::WinHttpConnect(m_mobileSession, kSearchHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
        }

        m_browserSession = OpenWinHttpSession(kBrowserUserAgent, 4000, 4000, 8000, true);
        if (m_browserSession) {
            m_browserSearchConnect = ::WinHttpConnect(m_browserSession, kSearchHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
            m_browserLyricConnect = ::WinHttpConnect(m_browserSession, kLyricHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
        }
    }

    std::vector<QqMusicSong> SearchMobile(const std::string& keywordUtf8, int limit) {
        const std::string reqKey = "music.search.SearchCgiService.DoSearchForQQMusicMobile";
        const int pageSize = (limit > 0) ? limit : 15;

        nlohmann::json payload = {
            {"comm", {
                {"ct", "11"},
                {"v", "20080508"},
                {"tmeLoginType", "0"},
                {"tmeLoginMethod", "0"}
            }},
            {reqKey, {
                {"module", "music.search.SearchCgiService"},
                {"method", "DoSearchForQQMusicMobile"},
                {"param", {
                    {"query", keywordUtf8},
                    {"highlight", 1},
                    {"searchid", ""},
                    {"sub_searchid", 0},
                    {"search_type", 0},
                    {"nqc_flag", 0},
                    {"sin", 0},
                    {"ein", 30},
                    {"page_num", 1},
                    {"num_per_page", pageSize},
                    {"cat", 2},
                    {"grp", 1},
                    {"remoteplace", ""},
                    {"from", ""},
                    {"multi_zhida", 1},
                    {"sem", 0},
                    {"related_data", ""},
                    {"ambi_data", ""}
                }}
            }}
        };

        std::string body = payload.dump();
        std::string resp = ExecuteWinHttpRequest(
            m_mobileSearchConnect, L"POST", L"/cgi-bin/musicu.fcg", kMobileSearchHeaders, &body);
        if (resp.empty()) {
            return {};
        }

        try {
            nlohmann::json j = nlohmann::json::parse(resp);
            if (j.value("code", -1) != 0 || !j.contains(reqKey) || !j[reqKey].is_object()) {
                return {};
            }
            const auto& reqObj = j[reqKey];
            if (reqObj.value("code", -1) != 0 || !reqObj.contains("data")) {
                return {};
            }
            const auto& data = reqObj["data"];
            if (data.value("code", -1) != 0 || !data.contains("body")) {
                return {};
            }
            const auto& respBody = data["body"];
            if (respBody.contains("item_song")) {
                return ParseSearchList(respBody["item_song"], limit);
            }
        } catch (const std::exception&) {
            return {};
        }
        return {};
    }

    std::vector<QqMusicSong> SearchDesktop(const std::string& keywordUtf8, int limit) {
        const int pageSize = (limit > 0) ? limit : 15;
        nlohmann::json payload = {
            {"req_1", {
                {"module", "music.search.SearchCgiService"},
                {"method", "DoSearchForQQMusicDesktop"},
                {"param", {
                    {"num_per_page", std::to_string(pageSize)},
                    {"page_num", "1"},
                    {"query", keywordUtf8},
                    {"search_type", 0}
                }}
            }}
        };

        std::string body = payload.dump();
        std::string resp = ExecuteWinHttpRequest(
            m_browserSearchConnect, L"POST", L"/cgi-bin/musicu.fcg", kDesktopSearchHeaders, &body);
        if (resp.empty()) {
            return {};
        }

        try {
            nlohmann::json j = nlohmann::json::parse(resp);
            if (j.value("code", -1) != 0 || !j.contains("req_1") || !j["req_1"].is_object()) {
                return {};
            }
            const auto& req1 = j["req_1"];
            if (req1.value("code", -1) != 0 || !req1.contains("data")) {
                return {};
            }
            const auto& data = req1["data"];
            if (data.value("code", -1) != 0 || !data.contains("body")) {
                return {};
            }
            const auto& respBody = data["body"];
            if (respBody.contains("song") && respBody["song"].is_object() &&
                respBody["song"].contains("list")) {
                return ParseSearchList(respBody["song"]["list"], limit);
            }
        } catch (const std::exception&) {
            return {};
        }
        return {};
    }

    std::string FetchLyricJson(const std::wstring& path) {
        return ExecuteWinHttpRequest(m_browserLyricConnect, L"GET", path, kLyricHeaders, nullptr);
    }

private:
    ScopedHInternet m_mobileSession;
    ScopedHInternet m_mobileSearchConnect;
    ScopedHInternet m_browserSession;
    ScopedHInternet m_browserSearchConnect;
    ScopedHInternet m_browserLyricConnect;
};

QqMusicClient::QqMusicClient() : m_impl(std::make_unique<Impl>()) {}
QqMusicClient::~QqMusicClient() = default;
QqMusicClient::QqMusicClient(QqMusicClient&&) noexcept = default;
QqMusicClient& QqMusicClient::operator=(QqMusicClient&&) noexcept = default;

std::vector<QqMusicSong> QqMusicClient::SearchSongs(const std::wstring& keyword, int limit) {
    if (keyword.empty()) {
        return {};
    }
    const std::wstring simplified = spotcloud::utils::ToSimplifiedChinese(keyword);
    const std::string keywordUtf8 = spotcloud::utils::Utf16ToUtf8(simplified);
    if (keywordUtf8.empty()) {
        return {};
    }

    auto results = m_impl->SearchMobile(keywordUtf8, limit);
    if (results.empty()) {
        results = m_impl->SearchDesktop(keywordUtf8, limit);
    }
    return results;
}

LyricsData QqMusicClient::GetLyric(const std::string& songMid) {
    LyricsData result;
    if (songMid.empty()) {
        return result;
    }

    const std::string encodedMid = spotcloud::utils::UrlEncode(songMid);
    const std::wstring path = L"/lyric/fcgi-bin/fcg_query_lyric_new.fcg?songmid=" +
                              spotcloud::utils::Utf8ToUtf16(encodedMid) +
                              L"&g_tk=5381&format=json&inCharset=utf8&outCharset=utf-8&notice=0&platform=yqq&needNewCode=0";

    const std::string resp = m_impl->FetchLyricJson(path);
    if (resp.empty()) {
        return result;
    }

    try {
        nlohmann::json j = nlohmann::json::parse(resp);
        if (j.value("retcode", -1) != 0) {
            return result;
        }
        const std::string encodedLyric = j.value("lyric", "");
        if (encodedLyric.empty()) {
            return result;
        }
        const std::vector<uint8_t> decodedBytes = Base64Decode(encodedLyric);
        if (decodedBytes.empty()) {
            return result;
        }
        std::string rawLrc(reinterpret_cast<const char*>(decodedBytes.data()), decodedBytes.size());
        std::string cleanLrc = DecodeHtmlEntitiesUtf8(rawLrc);
        return ParseLrc(cleanLrc);
    } catch (const std::exception&) {
        return LyricsData{};
    }
}

LyricsData QqMusicClient::SearchAndGetLyric(
    const std::wstring& keyword,
    int64_t targetDurationMs,
    const std::wstring& targetTitle,
    const std::wstring& targetArtist
) {
    const auto candidates = SearchSongs(keyword, 15);
    const auto matched = SelectQqMusicMatch(candidates, targetDurationMs, targetTitle, targetArtist);
    if (!matched.has_value()) {
        return LyricsData{};
    }
    return GetLyric(matched->mid);
}

} // namespace spotcloud::netease
