#pragma once

#include <cmath>
#include <algorithm>
#include <cstdint>
#include <chrono>

namespace spotcloud::render {

// EaseOutCubic easing curve: f(t) = 1.0f - (1.0f - t)^3
[[nodiscard]] inline float EaseOutCubic(float t) noexcept {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    float inv = 1.0f - t;
    return 1.0f - (inv * inv * inv);
}

// Character-Adaptive Carousel Dwell Time Formula
// Each comment stays on screen for a duration proportional to its character count, bounded by
// an explicit minimum (short comments must not flicker past) and maximum (long comments must
// not stall the rotation):
//     T_delay = clamp(kCarouselMinDwellMs, kCarouselMaxDwellMs,
//                     kCarouselMinDwellMs + charCount * kCarouselDwellMsPerChar)
inline constexpr int64_t kCarouselMinDwellMs = 4500;   // 4.5 s floor for very short comments
inline constexpr int64_t kCarouselMaxDwellMs = 15000;  // 15 s ceiling for very long comments
inline constexpr int64_t kCarouselDwellMsPerChar = 80; // ~12.5 characters per second

[[nodiscard]] inline int64_t CalculateCarouselDelayMs(size_t charCount) noexcept {
    const int64_t calculated =
        kCarouselMinDwellMs + static_cast<int64_t>(charCount) * kCarouselDwellMsPerChar;
    return std::clamp(calculated, kCarouselMinDwellMs, kCarouselMaxDwellMs);
}

// Value Interpolation Helper
template <typename T>
[[nodiscard]] inline T Interpolate(T start, T end, float progress) noexcept {
    return static_cast<T>(start + static_cast<float>(end - start) * EaseOutCubic(progress));
}

enum class AnimationType {
    HeightTransition,       // 58px -> 400px over 250ms
    DrawerSlide,            // 0% -> 100% over 200ms
    CarouselCrossFade       // Opacity 0.0 -> 1.0 over 180ms
};

class AnimationController {
public:
    AnimationController() = default;

    void Start(float startVal, float targetVal, int durationMs);
    void Update(const std::chrono::steady_clock::time_point& now);
    void Finish();

    [[nodiscard]] bool IsActive() const noexcept { return m_active; }
    [[nodiscard]] float GetCurrentValue() const noexcept { return m_currentValue; }
    [[nodiscard]] float GetProgress() const noexcept { return m_progress; }

private:
    bool m_active = false;
    float m_startVal = 0.0f;
    float m_targetVal = 0.0f;
    float m_currentValue = 0.0f;
    float m_progress = 0.0f;
    int m_durationMs = 200;
    std::chrono::steady_clock::time_point m_startTime;
};

} // namespace spotcloud::render
