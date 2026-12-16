#include <iostream>
#include <string>
#include "utils/emoji_mapper.h"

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

bool TestNoEmoticons() {
    using namespace spotcloud::utils;

    TEST_ASSERT(!MightContainEmoticon(L""), "Empty string should not contain emoticon");
    TEST_ASSERT(!MightContainEmoticon(L"这首歌真的太好听了！"), "Plain Chinese should not contain emoticon");
    TEST_ASSERT(!MightContainEmoticon(L"Hello world 123!"), "Plain English should not contain emoticon");

    std::wstring text = L"周杰伦 - 晴天";
    TEST_ASSERT(ReplaceNeteaseEmoticons(text) == text, "Unchanged when no bracket");
    return true;
}

bool TestSingleEmoticon() {
    using namespace spotcloud::utils;

    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[可爱]") == L"😊", "[可爱] should map to 😊");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[憨笑]") == L"☺️", "[憨笑] should map to ☺️");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[大笑]") == L"😃", "[大笑] should map to 😃");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[大哭]") == L"😂", "[大哭] should map to 😂");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[流泪]") == L"😭", "[流泪] should map to 😭");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[笑哭]") == L"😂", "[笑哭] should map to 😂");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[爱心]") == L"❤️", "[爱心] should map to ❤️");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[跳舞]") == L"👯", "[跳舞] should map to 👯");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[便便]") == L"💩", "[便便] should map to 💩");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[18]") == L"🔞", "[18] should map to 🔞");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[圈]") == L"⭕", "[圈] should map to ⭕");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[叉]") == L"❌", "[叉] should map to ❌");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[爱意]") == L"💏", "[爱意] should map to 💏");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[示爱]") == L"💑", "[示爱] should map to 💑");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[赞]") == L"👍", "[赞] should map to 👍");
    TEST_ASSERT(ReplaceNeteaseEmoticons(L"[抱抱]") == L"🫂", "[抱抱] should map to 🫂");
    return true;
}

bool TestMixedTextAndEmoticons() {
    using namespace spotcloud::utils;

    std::wstring input = L"前奏一响眼泪就下来了[流泪] 真的太好听了[可爱][大哭] 支持！[强]";
    std::wstring expected = L"前奏一响眼泪就下来了😭 真的太好听了😊😂 支持！👍";
    TEST_ASSERT(ReplaceNeteaseEmoticons(input) == expected, "Mixed comment text failed");

    std::wstring consecutive = L"[可爱][憨笑][大笑]";
    std::wstring expectedConsecutive = L"😊☺️😃";
    TEST_ASSERT(ReplaceNeteaseEmoticons(consecutive) == expectedConsecutive, "Consecutive emoticons failed");
    return true;
}

bool TestUnrecognizedBracketedText() {
    using namespace spotcloud::utils;

    // Normal brackets or unknown tags should not be corrupted
    std::wstring input = L"【精选】周杰伦 [Live版] (2004) [未知表情代码XYZ]";
    std::wstring expected = L"【精选】周杰伦 [Live版] (2004) [未知表情代码XYZ]";
    TEST_ASSERT(ReplaceNeteaseEmoticons(input) == expected, "Unrecognized brackets should be preserved");

    std::wstring unmatched = L"测试 [可爱 未闭合括号 和 [憨笑]";
    std::wstring expectedUnmatched = L"测试 [可爱 未闭合括号 和 ☺️";
    TEST_ASSERT(ReplaceNeteaseEmoticons(unmatched) == expectedUnmatched, "Unmatched bracket should handle gracefully");
    return true;
}

int main() {
    std::cout << "=== Running test_emoji_mapper ===" << std::endl;

    RUN_TEST(TestNoEmoticons);
    RUN_TEST(TestSingleEmoticon);
    RUN_TEST(TestMixedTextAndEmoticons);
    RUN_TEST(TestUnrecognizedBracketedText);

    std::cout << "\nResults: " << g_testsPassed << " passed, "
              << g_testsFailed << " failed of "
              << g_testsRun << " total." << std::endl;

    return (g_testsFailed == 0) ? 0 : 1;
}
