#include "utils/color_palette.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace {

bool IsHexColor(const std::string& value) {
    if (value.size() != 7 || value[0] != '#') {
        return false;
    }
    for (size_t i = 1; i < value.size(); ++i) {
        const char ch = value[i];
        const bool digit = ch >= '0' && ch <= '9';
        const bool upper = ch >= 'A' && ch <= 'F';
        if (!digit && !upper) {
            return false;
        }
    }
    return true;
}

} // namespace

int main() {
    palette::Config cfg;

    // The sample pair must produce the fixed white comment colour plus a panel colour.
    const auto sample = palette::generate("#E53935", "#2878E3", cfg);
    if (!sample) {
        std::fprintf(stderr, "[FAIL] sample colours produced no result\n");
        return 1;
    }
    if (sample->colorC != "#FFFFFF") {
        std::fprintf(stderr, "[FAIL] comment colour must be fixed white, got %s\n",
                     sample->colorC.c_str());
        return 1;
    }
    if (!IsHexColor(sample->colorD) || sample->colorD == "#FFFFFF") {
        std::fprintf(stderr, "[FAIL] panel colour must be a valid non-white #RRGGBB, got %s\n",
                     sample->colorD.c_str());
        return 1;
    }
    if (!sample->meetsRequirement ||
        sample->contrastA < cfg.minContrast - 1e-6 ||
        sample->contrastB < cfg.minContrast - 1e-6 ||
        sample->contrastC < cfg.minContrast - 1e-6) {
        std::fprintf(stderr, "[FAIL] sample result must meet the contrast requirement\n");
        return 1;
    }
    if (sample->panelLightness < 0.0 || sample->panelLightness > 1.0 ||
        sample->panelChroma < 0.0 ||
        sample->panelChroma > cfg.maxPanelChroma + 1e-6) {
        std::fprintf(stderr, "[FAIL] panel metrics are outside the configured range\n");
        return 1;
    }

    // Invalid inputs are rejected rather than throwing or returning a partial result.
    if (palette::generate("not-a-colour", "#2878E3", cfg).has_value() ||
        palette::generate("#E53935", "#12345", cfg).has_value()) {
        std::fprintf(stderr, "[FAIL] malformed colours must be rejected\n");
        return 1;
    }

    std::printf("[PASS] C=%s D=%s minContrast=%.2f L=%.3f Cc=%.3f\n",
                sample->colorC.c_str(), sample->colorD.c_str(),
                sample->minContrast, sample->panelLightness, sample->panelChroma);
    return 0;
}
