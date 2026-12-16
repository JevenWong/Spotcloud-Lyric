#include "app/async_tasks.h"

#include "netease/title_cleaner.h"
#include "utils/string_utils.h"
#include "window/window.h"

namespace spotcloud::app {

namespace {

// Helper: Append compact NetEase thumbnail resize parameter (?param=200y200)
std::string AppendNetEaseThumbParam(const std::string& url) {
    if (url.empty()) return {};
    if (url.find("param=") != std::string::npos) return url;
    return url + (url.find('?') == std::string::npos ? "?param=200y200" : "&param=200y200");
}

// Helper: fetch hot + latest comments (and optionally lyrics) concurrently for one song.
// WinHTTP explicitly allows several threads to create separate requests on one connection
// handle, so the shared NeteaseClient session/connect handle is safe across threads.
void FetchCommentsAndLyrics(
    spotcloud::netease::NeteaseClient& client,
    int64_t songId,
    std::vector<spotcloud::netease::CommentItem>& hotOut,
    std::vector<spotcloud::netease::CommentItem>& latestOut,
    int32_t& latestTotalOut,
    spotcloud::netease::LyricsData* lyricsOut = nullptr) {

    std::vector<spotcloud::netease::CommentItem> latest;
    int32_t latestTotal = 0;
    spotcloud::netease::LyricsData lyrics;

    std::thread latestThread;
    std::thread lyricsThread;
    try {
        latestThread = std::thread([&client, songId, &latest, &latestTotal]() {
            try {
                auto page = client.GetLatestComments(songId, 20);
                latest = std::move(page.comments);
                latestTotal = page.totalCount;
            } catch (...) {
                // Keep the worker thread exception-free: an escaping exception would terminate.
            }
        });
        if (lyricsOut) {
            lyricsThread = std::thread([&client, songId, &lyrics]() {
                try {
                    lyrics = client.GetLyric(songId);
                } catch (...) {
                    lyrics = {};
                }
            });
        }
    } catch (...) {
        // Thread creation failed: join any started thread and degrade to serial requests.
        if (latestThread.joinable()) latestThread.join();
        if (lyricsThread.joinable()) lyricsThread.join();
        try { hotOut = client.GetHotComments(songId, 20); } catch (...) {}
        try {
            auto page = client.GetLatestComments(songId, 20);
            latestOut = std::move(page.comments);
            latestTotalOut = page.totalCount;
        } catch (...) {}
        if (lyricsOut) {
            try { *lyricsOut = client.GetLyric(songId); } catch (...) { *lyricsOut = {}; }
        }
        return;
    }

    try {
        hotOut = client.GetHotComments(songId, 20);
    } catch (...) {
        hotOut.clear();
    }
    latestThread.join();
    if (lyricsThread.joinable()) {
        lyricsThread.join();
    }
    latestOut = std::move(latest);
    latestTotalOut = latestTotal;
    if (lyricsOut) {
        *lyricsOut = std::move(lyrics);
    }
}

} // namespace

AsyncTaskDispatcher::AsyncContext::AsyncContext()
    : coverSession(spotcloud::netease::OpenWinHttpSession(
          L"Mozilla/5.0 SpotCloud/1.0", 4000, 4000, 8000, false)) {}

AsyncTaskDispatcher::AsyncTaskDispatcher()
    : m_ctx(std::make_shared<AsyncContext>()) {}

AsyncTaskDispatcher::~AsyncTaskDispatcher() {
    Cancel();
}

void AsyncTaskDispatcher::Cancel() noexcept {
    if (m_ctx) {
        m_ctx->cancelled.store(true);
    }
}

void AsyncTaskDispatcher::StartSearchAndMatch(
    HWND hwnd,
    std::wstring trackKey,
    std::wstring title,
    std::wstring artist,
    std::wstring album,
    int64_t durationMs) const {

    LaunchDetached([hwnd,
                    trackKey = std::move(trackKey),
                    title = std::move(title),
                    artist = std::move(artist),
                    album = std::move(album),
                    durationMs](AsyncContext& ctx) mutable {
        auto payload = std::make_unique<NetEaseAsyncPayload>();
        payload->type = NetEaseMsgType::SearchCompleted;
        payload->trackKey = std::move(trackKey);

        std::wstring clean = spotcloud::netease::CleanTitle(title);
        std::wstring query = artist.empty() ? clean : (clean + L" " + artist);

        // Convert search query and individual match keywords to Simplified Chinese
        std::wstring simplifiedQuery = spotcloud::utils::ToSimplifiedChinese(query);
        std::wstring simplifiedTitle = spotcloud::utils::ToSimplifiedChinese(title);
        std::wstring simplifiedCleanTitle = spotcloud::utils::ToSimplifiedChinese(clean);
        std::wstring simplifiedArtist = spotcloud::utils::ToSimplifiedChinese(artist);

        auto candidates = ctx.neteaseClient.SearchSongs(simplifiedQuery, spotcloud::render::kCandidateFetchLimit);
        if (ctx.cancelled.load()) return;
        if (candidates.empty() && !simplifiedTitle.empty()) {
            candidates = ctx.neteaseClient.SearchSongs(simplifiedTitle, spotcloud::render::kCandidateFetchLimit);
        }
        if (ctx.cancelled.load()) return;

        payload->candidates = candidates;
        if (!candidates.empty()) {
            const auto matchRes = spotcloud::netease::SelectBestMatchDetailed(
                candidates, album, durationMs, simplifiedCleanTitle, simplifiedArtist);
            payload->matchedSong = matchRes.song;

            if (matchRes.song.has_value()) {
                payload->songId = matchRes.song->id;
                int32_t latestTotal = 0;
                const bool neteaseMatched = (durationMs > 0)
                    ? matchRes.matchedWithinDuration
                    : matchRes.matchedTitleAndArtist;

                if (neteaseMatched) {
                    FetchCommentsAndLyrics(
                        ctx.neteaseClient,
                        matchRes.song->id,
                        payload->hotComments,
                        payload->latestComments,
                        latestTotal,
                        &payload->lyrics);
                    if (ctx.cancelled.load()) return;
                    if (!payload->lyrics.valid) {
                        payload->lyrics = ctx.qqMusicClient.SearchAndGetLyric(
                            simplifiedQuery, durationMs, simplifiedCleanTitle, simplifiedArtist);
                    }
                } else {
                    spotcloud::netease::LyricsData qqLyrics;
                    std::thread qqThread;
                    try {
                        qqThread = std::thread(
                            [&ctx, &simplifiedQuery, durationMs, &simplifiedCleanTitle, &simplifiedArtist, &qqLyrics]() {
                                try {
                                    qqLyrics = ctx.qqMusicClient.SearchAndGetLyric(
                                        simplifiedQuery, durationMs, simplifiedCleanTitle, simplifiedArtist);
                                } catch (...) {
                                    qqLyrics = {};
                                }
                            });
                    } catch (...) {
                    }

                    FetchCommentsAndLyrics(
                        ctx.neteaseClient,
                        matchRes.song->id,
                        payload->hotComments,
                        payload->latestComments,
                        latestTotal,
                        nullptr);

                    if (qqThread.joinable()) {
                        qqThread.join();
                        payload->lyrics = std::move(qqLyrics);
                    } else if (!ctx.cancelled.load()) {
                        payload->lyrics = ctx.qqMusicClient.SearchAndGetLyric(
                            simplifiedQuery, durationMs, simplifiedCleanTitle, simplifiedArtist);
                    }
                }

                payload->total = latestTotal;
                payload->hasLyricsFetch = true;
            }
        } else {
            payload->lyrics = ctx.qqMusicClient.SearchAndGetLyric(
                simplifiedQuery, durationMs, simplifiedCleanTitle, simplifiedArtist);
            payload->hasLyricsFetch = true;
        }

        if (ctx.cancelled.load()) return;
        PostAppPayload(hwnd, spotcloud::window::WM_APP_NETEASE_UPDATE, std::move(payload));
    });
}

void AsyncTaskDispatcher::StartFetchComments(
    HWND hwnd,
    std::wstring trackKey,
    int64_t songId,
    std::optional<spotcloud::netease::CandidateSong> matchedSong,
    std::vector<spotcloud::netease::CandidateSong> candidates) const {

    LaunchDetached([hwnd,
                    trackKey = std::move(trackKey),
                    songId,
                    matchedSong = std::move(matchedSong),
                    candidates = std::move(candidates)](AsyncContext& ctx) mutable {
        auto payload = std::make_unique<NetEaseAsyncPayload>();
        payload->type = NetEaseMsgType::CommentsLoaded;
        payload->songId = songId;
        payload->trackKey = std::move(trackKey);

        int32_t latestTotal = 0;
        FetchCommentsAndLyrics(
            ctx.neteaseClient,
            songId,
            payload->hotComments,
            payload->latestComments,
            latestTotal);
        if (ctx.cancelled.load()) return;

        payload->total = latestTotal;
        payload->matchedSong = std::move(matchedSong);
        payload->candidates = std::move(candidates);

        PostAppPayload(hwnd, spotcloud::window::WM_APP_NETEASE_UPDATE, std::move(payload));
    });
}

void AsyncTaskDispatcher::StartFetchLyrics(HWND hwnd, std::wstring trackKey, int64_t songId) const {
    if (songId <= 0) {
        return;
    }

    LaunchDetached([hwnd, trackKey = std::move(trackKey), songId](AsyncContext& ctx) mutable {
        auto payload = std::make_unique<LyricsAsyncPayload>();
        payload->songId = songId;
        payload->trackKey = std::move(trackKey);
        payload->lyrics = ctx.neteaseClient.GetLyric(songId);
        if (ctx.cancelled.load()) return;

        PostAppPayload(hwnd, spotcloud::window::WM_APP_LYRICS_LOADED, std::move(payload));
    });
}

void AsyncTaskDispatcher::StartFetchCover(HWND hwnd, std::wstring trackKey, std::string picUrl) const {
    std::string thumbUrl = AppendNetEaseThumbParam(picUrl);
    if (thumbUrl.empty()) {
        return;
    }

    LaunchDetached([hwnd, trackKey = std::move(trackKey), thumbUrl = std::move(thumbUrl)](AsyncContext& ctx) mutable {
        auto bytes = spotcloud::netease::DownloadWinHttpUrlBytes(ctx.coverSession, thumbUrl);
        if (ctx.cancelled.load() || bytes.empty()) return;

        auto payload = std::make_unique<NetEaseAsyncPayload>();
        payload->type = NetEaseMsgType::CoverLoaded;
        payload->trackKey = std::move(trackKey);
        payload->imageBytes = std::move(bytes);

        PostAppPayload(hwnd, spotcloud::window::WM_APP_NETEASE_UPDATE, std::move(payload));
    });
}

void AsyncTaskDispatcher::StartFetchMoreComments(
    HWND hwnd,
    int64_t songId,
    spotcloud::render::RenderState::CommentTab tab,
    int offset,
    int limit) const {

    LaunchDetached([hwnd, songId, tab, offset, limit](AsyncContext& ctx) {
        auto payload = std::make_unique<NetEaseAsyncPayload>();
        payload->type = NetEaseMsgType::MoreCommentsLoaded;
        payload->songId = songId;
        payload->targetTab = tab;

        std::vector<spotcloud::netease::CommentItem> items;
        if (tab == spotcloud::render::RenderState::CommentTab::Hot) {
            items = ctx.neteaseClient.GetHotComments(songId, limit, offset);
        } else {
            auto page = ctx.neteaseClient.GetLatestComments(songId, limit, offset);
            items = std::move(page.comments);
        }
        if (ctx.cancelled.load()) return;

        payload->moreComments = std::move(items);
        PostAppPayload(hwnd, spotcloud::window::WM_APP_NETEASE_UPDATE, std::move(payload));
    });
}

void AsyncTaskDispatcher::StartFetchSubComments(HWND hwnd, int64_t songId, int64_t parentCommentId) const {
    LaunchDetached([hwnd, songId, parentCommentId](AsyncContext& ctx) {
        auto payload = std::make_unique<NetEaseAsyncPayload>();
        payload->type = NetEaseMsgType::SubCommentsLoaded;
        payload->songId = songId;
        payload->parentCommentId = parentCommentId;

        auto floorRes = ctx.neteaseClient.GetFloorComments(songId, parentCommentId, -1, 20);
        if (ctx.cancelled.load()) return;

        payload->subComments = std::move(floorRes.comments);
        payload->total = floorRes.totalCount;
        payload->nextTime = floorRes.nextTime;
        payload->hasMore = floorRes.hasMore;

        PostAppPayload(hwnd, spotcloud::window::WM_APP_NETEASE_UPDATE, std::move(payload));
    });
}

void AsyncTaskDispatcher::StartFetchMoreSubComments(
    HWND hwnd,
    int64_t songId,
    int64_t parentCommentId,
    int64_t cursorTime,
    int limit) const {

    LaunchDetached([hwnd, songId, parentCommentId, cursorTime, limit](AsyncContext& ctx) {
        auto payload = std::make_unique<NetEaseAsyncPayload>();
        payload->type = NetEaseMsgType::MoreSubCommentsLoaded;
        payload->songId = songId;
        payload->parentCommentId = parentCommentId;

        auto floorRes = ctx.neteaseClient.GetFloorComments(songId, parentCommentId, cursorTime, limit);
        if (ctx.cancelled.load()) return;

        payload->moreComments = std::move(floorRes.comments);
        payload->nextTime = floorRes.nextTime;
        payload->hasMore = floorRes.hasMore;

        PostAppPayload(hwnd, spotcloud::window::WM_APP_NETEASE_UPDATE, std::move(payload));
    });
}

} // namespace spotcloud::app
