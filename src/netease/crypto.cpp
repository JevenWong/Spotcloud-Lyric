#include "crypto.h"

#include <windows.h>
#include <bcrypt.h>

#include <cstring>
#include <stdexcept>

namespace spotcloud::netease {

namespace {

// Base62 character table
constexpr char kBase64Chars[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "abcdefghijklmnopqrstuvwxyz"
    "0123456789+/";

// 65-limb structure for multi-precision product (64 limbs) + overflow guard limb
struct BigInt2080 {
    std::array<uint32_t, 65> limbs{};
};

BigInt2080 Multiply1024(const BigInt1024& a, const BigInt1024& b) {
    BigInt2080 c{};
    for (int i = 0; i < 32; ++i) {
        uint64_t carry = 0;
        for (int j = 0; j < 32; ++j) {
            uint64_t cur = static_cast<uint64_t>(a.limbs[i]) * b.limbs[j] + c.limbs[i + j] + carry;
            c.limbs[i + j] = static_cast<uint32_t>(cur);
            carry = cur >> 32;
        }
        int k = i + 32;
        while (carry > 0 && k < 65) {
            uint64_t cur = static_cast<uint64_t>(c.limbs[k]) + carry;
            c.limbs[k] = static_cast<uint32_t>(cur);
            carry = cur >> 32;
            ++k;
        }
    }
    return c;
}

// Knuth Algorithm D division: computes u mod v
// Note: Since v[31] >= 0x80000000 (modulus MSB = 1), v is already normalized (d = 0).
BigInt1024 ModuloKnuth(BigInt2080& u, const BigInt1024& v) {
    constexpr int n = 32;
    constexpr int m = 65 - n - 1; // 32
    constexpr uint64_t B = 1ULL << 32;

    for (int j = m; j >= 0; --j) {
        uint64_t num = (static_cast<uint64_t>(u.limbs[j + n]) << 32) | u.limbs[j + n - 1];
        uint64_t q_hat = num / v.limbs[n - 1];
        uint64_t r_hat = num % v.limbs[n - 1];

        while (q_hat >= B || (q_hat * v.limbs[n - 2] > (r_hat << 32) + u.limbs[j + n - 2])) {
            q_hat -= 1;
            r_hat += v.limbs[n - 1];
            if (r_hat >= B) {
                break;
            }
        }

        // Multiply and subtract: u[j..j+n] -= q_hat * v
        uint64_t borrow = 0;
        for (int i = 0; i < n; ++i) {
            uint64_t prod = q_hat * v.limbs[i] + borrow;
            uint32_t p_lo = static_cast<uint32_t>(prod);
            borrow = prod >> 32;
            if (u.limbs[j + i] < p_lo) {
                borrow += 1;
            }
            u.limbs[j + i] -= p_lo;
        }

        if (u.limbs[j + n] < borrow) {
            u.limbs[j + n] -= static_cast<uint32_t>(borrow);
            // Underflow: q_hat was 1 too large, add back v
            uint64_t carry = 0;
            for (int i = 0; i < n; ++i) {
                uint64_t s = static_cast<uint64_t>(u.limbs[j + i]) + v.limbs[i] + carry;
                u.limbs[j + i] = static_cast<uint32_t>(s);
                carry = s >> 32;
            }
            u.limbs[j + n] += static_cast<uint32_t>(carry);
        } else {
            u.limbs[j + n] -= static_cast<uint32_t>(borrow);
        }
    }

    BigInt1024 rem;
    for (int i = 0; i < n; ++i) {
        rem.limbs[i] = u.limbs[i];
    }
    return rem;
}

BigInt1024 ModMul(const BigInt1024& a, const BigInt1024& b, const BigInt1024& n) {
    BigInt2080 prod = Multiply1024(a, b);
    return ModuloKnuth(prod, n);
}

struct AesCbcProvider {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    DWORD cbKeyObject = 0;
    bool valid = false;

    AesCbcProvider() {
        NTSTATUS status = ::BCryptOpenAlgorithmProvider(
            &hAlg, BCRYPT_AES_ALGORITHM, MS_PRIMITIVE_PROVIDER, 0);
        if (!BCRYPT_SUCCESS(status) || !hAlg) {
            hAlg = nullptr;
            return;
        }
        status = ::BCryptSetProperty(
            hAlg,
            BCRYPT_CHAINING_MODE,
            reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_CBC)),
            sizeof(BCRYPT_CHAIN_MODE_CBC),
            0);
        if (!BCRYPT_SUCCESS(status)) {
            ::BCryptCloseAlgorithmProvider(hAlg, 0);
            hAlg = nullptr;
            return;
        }
        DWORD cbData = 0;
        status = ::BCryptGetProperty(
            hAlg, BCRYPT_OBJECT_LENGTH,
            reinterpret_cast<PUCHAR>(&cbKeyObject), sizeof(DWORD), &cbData, 0);
        if (!BCRYPT_SUCCESS(status) || cbKeyObject == 0) {
            ::BCryptCloseAlgorithmProvider(hAlg, 0);
            hAlg = nullptr;
            return;
        }
        valid = true;
    }

    ~AesCbcProvider() {
        if (hAlg) {
            ::BCryptCloseAlgorithmProvider(hAlg, 0);
            hAlg = nullptr;
        }
    }

    AesCbcProvider(const AesCbcProvider&) = delete;
    AesCbcProvider& operator=(const AesCbcProvider&) = delete;
};

const AesCbcProvider& GetAesCbcProvider() {
    static const AesCbcProvider provider;
    return provider;
}

struct ScopedBCryptKey {
    BCRYPT_KEY_HANDLE hKey = nullptr;
    ~ScopedBCryptKey() {
        if (hKey) {
            ::BCryptDestroyKey(hKey);
        }
    }
};

} // anonymous namespace

// ---------------------------------------------------------------------------
// Base64 Encoding & Decoding
// ---------------------------------------------------------------------------

std::string Base64Encode(const uint8_t* data, size_t length) {
    std::string out;
    out.reserve(((length + 2) / 3) * 4);

    size_t i = 0;
    while (i + 2 < length) {
        uint32_t val = (static_cast<uint32_t>(data[i]) << 16) |
                       (static_cast<uint32_t>(data[i + 1]) << 8) |
                       static_cast<uint32_t>(data[i + 2]);
        out.push_back(kBase64Chars[(val >> 18) & 0x3F]);
        out.push_back(kBase64Chars[(val >> 12) & 0x3F]);
        out.push_back(kBase64Chars[(val >> 6) & 0x3F]);
        out.push_back(kBase64Chars[val & 0x3F]);
        i += 3;
    }

    if (i < length) {
        uint32_t val = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < length) {
            val |= static_cast<uint32_t>(data[i + 1]) << 8;
            out.push_back(kBase64Chars[(val >> 18) & 0x3F]);
            out.push_back(kBase64Chars[(val >> 12) & 0x3F]);
            out.push_back(kBase64Chars[(val >> 6) & 0x3F]);
            out.push_back('=');
        } else {
            out.push_back(kBase64Chars[(val >> 18) & 0x3F]);
            out.push_back(kBase64Chars[(val >> 12) & 0x3F]);
            out.push_back('=');
            out.push_back('=');
        }
    }

    return out;
}

std::vector<uint8_t> Base64Decode(const std::string& base64Str) {
    static const auto decodeTable = []() {
        std::array<int8_t, 256> tbl;
        tbl.fill(-1);
        for (int i = 0; i < 64; ++i) {
            tbl[static_cast<uint8_t>(kBase64Chars[i])] = static_cast<int8_t>(i);
        }
        return tbl;
    }();

    std::vector<uint8_t> out;
    out.reserve((base64Str.size() * 3) / 4);

    uint32_t buf = 0;
    int bits = 0;

    for (char c : base64Str) {
        if (c == '=') {
            break;
        }
        uint8_t uc = static_cast<uint8_t>(c);
        int8_t val = decodeTable[uc];
        if (val < 0) {
            continue; // Skip whitespace or invalid chars
        }
        buf = (buf << 6) | static_cast<uint32_t>(val);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>((buf >> bits) & 0xFF));
        }
    }

    return out;
}

// ---------------------------------------------------------------------------
// Secret Key Generation via BCryptGenRandom
// ---------------------------------------------------------------------------

std::string GenerateSecretKey(size_t length) {
    std::vector<uint8_t> randBytes(length);
    NTSTATUS status = BCryptGenRandom(
        nullptr,
        randBytes.data(),
        static_cast<ULONG>(length),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG
    );
    if (!BCRYPT_SUCCESS(status)) {
        // Fallback to rand() if system RNG is unavailable
        for (size_t i = 0; i < length; ++i) {
            randBytes[i] = static_cast<uint8_t>(std::rand() & 0xFF);
        }
    }

    std::string secret;
    secret.reserve(length);
    for (size_t i = 0; i < length; ++i) {
        secret.push_back(kBase62Alphabet[randBytes[i] % 62]);
    }
    return secret;
}

// ---------------------------------------------------------------------------
// Windows BCrypt AES-128-CBC Encryption / Decryption with PKCS#7 Padding
// ---------------------------------------------------------------------------

std::vector<uint8_t> Aes128CbcEncrypt(
    const uint8_t* data, size_t length,
    const std::string& key,
    const std::string& iv
) {
    if ((data == nullptr && length > 0) || key.size() != 16 || iv.size() != 16) {
        return {};
    }

    uint8_t dummy = 0;
    const uint8_t* pInput = (length == 0 && data == nullptr) ? &dummy : data;

    const auto& provider = GetAesCbcProvider();
    if (!provider.valid) {
        return {};
    }

    std::vector<uint8_t> keyObject(provider.cbKeyObject);
    ScopedBCryptKey scopedKey;
    NTSTATUS status = ::BCryptGenerateSymmetricKey(
        provider.hAlg,
        &scopedKey.hKey,
        keyObject.data(),
        provider.cbKeyObject,
        reinterpret_cast<PUCHAR>(const_cast<char*>(key.data())),
        static_cast<ULONG>(key.size()),
        0
    );
    if (!BCRYPT_SUCCESS(status)) {
        return {};
    }

    // Determine output size
    std::array<uint8_t, 16> ivCopy{};
    std::memcpy(ivCopy.data(), iv.data(), 16);
    ULONG cbResult = 0;
    status = ::BCryptEncrypt(
        scopedKey.hKey,
        reinterpret_cast<PUCHAR>(const_cast<uint8_t*>(pInput)),
        static_cast<ULONG>(length),
        nullptr,
        ivCopy.data(),
        static_cast<ULONG>(ivCopy.size()),
        nullptr,
        0,
        &cbResult,
        BCRYPT_BLOCK_PADDING
    );

    if (!BCRYPT_SUCCESS(status)) {
        return {};
    }

    std::vector<uint8_t> ciphertext(cbResult);
    std::memcpy(ivCopy.data(), iv.data(), 16); // Reset IV as BCrypt modifies it in-place
    status = ::BCryptEncrypt(
        scopedKey.hKey,
        reinterpret_cast<PUCHAR>(const_cast<uint8_t*>(pInput)),
        static_cast<ULONG>(length),
        nullptr,
        ivCopy.data(),
        static_cast<ULONG>(ivCopy.size()),
        ciphertext.data(),
        static_cast<ULONG>(ciphertext.size()),
        &cbResult,
        BCRYPT_BLOCK_PADDING
    );

    if (!BCRYPT_SUCCESS(status)) {
        return {};
    }
    ciphertext.resize(cbResult);
    return ciphertext;
}

std::vector<uint8_t> Aes128CbcDecrypt(
    const uint8_t* data, size_t length,
    const std::string& key,
    const std::string& iv
) {
    if (!data || key.size() != 16 || iv.size() != 16 || length == 0 || (length % 16 != 0)) {
        return {};
    }

    const auto& provider = GetAesCbcProvider();
    if (!provider.valid) {
        return {};
    }

    std::vector<uint8_t> keyObject(provider.cbKeyObject);
    ScopedBCryptKey scopedKey;
    NTSTATUS status = ::BCryptGenerateSymmetricKey(
        provider.hAlg,
        &scopedKey.hKey,
        keyObject.data(),
        provider.cbKeyObject,
        reinterpret_cast<PUCHAR>(const_cast<char*>(key.data())),
        static_cast<ULONG>(key.size()),
        0
    );
    if (!BCRYPT_SUCCESS(status)) {
        return {};
    }

    std::array<uint8_t, 16> ivCopy{};
    std::memcpy(ivCopy.data(), iv.data(), 16);
    ULONG cbResult = 0;
    status = ::BCryptDecrypt(
        scopedKey.hKey,
        reinterpret_cast<PUCHAR>(const_cast<uint8_t*>(data)),
        static_cast<ULONG>(length),
        nullptr,
        ivCopy.data(),
        static_cast<ULONG>(ivCopy.size()),
        nullptr,
        0,
        &cbResult,
        BCRYPT_BLOCK_PADDING
    );

    if (!BCRYPT_SUCCESS(status)) {
        return {};
    }

    std::vector<uint8_t> plaintext(cbResult);
    std::memcpy(ivCopy.data(), iv.data(), 16);
    status = ::BCryptDecrypt(
        scopedKey.hKey,
        reinterpret_cast<PUCHAR>(const_cast<uint8_t*>(data)),
        static_cast<ULONG>(length),
        nullptr,
        ivCopy.data(),
        static_cast<ULONG>(ivCopy.size()),
        plaintext.data(),
        static_cast<ULONG>(plaintext.size()),
        &cbResult,
        BCRYPT_BLOCK_PADDING
    );

    if (!BCRYPT_SUCCESS(status)) {
        return {};
    }
    plaintext.resize(cbResult);
    return plaintext;
}

// ---------------------------------------------------------------------------
// BigInt1024 Implementation
// ---------------------------------------------------------------------------

BigInt1024 BigInt1024::FromSecretKey(const std::string& secretKey) {
    BigInt1024 res;
    if (secretKey.size() >= 16) {
        // Direct little-endian packing of 16-byte secretKey into limbs[0..3]
        // As verified in ARCHITECTURE.md lines 896-931 and tests/verify_limbs.cpp
        std::memcpy(res.limbs.data(), secretKey.data(), 16);
    }
    return res;
}

BigInt1024 BigInt1024::FromHex(const std::string& hexStr) {
    BigInt1024 res;
    std::string s = hexStr;
    if (s.size() < 256) {
        s = std::string(256 - s.size(), '0') + s;
    }
    for (int i = 0; i < 32; ++i) {
        int pos = 256 - (i + 1) * 8;
        std::string sub = s.substr(pos, 8);
        res.limbs[i] = static_cast<uint32_t>(std::stoul(sub, nullptr, 16));
    }
    return res;
}

std::string BigInt1024::ToHex256() const {
    static constexpr char kHexDigits[] = "0123456789abcdef";
    std::string out(256, '0');
    size_t outIdx = 0;
    for (int i = 31; i >= 0; --i) {
        const uint32_t limb = limbs[i];
        for (int shift = 28; shift >= 0; shift -= 4) {
            out[outIdx++] = kHexDigits[(limb >> shift) & 0xF];
        }
    }
    return out;
}

BigInt1024 BigInt1024::ModPow65537(const BigInt1024& M, const BigInt1024& N) {
    // e = 65537 = 2^16 + 1
    // M^e = (M^(2^16)) * M mod N
    BigInt1024 curr = M;
    for (int i = 0; i < 16; ++i) {
        curr = ModMul(curr, curr, N);
    }
    curr = ModMul(curr, M, N);
    return curr;
}

// ---------------------------------------------------------------------------
// WeapiEncrypt
// ---------------------------------------------------------------------------

WeapiResult WeapiEncrypt(
    const std::string& plaintextJson,
    const std::string& customSecretKey
) {
    std::string secretKey = customSecretKey.empty() ? GenerateSecretKey(16) : customSecretKey;

    // Pass 1: AES-128-CBC with presetKey -> Base64 enc1
    std::vector<uint8_t> enc1Bytes = Aes128CbcEncrypt(
        reinterpret_cast<const uint8_t*>(plaintextJson.data()),
        plaintextJson.size(),
        kPresetAesKey,
        kPresetIv);
    std::string enc1 = Base64Encode(enc1Bytes);

    // Pass 2: AES-128-CBC of enc1 with secretKey -> Base64 params
    std::vector<uint8_t> enc2Bytes = Aes128CbcEncrypt(
        reinterpret_cast<const uint8_t*>(enc1.data()),
        enc1.size(),
        secretKey,
        kPresetIv);
    std::string params = Base64Encode(enc2Bytes);

    // RSA-1024 encryption of secretKey -> 256 lowercase hex chars encSecKey
    static const BigInt1024 kModulus = BigInt1024::FromHex(kRsaModulusHex);
    BigInt1024 M = BigInt1024::FromSecretKey(secretKey);
    BigInt1024 C = BigInt1024::ModPow65537(M, kModulus);
    std::string encSecKey = C.ToHex256();

    return WeapiResult{ std::move(params), std::move(encSecKey) };
}

} // namespace spotcloud::netease
