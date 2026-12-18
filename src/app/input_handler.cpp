#include "app/input_handler.h"

#include "render/ui_geometry.h"
#include "utils/string_utils.h"

#include <algorithm>
#include <cmath>
#include <shellapi.h>
#include <utility>

namespace spotcloud::app {

void ResetSubCommentsState(spotcloud::render::RenderState& renderState) {
    renderState.isSubCommentsOpen = false;
    renderState.activeParentComment.reset();
    renderState.subComments.clear();
    renderState.scrollOffsetSub = 0.0f;
    renderState.subCommentsTotal = 0;
    renderState.subCommentsNextTime = -1;
    renderState.loadingSubComments = false;
    renderState.loadingMoreSubComments = false;
    renderState.subCommentsHasMore = false;
}

InputHandler::InputHandler(Host host)
    : m_host(std::move(host)) {}

POINT InputHandler::ClientPointToDip(POINT ptPhysical) const {
    const float scale = m_host.window.GetDpiScale();
    if (scale > 0.0f && scale != 1.0f) {
        ptPhysical.x = static_cast<LONG>(std::round(ptPhysical.x / scale));
        ptPhysical.y = static_cast<LONG>(std::round(ptPhysical.y / scale));
    }
    return ptPhysical;
}

bool InputHandler::HandleDoubleClick(POINT pt) {
    auto& render = m_host.state.render;
    if (render.isCandidateModalOpen) {
        return false;
    }

    // Double-click album cover art: hide the entire widget
    if (::PtInRect(&spotcloud::render::kRectCoverArt, pt)) {
        CancelPendingCapsuleClick();
        m_host.window.Show(false);
        return true;
    }

    // Double-click song title: open song URL in default browser
    if (::PtInRect(&spotcloud::render::kRectSongTitle, pt)) {
        CancelPendingCapsuleClick();
        OpenNetEaseSongUrl();
        return true;
    }

    // Double-click collapsed comment display area: expand and open that comment's sub-comments
    if (!render.isExpanded) {
        const RECT rcCapsule = { 7, 65, render.windowWidth - 7, render.windowHeight };
        if (::PtInRect(&rcCapsule, pt)) {
            CancelPendingCapsuleClick();
            if (render.isLoading) {
                return false;
            }
            const auto& list = !render.hotComments.empty() ? render.hotComments : render.allComments;
            if (list.empty()) {
                return false;
            }
            const auto comment = list[render.activeCommentIndex % list.size()];
            OpenSubComments(comment);
            return true;
        }
    }

    return false;
}

void InputHandler::FlushPendingCapsuleClick() {
    const PendingCapsuleClick pending = m_pendingCapsuleClick;
    m_pendingCapsuleClick = PendingCapsuleClick::None;
    if (pending == PendingCapsuleClick::None || m_host.state.render.isExpanded) {
        return;
    }
    if (pending == PendingCapsuleClick::Prev) {
        m_host.prevComment();
    } else {
        m_host.nextComment();
    }
}

void InputHandler::CancelPendingCapsuleClick() {
    m_pendingCapsuleClick = PendingCapsuleClick::None;
    if (m_host.cancelCapsuleClickTimer) {
        m_host.cancelCapsuleClickTimer();
    }
}

void InputHandler::OpenSubComments(const spotcloud::netease::CommentItem& comment) {
    auto& render = m_host.state.render;
    const bool wasCollapsed = !render.isExpanded;
    if (wasCollapsed) {
        m_host.window.SetExpanded(true);
        render.isExpanded = true;
        if (m_host.stopCarouselDwell) {
            m_host.stopCarouselDwell();
        }
    }

    // Reset the floor paging state so the previous thread's replies or cursor can
    // never leak into this one while the first page is in flight.
    ResetSubCommentsState(render);
    render.activeParentComment = comment;
    render.isSubCommentsOpen = true;
    render.loadingSubComments = true;
    m_host.window.SetViewMode(spotcloud::window::ViewMode::SubCommentsDrawer);
    render.viewMode = spotcloud::window::ViewMode::SubCommentsDrawer;
    if (render.matchedSong.has_value()) {
        m_host.asyncTasks.StartFetchSubComments(
            m_host.window.GetHwnd(),
            render.matchedSong->id,
            comment.commentId);
    }
    if (wasCollapsed) {
        m_host.syncWindowHeight();
    } else {
        m_host.updateLayoutGeometry();
    }
    m_host.renderAndPresent();
}

void InputHandler::OpenNetEaseSongUrl() const {
    const auto& render = m_host.state.render;
    std::wstring url;
    if (render.matchedSong.has_value() && render.matchedSong->id > 0) {
        url = L"https://music.163.com/#/song?id=" + std::to_wstring(render.matchedSong->id);
    } else if (!render.track.title.empty()) {
        std::wstring query = render.track.title;
        if (!render.track.artist.empty()) {
            query += L" " + render.track.artist;
        }
        query = spotcloud::utils::Trim(query);
        if (query.empty()) {
            return;
        }
        query = spotcloud::utils::ToSimplifiedChinese(query);
        const std::string utf8Kw = spotcloud::utils::Utf16ToUtf8(query);
        const std::string encodedKw = spotcloud::utils::UrlEncode(utf8Kw);
        url = L"https://music.163.com/#/search/m/?s=" + spotcloud::utils::Utf8ToUtf16(encodedKw) + L"&type=1";
    }

    if (!url.empty()) {
        ::ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void InputHandler::HandleLeftButtonDown(POINT pt) {
    auto& render = m_host.state.render;
    CancelPendingCapsuleClick();

    // 1. Candidate ("换源") panel open
    if (render.isCandidateModalOpen) {
        // Header controls stay usable: close the panel first, then run the normal handler below.
        const bool onHeaderControl =
            ::PtInRect(&spotcloud::render::kRectPlayCtlPrev, pt) ||
            ::PtInRect(&spotcloud::render::kRectPlayCtlPlay, pt) ||
            ::PtInRect(&spotcloud::render::kRectPlayCtlNext, pt) ||
            ::PtInRect(&spotcloud::render::kRectPinButton, pt) ||
            ::PtInRect(&spotcloud::render::kRectExpandCollapseBtn, pt);

        if (onHeaderControl) {
            render.isCandidateModalOpen = false;
            m_host.window.SetModalOpen(false);
            m_host.renderAndPresent();
        } else {
            if (::PtInRect(&spotcloud::render::kRectCandidateSwitchBtn, pt)) {
                render.isCandidateModalOpen = false;
                m_host.window.SetModalOpen(false);
                m_host.renderAndPresent();
                return;
            }
            const RECT rcClose = spotcloud::render::CandidateCloseRect(render.windowWidth);
            if (::PtInRect(&rcClose, pt)) {
                render.isCandidateModalOpen = false;
                m_host.window.SetModalOpen(false);
                m_host.renderAndPresent();
                return;
            }

            const float listTop = spotcloud::render::kCandidateListTop;
            const float listBottom = listTop + spotcloud::render::CandidateViewportHeight(render.windowHeight);
            if (static_cast<float>(pt.y) >= listTop && static_cast<float>(pt.y) <= listBottom) {
                for (size_t i = 0; i < render.candidates.size(); ++i) {
                    const RECT rcRow = spotcloud::render::CandidateRowRect(
                        i, render.candidateScrollOffset, render.windowWidth);
                    if (::PtInRect(&rcRow, pt)) {
                        render.matchedSong = render.candidates[i];
                        render.isCandidateModalOpen = false;
                        m_host.window.SetModalOpen(false);

                        // If currently in the sub-comments drawer, return to the main comments view
                        if (render.isSubCommentsOpen) {
                            ResetSubCommentsState(render);
                            m_host.window.SetViewMode(spotcloud::window::ViewMode::ExpandedCard);
                            render.viewMode = spotcloud::window::ViewMode::ExpandedCard;
                            m_host.updateLayoutGeometry();
                        }

                        m_host.asyncTasks.StartFetchComments(
                            m_host.window.GetHwnd(),
                            m_host.state.currentTrackKey,
                            render.matchedSong->id,
                            render.matchedSong,
                            render.candidates);
                        m_host.renderAndPresent();
                        return;
                    }
                }
            }
            return;
        }
    }

    // 3. Sub-Comments Drawer view
    if (render.isSubCommentsOpen) {
        if (::PtInRect(&spotcloud::render::kRectDrawerBackBtn, pt)) {
            render.isSubCommentsOpen = false;
            m_host.window.SetViewMode(spotcloud::window::ViewMode::ExpandedCard);
            render.viewMode = spotcloud::window::ViewMode::ExpandedCard;
            m_host.updateLayoutGeometry();
            m_host.renderAndPresent();
            return;
        }
    }

    // 4. TopHeader Unified Controls
    if (::PtInRect(&spotcloud::render::kRectPlayCtlPrev, pt)) {
        m_host.smtcController.PreviousTrack();
        return;
    }
    if (::PtInRect(&spotcloud::render::kRectPlayCtlPlay, pt)) {
        m_host.smtcController.TogglePlayPause();
        render.track.isPlaying = !render.track.isPlaying;
        m_host.renderAndPresent();
        return;
    }
    if (::PtInRect(&spotcloud::render::kRectPlayCtlNext, pt)) {
        m_host.smtcController.NextTrack();
        return;
    }
    if (::PtInRect(&spotcloud::render::kRectCandidateSwitchBtn, pt)) {
        render.isCandidateModalOpen = !render.isCandidateModalOpen;
        if (render.isCandidateModalOpen) {
            m_host.markMarqueeStart();
            render.candidateScrollOffset = 0.0f;
            // The candidate panel needs the expanded body area; expand first if needed.
            if (!render.isExpanded) {
                m_host.window.SetExpanded(true);
                render.isExpanded = true;
                m_host.window.SetViewMode(spotcloud::window::ViewMode::ExpandedCard);
                render.viewMode = spotcloud::window::ViewMode::ExpandedCard;
                m_host.stopCarouselDwell();
                m_host.syncWindowHeight();
            }
        }
        m_host.window.SetModalOpen(render.isCandidateModalOpen);
        m_host.renderAndPresent();
        return;
    }
    if (::PtInRect(&spotcloud::render::kRectPinButton, pt)) {
        const bool nextLock = !m_host.window.IsLocked();
        m_host.window.SetLocked(nextLock);
        render.isLocked = nextLock;
        m_host.renderAndPresent();
        return;
    }
    if (::PtInRect(&spotcloud::render::kRectExpandCollapseBtn, pt)) {
        const bool nextExp = !m_host.window.IsExpanded();
        if (!nextExp && render.isSubCommentsOpen) {
            ResetSubCommentsState(render);
        }
        m_host.window.SetExpanded(nextExp);
        render.isExpanded = nextExp;
        const auto nextViewMode = nextExp
            ? spotcloud::window::ViewMode::ExpandedCard
            : spotcloud::window::ViewMode::CollapsedCapsule;
        m_host.window.SetViewMode(nextViewMode);
        render.viewMode = nextViewMode;
        m_host.syncWindowHeight();
        // The carousel only runs on the collapsed capsule.
        if (nextExp) {
            m_host.stopCarouselDwell();
        } else {
            m_host.restartCarouselDwell();
        }
        m_host.renderAndPresent();
        return;
    }

    // 5. Expanded Card Tabs & Comments
    if (render.isExpanded && !render.isSubCommentsOpen) {
        const RECT rcTabHot = spotcloud::render::LayoutHotTab(m_host.renderCtx).pill;
        if (::PtInRect(&rcTabHot, pt)) {
            render.commentTab = spotcloud::render::RenderState::CommentTab::Hot;
            m_host.renderAndPresent();
            return;
        }
        const RECT rcTabLatest = spotcloud::render::LayoutLatestTab(m_host.renderCtx, render.totalComments).pill;
        if (::PtInRect(&rcTabLatest, pt)) {
            render.commentTab = spotcloud::render::RenderState::CommentTab::Latest;
            m_host.renderAndPresent();
            return;
        }

        const auto& list = (render.commentTab == spotcloud::render::RenderState::CommentTab::Hot)
            ? render.hotComments
            : render.allComments;

        for (const auto& card : spotcloud::render::CollectVisibleExpandedCards(m_host.renderCtx, render)) {
            if (::PtInRect(&card.hitRect, pt)) {
                const auto comment = list[card.index];
                OpenSubComments(comment);
                return;
            }
        }
    }

    // 6. Collapsed Capsule Navigation: left half -> Prev, right half -> Next (deferred until
    // the double-click window expires so a double-click enters sub-comments without flipping first).
    const RECT rcCapsule = { 7, 65, render.windowWidth - 7, render.windowHeight };
    if (!render.isExpanded && ::PtInRect(&rcCapsule, pt) &&
        !render.isLoading && (!render.hotComments.empty() || !render.allComments.empty())) {
        const PendingCapsuleClick direction = (pt.x < spotcloud::render::kWindowWidth / 2)
            ? PendingCapsuleClick::Prev
            : PendingCapsuleClick::Next;
        if (m_host.scheduleCapsuleClickTimer) {
            m_pendingCapsuleClick = direction;
            m_host.scheduleCapsuleClickTimer();
        } else if (direction == PendingCapsuleClick::Prev) {
            m_host.prevComment();
        } else {
            m_host.nextComment();
        }
    }
}

void InputHandler::HandleMouseWheel(short delta) {
    auto& render = m_host.state.render;

    // The candidate panel has its own scroll: five rows visible out of the fetched set.
    if (render.isCandidateModalOpen) {
        const float maxScroll = spotcloud::render::CandidateMaxScroll(
            render.candidates.size(), render.windowHeight);
        float& offset = render.candidateScrollOffset;
        const float step = spotcloud::render::kCandidateRowPitch;
        if (delta > 0) {
            offset = std::max(0.0f, offset - step);
        } else {
            offset = std::min(maxScroll, offset + step);
        }
        m_host.renderAndPresent();
        return;
    }

    // The wheel only scrolls the expanded lists; over the collapsed capsule it is ignored
    // (click its left / right half to step through comments instead).
    if (!render.isExpanded) return;

    const float maxScroll = spotcloud::render::CalculateExpandedMaxScroll(m_host.renderCtx, render);
    const float scrollStep = 56.0f;
    float& offset = render.GetActiveScrollOffset();
    if (delta > 0) {
        if (maxScroll > 0.0f) {
            offset = std::max(0.0f, offset - scrollStep);
            m_host.renderAndPresent();
        }
    } else {
        if (maxScroll > 0.0f) {
            offset = std::min(maxScroll, offset + scrollStep);
            m_host.renderAndPresent();
        }

        // Bottom reached detection for infinite scroll
        if (render.isSubCommentsOpen) {
            // Same bottom-edge trigger as the hot/latest lists, applied to the floor thread.
            if (!render.loadingMoreSubComments &&
                render.subCommentsHasMore &&
                render.activeParentComment.has_value() &&
                render.matchedSong.has_value() &&
                (maxScroll <= 0.0f || offset >= maxScroll - 40.0f)) {
                render.loadingMoreSubComments = true;
                m_host.asyncTasks.StartFetchMoreSubComments(
                    m_host.window.GetHwnd(),
                    render.matchedSong->id,
                    render.activeParentComment->commentId,
                    render.subCommentsNextTime,
                    10
                );
                m_host.renderAndPresent();
            }
        } else if (!render.loadingMoreComments && render.matchedSong.has_value()) {
            const bool isHot = (render.commentTab == spotcloud::render::RenderState::CommentTab::Hot);
            const bool hasMore = isHot ? render.hotCommentsHasMore : render.allCommentsHasMore;
            if (hasMore && (maxScroll <= 0.0f || offset >= maxScroll - 40.0f)) {
                const int currentCount = isHot ? static_cast<int>(render.hotComments.size())
                                               : static_cast<int>(render.allComments.size());
                render.loadingMoreComments = true;
                m_host.asyncTasks.StartFetchMoreComments(
                    m_host.window.GetHwnd(),
                    render.matchedSong->id,
                    render.commentTab,
                    currentCount,
                    10);
                m_host.renderAndPresent();
            }
        }
    }
}

InputHandler::HoverKey InputHandler::ComputeHoverKey(POINT pt) const {
    HoverKey key;
    if (pt.x < 0 || pt.y < 0) {
        return key;
    }

    const auto& render = m_host.state.render;

    const RECT rcPrev = { 282, spotcloud::render::kRectPlayCtlPill.top + 2, 302, spotcloud::render::kRectPlayCtlPill.bottom - 2 };
    const RECT rcPlay = { 306, spotcloud::render::kRectPlayCtlPill.top + 1, 328, spotcloud::render::kRectPlayCtlPill.bottom - 1 };
    const RECT rcNext = { 332, spotcloud::render::kRectPlayCtlPill.top + 2, 352, spotcloud::render::kRectPlayCtlPill.bottom - 2 };
    if (::PtInRect(&spotcloud::render::kRectPlayCtlPill, pt)) key.headerMask |= (1u << 0);
    if (::PtInRect(&rcPrev, pt)) key.headerMask |= (1u << 1);
    if (::PtInRect(&rcPlay, pt)) key.headerMask |= (1u << 2);
    if (::PtInRect(&rcNext, pt)) key.headerMask |= (1u << 3);
    if (::PtInRect(&spotcloud::render::kRectCandidateSwitchBtn, pt)) key.headerMask |= (1u << 4);
    if (::PtInRect(&spotcloud::render::kRectPinButton, pt)) key.headerMask |= (1u << 5);
    if (::PtInRect(&spotcloud::render::kRectExpandCollapseBtn, pt)) key.headerMask |= (1u << 6);

    if (render.isCandidateModalOpen) {
        const RECT rcClose = spotcloud::render::CandidateCloseRect(render.windowWidth);
        if (::PtInRect(&rcClose, pt)) {
            key.bodyKind = 5;
            return key;
        }
        const float listTop = spotcloud::render::kCandidateListTop;
        const float listBottom = listTop + spotcloud::render::CandidateViewportHeight(render.windowHeight);
        if (static_cast<float>(pt.y) >= listTop && static_cast<float>(pt.y) <= listBottom) {
            for (size_t i = 0; i < render.candidates.size(); ++i) {
                const RECT rc = spotcloud::render::CandidateRowRect(
                    i, render.candidateScrollOffset, render.windowWidth);
                if (rc.bottom < listTop || rc.top > listBottom) continue;
                if (::PtInRect(&rc, pt)) {
                    key.bodyKind = 4;
                    key.bodyIndex = static_cast<int>(i);
                    return key;
                }
            }
        }
        return key;
    }

    if (!render.isExpanded) {
        return key;
    }

    if (render.isSubCommentsOpen) {
        if (::PtInRect(&spotcloud::render::kRectDrawerBackBtn, pt)) {
            key.bodyKind = 3;
            return key;
        }
        if (pt.y >= static_cast<LONG>(spotcloud::render::kExpandedListTop) && !render.subComments.empty()) {
            for (const auto& card : spotcloud::render::CollectVisibleSubCommentCards(m_host.renderCtx, render)) {
                if (::PtInRect(&card.hitRect, pt)) {
                    key.bodyKind = 2;
                    key.bodyIndex = static_cast<int>(card.index);
                    return key;
                }
            }
        }
        return key;
    }

    if (pt.y >= static_cast<LONG>(spotcloud::render::kExpandedListTop)) {
        for (const auto& card : spotcloud::render::CollectVisibleExpandedCards(m_host.renderCtx, render)) {
            if (::PtInRect(&card.hitRect, pt)) {
                key.bodyKind = 1;
                key.bodyIndex = static_cast<int>(card.index);
                return key;
            }
        }
    }
    return key;
}

void InputHandler::HandleMouseMove(POINT pt) {
    const POINT prevPt = m_host.state.render.mousePos;
    m_host.state.render.mousePos = pt;

    if (ComputeHoverKey(prevPt) != ComputeHoverKey(pt)) {
        m_host.renderAndPresent();
    }
}

} // namespace spotcloud::app
