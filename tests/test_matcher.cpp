#include <iostream>
#include <string>
#include <vector>
#include <optional>

#include "netease/title_cleaner.h"
#include "netease/song_matcher.h"
#include "netease/qqmusic_client.h"

static int g_testsRun = 0;
static int g_testsPassed = 0;
static int g_testsFailed = 0;

#define TEST_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "  [FAIL] Line " << __LINE__ << ": " << (msg) \
                      << " (assertion: " #cond ")" << std::endl; \
            return false; \
        } \
    } while (0)

#define RUN_TEST(testFunc) \
    do { \
        ++g_testsRun; \
        std::cout << "[RUN] " << #testFunc << "... " << std::flush; \
        if (testFunc()) { \
            ++g_testsPassed; \
            std::cout << "[PASS]" << std::endl; \
        } else { \
            ++g_testsFailed; \
            std::cout << "[FAILED]" << std::endl; \
        } \
    } while (0)

// 1. Test Title Cleaner - ASCII Brackets & Keywords
bool TestTitleCleanerAsciiBrackets() {
    using namespace spotcloud::netease;

    TEST_ASSERT(CleanTitle(L"One Dance (feat. Wizkid & Kyla)") == L"One Dance", "feat inside () failed");
    TEST_ASSERT(CleanTitle(L"Song ft. Artist [2024 Remaster]") == L"Song ft. Artist", "[2024 Remaster] failed");
    TEST_ASSERT(CleanTitle(L"Track {Deluxe Version}") == L"Track", "{Deluxe Version} failed");
    TEST_ASSERT(CleanTitle(L"Live Song (Live at Wembley)") == L"Live Song", "(Live at Wembley) failed");
    TEST_ASSERT(CleanTitle(L"Acoustic Melody (Acoustic)") == L"Acoustic Melody", "(Acoustic) failed");
    TEST_ASSERT(CleanTitle(L"Special Track (Bonus Track)") == L"Special Track", "(Bonus Track) failed");
    TEST_ASSERT(CleanTitle(L"Explicit Song (Explicit)") == L"Explicit Song", "(Explicit) failed");
    TEST_ASSERT(CleanTitle(L"Club Song (Radio Edit)") == L"Club Song", "(Radio Edit) failed");

    // Multiple brackets
    TEST_ASSERT(CleanTitle(L"Song (feat. Drake) [2024 Remaster]") == L"Song", "Multiple brackets failed");

    return true;
}

// 2. Test Title Cleaner - Chinese Full-Width Brackets & Characters
bool TestTitleCleanerChineseBrackets() {
    using namespace spotcloud::netease;

    TEST_ASSERT(CleanTitle(L"晴天（Live版）") == L"晴天", "Chinese （Live版） failed");
    TEST_ASSERT(CleanTitle(L"晴天 【2020 重制版】") == L"晴天", "Chinese 【2020 重制版】 failed");
    TEST_ASSERT(CleanTitle(L"夜曲（重制）") == L"夜曲", "Chinese （重制） failed");
    TEST_ASSERT(CleanTitle(L"青花瓷【Live 现场版】") == L"青花瓷", "Chinese 【Live 现场版】 failed");

    return true;
}

// 3. Test Title Cleaner - Trailing Dash Patterns
bool TestTitleCleanerTrailingDashes() {
    using namespace spotcloud::netease;

    TEST_ASSERT(CleanTitle(L"Hotel California - 2013 Remaster") == L"Hotel California", "Trailing - 2013 Remaster failed");
    TEST_ASSERT(CleanTitle(L"Track - 2011 - Remaster") == L"Track", "Trailing - 2011 - Remaster failed");
    TEST_ASSERT(CleanTitle(L"Song — 2020 Remastered") == L"Song", "Trailing em-dash Remastered failed");
    TEST_ASSERT(CleanTitle(L"Song – Live") == L"Song", "Trailing en-dash Live failed");
    TEST_ASSERT(CleanTitle(L"My Song - Radio Edit") == L"My Song", "Trailing - Radio Edit failed");
    TEST_ASSERT(CleanTitle(L"My Song - Bonus Track") == L"My Song", "Trailing - Bonus Track failed");
    TEST_ASSERT(CleanTitle(L"稻香 - 重制版") == L"稻香", "Trailing - 重制版 failed");

    return true;
}

// 4. Test Title Cleaner - Edge Cases & Fallback
bool TestTitleCleanerEdgeCases() {
    using namespace spotcloud::netease;

    // Entire title is noise keyword -> cleaned is empty, returns original title
    TEST_ASSERT(CleanTitle(L"(feat. Drake)") == L"(feat. Drake)", "All noise bracketed should fallback to original");
    TEST_ASSERT(CleanTitle(L"feat. Drake") == L"feat. Drake", "Non-bracketed feat title without prefix should be preserved");

    // Empty and whitespace strings
    TEST_ASSERT(CleanTitle(L"") == L"", "Empty title failed");
    TEST_ASSERT(CleanTitle(L"   ") == L"   ", "Whitespace title fallback failed");

    // Clean title that needs no modification
    TEST_ASSERT(CleanTitle(L"Bohemian Rhapsody") == L"Bohemian Rhapsody", "Clean title modified unexpectedly");
    TEST_ASSERT(CleanTitle(L"晴天") == L"晴天", "Clean Chinese title modified unexpectedly");

    return true;
}

// 5. Test Album Normalization
bool TestAlbumNormalization() {
    using namespace spotcloud::netease;

    TEST_ASSERT(NormalizeAlbum(L"葉惠美") == L"叶惠美", "Traditional Chinese album normalize to simplified failed");
    TEST_ASSERT(NormalizeAlbum(L"《叶惠美》") == L"叶惠美", "Chinese book brackets 《》 stripping failed");
    TEST_ASSERT(NormalizeAlbum(L"  Greatest   Hits  ") == L"greatesthits", "Whitespace stripping failed");
    TEST_ASSERT(NormalizeAlbum(L"Abbey Road") == L"abbeyroad", "Lowercasing failed");
    TEST_ASSERT(NormalizeAlbum(L"") == L"", "Empty album normalize failed");

    return true;
}

// 6. Test Matcher - Boundary Guard (Empty Candidates)
bool TestMatcherEmptyGuard() {
    using namespace spotcloud::netease;

    std::vector<CandidateSong> emptyList;
    auto match = SelectBestMatch(emptyList, L"葉惠美", 269733);
    TEST_ASSERT(!match.has_value(), "Empty candidate list must return std::nullopt");

    return true;
}

// 7. Test Matcher - First Candidate Within Duration Tolerance (< 6s) Wins by Rank Order
bool TestMatcherDurationFilterRankOrder() {
    using namespace spotcloud::netease;

    // Even if candidate 2 has delta 0ms, candidate 1 is ranked higher and has delta 5000ms (< 6000ms).
    std::vector<CandidateSong> rankWins = {
        {1, L"Song 1", L"Artist", L"Different Album", "", 205000},
        {2, L"Song 2", L"Artist", L"Target Album", "", 200000},
        {3, L"Song 3", L"Artist", L"Target Album", "", 200000}
    };

    auto match = SelectBestMatch(rankWins, L"Target Album", 200000);
    TEST_ASSERT(match.has_value(), "Match should succeed");
    TEST_ASSERT(match->id == 1, "Must select first ranked candidate within < 6s tolerance");

    // Candidate 0 is outside 6s (exact 6000ms boundary must be excluded), candidate 1 is 5999ms (< 6s).
    std::vector<CandidateSong> boundaryCandidates = {
        {10, L"Exact 6s Off", L"Artist", L"Album A", "", 206000},
        {11, L"5999ms Off", L"Artist", L"Album B", "", 194001},
        {12, L"Exact Match", L"Artist", L"Album C", "", 200000}
    };

    auto boundaryMatch = SelectBestMatch(boundaryCandidates, L"", 200000);
    TEST_ASSERT(boundaryMatch.has_value(), "Boundary match should succeed");
    TEST_ASSERT(boundaryMatch->id == 11, "6000ms diff must be skipped and 5999ms diff must be selected");

    // Short target duration (< 6s) must not match a candidate with unknown durationMs == 0.
    std::vector<CandidateSong> zeroDurationCand = {
        {20, L"Unknown Duration", L"Artist", L"Album A", "", 0},
        {21, L"Valid Short Track", L"Artist", L"Album B", "", 3500}
    };
    auto shortMatch = SelectBestMatch(zeroDurationCand, L"", 3000);
    TEST_ASSERT(shortMatch.has_value(), "Short track match should succeed");
    TEST_ASSERT(shortMatch->id == 21, "Candidate with durationMs == 0 must not match via tolerance");

    return true;
}

// 8. Test Matcher - Fallback to candidates[0] When No Match Within 6s or Duration Missing
bool TestMatcherFallbackToTopOne() {
    using namespace spotcloud::netease;

    // 6 candidates, none within 6s of targetDurationMs -> fallback to candidates[0]
    std::vector<CandidateSong> sixNoMatch = {
        {101, L"Top 1", L"Artist", L"Album 1", "", 180000},
        {102, L"Top 2", L"Artist", L"Album 2", "", 186000},
        {103, L"Top 3", L"Artist", L"Album 3", "", 190000},
        {104, L"Top 4", L"Artist", L"Album 4", "", 195000},
        {105, L"Top 5", L"Artist", L"Album 5", "", 210000},
        {106, L"Top 6", L"Artist", L"Album 6", "", 220000}
    };

    auto fallbackMatch = SelectBestMatch(sixNoMatch, L"Album 6", 202000);
    TEST_ASSERT(fallbackMatch.has_value(), "Fallback match should succeed");
    TEST_ASSERT(fallbackMatch->id == 101, "Must fallback to candidates[0] when none within 6s");

    // Missing / invalid targetDurationMs -> immediate fallback to candidates[0]
    std::vector<CandidateSong> candidates = {
        {201, L"Main Song", L"Artist", L"Album A", "", 100000},
        {202, L"Other Song", L"Artist", L"Album B", "", 150000}
    };

    auto matchZero = SelectBestMatch(candidates, L"Album B", 0);
    TEST_ASSERT(matchZero.has_value(), "Match with 0 duration should succeed");
    TEST_ASSERT(matchZero->id == 201, "Must return candidates[0] when targetDurationMs == 0");

    auto matchNegative = SelectBestMatch(candidates, L"Album B", -100);
    TEST_ASSERT(matchNegative.has_value(), "Match with negative duration should succeed");
    TEST_ASSERT(matchNegative->id == 201, "Must return candidates[0] when targetDurationMs < 0");

    return true;
}

// 9. Test Detailed Match Flags and QQ Music Duration Matching
bool TestDetailedAndQqMusicMatcher() {
    using namespace spotcloud::netease;

    std::vector<CandidateSong> neCands = {
        {1, L"Long Version", L"Artist", L"Album 1", "", 210000},
        {2, L"Right Version", L"Artist", L"Album 2", "", 203000}
    };
    auto hit = SelectBestMatchDetailed(neCands, L"", 200000);
    TEST_ASSERT(hit.song.has_value() && hit.song->id == 2 && hit.matchedWithinDuration,
                "Expected NetEase match within 6s");

    auto miss = SelectBestMatchDetailed(neCands, L"", 180000);
    TEST_ASSERT(miss.song.has_value() && miss.song->id == 1 && !miss.matchedWithinDuration,
                "Expected NetEase fallback to rank 0 with matchedWithinDuration=false when all >= 6s");

    auto noDur = SelectBestMatchDetailed(neCands, L"", 0);
    TEST_ASSERT(noDur.song.has_value() && noDur.song->id == 1 && !noDur.matchedWithinDuration,
                "Expected NetEase fallback to rank 0 when targetDurationMs == 0");

    std::vector<QqMusicSong> qqCands = {
        {"mid1", L"Live", L"Artist", 215000},
        {"mid2", L"Studio", L"Artist", 204000},
        {"mid3", L"Exact", L"Artist", 200000}
    };
    auto qqHit = SelectQqMusicMatch(qqCands, 200000);
    TEST_ASSERT(qqHit.has_value() && qqHit->mid == "mid2", "QQ must pick first ranked match < 6s");

    auto qqMiss = SelectQqMusicMatch(qqCands, 180000);
    TEST_ASSERT(!qqMiss.has_value(), "QQ must return nullopt when all candidates >= 6s");

    auto qqNoDur = SelectQqMusicMatch(qqCands, 0);
    TEST_ASSERT(qqNoDur.has_value() && qqNoDur->mid == "mid1",
                "QQ must fallback to rank 0 when targetDurationMs <= 0 and target text empty");

    return true;
}

// 10. Test Title & Artist Containment Guard for < 6s Candidates (NetEase & QQ Music)
bool TestTitleAndArtistContainmentGuard() {
    using namespace spotcloud::netease;

    // Helper checks: case-insensitive, Traditional->Simplified, multi-artist delimiter tolerance
    TEST_ASSERT(SongMatchesTitleAndArtist(
        L"Cruel Summer (Taylor's Version)", L"Taylor Swift, Ice Spice", L"cruel summer", L"taylor swift"),
        "Expected case-insensitive substring match for title and artist");
    TEST_ASSERT(SongMatchesTitleAndArtist(
        L"晴天 (Live)", L"周杰倫", L"晴天", L"周杰伦"),
        "Expected Traditional/Simplified normalization to match");
    TEST_ASSERT(SongMatchesTitleAndArtist(
        L"珊瑚海", L"梁心颐 / 周杰伦", L"珊瑚海", L"周杰伦, 梁心颐"),
        "Expected multi-artist unordered containment to match");
    TEST_ASSERT(!SongMatchesTitleAndArtist(
        L"Other Song", L"Taylor Swift", L"Cruel Summer", L"Taylor Swift"),
        "Wrong title must be rejected");
    TEST_ASSERT(!SongMatchesTitleAndArtist(
        L"Cruel Summer", L"Cover Singer", L"Cruel Summer", L"Taylor Swift"),
        "Wrong artist must be rejected");

    // NetEase: rank-0 is within < 6s but wrong artist, rank-1 is within < 6s with wrong title,
    // rank-2 is within < 6s and matches both title & artist -> rank-2 must be chosen.
    std::vector<CandidateSong> neMixed = {
        {1, L"Cruel Summer", L"Cover Band", L"Cover Album", "", 178500},
        {2, L"Summer Cruel Remix", L"Taylor Swift", L"Mix", "", 178500},
        {3, L"Cruel Summer (Live)", L"Taylor Swift", L"Lover", "", 179000}
    };
    auto nePicked = SelectBestMatchDetailed(neMixed, L"", 178427, L"Cruel Summer", L"Taylor Swift");
    TEST_ASSERT(nePicked.song.has_value() && nePicked.song->id == 3 &&
                    nePicked.matchedWithinDuration && nePicked.matchedTitleAndArtist,
                "NetEase must skip <6s candidates that fail title/artist containment");

    // NetEase: all < 6s candidates fail title/artist containment -> fallback to rank-0 with matchedWithinDuration=false
    std::vector<CandidateSong> neAllBogus = {
        {10, L"Completely Different Song", L"Someone Else", L"Album", "", 178500},
        {11, L"Cruel Summer", L"Cover Singer", L"Album", "", 178800}
    };
    auto neMiss = SelectBestMatchDetailed(neAllBogus, L"", 178427, L"Cruel Summer", L"Taylor Swift");
    TEST_ASSERT(neMiss.song.has_value() && neMiss.song->id == 10 &&
                    !neMiss.matchedWithinDuration && !neMiss.matchedTitleAndArtist,
                "NetEase must fallback to rank-0 comments when no <6s candidate matches title+artist");

    // NetEase with durationMs == 0: skips wrong rank-0 and picks first matching title+artist candidate
    auto neNoDur = SelectBestMatchDetailed(neMixed, L"", 0, L"Cruel Summer", L"Taylor Swift");
    TEST_ASSERT(neNoDur.song.has_value() && neNoDur.song->id == 3 &&
                    !neNoDur.matchedWithinDuration && neNoDur.matchedTitleAndArtist,
                "NetEase with durationMs==0 must prefer first title+artist match");

    // QQ Music: skips < 6s candidates failing title/artist, picks rank-2; returns nullopt if none match
    std::vector<QqMusicSong> qqMixed = {
        {"bad1", L"Cruel Summer", L"Cover Band", 178500},
        {"bad2", L"Unrelated Track", L"Taylor Swift", 178400},
        {"good3", L"Cruel Summer", L"Taylor Swift", 179000}
    };
    auto qqPicked = SelectQqMusicMatch(qqMixed, 178427, L"Cruel Summer", L"Taylor Swift");
    TEST_ASSERT(qqPicked.has_value() && qqPicked->mid == "good3",
                "QQ Music must skip <6s candidates failing title/artist containment");

    std::vector<QqMusicSong> qqNoMatch = {
        {"bad1", L"Cruel Summer", L"Cover Band", 178500},
        {"bad2", L"Unrelated Track", L"Taylor Swift", 178400}
    };
    auto qqMiss = SelectQqMusicMatch(qqNoMatch, 178427, L"Cruel Summer", L"Taylor Swift");
    TEST_ASSERT(!qqMiss.has_value(),
                "QQ Music must return nullopt when no <6s candidate matches title and artist");

    auto qqNoDurMiss = SelectQqMusicMatch(qqNoMatch, 0, L"Cruel Summer", L"Taylor Swift");
    TEST_ASSERT(!qqNoDurMiss.has_value(),
                "QQ Music must return nullopt when durationMs<=0 and no candidate matches title and artist");

    return true;
}

// 11. Test Title Cleaner - Keyword-Agnostic Bracket & Trailing Dash Stripping
bool TestTitleCleanerUnconditionalBracketsAndDashes() {
    using namespace spotcloud::netease;

    TEST_ASSERT(CleanTitle(L"光亮 (《紫禁城》主题曲)") == L"光亮",
                "Bracketed OST suffix must be stripped regardless of keywords");
    TEST_ASSERT(CleanTitle(L"大鱼（动画电影《大鱼海棠》印象曲）") == L"大鱼",
                "Full-width bracketed theme suffix must be stripped");
    TEST_ASSERT(CleanTitle(L"起风了【任意自定义说明】") == L"起风了",
                "Any Chinese square bracketed suffix must be stripped");
    TEST_ASSERT(CleanTitle(L"光亮 (电影《紫禁城》(Live) 主题曲)") == L"光亮",
                "Nested brackets must be stripped cleanly");

    TEST_ASSERT(CleanTitle(L"人世间 - 电视剧《人世间》主题曲") == L"人世间",
                "Trailing dash OST suffix must be stripped");
    TEST_ASSERT(CleanTitle(L"孤勇者 — 《英雄联盟：双城之战》中文主题曲") == L"孤勇者",
                "Trailing em-dash suffix must be stripped");
    TEST_ASSERT(CleanTitle(L"晴天 - (自定义后缀)") == L"晴天",
                "Trailing dash followed by brackets must not leave dangling dash");

    TEST_ASSERT(CleanTitle(L"Anti-Hero") == L"Anti-Hero",
                "Hyphenated words without whitespace must be preserved");
    TEST_ASSERT(CleanTitle(L"Anti-Hero (Acoustic)") == L"Anti-Hero",
                "Hyphenated words with bracketed suffix must keep hyphen");
    TEST_ASSERT(CleanTitle(L"(纯括号歌名)") == L"(纯括号歌名)",
                "Entire title enclosed in brackets must fallback to original");

    return true;
}

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << " SpotCloud Native - Song Matcher Tests  " << std::endl;
    std::cout << "========================================" << std::endl;

    RUN_TEST(TestTitleCleanerAsciiBrackets);
    RUN_TEST(TestTitleCleanerChineseBrackets);
    RUN_TEST(TestTitleCleanerTrailingDashes);
    RUN_TEST(TestTitleCleanerEdgeCases);
    RUN_TEST(TestAlbumNormalization);
    RUN_TEST(TestMatcherEmptyGuard);
    RUN_TEST(TestMatcherDurationFilterRankOrder);
    RUN_TEST(TestMatcherFallbackToTopOne);
    RUN_TEST(TestDetailedAndQqMusicMatcher);
    RUN_TEST(TestTitleAndArtistContainmentGuard);
    RUN_TEST(TestTitleCleanerUnconditionalBracketsAndDashes);

    std::cout << "========================================" << std::endl;
    std::cout << "Summary: " << g_testsPassed << "/" << g_testsRun
              << " test suites passed. Failures: " << g_testsFailed << std::endl;
    std::cout << "========================================" << std::endl;

    return (g_testsFailed == 0) ? 0 : 1;
}
