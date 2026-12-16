#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <array>

namespace spotcloud::netease {

// Standard Weapi Cryptographic Constants
inline constexpr const char* kPresetAesKey = "0CoJUm6Qyw8W8jud";
inline constexpr const char* kPresetIv = "0102030405060708";
inline constexpr const char* kBase62Alphabet = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
inline constexpr const char* kRsaModulusHex =
    "e0b509f6259df8642dbc35662901477df22677ec152b5ff68ace615bb7b72515"
    "2b3ab17a876aea8a5aa76d2e417629ec4ee341f56135fccf695280104e0312ec"
    "bda92557c93870114af6c9d05c4f7f0c3685b7a46bee255932575cce10b424d8"
    "13cfe4875d3e82047b97ddef52741d546b8e289dc6935b3ece0462db0a22b8e7";
inline constexpr uint32_t kRsaPublicExponent = 65537; // 0x10001

// Result structure returned by WeapiEncrypt
struct WeapiResult {
    std::string params;     // Base64 double-encrypted payload
    std::string encSecKey;  // 256 lowercase hex digits (RSA-1024 encrypted secret key)
};

// Base64 encoding & decoding
[[nodiscard]] std::string Base64Encode(const uint8_t* data, size_t length);
[[nodiscard]] inline std::string Base64Encode(const std::vector<uint8_t>& data) {
    return Base64Encode(data.data(), data.size());
}
[[nodiscard]] std::vector<uint8_t> Base64Decode(const std::string& base64Str);

// Generate random 16-character secretKey from Base62 alphabet using BCryptGenRandom
[[nodiscard]] std::string GenerateSecretKey(size_t length = 16);

// AES-128-CBC encryption and decryption with PKCS#7 padding via Windows BCrypt
[[nodiscard]] std::vector<uint8_t> Aes128CbcEncrypt(
    const uint8_t* data, size_t length,
    const std::string& key,
    const std::string& iv = kPresetIv
);

[[nodiscard]] inline std::vector<uint8_t> Aes128CbcEncrypt(
    const std::vector<uint8_t>& data,
    const std::string& key,
    const std::string& iv = kPresetIv
) {
    return Aes128CbcEncrypt(data.data(), data.size(), key, iv);
}

[[nodiscard]] std::vector<uint8_t> Aes128CbcDecrypt(
    const uint8_t* data, size_t length,
    const std::string& key,
    const std::string& iv = kPresetIv
);

[[nodiscard]] inline std::vector<uint8_t> Aes128CbcDecrypt(
    const std::vector<uint8_t>& data,
    const std::string& key,
    const std::string& iv = kPresetIv
) {
    return Aes128CbcDecrypt(data.data(), data.size(), key, iv);
}

// 1024-bit BigInt for RSA modular exponentiation: 32 x 32-bit limbs (little-endian)
struct BigInt1024 {
    std::array<uint32_t, 32> limbs{};

    BigInt1024() = default;

    // Initialize from 16-byte secretKey packed into limbs[0..3] as specified in ARCHITECTURE.md line 896-925
    static BigInt1024 FromSecretKey(const std::string& secretKey);

    // Initialize from 256-hex string
    static BigInt1024 FromHex(const std::string& hexStr);

    // Convert to exactly 256 lowercase hex characters (128 bytes, left-zero-padded)
    [[nodiscard]] std::string ToHex256() const;

    // Compute (M^65537) mod N via 16 modular squarings and 1 modular multiplication
    [[nodiscard]] static BigInt1024 ModPow65537(const BigInt1024& M, const BigInt1024& N);
};

// Double AES-128-CBC + RSA-1024 Weapi Encryption
// If customSecretKey is provided (e.g. for testing), it will be used instead of generating a random key.
[[nodiscard]] WeapiResult WeapiEncrypt(
    const std::string& plaintextJson,
    const std::string& customSecretKey = ""
);

} // namespace spotcloud::netease
