#include "utils/color_palette.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace palette {

constexpr double PI = 3.14159265358979323846;
constexpr const char* FIXED_C_HEX = "#FFFFFF";

struct RGB { double r, g, b; };       // sRGB, [0, 1]
struct LinearRGB { double r, g, b; };
struct Lab { double L, a, b; };       // OKLab
struct LCH { double L, C, h; };       // OKLCH; h in degrees

struct Color {
    RGB rgb{};
    Lab lab{};
    LCH lch{};
    double luminance = 0.0;
    int r8 = 0, g8 = 0, b8 = 0;
};

struct Candidate {
    Color color;
    double score = -1e100;
};

double clamp01(double x) {
    return std::clamp(x, 0.0, 1.0);
}

double srgbToLinear(double c) {
    return c <= 0.04045 ? c / 12.92
                        : std::pow((c + 0.055) / 1.055, 2.4);
}

double linearToSrgb(double c) {
    c = std::clamp(c, 0.0, 1.0);
    return c <= 0.0031308 ? 12.92 * c
                          : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
}

Color makeColorFrom8Bit(int r8, int g8, int b8) {
    Color c;
    c.r8 = std::clamp(r8, 0, 255);
    c.g8 = std::clamp(g8, 0, 255);
    c.b8 = std::clamp(b8, 0, 255);
    c.rgb = {c.r8 / 255.0, c.g8 / 255.0, c.b8 / 255.0};

    const double r = srgbToLinear(c.rgb.r);
    const double g = srgbToLinear(c.rgb.g);
    const double b = srgbToLinear(c.rgb.b);
    c.luminance = 0.2126 * r + 0.7152 * g + 0.0722 * b;

    const double l = std::cbrt(
        0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(
        0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(
        0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);

    c.lab = {
        0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
        1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
        0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s
    };
    c.lch.L = c.lab.L;
    c.lch.C = std::hypot(c.lab.a, c.lab.b);
    c.lch.h = std::atan2(c.lab.b, c.lab.a) * 180.0 / PI;
    if (c.lch.h < 0.0) c.lch.h += 360.0;
    return c;
}

std::optional<Color> parseHex(const std::string& input) {
    std::string s = input;
    if (!s.empty() && s.front() == '#') s.erase(s.begin());
    if (s.size() != 6) return std::nullopt;
    for (unsigned char ch : s) {
        if (!std::isxdigit(ch)) return std::nullopt;
    }

    try {
        const unsigned long v = std::stoul(s, nullptr, 16);
        return makeColorFrom8Bit(
            static_cast<int>((v >> 16) & 0xFF),
            static_cast<int>((v >> 8) & 0xFF),
            static_cast<int>(v & 0xFF));
    } catch (...) {
        return std::nullopt;
    }
}

LinearRGB oklabToLinearRGB(double L, double a, double b) {
    const double lp = L + 0.3963377774 * a + 0.2158037573 * b;
    const double mp = L - 0.1055613458 * a - 0.0638541728 * b;
    const double sp = L - 0.0894841775 * a - 1.2914855480 * b;
    const double l = lp * lp * lp;
    const double m = mp * mp * mp;
    const double s = sp * sp * sp;

    return {
         4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
        -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
        -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s
    };
}

std::optional<Color> fromOKLCH(double L, double C, double hueDegrees) {
    const double h = hueDegrees * PI / 180.0;
    const LinearRGB lin = oklabToLinearRGB(
        L, C * std::cos(h), C * std::sin(h));

    constexpr double eps = 1e-8;
    if (lin.r < -eps || lin.r > 1.0 + eps ||
        lin.g < -eps || lin.g > 1.0 + eps ||
        lin.b < -eps || lin.b > 1.0 + eps) {
        return std::nullopt;
    }

    return makeColorFrom8Bit(
        static_cast<int>(std::lround(linearToSrgb(lin.r) * 255.0)),
        static_cast<int>(std::lround(linearToSrgb(lin.g) * 255.0)),
        static_cast<int>(std::lround(linearToSrgb(lin.b) * 255.0)));
}

double contrastRatio(const Color& a, const Color& b) {
    const double hi = std::max(a.luminance, b.luminance);
    const double lo = std::min(a.luminance, b.luminance);
    return (hi + 0.05) / (lo + 0.05);
}

double signedHueDiff(double from, double to) {
    return std::fmod(to - from + 540.0, 360.0) - 180.0;
}

std::string toHex(const Color& c) {
    char buf[8] = {};
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", c.r8, c.g8, c.b8);
    return std::string(buf);
}

std::vector<double> makePanelHueCandidates(const Color& A, const Color& B) {
    std::vector<double> hues;

    // The panel tint follows the combined direction of A and B in OKLab.
    // If their chromatic components cancel, use the more chromatic input.
    const double vx = A.lab.a + B.lab.a;
    const double vy = A.lab.b + B.lab.b;
    double baseHue = 220.0;

    if (std::hypot(vx, vy) > 0.025) {
        baseHue = std::atan2(vy, vx) * 180.0 / PI;
        if (baseHue < 0.0) baseHue += 360.0;
    } else if (A.lch.C >= B.lch.C && A.lch.C > 0.025) {
        baseHue = A.lch.h;
    } else if (B.lch.C > 0.025) {
        baseHue = B.lch.h;
    }

    auto addUnique = [&hues](double h) {
        h = std::fmod(h, 360.0);
        if (h < 0.0) h += 360.0;
        for (double existing : hues) {
            if (std::abs(signedHueDiff(existing, h)) < 1.0) return;
        }
        hues.push_back(h);
    };

    addUnique(baseHue);
    addUnique(baseHue - 20.0);
    addUnique(baseHue + 20.0);
    if (A.lch.C > 0.025) addUnique(A.lch.h);
    if (B.lch.C > 0.025) addUnique(B.lch.h);
    return hues;
}

template <typename Visitor>
void visitPanelCandidates(
    const Color& A, const Color& B, const Config& cfg, Visitor&& visit) {

    // Include all 256 neutral grays. This gives reliable coverage of the
    // luminance axis, including narrow contrast-feasible intervals.
    for (int v = 0; v <= 255; ++v) {
        visit(makeColorFrom8Bit(v, v, v));
    }

    const std::vector<double> hues = makePanelHueCandidates(A, B);
    std::vector<double> chromas = {0.0};

    if (cfg.maxPanelChroma > 0.0) {
        const double maxC = cfg.maxPanelChroma;
        chromas.push_back(std::min(maxC, maxC * 0.25));
        chromas.push_back(std::min(maxC, maxC * 0.50));
        chromas.push_back(std::min(maxC, maxC * 0.75));
        chromas.push_back(maxC);
    }

    const double step = cfg.lightnessStep;
    const int steps = static_cast<int>(std::ceil(0.62 / step));

    // White text requires a dark-enough panel. L up to 0.62 allows a small
    // gamut-dependent margin; WCAG filtering removes backgrounds that are
    // actually too bright.
    for (int i = 0; i <= steps; ++i) {
        const double L = std::min(0.62, i * step);
        for (double C : chromas) {
            if (C == 0.0) {
                auto color = fromOKLCH(L, 0.0, 0.0);
                if (color) visit(*color);
            } else {
                for (double h : hues) {
                    auto color = fromOKLCH(L, C, h);
                    if (color) visit(*color);
                }
            }
        }
    }
}

// A higher score prefers the requested panel lightness and a subtle tint
// related to A/B. Contrast is a hard constraint, not merely a score bonus.
double panelStyleScore(const Color& D, const Color& A, const Color& B,
                       const Config& cfg, double minCR) {
    const double lightnessPenalty =
        2.5 * std::abs(D.lch.L - cfg.targetPanelLightness);

    const double chromaScale = std::max(cfg.maxPanelChroma, 1e-9);
    const double chromaPenalty =
        0.55 * std::abs(D.lch.C - cfg.targetPanelChroma) / chromaScale;

    double hueBonus = 0.0;
    if (D.lch.C > 1e-5) {
        const double vx = A.lab.a + B.lab.a;
        const double vy = A.lab.b + B.lab.b;
        if (std::hypot(vx, vy) > 0.025) {
            double meanHue = std::atan2(vy, vx) * 180.0 / PI;
            if (meanHue < 0.0) meanHue += 360.0;
            const double delta = signedHueDiff(meanHue, D.lch.h);
            hueBonus = 0.06 * (D.lch.C / chromaScale)
                     * std::cos(delta * PI / 180.0);
        }
    }

    // A small safety preference favours candidates with some contrast margin.
    const double contrastBonus =
        0.025 * std::log(std::max(1.0, minCR / cfg.minContrast));

    return -lightnessPenalty - chromaPenalty + hueBonus + contrastBonus;
}

std::optional<Result> generate(const std::string& hexA,
                               const std::string& hexB,
                               const Config& cfg) {
    if (!std::isfinite(cfg.minContrast) || cfg.minContrast <= 1.0 ||
        !std::isfinite(cfg.targetPanelLightness) ||
        cfg.targetPanelLightness < 0.0 || cfg.targetPanelLightness > 1.0 ||
        !std::isfinite(cfg.targetPanelChroma) || cfg.targetPanelChroma < 0.0 ||
        !std::isfinite(cfg.maxPanelChroma) || cfg.maxPanelChroma < 0.0 ||
        cfg.targetPanelChroma > cfg.maxPanelChroma ||
        !std::isfinite(cfg.lightnessStep) ||
        cfg.lightnessStep <= 0.0 || cfg.lightnessStep > 0.02) {
        return std::nullopt;
    }

    auto parsedA = parseHex(hexA);
    auto parsedB = parseHex(hexB);
    if (!parsedA || !parsedB) return std::nullopt;

    const Color A = *parsedA;
    const Color B = *parsedB;
    const Color C = *parseHex(FIXED_C_HEX); // C is always pure white.

    Candidate bestValid;
    Candidate bestFallback;
    double bestFallbackMinCR = -1.0;
    double bestFallbackScore = -1e100;
    bool foundValid = false;
    bool foundFallback = false;

    visitPanelCandidates(A, B, cfg, [&](const Color& D) {
        const double crA = contrastRatio(A, D);
        const double crB = contrastRatio(B, D);
        const double crC = contrastRatio(C, D);
        const double minCR = std::min({crA, crB, crC});
        const bool valid = crA >= cfg.minContrast &&
                           crB >= cfg.minContrast &&
                           crC >= cfg.minContrast;
        const double score = panelStyleScore(D, A, B, cfg, minCR);

        if (valid) {
            // Among valid candidates, prefer the best visual style. Contrast
            // already meets the required threshold for all three text colors.
            if (!foundValid || score > bestValid.score) {
                bestValid = {D, score};
                foundValid = true;
            }
        } else if (!foundFallback || minCR > bestFallbackMinCR + 1e-9 ||
                   (std::abs(minCR - bestFallbackMinCR) <= 1e-9 &&
                    score > bestFallbackScore)) {
            // If no candidate can meet all constraints, maximize the worst
            // contrast first, then use the visual score as a tie-breaker.
            bestFallback = {D, score};
            bestFallbackMinCR = minCR;
            bestFallbackScore = score;
            foundFallback = true;
        }
    });

    if (!foundValid && !foundFallback) return std::nullopt;

    const Color& D = foundValid ? bestValid.color : bestFallback.color;
    const double crA = contrastRatio(A, D);
    const double crB = contrastRatio(B, D);
    const double crC = contrastRatio(C, D);
    const double minCR = std::min({crA, crB, crC});

    return Result{
        FIXED_C_HEX,
        toHex(D),
        crA,
        crB,
        crC,
        minCR,
        D.lch.L,
        D.lch.C,
        foundValid
    };
}

} // namespace palette

#ifndef COLOR_PALETTE_NO_MAIN
int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: " << argv[0] << " <colorA> <colorB>\n"
                  << "Example: " << argv[0] << " #E53935 #2878E3\n";
        return 2;
    }

    palette::Config cfg;
    cfg.minContrast = 4.5;
    cfg.targetPanelLightness = 0.42;
    cfg.targetPanelChroma = 0.012;
    cfg.maxPanelChroma = 0.032;
    cfg.lightnessStep = 0.0005;

    const auto result = palette::generate(argv[1], argv[2], cfg);
    if (!result) {
        std::cerr << "Invalid color input or invalid configuration.\n";
        return 1;
    }

    std::cout << std::fixed << std::setprecision(3);
    std::cout << "A: " << argv[1] << '\n';
    std::cout << "B: " << argv[2] << '\n';
    std::cout << "C (fixed): " << result->colorC << '\n';
    std::cout << "D (panel): " << result->colorD << '\n';
    std::cout << "Contrast A/D: " << result->contrastA << ":1\n";
    std::cout << "Contrast B/D: " << result->contrastB << ":1\n";
    std::cout << "Contrast C/D: " << result->contrastC << ":1\n";
    std::cout << "Minimum contrast: " << result->minContrast << ":1\n";
    std::cout << "Panel OKLCH L: " << result->panelLightness << '\n';
    std::cout << "Panel OKLCH C: " << result->panelChroma << '\n';
    std::cout << "Meets WCAG contrast requirement: "
              << (result->meetsRequirement ? "YES" : "NO") << '\n';

    if (!result->meetsRequirement) {
        std::cout << "Warning: no sampled panel color satisfies all three "
                     "contrast constraints. D is the best fallback by "
                     "maximum minimum contrast.\n";
    }
    return 0;
}
#endif
