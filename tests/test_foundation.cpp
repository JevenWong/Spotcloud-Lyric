#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <cstdlib>

#include "utils/string_utils.h"
#include "utils/raii.h"
#include "config/config.h"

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

// 1. String UTF-8 <-> UTF-16 conversions
bool TestUtf8Utf16Conversions() {
    using namespace spotcloud::utils;

    // Empty string
    TEST_ASSERT(Utf8ToUtf16("") == L"", "Empty UTF-8 should convert to empty wide string");
    TEST_ASSERT(Utf16ToUtf8(L"") == "", "Empty wide string should convert to empty UTF-8 string");

    // Standard ASCII
    std::string ascii = "SpotCloud Native Win32 C++20 Direct2D";
    std::wstring wideAscii = L"SpotCloud Native Win32 C++20 Direct2D";
    TEST_ASSERT(Utf8ToUtf16(ascii) == wideAscii, "ASCII UTF-8 to UTF-16 failed");
    TEST_ASSERT(Utf16ToUtf8(wideAscii) == ascii, "ASCII UTF-16 to UTF-8 failed");

    // Chinese characters and music metadata
    std::string chinese = "网易云音乐 - 周杰伦 - 晴天 (Live 2024 【重制版】)";
    std::wstring wideChinese = L"网易云音乐 - 周杰伦 - 晴天 (Live 2024 【重制版】)";
    TEST_ASSERT(Utf8ToUtf16(chinese) == wideChinese, "Chinese text UTF-8 to UTF-16 failed");
    TEST_ASSERT(Utf16ToUtf8(wideChinese) == chinese, "Chinese text UTF-16 to UTF-8 failed");

    // Emoji, symbols, full-width brackets
    std::string symbols = "🎵 音乐 & 评论 ★☆ 100% 💖 《夜曲》 [Remastered] ";
    std::wstring wideSymbols = L"🎵 音乐 & 评论 ★☆ 100% 💖 《夜曲》 [Remastered] ";
    TEST_ASSERT(Utf8ToUtf16(symbols) == wideSymbols, "Symbols & Emoji UTF-8 to UTF-16 failed");
    TEST_ASSERT(Utf16ToUtf8(wideSymbols) == symbols, "Symbols & Emoji UTF-16 to UTF-8 failed");

    // Roundtrip verification
    std::string complexUtf8 = "测试 / 特殊字符 / ~!@#$%^&*()_+ / 🎧";
    TEST_ASSERT(Utf16ToUtf8(Utf8ToUtf16(complexUtf8)) == complexUtf8, "Roundtrip UTF-8 -> UTF-16 -> UTF-8 failed");

    std::wstring complexWide = L"测试 / 特殊字符 / ~!@#$%^&*()_+ / 🎧";
    TEST_ASSERT(Utf8ToUtf16(Utf16ToUtf8(complexWide)) == complexWide, "Roundtrip UTF-16 -> UTF-8 -> UTF-16 failed");

    // Convenience aliases
    TEST_ASSERT(ToUtf16("test") == L"test", "ToUtf16 alias failed");
    TEST_ASSERT(ToUtf8(L"test") == "test", "ToUtf8 alias failed");
    TEST_ASSERT(Utf8ToWide("test") == L"test", "Utf8ToWide alias failed");
    TEST_ASSERT(WideToUtf8(L"test") == "test", "WideToUtf8 alias failed");

    return true;
}

// 2. String Trimming
bool TestStringTrimming() {
    using namespace spotcloud::utils;

    // Both ends trimmed
    TEST_ASSERT(Trim("  \t\r\n hello world  \n\t ") == "hello world", "Trim std::string failed");
    TEST_ASSERT(Trim(L"  \t\r\n 周杰伦 晴天  \n\t ") == L"周杰伦 晴天", "Trim std::wstring failed");

    // Left trim only
    TEST_ASSERT(TrimLeft("   left only   ") == "left only   ", "TrimLeft std::string failed");
    TEST_ASSERT(TrimLeft(L"   left only   ") == L"left only   ", "TrimLeft std::wstring failed");

    // Right trim only
    TEST_ASSERT(TrimRight("   right only   ") == "   right only", "TrimRight std::string failed");
    TEST_ASSERT(TrimRight(L"   right only   ") == L"   right only", "TrimRight std::wstring failed");

    // Already clean
    TEST_ASSERT(Trim("already clean") == "already clean", "Trim clean std::string failed");
    TEST_ASSERT(Trim(L"already clean") == L"already clean", "Trim clean std::wstring failed");

    // All whitespace
    TEST_ASSERT(Trim("   \t\r\n   ") == "", "Trim all whitespace std::string failed");
    TEST_ASSERT(Trim(L"   \t\r\n   ") == L"", "Trim all whitespace std::wstring failed");

    // Empty string
    TEST_ASSERT(Trim("") == "", "Trim empty std::string failed");
    TEST_ASSERT(Trim(L"") == L"", "Trim empty std::wstring failed");

    // Custom delimiters
    TEST_ASSERT(Trim("---content---", "-") == "content", "Trim custom delimiter std::string failed");
    TEST_ASSERT(Trim(L"###content###", L"#") == L"content", "Trim custom delimiter std::wstring failed");

    // In-place trimming
    std::string s = "   in-place test   ";
    TrimInPlace(s);
    TEST_ASSERT(s == "in-place test", "TrimInPlace std::string failed");

    std::wstring ws = L"   in-place wide test   ";
    TrimInPlace(ws);
    TEST_ASSERT(ws == L"in-place wide test", "TrimInPlace std::wstring failed");

    return true;
}

// 3. URL Encode & Decode
bool TestUrlEncodeDecode() {
    using namespace spotcloud::utils;

    // RFC 3986 unreserved characters should not be encoded
    std::string unreserved = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.~";
    TEST_ASSERT(UrlEncode(unreserved) == unreserved, "Unreserved characters should remain unencoded");

    // Space and reserved characters
    TEST_ASSERT(UrlEncode("hello world") == "hello%20world", "Space should be encoded as %20");
    TEST_ASSERT(UrlEncode("a&b=c?d") == "a%26b%3Dc%3Fd", "Special characters should be encoded");

    // Slash handling
    TEST_ASSERT(UrlEncode("api/v1/search", false) == "api/v1/search", "Slash preserved when encodeSlash=false");
    TEST_ASSERT(UrlEncode("api/v1/search", true) == "api%2Fv1%2Fsearch", "Slash encoded when encodeSlash=true");

    // UTF-8 Chinese characters
    std::string chinese = "网易云";
    std::string encodedChinese = UrlEncode(chinese);
    TEST_ASSERT(encodedChinese == "%E7%BD%91%E6%98%93%E4%BA%91", "UTF-8 Chinese URL encode failed");

    // URL decode
    TEST_ASSERT(UrlDecode("hello%20world") == "hello world", "Decode %20 failed");
    TEST_ASSERT(UrlDecode("hello+world", true) == "hello world", "Decode + as space failed");
    TEST_ASSERT(UrlDecode("hello+world", false) == "hello+world", "Decode + preserved when plusAsSpace=false");
    TEST_ASSERT(UrlDecode(encodedChinese) == chinese, "Decode UTF-8 Chinese failed");

    // Roundtrip verification
    std::string rawQuery = "周杰伦 - 晴天 (Live) & 100% 经典!";
    std::string roundtrip = UrlDecode(UrlEncode(rawQuery));
    TEST_ASSERT(roundtrip == rawQuery, "URL encode/decode roundtrip failed");

    // Resilient handling of malformed percent sequences
    TEST_ASSERT(UrlDecode("100%") == "100%", "Malformed trailing % should be preserved");
    TEST_ASSERT(UrlDecode("test%2") == "test%2", "Malformed single hex digit should be preserved");
    TEST_ASSERT(UrlDecode("test%ZZ") == "test%ZZ", "Malformed invalid hex digits should be preserved");

    return true;
}

// 4. RAII Utilities
struct MockComObject {
    int refCount = 1;
    void Release() {
        --refCount;
    }
};

bool TestRaiiUtilities() {
    using namespace spotcloud::utils;

    // SafeRelease
    {
        MockComObject mock;
        MockComObject* ptr = &mock;
        SafeRelease(ptr);
        TEST_ASSERT(mock.refCount == 0, "SafeRelease must call Release()");
        TEST_ASSERT(ptr == nullptr, "SafeRelease must set pointer to nullptr");

        // SafeRelease on nullptr must be a safe no-op
        SafeRelease(ptr);
        TEST_ASSERT(ptr == nullptr, "SafeRelease on nullptr must remain nullptr");
    }

    // ScopeExit normal execution
    {
        bool executed = false;
        {
            auto guard = MakeScopeExit([&] { executed = true; });
            TEST_ASSERT(!executed, "ScopeExit must not execute before scope end");
        }
        TEST_ASSERT(executed, "ScopeExit must execute at scope exit");
    }

    // ScopeExit Dismiss
    {
        bool dismissedCalled = false;
        {
            auto guard = MakeScopeExit([&] { dismissedCalled = true; });
            guard.Dismiss();
        }
        TEST_ASSERT(!dismissedCalled, "Dismissed ScopeExit must not execute");
    }

    // ScopeExit move semantics
    {
        int executeCount = 0;
        {
            auto guard1 = MakeScopeExit([&] { ++executeCount; });
            auto guard2 = std::move(guard1);
        }
        TEST_ASSERT(executeCount == 1, "Moved ScopeExit must execute exactly once");
    }

    // GdiDcHandle and GdiObjectHandle
    {
        GdiDcHandle hdcMem(::CreateCompatibleDC(nullptr));
        TEST_ASSERT(hdcMem.Get() != nullptr, "CreateCompatibleDC should succeed");
        TEST_ASSERT(static_cast<bool>(hdcMem), "GdiDcHandle operator bool should be true");

        GdiObjectHandle hBrush(::CreateSolidBrush(RGB(255, 128, 0)));
        TEST_ASSERT(hBrush.Get() != nullptr, "CreateSolidBrush should succeed");
        TEST_ASSERT(static_cast<bool>(hBrush), "GdiObjectHandle operator bool should be true");

        // Test GdiSelectObjectScope
        {
            GdiSelectObjectScope selectScope(hdcMem.Get(), hBrush.Get());
            TEST_ASSERT(selectScope.GetOldObject() != nullptr, "GdiSelectObjectScope must capture old object");
        }
        // selectScope restored original object; hBrush and hdcMem will safely clean up on destruction
    }

    return true;
}

// 5. Config Serialization & Deserialization
bool TestConfigSerialization() {
    using namespace spotcloud::config;

    // Default AppSettings
    AppSettings defSettings;
    TEST_ASSERT(defSettings.geometry.x == -1, "Default geometry x should be -1");
    TEST_ASSERT(defSettings.geometry.y == -1, "Default geometry y should be -1");
    TEST_ASSERT(defSettings.geometry.collapsedWidth == 480, "Default collapsedWidth should be 480");
    TEST_ASSERT(defSettings.geometry.collapsedHeight == 58, "Default collapsedHeight should be 58");
    TEST_ASSERT(defSettings.geometry.expandedWidth == 480, "Default expandedWidth should be 480");
    TEST_ASSERT(defSettings.geometry.expandedHeight == 400, "Default expandedHeight should be 400");
    TEST_ASSERT(defSettings.isPinned == false, "Default isPinned should be false");
    TEST_ASSERT(defSettings.musicOnlyFilter == true, "Default musicOnlyFilter should be true");
    TEST_ASSERT(defSettings.customCacheDir.empty(), "Default customCacheDir should be empty");
    TEST_ASSERT(defSettings.carouselIntervalMs == 6000, "Default carouselIntervalMs should be 6000");
    TEST_ASSERT(defSettings.colorScheme == 0, "Default colorScheme should be 常规 (0)");

    // Serialization roundtrip for default settings
    nlohmann::json jDef = defSettings;
    AppSettings parsedDef = jDef.get<AppSettings>();
    TEST_ASSERT(parsedDef == defSettings, "Default settings JSON roundtrip failed");

    // Custom AppSettings
    AppSettings custom;
    custom.geometry.x = 120;
    custom.geometry.y = 80;
    custom.geometry.collapsedWidth = 500;
    custom.geometry.collapsedHeight = 60;
    custom.geometry.expandedWidth = 500;
    custom.geometry.expandedHeight = 420;
    custom.isPinned = true;
    custom.musicOnlyFilter = false;
    custom.customCacheDir = L"C:\\Users\\SpotCloud\\Cache\\测试目录";
    custom.carouselIntervalMs = 7500;
    custom.colorScheme = 1;

    nlohmann::json jCustom = custom;
    AppSettings parsedCustom = jCustom.get<AppSettings>();
    TEST_ASSERT(parsedCustom == custom, "Custom settings JSON roundtrip failed");
    TEST_ASSERT(parsedCustom.geometry.x == 120, "Custom geometry x mismatch");
    TEST_ASSERT(parsedCustom.isPinned == true, "Custom isPinned mismatch");
    TEST_ASSERT(parsedCustom.musicOnlyFilter == false, "Custom musicOnlyFilter mismatch");
    TEST_ASSERT(parsedCustom.customCacheDir == L"C:\\Users\\SpotCloud\\Cache\\测试目录", "Custom customCacheDir mismatch");
    TEST_ASSERT(parsedCustom.carouselIntervalMs == 7500, "Custom carouselIntervalMs mismatch");
    TEST_ASSERT(parsedCustom.colorScheme == 1, "Custom colorScheme mismatch");

    // Alias compatibility tests (isLocked -> isPinned, isMusicOnly -> musicOnlyFilter)
    nlohmann::json jAliases = {
        {"isLocked", true},
        {"isMusicOnly", false}
    };
    AppSettings parsedAliases = jAliases.get<AppSettings>();
    TEST_ASSERT(parsedAliases.isPinned == true, "Alias 'isLocked' should map to isPinned");
    TEST_ASSERT(parsedAliases.musicOnlyFilter == false, "Alias 'isMusicOnly' should map to musicOnlyFilter");

    return true;
}

// 6. Config Save and Load to Disk
bool TestConfigFileSaveAndLoad() {
    using namespace spotcloud::config;

    std::filesystem::path tempDir = std::filesystem::temp_directory_path();
    std::filesystem::path testPath = tempDir / L"spotcloud_test_foundation_config.json";

    std::error_code ec;
    std::filesystem::remove(testPath, ec);

    AppSettings toSave;
    toSave.geometry.x = 220;
    toSave.geometry.y = 150;
    toSave.geometry.collapsedWidth = 480;
    toSave.geometry.collapsedHeight = 58;
    toSave.geometry.expandedWidth = 480;
    toSave.geometry.expandedHeight = 450;
    toSave.isPinned = true;
    toSave.musicOnlyFilter = true;
    toSave.customCacheDir = L"D:\\Music\\SpotCloud\\自定义缓存";
    toSave.carouselIntervalMs = 8000;

    bool saveResult = SaveConfig(toSave, testPath.wstring());
    TEST_ASSERT(saveResult, "SaveConfig should return true");
    TEST_ASSERT(std::filesystem::exists(testPath), "Saved config file must exist on disk");

    AppSettings loaded = LoadConfig(testPath.wstring());
    TEST_ASSERT(loaded == toSave, "Loaded config must match saved config");

    // Cleanup
    std::filesystem::remove(testPath, ec);
    return true;
}

// 7. Config Corrupted File Recovery
bool TestConfigCorruptedRecovery() {
    using namespace spotcloud::config;

    std::filesystem::path tempDir = std::filesystem::temp_directory_path();
    std::filesystem::path corruptPath = tempDir / L"spotcloud_test_corrupt.json";
    std::filesystem::path nonExistentPath = tempDir / L"spotcloud_test_non_existent.json";

    std::error_code ec;
    std::filesystem::remove(corruptPath, ec);
    std::filesystem::remove(nonExistentPath, ec);

    // 1. Non-existent file should safely return default settings
    AppSettings fromNonExistent = LoadConfig(nonExistentPath.wstring());
    AppSettings defaultSettings;
    TEST_ASSERT(fromNonExistent == defaultSettings, "Loading non-existent file must return default settings");

    // 2. Corrupted JSON file should recover gracefully to default settings
    {
        std::ofstream out(corruptPath, std::ios::binary);
        out << "{ invalid json syntax: [ not closed ...";
        out.close();
    }
    AppSettings fromCorrupt = LoadConfig(corruptPath.wstring());
    TEST_ASSERT(fromCorrupt == defaultSettings, "Loading corrupt JSON must recover to default settings");

    // 3. Valid JSON with empty object {} should populate defaults
    {
        std::ofstream out(corruptPath, std::ios::binary | std::ios::trunc);
        out << "{}";
        out.close();
    }
    AppSettings fromEmptyJson = LoadConfig(corruptPath.wstring());
    TEST_ASSERT(fromEmptyJson == defaultSettings, "Loading empty JSON object must return default settings");

    // 4. Valid JSON with partially valid fields
    {
        std::ofstream out(corruptPath, std::ios::binary | std::ios::trunc);
        out << "{\"isPinned\": true, \"carouselIntervalMs\": 9999}";
        out.close();
    }
    AppSettings fromPartial = LoadConfig(corruptPath.wstring());
    TEST_ASSERT(fromPartial.isPinned == true, "Partial JSON isPinned should be loaded");
    TEST_ASSERT(fromPartial.carouselIntervalMs == 9999, "Partial JSON carouselIntervalMs should be loaded");
    TEST_ASSERT(fromPartial.musicOnlyFilter == true, "Missing fields should retain defaults");
    TEST_ASSERT(fromPartial.geometry == defaultSettings.geometry, "Missing geometry should retain defaults");

    // Cleanup
    std::filesystem::remove(corruptPath, ec);
    return true;
}

// 8. Default Config Path Resolution
bool TestGetDefaultConfigPath() {
    using namespace spotcloud::config;

    std::wstring path = GetDefaultConfigPath();
    TEST_ASSERT(!path.empty(), "Default config path must not be empty");
    TEST_ASSERT(path.find(L"spotcloud-lyric") != std::wstring::npos, "Default config path should contain spotcloud-lyric");
    TEST_ASSERT(path.find(L"config.json") != std::wstring::npos, "Default config path should contain config.json");

    return true;
}

// 9. Traditional Chinese to Simplified Chinese Conversion
bool TestToSimplifiedChinese() {
    using namespace spotcloud::utils;

    TEST_ASSERT(ToSimplifiedChinese(L"") == L"", "Empty string should return empty");
    TEST_ASSERT(ToSimplifiedChinese(L"周杰倫") == L"周杰伦", "Jay Chou traditional to simplified failed");
    TEST_ASSERT(ToSimplifiedChinese(L"王菲 - 紅豆") == L"王菲 - 红豆", "Faye Wong Red Bean failed");
    TEST_ASSERT(ToSimplifiedChinese(L"陳奕迅 - 十年") == L"陈奕迅 - 十年", "Eason Chan Ten Years failed");
    TEST_ASSERT(ToSimplifiedChinese(L"葉惠美") == L"叶惠美", "Yeh Hui-Mei failed");
    TEST_ASSERT(ToSimplifiedChinese(L"晴天 (Remastered 2020)") == L"晴天 (Remastered 2020)", "Mixed text failed");
    TEST_ASSERT(ToSimplifiedChinese(L"张学友 - 吻别") == L"张学友 - 吻别", "Already simplified text should remain unchanged");

    return true;
}

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "  SpotCloud Native - Foundation Tests   " << std::endl;
    std::cout << "========================================" << std::endl;

    RUN_TEST(TestUtf8Utf16Conversions);
    RUN_TEST(TestStringTrimming);
    RUN_TEST(TestUrlEncodeDecode);
    RUN_TEST(TestToSimplifiedChinese);
    RUN_TEST(TestRaiiUtilities);
    RUN_TEST(TestConfigSerialization);
    RUN_TEST(TestConfigFileSaveAndLoad);
    RUN_TEST(TestConfigCorruptedRecovery);
    RUN_TEST(TestGetDefaultConfigPath);

    std::cout << "========================================" << std::endl;
    std::cout << "Summary: " << g_testsPassed << "/" << g_testsRun
              << " test suites passed. Failures: " << g_testsFailed << std::endl;
    std::cout << "========================================" << std::endl;

    return (g_testsFailed == 0) ? 0 : 1;
}
