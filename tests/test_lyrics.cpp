#include <iostream>
#include <string>

#include "netease/lyric_data.h"
#include "netease/qqmusic_client.h"
#include "utils/string_utils.h"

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

bool TestParseLrcBasicAndMultiTag() {
    using namespace spotcloud::netease;

    const std::string lrc =
        "[ti:晴天]\n"
        "[ar:周杰伦]\n"
        "[00:01.50]故事的小黄花\r\n"
        "[00:05.200][01:10.05]从出生那年就飘着\n"
        "[00:10]空拍无毫秒\n"
        "[00:15.00]\n";

    LyricsData data = ParseLrc(lrc);
    TEST_ASSERT(data.valid, "LRC should be valid");
    TEST_ASSERT(data.lines.size() == 4, "Should produce 4 non-empty timestamped lines");
    TEST_ASSERT(data.lines[0].startMs == 1500, "Line 0 startMs mismatch");
    TEST_ASSERT(data.lines[0].text == L"故事的小黄花", "Line 0 text mismatch");
    TEST_ASSERT(data.lines[1].startMs == 5200, "Line 1 startMs mismatch");
    TEST_ASSERT(data.lines[1].text == L"从出生那年就飘着", "Line 1 text mismatch");
    TEST_ASSERT(data.lines[2].startMs == 10000, "Line 2 startMs (no ms) mismatch");
    TEST_ASSERT(data.lines[3].startMs == 70050, "Multi-tag sorted line startMs mismatch");
    TEST_ASSERT(data.lines[3].text == L"从出生那年就飘着", "Multi-tag sorted text mismatch");

    TEST_ASSERT(data.FindCurrentLine(1000) == -1, "Before first line should return -1");
    TEST_ASSERT(data.FindCurrentLine(1500) == 0, "Exact timestamp should match line 0");
    TEST_ASSERT(data.FindCurrentLine(6000) == 1, "Mid-line should match line 1");
    TEST_ASSERT(data.FindCurrentLine(20000) == 2, "Pause after blank tag stays on line 2");
    TEST_ASSERT(data.FindCurrentLine(75000) == 3, "After last timestamp should match line 3");
    return true;
}

bool TestParseLrcOffsetAndEmpty() {
    using namespace spotcloud::netease;

    const std::string lrc =
        "[offset:500]\n"
        "[00:02.00]測試繁體轉簡體\n";
    LyricsData data = ParseLrc(lrc);
    TEST_ASSERT(data.valid, "LRC with offset should be valid");
    TEST_ASSERT(data.lines.size() == 1, "Should have 1 line");
    TEST_ASSERT(data.lines[0].startMs == 1500, "Offset 500 should shift 2000 -> 1500");
    TEST_ASSERT(data.lines[0].text == L"测试繁体转简体", "Should convert Traditional Chinese to Simplified");

    LyricsData empty = ParseLrc("[ti:Pure Music]\n[00:01.00]\n");
    TEST_ASSERT(!empty.valid, "Lyrics with no non-empty text should be invalid");
    return true;
}

bool TestParseYrcSyllablesAndInterlude() {
    using namespace spotcloud::netease;

    const std::string yrc =
        R"({"t":0,"c":[{"tx":"作词: "},{"tx":"Ryan Tedder"}]})" "\n"
        "[420,4440](420,1320,0)Lately(1740,0,0), (1740,570,0)I've (2310,600,0)been (2910,400,0)(Live)\n"
        "[37740,1380](37740,150,0)I (37890,360,0)see (38250,270,0)this (38520,600,0)life\n";

    LyricsData data = ParseYrc(yrc);
    TEST_ASSERT(data.valid, "YRC should be valid");
    TEST_ASSERT(data.lines.size() == 2, "JSON credit line should be skipped");
    TEST_ASSERT(data.lines[0].startMs == 420, "YRC line 0 startMs mismatch");
    TEST_ASSERT(data.lines[0].endMs == 4860, "YRC line 0 endMs mismatch");
    TEST_ASSERT(data.lines[0].text == L"Lately, I've been (Live)", "YRC literal parens should remain intact");
    TEST_ASSERT(data.lines[1].startMs == 37740, "YRC line 1 startMs mismatch");
    TEST_ASSERT(data.lines[1].text == L"I see this life", "YRC line 1 text mismatch");

    TEST_ASSERT(data.FindCurrentLine(300) == -1, "Intro before first YRC line returns -1");
    TEST_ASSERT(data.FindCurrentLine(2000) == 0, "Inside line 0 returns 0");
    TEST_ASSERT(data.FindCurrentLine(5500) == 0, "Slow pause after line 0 keeps line 0");
    TEST_ASSERT(data.FindCurrentLine(10000) == 0, "Gap before line 1 keeps line 0");
    TEST_ASSERT(data.FindCurrentLine(38000) == 1, "Inside line 1 returns 1");
    return true;
}

bool TestDecodeQqLrcEntities() {
    using namespace spotcloud::netease;

    const std::string raw = "[00:05.00]I&apos;m &quot;fine&quot; &amp; don&#39;t &lt;stop&gt;\n";
    const std::string decoded = DecodeHtmlEntitiesUtf8(raw);
    LyricsData data = ParseLrc(decoded);
    TEST_ASSERT(data.valid && data.lines.size() == 1, "Decoded QQ LRC should parse 1 line");
    TEST_ASSERT(data.lines[0].text == L"I'm \"fine\" & don't <stop>", "HTML entities should decode cleanly");
    return true;
}

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "  SpotCloud Native - Lyrics Tests       " << std::endl;
    std::cout << "========================================" << std::endl;

    RUN_TEST(TestParseLrcBasicAndMultiTag);
    RUN_TEST(TestParseLrcOffsetAndEmpty);
    RUN_TEST(TestParseYrcSyllablesAndInterlude);
    RUN_TEST(TestDecodeQqLrcEntities);

    std::cout << "========================================" << std::endl;
    std::cout << "Summary: " << g_testsPassed << "/" << g_testsRun
              << " test suites passed. Failures: " << g_testsFailed << std::endl;
    std::cout << "========================================" << std::endl;
    return (g_testsFailed == 0) ? 0 : 1;
}
