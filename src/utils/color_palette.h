#pragma once

#include <optional>
#include <string>

// Dynamic colour scheme for the "多彩" appearance preset.
//
// The album cover supplies colorA (primary) and colorB (accent). Comment text is fixed white
// (colorC); generate() picks colorD so the panel background keeps a readable contrast with A, B
// and white. Inputs and outputs are "#RRGGBB" strings.
namespace palette {

struct Config {
    // WCAG contrast threshold for each of A, B, and fixed white C.
    double minContrast = 4.5;

    // The visual target for the panel. White text forces a suitably dark panel whenever the
    // contrast constraints are feasible.
    double targetPanelLightness = 0.42;

    // Keep a large-area panel close to neutral, with a subtle tint at most.
    double targetPanelChroma = 0.012;
    double maxPanelChroma = 0.032;

    // OKLCH search resolution. Smaller values increase search time.
    double lightnessStep = 0.0005;
};

struct Result {
    std::string colorC; // Always "#FFFFFF": comments are fixed white.
    std::string colorD;
    double contrastA = 0.0;
    double contrastB = 0.0;
    double contrastC = 0.0;
    double minContrast = 0.0;
    double panelLightness = 0.0;
    double panelChroma = 0.0;
    bool meetsRequirement = false;
};

// Returns std::nullopt when either input is not a valid "#RRGGBB" colour or no candidate can be
// generated. The search is exhaustive, so this can take tens of milliseconds: call it off the
// UI thread if it runs on a latency-sensitive path.
[[nodiscard]] std::optional<Result> generate(
    const std::string& hexA,
    const std::string& hexB,
    const Config& cfg = {}
);

} // namespace palette
