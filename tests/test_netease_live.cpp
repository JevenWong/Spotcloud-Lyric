#include <iostream>
#include <string>
#include <vector>

#include "netease/netease_client.h"
#include "netease/qqmusic_client.h"
#include "netease/song_matcher.h"
#include "netease/title_cleaner.h"
#include "utils/string_utils.h"

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "  SpotCloud Native - NetEase Live Probe " << std::endl;
    std::cout << "========================================" << std::endl;

    spotcloud::netease::NeteaseClient client;

    // 1. Live Search Test
    std::wstring query = L"晴天 周杰伦";
    std::cout << "[LIVE] Searching for: " << spotcloud::utils::Utf16ToUtf8(query) << "... " << std::flush;
    auto candidates = client.SearchSongs(query, 6);
    std::cout << "Found " << candidates.size() << " candidates." << std::endl;

    if (candidates.empty()) {
        std::cerr << "  [WARN] Search returned 0 candidates (network or anti-spider barrier)." << std::endl;
    } else {
        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto& c = candidates[i];
            std::cout << "  [" << (i + 1) << "] ID: " << c.id
                      << " | Title: " << spotcloud::utils::Utf16ToUtf8(c.name)
                      << " | Artist: " << spotcloud::utils::Utf16ToUtf8(c.artists)
                      << " | Album: " << spotcloud::utils::Utf16ToUtf8(c.album)
                      << " | Duration: " << c.durationMs << "ms" << std::endl;
        }

        // Test 4-Tier Matcher against live candidates
        auto best = spotcloud::netease::SelectBestMatch(candidates, L"叶惠美", 269733);
        if (best.has_value()) {
            std::cout << "  [PASS] SelectBestMatch selected ID " << best->id
                      << " (" << spotcloud::utils::Utf16ToUtf8(best->name) << ")" << std::endl;
        }
    }

    // 2. Live Hot Comments Test (Song: 周杰伦 - 晴天, ID: 186016)
    int64_t targetSongId = 186016;
    std::cout << "\n[LIVE] Fetching hot comments for Song ID " << targetSongId << "... " << std::flush;
    auto hotComments = client.GetHotComments(targetSongId, 5, 0);
    std::cout << "Retrieved " << hotComments.size() << " hot comments." << std::endl;

    int64_t parentCommentIdForFloor = 0;
    if (!hotComments.empty()) {
        for (size_t i = 0; i < hotComments.size(); ++i) {
            const auto& c = hotComments[i];
            std::cout << "  [" << (i + 1) << "] " << spotcloud::utils::Utf16ToUtf8(c.userName)
                      << " (Likes: " << c.likedCount << ", Replies: " << c.replyCount << "): "
                      << spotcloud::utils::Utf16ToUtf8(c.content.substr(0, 40))
                      << (c.content.size() > 40 ? "..." : "") << std::endl;
            if (c.replyCount > 0 && parentCommentIdForFloor == 0) {
                parentCommentIdForFloor = c.commentId;
            }
        }
    } else {
        std::cout << "  [INFO] No hot comments returned or song has 0 comments." << std::endl;
    }

    // 3. Live Latest Comments Test
    std::cout << "\n[LIVE] Fetching latest comments for Song ID " << targetSongId << "... " << std::flush;
    auto latestPage = client.GetLatestComments(targetSongId, 5, 0);
    std::cout << "Retrieved " << latestPage.comments.size() << " latest comments (thread total "
              << latestPage.totalCount << ")." << std::endl;
    for (const auto& c : latestPage.comments) {
        if (c.replyCount > 0 && parentCommentIdForFloor == 0) {
            parentCommentIdForFloor = c.commentId;
        }
    }

    if (parentCommentIdForFloor == 0) {
        // Try searching for Cruel Summer / Taylor Swift
        auto cand = client.SearchSongs(L"Cruel Summer Taylor Swift", 3);
        if (!cand.empty()) {
            std::cout << "Checking Taylor Swift song ID " << cand[0].id << std::endl;
            auto h = client.GetHotComments(cand[0].id, 10, 0);
            std::cout << "Cruel summer hot comments: " << h.size() << std::endl;
            for (const auto& c : h) {
                std::cout << "Comment " << c.commentId << " replyCount: " << c.replyCount << std::endl;
                if (c.replyCount > 0) {
                    targetSongId = cand[0].id;
                    parentCommentIdForFloor = c.commentId;
                    break;
                }
            }
        }
    }

    // 4. Live Floor Comments Test
    std::cout << "\n[LIVE] Fetching floor sub-comments for 1606294810..." << std::endl;
    auto floorRes = client.GetFloorComments(1382576173, 1606294810, -1, 10);
    std::cout << "Retrieved " << floorRes.comments.size() << " sub-comments." << std::endl;
    for (size_t i = 0; i < floorRes.comments.size(); ++i) {
        std::cout << "  Sub [" << (i+1) << "] " << spotcloud::utils::Utf16ToUtf8(floorRes.comments[i].userName);
        if (!floorRes.comments[i].beRepliedUser.empty()) {
            std::cout << " (replying to " << spotcloud::utils::Utf16ToUtf8(floorRes.comments[i].beRepliedUser) << ")";
        }
        std::cout << ": " << spotcloud::utils::Utf16ToUtf8(floorRes.comments[i].content) << std::endl;
    }

    // 5. Live Lyrics Test (LRC + YRC)
    std::cout << "\n[LIVE] Fetching lyrics for Song ID 186016 (LRC)... " << std::flush;
    auto lyrics = client.GetLyric(186016);
    std::cout << "valid=" << (lyrics.valid ? "true" : "false")
              << ", lines=" << lyrics.lines.size() << std::endl;
    for (size_t i = 0; i < std::min<size_t>(5, lyrics.lines.size()); ++i) {
        std::cout << "  [" << lyrics.lines[i].startMs << "ms] "
                  << spotcloud::utils::Utf16ToUtf8(lyrics.lines[i].text) << std::endl;
    }

    std::cout << "\n[LIVE] Fetching lyrics for Song ID 1382576173 (YRC)... " << std::flush;
    auto yrcLyrics = client.GetLyric(1382576173);
    std::cout << "valid=" << (yrcLyrics.valid ? "true" : "false")
              << ", lines=" << yrcLyrics.lines.size() << std::endl;
    for (size_t i = 0; i < std::min<size_t>(6, yrcLyrics.lines.size()); ++i) {
        std::cout << "  [" << yrcLyrics.lines[i].startMs << ".." << yrcLyrics.lines[i].endMs << "ms] "
                  << spotcloud::utils::Utf16ToUtf8(yrcLyrics.lines[i].text) << std::endl;
    }

    // 6. Live QQ Music LRC Fallback Test
    spotcloud::netease::QqMusicClient qqClient;
    std::cout << "\n[LIVE] Fetching QQ Music LRC for 'Cruel Summer Taylor Swift' (178427ms)... " << std::flush;
    auto qqLyrics = qqClient.SearchAndGetLyric(
        L"Cruel Summer Taylor Swift", 178427, L"Cruel Summer", L"Taylor Swift");
    std::cout << "valid=" << (qqLyrics.valid ? "true" : "false")
              << ", lines=" << qqLyrics.lines.size() << std::endl;
    for (size_t i = 0; i < std::min<size_t>(5, qqLyrics.lines.size()); ++i) {
        std::cout << "  [" << qqLyrics.lines[i].startMs << "ms] "
                  << spotcloud::utils::Utf16ToUtf8(qqLyrics.lines[i].text) << std::endl;
    }

    std::cout << "\n========================================" << std::endl;
    std::cout << "  Live Probe Complete                   " << std::endl;
    std::cout << "========================================" << std::endl;
    return 0;
}
