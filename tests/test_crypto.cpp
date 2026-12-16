#include <iostream>
#include <string>
#include <vector>
#include <cstdint>
#include <algorithm>

#include "netease/crypto.h"
#include "netease/winhttp_utils.h"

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

// 1. Test Base64 Encoding & Decoding
bool TestBase64EncodeDecode() {
    using namespace spotcloud::netease;

    // Standard RFC 4648 test vectors
    TEST_ASSERT(Base64Encode(nullptr, 0) == "", "Base64 empty failed");

    std::string f = "f";
    TEST_ASSERT(Base64Encode(reinterpret_cast<const uint8_t*>(f.data()), f.size()) == "Zg==", "Base64 'f' failed");

    std::string fo = "fo";
    TEST_ASSERT(Base64Encode(reinterpret_cast<const uint8_t*>(fo.data()), fo.size()) == "Zm8=", "Base64 'fo' failed");

    std::string foo = "foo";
    TEST_ASSERT(Base64Encode(reinterpret_cast<const uint8_t*>(foo.data()), foo.size()) == "Zm9v", "Base64 'foo' failed");

    std::string foob = "foob";
    TEST_ASSERT(Base64Encode(reinterpret_cast<const uint8_t*>(foob.data()), foob.size()) == "Zm9vYg==", "Base64 'foob' failed");

    std::string fooba = "fooba";
    TEST_ASSERT(Base64Encode(reinterpret_cast<const uint8_t*>(fooba.data()), fooba.size()) == "Zm9vYmE=", "Base64 'fooba' failed");

    std::string foobar = "foobar";
    TEST_ASSERT(Base64Encode(reinterpret_cast<const uint8_t*>(foobar.data()), foobar.size()) == "Zm9vYmFy", "Base64 'foobar' failed");

    // Roundtrip decoding
    auto decFoobar = Base64Decode("Zm9vYmFy");
    std::string decFoobarStr(decFoobar.begin(), decFoobar.end());
    TEST_ASSERT(decFoobarStr == "foobar", "Base64 decode 'foobar' failed");

    // Complex UTF-8 string roundtrip
    std::string chinese = "网易云音乐 Weapi 加密测试 🎵 123456";
    std::vector<uint8_t> chineseBytes(chinese.begin(), chinese.end());
    std::string b64Chinese = Base64Encode(chineseBytes);
    std::vector<uint8_t> decodedChinese = Base64Decode(b64Chinese);
    std::string decodedChineseStr(decodedChinese.begin(), decodedChinese.end());
    TEST_ASSERT(decodedChineseStr == chinese, "Base64 roundtrip with UTF-8 failed");

    return true;
}

// 2. Test AES-128-CBC Encryption & Decryption via BCrypt
bool TestAes128CbcEncryptionDecryption() {
    using namespace spotcloud::netease;

    std::string key = kPresetAesKey;
    std::string iv = kPresetIv;

    // Test data across various block lengths
    std::vector<std::string> testCases = {
        "A",                                         // 1 byte
        "123456789012345",                           // 15 bytes
        "1234567890123456",                          // 16 bytes (exact 1 block, padded to 32 bytes)
        "12345678901234567",                         // 17 bytes (padded to 32 bytes)
        "{\"rid\":\"R_SO_4_186016\",\"limit\":20}",  // JSON payload
        std::string(256, 'X')                        // 256 bytes
    };

    for (const auto& plaintext : testCases) {
        std::vector<uint8_t> plainBytes(plaintext.begin(), plaintext.end());
        std::vector<uint8_t> ciphertext = Aes128CbcEncrypt(plainBytes, key, iv);

        TEST_ASSERT(!ciphertext.empty(), "Ciphertext should not be empty");
        TEST_ASSERT(ciphertext.size() % 16 == 0, "Ciphertext size must be multiple of 16 (AES block size)");
        TEST_ASSERT(ciphertext.size() > plainBytes.size(), "Ciphertext with PKCS#7 padding must be larger than plaintext");

        std::vector<uint8_t> decrypted = Aes128CbcDecrypt(ciphertext, key, iv);
        TEST_ASSERT(!decrypted.empty(), "Decrypted data should not be empty");
        TEST_ASSERT(decrypted == plainBytes, "Decrypted data must match original plaintext exactly");
    }

    // 0-byte input test cases (Defect fix verification)
    {
        auto ToHex = [](const std::vector<uint8_t>& bytes) -> std::string {
            static const char hexChars[] = "0123456789abcdef";
            std::string hex;
            hex.reserve(bytes.size() * 2);
            for (uint8_t b : bytes) {
                hex.push_back(hexChars[(b >> 4) & 0x0F]);
                hex.push_back(hexChars[b & 0x0F]);
            }
            return hex;
        };

        // 1. Encrypting empty vector produces 16 bytes of ciphertext matching expected hex
        std::vector<uint8_t> emptyVec;
        std::vector<uint8_t> emptyCipher = Aes128CbcEncrypt(emptyVec, key, iv);
        TEST_ASSERT(emptyCipher.size() == 16, "0-byte input must produce 16-byte PKCS#7 block");
        std::string emptyHex = ToHex(emptyCipher);
        TEST_ASSERT(emptyHex == "d714c95766463ee3c00d0667b559f0cc",
                    "0-byte input encryption must match expected hex vector d714c95766463ee3c00d0667b559f0cc");

        // 2. Decrypting those 16 bytes produces an empty vector (0 bytes)
        std::vector<uint8_t> emptyDecrypted = Aes128CbcDecrypt(emptyCipher, key, iv);
        TEST_ASSERT(emptyDecrypted.empty(), "Decryption of 16-byte ciphertext from 0-byte plaintext must produce 0 bytes");

        // 3. Encrypting (nullptr, 0) produces the same 16-byte ciphertext
        std::vector<uint8_t> nullCipher = Aes128CbcEncrypt(nullptr, 0, key, iv);
        TEST_ASSERT(nullCipher.size() == 16, "Encrypting (nullptr, 0) must produce 16-byte ciphertext");
        TEST_ASSERT(ToHex(nullCipher) == "d714c95766463ee3c00d0667b559f0cc",
                    "Encrypting (nullptr, 0) must match expected hex vector d714c95766463ee3c00d0667b559f0cc");
    }

    return true;
}

// 3. Test Random SecretKey Generation
bool TestSecretKeyGeneration() {
    using namespace spotcloud::netease;

    std::string key1 = GenerateSecretKey(16);
    std::string key2 = GenerateSecretKey(16);

    TEST_ASSERT(key1.size() == 16, "Secret key length must be 16");
    TEST_ASSERT(key2.size() == 16, "Secret key length must be 16");
    TEST_ASSERT(key1 != key2, "Two randomly generated keys should not be identical");

    std::string alphabet = kBase62Alphabet;
    for (char c : key1) {
        TEST_ASSERT(alphabet.find(c) != std::string::npos, "Key character must belong to Base62 alphabet");
    }
    for (char c : key2) {
        TEST_ASSERT(alphabet.find(c) != std::string::npos, "Key character must belong to Base62 alphabet");
    }

    return true;
}

// 4. Test BigInt1024 Limb Packing
bool TestBigIntLimbPacking() {
    using namespace spotcloud::netease;

    std::string secretKey = "abcdef0123456789";
    BigInt1024 M = BigInt1024::FromSecretKey(secretKey);

    // Verify exact limb packing from ARCHITECTURE.md Section 6.1.2:
    // M = 0x39383736353433323130666564636261
    TEST_ASSERT(M.limbs[0] == 0x64636261, "Limb 0 mismatch");
    TEST_ASSERT(M.limbs[1] == 0x31306665, "Limb 1 mismatch");
    TEST_ASSERT(M.limbs[2] == 0x35343332, "Limb 2 mismatch");
    TEST_ASSERT(M.limbs[3] == 0x39383736, "Limb 3 mismatch");

    for (size_t i = 4; i < 32; ++i) {
        TEST_ASSERT(M.limbs[i] == 0, "Higher limbs [4..31] must be zero");
    }

    return true;
}

// 5. Test BigInt1024 RSA Modular Exponentiation against Golden Vector
bool TestBigIntRsaModularExponentiation() {
    using namespace spotcloud::netease;

    std::string secretKey = "abcdef0123456789";
    BigInt1024 M = BigInt1024::FromSecretKey(secretKey);
    BigInt1024 N = BigInt1024::FromHex(kRsaModulusHex);

    BigInt1024 C = BigInt1024::ModPow65537(M, N);
    std::string encSecKey = C.ToHex256();

    // Golden test vector calculated via Python pow(M, 65537, N) and test_weapi_live_check.cjs:
    std::string expectedHex =
        "b5121d4c07109e2ab7c4e1f830eb9533d6867ae56063ec9ff1aaed9983242c5f"
        "8d2117b03b1a2e0969733cd0a03dfd05f3e0adf903cd4ef513d36252afe7ea07"
        "9e2a165fd1c4a47de2203fb94d496a252737ab80fa61d499786b67d7913f415d"
        "3613f73c196a86ff89322e0bf8ac5622a6383f99dfaea928f0d5002dffa756ca";

    TEST_ASSERT(encSecKey.size() == 256, "encSecKey length must be exactly 256 lowercase hex characters");
    TEST_ASSERT(encSecKey == expectedHex, "encSecKey does not match golden test vector");

    return true;
}

// 6. Test WeapiEncrypt End-to-End Pipeline & Decrypt Reversibility
bool TestWeapiEncryptPipeline() {
    using namespace spotcloud::netease;

    std::string plaintextJson = "{\"rid\":\"R_SO_4_186016\",\"limit\":20,\"offset\":0,\"csrf_token\":\"\"}";
    std::string fixedSecretKey = "abcdef0123456789";

    // 1. With deterministic secretKey
    WeapiResult res = WeapiEncrypt(plaintextJson, fixedSecretKey);

    TEST_ASSERT(!res.params.empty(), "params should not be empty");
    TEST_ASSERT(res.encSecKey.size() == 256, "encSecKey must be 256 characters");

    // Golden vector verification for encSecKey
    std::string expectedHex =
        "b5121d4c07109e2ab7c4e1f830eb9533d6867ae56063ec9ff1aaed9983242c5f"
        "8d2117b03b1a2e0969733cd0a03dfd05f3e0adf903cd4ef513d36252afe7ea07"
        "9e2a165fd1c4a47de2203fb94d496a252737ab80fa61d499786b67d7913f415d"
        "3613f73c196a86ff89322e0bf8ac5622a6383f99dfaea928f0d5002dffa756ca";
    TEST_ASSERT(res.encSecKey == expectedHex, "encSecKey mismatch in WeapiEncrypt");

    // 2. Full Decryption Pipeline Verification:
    // Decode params Base64 -> decrypt with fixedSecretKey -> get enc1 Base64
    std::vector<uint8_t> paramsCiphertext = Base64Decode(res.params);
    std::vector<uint8_t> enc1Decrypted = Aes128CbcDecrypt(paramsCiphertext, fixedSecretKey, kPresetIv);
    std::string enc1Str(enc1Decrypted.begin(), enc1Decrypted.end());

    // Decode enc1 Base64 -> decrypt with kPresetAesKey -> get original plaintext JSON
    std::vector<uint8_t> enc1Ciphertext = Base64Decode(enc1Str);
    std::vector<uint8_t> originalPlaintext = Aes128CbcDecrypt(enc1Ciphertext, kPresetAesKey, kPresetIv);
    std::string recoveredJson(originalPlaintext.begin(), originalPlaintext.end());

    TEST_ASSERT(recoveredJson == plaintextJson, "Recovered JSON must match original plaintext JSON");

    // 3. With random secretKey
    WeapiResult randomRes = WeapiEncrypt(plaintextJson);
    TEST_ASSERT(!randomRes.params.empty(), "Random params should not be empty");
    TEST_ASSERT(randomRes.encSecKey.size() == 256, "Random encSecKey must be 256 hex characters");

    return true;
}

// 7. Test WinHTTP Utils Edge Cases (offline)
bool TestWinHttpUtilsEdgeCases() {
    using namespace spotcloud::netease;

    TEST_ASSERT(DownloadWinHttpUrlBytes(nullptr, "https://example.com").empty(),
                "DownloadWinHttpUrlBytes with null session must return empty");

    ScopedHInternet session = OpenWinHttpSession(L"SpotCloudTest/1.0", 4000, 4000, 8000, true);
    TEST_ASSERT(static_cast<bool>(session) == true,
                "OpenWinHttpSession must return a valid handle");

    TEST_ASSERT(DownloadWinHttpUrlBytes(session, "").empty(),
                "DownloadWinHttpUrlBytes with empty URL must return empty");
    TEST_ASSERT(DownloadWinHttpUrlBytes(session, "not a url").empty(),
                "DownloadWinHttpUrlBytes with invalid URL must return empty");
    TEST_ASSERT(DownloadWinHttpUrlBytes(session, "ftp://127.0.0.1/cover.jpg").empty(),
                "DownloadWinHttpUrlBytes with non-HTTP(S) scheme must return empty");

    return true;
}

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "  SpotCloud Native - NetEase Crypto Tests" << std::endl;
    std::cout << "========================================" << std::endl;

    RUN_TEST(TestBase64EncodeDecode);
    RUN_TEST(TestAes128CbcEncryptionDecryption);
    RUN_TEST(TestSecretKeyGeneration);
    RUN_TEST(TestBigIntLimbPacking);
    RUN_TEST(TestBigIntRsaModularExponentiation);
    RUN_TEST(TestWeapiEncryptPipeline);
    RUN_TEST(TestWinHttpUtilsEdgeCases);

    std::cout << "========================================" << std::endl;
    std::cout << "Summary: " << g_testsPassed << "/" << g_testsRun
              << " test suites passed. Failures: " << g_testsFailed << std::endl;
    std::cout << "========================================" << std::endl;

    return (g_testsFailed == 0) ? 0 : 1;
}
