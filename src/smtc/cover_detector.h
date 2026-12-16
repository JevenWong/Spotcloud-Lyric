#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace spotcloud::smtc {

// Empirically observed Spotify Desktop SMTC placeholder logo (7,125-byte PNG)
inline constexpr size_t kSpotifyLogoByteSize = 7125;
inline constexpr uint64_t kSpotifyLogoFnv1a64 = 0x5f16df008af49dbcULL;

[[nodiscard]] inline uint64_t ComputeCoverFnv1a64(const uint8_t* data, size_t size) noexcept {
    uint64_t hash = 14695981039346656037ULL;
    if (!data || size == 0) {
        return hash;
    }
    for (size_t i = 0; i < size; ++i) {
        hash ^= data[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

// Detects empty SMTC thumbnails and Spotify's static placeholder logo PNG by exact
// byte-size and FNV-1a 64-bit fingerprint so the app can fall back to NetEase artwork.
class CoverPlaceholderDetector {
public:
    [[nodiscard]] bool IsPlaceholder(const std::vector<uint8_t>& bytes) const noexcept {
        if (bytes.empty()) {
            return true;
        }
        return bytes.size() == kSpotifyLogoByteSize &&
               ComputeCoverFnv1a64(bytes.data(), bytes.size()) == kSpotifyLogoFnv1a64;
    }
};

} // namespace spotcloud::smtc
