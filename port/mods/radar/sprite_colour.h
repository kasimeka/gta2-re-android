// A sprite's main colour, for a plain blip in the same colour as the sprite the HUD shows (a gang's arrow).
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "radar/colour.h"

namespace PortRadar
{
// The palette colour most of a sprite's pixels show, leaving out colour 0 (transparent) and near-black colours (its
// outline and shading); none when it has nothing else. pixels: width x height, rows kPageStride apart.
constexpr std::optional<Rgba> MainColour(std::span<const uint8_t> pixels, size_t width, size_t height,
                                         const Palette& argb)
{
    constexpr uint32_t kDarkest = 48;
    std::array<uint32_t, kPaletteColours> counts{};
    for (size_t y = 0; y < height; ++y)
    {
        for (size_t x = 0; x < width; ++x)
        {
            ++counts[pixels[(y * kPageStride) + x]];
        }
    }
    std::optional<size_t> best;
    for (size_t i = 1; i < counts.size(); ++i)
    {
        const Rgba c = RgbaOf(argb[i]);
        const uint32_t brightest = std::max({Channel(c, 0), Channel(c, 1), Channel(c, 2)});
        if (counts[i] > 0 && brightest >= kDarkest && (!best || counts[i] > counts[*best]))
        {
            best = i;
        }
    }
    return best.transform([&](size_t i) { return RgbaOf(argb[i]); });
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace Checks
{
constexpr Palette kPalette = [] {
    Palette p{};
    p[1] = 0x00000000U; // black outline
    p[2] = 0x0000C000U; // green
    p[3] = 0x00C00000U; // red
    return p;
}();
constexpr std::array<uint8_t, kPageStride + 4> kSprite = [] {
    std::array<uint8_t, kPageStride + 4> s{};
    s[0] = 1;
    s[1] = 1;
    s[2] = 1;
    s[3] = 2;
    s[kPageStride] = 2;
    s[kPageStride + 1] = 3;
    return s;
}();
static_assert(*MainColour(kSprite, 4, 2, kPalette) == Rgba{0xFF00C000U}, "the most common, not the outline");
static_assert(!MainColour(std::array<uint8_t, 4>{0, 1, 0, 1}, 4, 1, kPalette), "only transparent and black");
} // namespace Checks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)
} // namespace PortRadar
