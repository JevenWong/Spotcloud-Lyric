#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "netease/lyric_data.h"
#include "netease/netease_client.h"
#include "netease/qqmusic_client.h"
#include "netease/song_matcher.h"
#include "netease/winhttp_utils.h"
#include "render/ui_components.h"

namespace spotcloud::app {

enum class NetEaseMsgType {
    SearchCompleted,
    CommentsLoaded,
    MoreCommentsLoaded,
    SubCommentsLoaded,
    MoreSubCommentsLoaded,
    CoverLoaded,
    Error
};

struct NetEaseAsyncPayload {
    NetEaseMsgType type;
    int64_t songId = 0;
    std::wstring trackKey;
    int64_t parentCommentId = 0;    // Sub-comment pages: which floor thread this page belongs to
    int64_t nextTime = -1;          // Sub-comment pages: cursor for the following page
    bool hasMore = false;           // Sub-comment pages: server-reported continuation flag
    std::vector<spotcloud::netease::CandidateSong> candidates;
    std::optional<spotcloud::netease::CandidateSong> matchedSong;
    std::vector<spotcloud::netease::CommentItem> hotComments;
    std::vector<spotcloud::netease::CommentItem> latestComments;
    std::vector<spotcloud::netease::CommentItem> moreComments;
    spotcloud::netease::LyricsData lyrics;
    bool hasLyricsFetch = false;
    spotcloud::render::RenderState::CommentTab targetTab = spotcloud::render::RenderState::CommentTab::Hot;
    std::vector<spotcloud::netease::CommentItem> subComments;
    std::vector<uint8_t> imageBytes;
    int32_t total = 0;
    std::wstring error;
};

struct LyricsAsyncPayload {
    int64_t songId = 0;
    std::wstring trackKey;
    spotcloud::netease::LyricsData lyrics;
};

// Transfers ownership of a heap-allocated payload across PostMessageW to the UI HWND.
template <typename T>
inline bool PostAppPayload(HWND hwnd, UINT msg, std::unique_ptr<T> payload) {
    if (!hwnd || !::IsWindow(hwnd)) {
        return false;
    }
    if (!::PostMessageW(hwnd, msg, reinterpret_cast<WPARAM>(payload.get()), 0)) {
        return false;
    }
    payload.release();
    return true;
}

// Dispatches detached background worker tasks for NetEase/QQMusic queries and cover downloads.
class AsyncTaskDispatcher {
public:
    struct AsyncContext {
        spotcloud::netease::NeteaseClient neteaseClient;
        spotcloud::netease::QqMusicClient qqMusicClient;
        spotcloud::netease::ScopedHInternet coverSession;
        std::atomic<bool> cancelled{false};

        AsyncContext();
    };

    AsyncTaskDispatcher();
    ~AsyncTaskDispatcher();

    AsyncTaskDispatcher(const AsyncTaskDispatcher&) = delete;
    AsyncTaskDispatcher& operator=(const AsyncTaskDispatcher&) = delete;

    void Cancel() noexcept;

    // Runs fn(AsyncContext&) on a detached worker thread guarded against cancellation and exceptions.
    // Returns false if std::thread creation threw.
    template <typename Fn>
    bool LaunchDetached(Fn&& fn) const {
        try {
            std::thread([ctx = m_ctx, fn = std::forward<Fn>(fn)]() mutable {
                try {
                    if (!ctx || ctx->cancelled.load()) {
                        return;
                    }
                    fn(*ctx);
                } catch (...) {
                    // Keep worker threads exception-free: escaping exceptions call std::terminate.
                }
            }).detach();
            return true;
        } catch (...) {
            return false;
        }
    }

    void StartSearchAndMatch(
        HWND hwnd,
        std::wstring trackKey,
        std::wstring title,
        std::wstring artist,
        std::wstring album,
        int64_t durationMs
    ) const;

    void StartFetchComments(
        HWND hwnd,
        std::wstring trackKey,
        int64_t songId,
        std::optional<spotcloud::netease::CandidateSong> matchedSong,
        std::vector<spotcloud::netease::CandidateSong> candidates
    ) const;

    void StartFetchLyrics(HWND hwnd, std::wstring trackKey, int64_t songId) const;
    void StartFetchCover(HWND hwnd, std::wstring trackKey, std::string picUrl) const;
    void StartFetchMoreComments(
        HWND hwnd,
        int64_t songId,
        spotcloud::render::RenderState::CommentTab tab,
        int offset,
        int limit = 10
    ) const;
    void StartFetchSubComments(HWND hwnd, int64_t songId, int64_t parentCommentId) const;
    void StartFetchMoreSubComments(
        HWND hwnd,
        int64_t songId,
        int64_t parentCommentId,
        int64_t cursorTime,
        int limit = 10
    ) const;

private:
    std::shared_ptr<AsyncContext> m_ctx;
};

} // namespace spotcloud::app
