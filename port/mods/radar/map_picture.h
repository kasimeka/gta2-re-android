// The radar's picture of a level's map: each column's top seen from above, kTexelsPerBlock texels a side per block,
// coloured from the lid tiles. The core turns a tile into patch colours; Build (map_picture.cpp) walks the level.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

class Map_0x370;
class gtx_0x106C;

namespace PortRadar::MapPicture
{
inline constexpr int32_t kTexelsPerBlock = 4;
inline constexpr int32_t kMapBlocks = 256;
inline constexpr int32_t kSide = kMapBlocks * kTexelsPerBlock;
inline constexpr size_t kBytes = static_cast<size_t>(kSide) * kSide * 4;

// A tile is 64x64 palette indices, in a style page whose rows are kPageStride apart; colour 0 is transparent.
inline constexpr int32_t kTileSide = 64;
inline constexpr size_t kPageStride = 256;
inline constexpr size_t kPaletteColours = 256;
inline constexpr int32_t kPatchSide = kTileSide / kTexelsPerBlock;
inline constexpr size_t kPatches = static_cast<size_t>(kTexelsPerBlock) * kTexelsPerBlock;
// The pixels a tile spans in its page.
inline constexpr size_t kTileSpan = ((kTileSide - 1) * kPageStride) + kTileSide;

// R,G,B,A bytes, little-endian: a frame texel.
struct Rgba
{
    uint32_t value;
    constexpr bool operator==(const Rgba&) const = default;
};

// A tile's colour as kTexelsPerBlock x kTexelsPerBlock patches, row by row; none for a patch that is all transparent,
// so whatever is under it shows.
using Patches = std::array<std::optional<Rgba>, kPatches>;

// The style's 32-bit (A)RGB as an opaque texel.
constexpr Rgba RgbaOf(uint32_t argb)
{
    constexpr uint32_t kByte = 0xFFU;
    return {.value = ((argb >> 16U) & kByte) | (argb & (kByte << 8U)) | ((argb & kByte) << 16U) | (kByte << 24U)};
}

// Each patch's average colour over its opaque pixels.
constexpr Patches PatchesOf(std::span<const uint8_t, kTileSpan> pixels,
                            const std::array<uint32_t, kPaletteColours>& argb)
{
    Patches out{};
    for (size_t patch = 0; patch < kPatches; ++patch)
    {
        const size_t left = (patch % kTexelsPerBlock) * kPatchSide;
        const size_t top = (patch / kTexelsPerBlock) * kPatchSide;
        std::array<uint32_t, 3> sum{};
        uint32_t opaque = 0;
        for (size_t y = top; y < top + kPatchSide; ++y)
        {
            for (size_t x = left; x < left + kPatchSide; ++x)
            {
                const uint8_t index = pixels[(y * kPageStride) + x];
                if (index != 0)
                {
                    const Rgba c = RgbaOf(argb[index]);
                    sum[0] += c.value & 0xFFU;
                    sum[1] += (c.value >> 8U) & 0xFFU;
                    sum[2] += (c.value >> 16U) & 0xFFU;
                    ++opaque;
                }
            }
        }
        if (opaque > 0)
        {
            out[patch] = Rgba{.value = (sum[0] / opaque) | ((sum[1] / opaque) << 8U) | ((sum[2] / opaque) << 16U) |
                                       (0xFFU << 24U)};
        }
    }
    return out;
}

// A tile's colour over all its opaque patches; none for a tile that is all transparent.
constexpr std::optional<Rgba> Average(const Patches& tile)
{
    std::array<uint32_t, 3> sum{};
    uint32_t count = 0;
    for (const std::optional<Rgba>& p : tile)
    {
        if (p)
        {
            sum[0] += p->value & 0xFFU;
            sum[1] += (p->value >> 8U) & 0xFFU;
            sum[2] += (p->value >> 16U) & 0xFFU;
            ++count;
        }
    }
    if (count == 0)
    {
        return std::nullopt;
    }
    return Rgba{.value = (sum[0] / count) | ((sum[1] / count) << 8U) | ((sum[2] / count) << 16U) | (0xFFU << 24U)};
}

// A lid's flip (mirrored left to right) and quarter turns clockwise, applied in that order (map_0x370's block_face).
inline constexpr uint16_t kLidFlip = 0x2000;
inline constexpr uint32_t kLidTurnShift = 14;

constexpr Patches Oriented(const Patches& tile, uint16_t lid)
{
    constexpr size_t n = kTexelsPerBlock;
    const bool flip = (lid & kLidFlip) != 0;
    const uint32_t turns = (static_cast<uint32_t>(lid) >> kLidTurnShift) & 3U;
    Patches out{};
    for (size_t y = 0; y < n; ++y)
    {
        for (size_t x = 0; x < n; ++x)
        {
            // Undo the turns, then the flip, to find where this patch came from.
            size_t sx = x;
            size_t sy = y;
            for (uint32_t t = 0; t < turns; ++t)
            {
                const size_t turnedX = sy;
                sy = n - 1 - sx;
                sx = turnedX;
            }
            sx = flip ? n - 1 - sx : sx;
            out[(y * n) + x] = tile[(sy * n) + sx];
        }
    }
    return out;
}

// Higher tops brighter, so roofs stand out from the streets: from kLowest at ground level to full at the top level.
inline constexpr int32_t kTopLevel = 7;
constexpr Rgba Shaded(Rgba c, int32_t z)
{
    constexpr uint32_t kLowest = 160;
    constexpr uint32_t kFull = 256;
    const uint32_t f = kLowest + ((kFull - kLowest) * static_cast<uint32_t>(z) / kTopLevel);
    const auto ch = [&](uint32_t shift) { return ((((c.value >> shift) & 0xFFU) * f) >> 8U) << shift; };
    return {.value = ch(0) | ch(8) | ch(16) | (c.value & 0xFF000000U)};
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace Checks
{
static_assert(RgbaOf(0x00102030U) == Rgba{0xFF302010U});
static_assert(Shaded(Rgba{0xFF808080U}, kTopLevel) == Rgba{0xFF808080U} &&
              Shaded(Rgba{0xFF808080U}, 0) == Rgba{0xFF505050U});

constexpr Patches kNumbered = [] {
    Patches p{};
    for (size_t i = 0; i < kPatches; ++i)
    {
        p[i] = Rgba{static_cast<uint32_t>(i)};
    }
    return p;
}();
static_assert(!Average(Patches{}));
static_assert(*Average(Patches{Rgba{0xFF000010U}, std::nullopt, Rgba{0xFF000030U}}) == Rgba{0xFF000020U},
              "transparent patches count for nothing");
static_assert(Oriented(kNumbered, 0) == kNumbered);
static_assert(Oriented(kNumbered, kLidFlip)[0] == Rgba{3}, "mirrored: the top-left takes the top-right");
static_assert(Oriented(kNumbered, 1U << kLidTurnShift)[0] == Rgba{12},
              "turned clockwise: the top-left takes the bottom-left");
static_assert(Oriented(kNumbered, 1U << kLidTurnShift)[3] == Rgba{0}, "and the top-right the top-left");
static_assert(Oriented(kNumbered, 2U << kLidTurnShift)[0] == Rgba{15});
} // namespace Checks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

// Paints the level's map into out (kBytes, row by row from the north-west corner). Game thread, at a level's start.
void Build(const Map_0x370& map, const gtx_0x106C& style, std::span<uint8_t, kBytes> out);
} // namespace PortRadar::MapPicture
