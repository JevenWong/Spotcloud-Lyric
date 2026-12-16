#include "render/album_palette.h"

#include <algorithm>
#include <cmath>

namespace spotcloud::render {
namespace {

constexpr int kHueBins = 24;
constexpr float kHueBinWidth = 360.0f / static_cast<float>(kHueBins);

struct Hsl {
    float h = 0.0f;
    float s = 0.0f;
    float l = 0.0f;
};

[[nodiscard]] float SrgbToLinear(float c) noexcept {
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

[[nodiscard]] float LinearToSrgb(float c) noexcept {
    return (c <= 0.0031308f) ? (c * 12.92f)
                             : (1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f);
}

[[nodiscard]] Hsl RgbToHsl(float r, float g, float b) noexcept {
    const float maxc = std::max({ r, g, b });
    const float minc = std::min({ r, g, b });
    const float delta = maxc - minc;

    Hsl hsl;
    hsl.l = (maxc + minc) * 0.5f;
    if (delta <= 0.00001f) {
        return hsl;
    }

    const float denom = 1.0f - std::abs(2.0f * hsl.l - 1.0f);
    hsl.s = (denom > 0.00001f) ? (delta / denom) : 0.0f;

    if (maxc == r) {
        hsl.h = 60.0f * std::fmod((g - b) / delta, 6.0f);
    } else if (maxc == g) {
        hsl.h = 60.0f * (((b - r) / delta) + 2.0f);
    } else {
        hsl.h = 60.0f * (((r - g) / delta) + 4.0f);
    }
    if (hsl.h < 0.0f) {
        hsl.h += 360.0f;
    }
    return hsl;
}

[[nodiscard]] D2D1_COLOR_F HslToRgb(float h, float s, float l) noexcept {
    const float c = (1.0f - std::abs(2.0f * l - 1.0f)) * s;
    const float hp = h / 60.0f;
    const float x = c * (1.0f - std::abs(std::fmod(hp, 2.0f) - 1.0f));

    float r = 0.0f, g = 0.0f, b = 0.0f;
    if (hp < 1.0f) {
        r = c; g = x;
    } else if (hp < 2.0f) {
        r = x; g = c;
    } else if (hp < 3.0f) {
        g = c; b = x;
    } else if (hp < 4.0f) {
        g = x; b = c;
    } else if (hp < 5.0f) {
        r = x; b = c;
    } else {
        r = c; b = x;
    }

    const float m = l - c * 0.5f;
    return D2D1_COLOR_F{ r + m, g + m, b + m, 1.0f };
}

// Pulls a colour into a readable band for text on the dark panel while keeping its hue.
[[nodiscard]] D2D1_COLOR_F TuneForText(
    const D2D1_COLOR_F& color,
    float minS, float maxS, float minL, float maxL
) noexcept {
    Hsl hsl = RgbToHsl(color.r, color.g, color.b);
    hsl.s = std::clamp(hsl.s, minS, maxS);
    hsl.l = std::clamp(hsl.l, minL, maxL);
    return HslToRgb(hsl.h, hsl.s, hsl.l);
}

} // namespace

AlbumPalette ExtractAlbumPalette(const uint8_t* bgra, uint32_t width, uint32_t height) noexcept {
    AlbumPalette palette;
    if (!bgra || width == 0 || height == 0) {
        return palette;
    }

    struct Bin {
        float weight = 0.0f;
        float r = 0.0f;
        float g = 0.0f;
        float b = 0.0f;
    };

    Bin bins[kHueBins];
    const uint32_t totalPixels = width * height;
    uint32_t vividPixels = 0;

    for (uint32_t i = 0; i < totalPixels; ++i) {
        const uint8_t b8 = bgra[i * 4 + 0];
        const uint8_t g8 = bgra[i * 4 + 1];
        const uint8_t r8 = bgra[i * 4 + 2];
        const uint8_t a8 = bgra[i * 4 + 3];
        if (a8 < 128) {
            continue;
        }

        float r = static_cast<float>(r8) / 255.0f;
        float g = static_cast<float>(g8) / 255.0f;
        float b = static_cast<float>(b8) / 255.0f;
        if (a8 < 255) {
            // 32bppPBGRA is premultiplied: undo it before measuring the colour.
            const float invAlpha = 255.0f / static_cast<float>(a8);
            r = std::min(1.0f, r * invAlpha);
            g = std::min(1.0f, g * invAlpha);
            b = std::min(1.0f, b * invAlpha);
        }

        const float maxc = std::max({ r, g, b });
        const float minc = std::min({ r, g, b });
        const float delta = maxc - minc;
        // Near-black pixels carry no hue; near-white ones are already rejected by the saturation
        // test below (white has S = 0), so fully saturated bright colours must stay eligible.
        if (maxc < 0.05f || delta <= 0.00001f) {
            continue;
        }

        const float s = delta / maxc;
        if (s < 0.15f) {
            continue;
        }

        float h;
        if (maxc == r) {
            h = 60.0f * std::fmod((g - b) / delta, 6.0f);
        } else if (maxc == g) {
            h = 60.0f * (((b - r) / delta) + 2.0f);
        } else {
            h = 60.0f * (((r - g) / delta) + 4.0f);
        }
        if (h < 0.0f) {
            h += 360.0f;
        }

        int bin = static_cast<int>(h / kHueBinWidth);
        bin = std::clamp(bin, 0, kHueBins - 1);

        // Vivid, mid-bright pixels carry the identity of the cover; weight them accordingly.
        const float weight = s * s * maxc;
        bins[bin].weight += weight;
        bins[bin].r += SrgbToLinear(r) * weight;
        bins[bin].g += SrgbToLinear(g) * weight;
        bins[bin].b += SrgbToLinear(b) * weight;
        ++vividPixels;
    }

    // A grey / black-and-white cover has no usable hue: keep the caller's default.
    if (vividPixels * 33 < totalPixels) {
        return palette;
    }

    int primaryBin = -1;
    float primaryWeight = 0.0f;
    for (int i = 0; i < kHueBins; ++i) {
        if (bins[i].weight > primaryWeight) {
            primaryWeight = bins[i].weight;
            primaryBin = i;
        }
    }
    if (primaryBin < 0 || primaryWeight <= 0.0f) {
        return palette;
    }

    auto colorForBin = [&bins](int bin) {
        float weight = 0.0f;
        float r = 0.0f, g = 0.0f, b = 0.0f;
        for (int offset = -1; offset <= 1; ++offset) {
            const int index = (bin + offset + kHueBins) % kHueBins;
            weight += bins[index].weight;
            r += bins[index].r;
            g += bins[index].g;
            b += bins[index].b;
        }
        if (weight <= 0.0f) {
            return D2D1_COLOR_F{ 0.0f, 0.0f, 0.0f, 1.0f };
        }
        return D2D1_COLOR_F{
            LinearToSrgb(std::clamp(r / weight, 0.0f, 1.0f)),
            LinearToSrgb(std::clamp(g / weight, 0.0f, 1.0f)),
            LinearToSrgb(std::clamp(b / weight, 0.0f, 1.0f)),
            1.0f
        };
    };

    const D2D1_COLOR_F primary = colorForBin(primaryBin);

    // Accent: strongest bin at least 45 degrees away. For a monochrome cover fall back to the
    // strongest other bin, and finally to a lighter variant of the primary.
    int accentBin = -1;
    float accentWeight = 0.0f;
    for (int i = 0; i < kHueBins; ++i) {
        if (i == primaryBin) {
            continue;
        }
        const int rawDistance = std::abs(i - primaryBin);
        const int distance = std::min(rawDistance, kHueBins - rawDistance);
        if (distance < 3) {
            continue;
        }
        if (bins[i].weight > accentWeight) {
            accentWeight = bins[i].weight;
            accentBin = i;
        }
    }
    if (accentBin < 0) {
        for (int i = 0; i < kHueBins; ++i) {
            if (i != primaryBin && bins[i].weight > accentWeight) {
                accentWeight = bins[i].weight;
                accentBin = i;
            }
        }
    }

    D2D1_COLOR_F accent;
    if (accentBin >= 0) {
        accent = colorForBin(accentBin);
    } else {
        Hsl hsl = RgbToHsl(primary.r, primary.g, primary.b);
        accent = HslToRgb(hsl.h, hsl.s, std::min(0.85f, hsl.l + 0.12f));
    }

    palette.primary = TuneForText(primary, 0.45f, 0.90f, 0.62f, 0.80f);
    palette.accent = TuneForText(accent, 0.40f, 0.85f, 0.66f, 0.84f);
    palette.valid = true;
    return palette;
}

} // namespace spotcloud::render
