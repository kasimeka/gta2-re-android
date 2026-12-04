// Colours as the style keeps them and as the radar draws them.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace PortRadar
{
// Style pages (tiles, sprites) are 256 palette indices wide; colour 0 is transparent.
inline constexpr size_t kPageStride = 256;
inline constexpr size_t kPaletteColours = 256;
// A palette's colours as the style keeps them: 32-bit (A)RGB.
using Palette = std::array<uint32_t, kPaletteColours>;

// R,G,B,A bytes, little-endian: a texel or a frame vertex's colour.
struct Rgba
{
    uint32_t value;
    constexpr bool operator==(const Rgba&) const = default;
};

// The style's 32-bit (A)RGB as an opaque colour.
constexpr Rgba RgbaOf(uint32_t argb)
{
    constexpr uint32_t kByte = 0xFFU;
    return {.value = ((argb >> 16U) & kByte) | (argb & (kByte << 8U)) | ((argb & kByte) << 16U) | (kByte << 24U)};
}

constexpr Rgba RgbaOf(const std::array<uint32_t, 3>& rgb)
{
    return {.value = rgb[0] | (rgb[1] << 8U) | (rgb[2] << 16U) | (0xFFU << 24U)};
}

// Red, green or blue (0, 1, 2).
constexpr uint32_t Channel(Rgba c, size_t i)
{
    return (c.value >> (8U * i)) & 0xFFU;
}

static_assert(RgbaOf(0x00102030U) == Rgba{0xFF302010U});
static_assert(Channel(Rgba{0xFF302010U}, 2) == 0x30U);
} // namespace PortRadar
