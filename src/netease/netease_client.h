#pragma once

#include <string>
#include <vector>
#include <optional>
#include <cstdint>
#include <memory>

#include "song_matcher.h"
#include "lyric_data.h"

namespace spotcloud::netease {

// Single comment data model
struct CommentItem {
    int64_t commentId = 0;
    std::wstring userName;
    std::string userAvatarUrl;
    std::wstring content;
    int64_t timeMs = 0;
    int32_t likedCount = 0;
    int32_t replyCount = 0;
    bool liked = false;
    std::wstring beRepliedUser;
    int64_t beRepliedCommentId = 0;
    std::wstring location;
    std::wstring timeStr;

    // Render/layout cache (populated lazily on UI thread, invalidated on width/content change)
    mutable float cachedExpandedWidth = 0.0f;
    mutable float cachedExpandedHeight = 0.0f;
    mutable size_t cachedExpandedContentLen = 0;
    mutable float cachedSubWidth = 0.0f;
    mutable float cachedSubHeight = 0.0f;
    mutable size_t cachedSubContentLen = 0;
    mutable int64_t cachedTimeMs = -1;
    mutable std::wstring cachedTimeStr;
    mutable std::wstring cachedFormattedTime;
    mutable bool cachedTimeValid = false;
};

// Floor / sub-comments (楼中楼) query result
struct FloorCommentsResult {
    std::vector<CommentItem> comments;
    int32_t totalCount = 0;
    bool hasMore = false;
    int64_t nextTime = -1;
};

// One page of the root comment list. totalCount is the server-reported total for the whole
// thread (the "全部评论 (N)" number), independent of how many items this page carries.
struct CommentsPage {
    std::vector<CommentItem> comments;
    int32_t totalCount = 0;
    bool hasMore = false;
};

// NetEase WinHTTP Client with Weapi encryption and anti-spider defense
class NeteaseClient {
public:
    NeteaseClient();
    ~NeteaseClient();

    // Non-copyable, movable
    NeteaseClient(const NeteaseClient&) = delete;
    NeteaseClient& operator=(const NeteaseClient&) = delete;
    NeteaseClient(NeteaseClient&&) noexcept;
    NeteaseClient& operator=(NeteaseClient&&) noexcept;

    // Search for songs by keyword query (limit defaults to 6)
    // Uses plain cloudsearch GET with automatic curl.exe fallback on -462 or network failure
    [[nodiscard]] std::vector<CandidateSong> SearchSongs(const std::wstring& keyword, int limit = 6);

    // Retrieve hot comments (神评) for a song
    [[nodiscard]] std::vector<CommentItem> GetHotComments(int64_t songId, int limit = 20, int offset = 0);

    // Retrieve latest time-sorted comments for a song with pagination.
    // The returned page also carries the thread's real total from the server.
    [[nodiscard]] CommentsPage GetLatestComments(int64_t songId, int limit = 20, int offset = 0);

    // Retrieve floor sub-comments (楼中楼) for a parent comment
    [[nodiscard]] FloorCommentsResult GetFloorComments(
        int64_t songId,
        int64_t parentCommentId,
        int64_t cursorTime = -1,
        int limit = 20
    );

    // Retrieve synchronized lyrics for a song (prefers YRC, falls back to LRC)
    [[nodiscard]] LyricsData GetLyric(int64_t songId);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace spotcloud::netease
