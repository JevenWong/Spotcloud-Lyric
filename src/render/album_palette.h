#pragma once

#include <cstdint>

#include <d2d1.h>

namespace spotcloud::render {

// Two colours extracted from a cover image. `primary` is the dominant vivid hue, `accent` is the
// second colour far enough away from it (or a lighter variant for monochrome covers). Both are
// normalised so they stay readable as text on the dark panel.
struct AlbumPalette {
    D2D1_COLOR_F primary{};
    D2D1_COLOR_F accent{};
    bool valid = false;
};

// Extracts the palette from a 32bpp BGRA (premultiplied) image. Covers are already scaled to
// 56x56 by the decode path, so this is a few thousand pixels and runs in well under a millisecond.
[[nodiscard]] AlbumPalette ExtractAlbumPalette(
    const uint8_t* bgra,
    uint32_t width,
    uint32_t height
) noexcept;

} // namespace spotcloud::render
