// The radar's picture of a level's map: each column's top seen from above, kTexelsPerBlock texels a side per block,
// coloured from the lid tiles. The core turns a tile into patch colours; Build (map_picture.cpp) walks the level.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "radar/colour.h"

class Map_0x370;
class gtx_0x106C;

namespace PortRadar::MapPicture
{
inline constexpr int32_t kTexelsPerBlock = 4;
inline constexpr int32_t kMapBlocks = 256;
inline constexpr int32_t kSide = kMapBlocks * kTexelsPerBlock;
inline constexpr size_t kBytes = static_cast<size_t>(kSide) * kSide * 4;

// A tile is 64x64 palette indices, in a style page.
inline constexpr int32_t kTileSide = 64;
inline constexpr int32_t kPatchSide = kTileSide / kTexelsPerBlock;
inline constexpr size_t kPatches = static_cast<size_t>(kTexelsPerBlock) * kTexelsPerBlock;
// The pixels a tile spans in its page.
inline constexpr size_t kTileSpan = ((kTileSide - 1) * kPageStride) + kTileSide;

// A patch of a tile: the average colour of its opaque pixels and how many of its kPatchPixels are opaque. A wire over
// a road covers a few, so it tints what is under it rather than hiding it.
inline constexpr uint32_t kPatchPixels = static_cast<uint32_t>(kPatchSide) * kPatchSide;
struct Patch
{
    Rgba colour;
    uint32_t covered;
    constexpr bool operator==(const Patch&) const = default;
};

// A tile as kTexelsPerBlock x kTexelsPerBlock patches, row by row.
using Patches = std::array<Patch, kPatches>;

constexpr Patches PatchesOf(std::span<const uint8_t, kTileSpan> pixels, const Palette& argb)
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
                    for (size_t i = 0; i < sum.size(); ++i)
                    {
                        sum[i] += Channel(c, i);
                    }
                    ++opaque;
                }
            }
        }
        const uint32_t n = opaque > 0 ? opaque : 1;
        out[patch] = {.colour = RgbaOf({sum[0] / n, sum[1] / n, sum[2] / n}), .covered = opaque};
    }
    return out;
}

// A tile's colour over all its opaque pixels; none for a tile that is all transparent.
constexpr std::optional<Rgba> Average(const Patches& tile)
{
    std::array<uint32_t, 3> sum{};
    uint32_t covered = 0;
    for (const Patch& p : tile)
    {
        for (size_t i = 0; i < sum.size(); ++i)
        {
            sum[i] += Channel(p.colour, i) * p.covered;
        }
        covered += p.covered;
    }
    if (covered == 0)
    {
        return std::nullopt;
    }
    return RgbaOf({sum[0] / covered, sum[1] / covered, sum[2] / covered});
}

// What a texel shows through a column's lids, layered from the top: the colour gathered so far and how much of what
// is under them still shows.
class Layered
{
  public:
    // The next lid down, its patch already shaded for its height.
    constexpr Layered Under(const Patch& p) const
    {
        const float cover =
            std::min(1.0F, kCoverWeight * static_cast<float>(p.covered) / static_cast<float>(kPatchPixels));
        Layered next = *this;
        for (size_t i = 0; i < mRgb.size(); ++i)
        {
            next.mRgb[i] += mThrough * cover * static_cast<float>(Channel(p.colour, i));
        }
        next.mThrough = mThrough * (1.0F - cover);
        return next;
    }
    // Nothing further down shows: the lids above cover it.
    constexpr bool Covered() const
    {
        return mThrough < kCovered;
    }
    // The texel, with ground showing wherever the lids leave room.
    constexpr Rgba Over(Rgba ground) const
    {
        std::array<uint32_t, 3> rgb{};
        for (size_t i = 0; i < rgb.size(); ++i)
        {
            const float v = mRgb[i] + (mThrough * static_cast<float>(Channel(ground, i)));
            rgb[i] = static_cast<uint32_t>(std::clamp(v + 0.5F, 0.0F, 255.0F));
        }
        return RgbaOf(rgb);
    }

  private:
    // Thin things (wires, railings) read a little heavier than the share of pixels they cover.
    static constexpr float kCoverWeight = 1.5F;
    // Less than one step of a colour channel.
    static constexpr float kCovered = 1.0F / 256.0F;
    std::array<float, 3> mRgb{};
    float mThrough = 1.0F;
};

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
    return RgbaOf({(Channel(c, 0) * f) >> 8U, (Channel(c, 1) * f) >> 8U, (Channel(c, 2) * f) >> 8U});
}

constexpr Patch Shaded(Patch p, int32_t z)
{
    return {.colour = Shaded(p.colour, z), .covered = p.covered};
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace Checks
{
static_assert(Shaded(Rgba{0xFF808080U}, kTopLevel) == Rgba{0xFF808080U} &&
              Shaded(Rgba{0xFF808080U}, 0) == Rgba{0xFF505050U});

// A tile whose top-left patch is a quarter red (palette colour 1) and the rest transparent.
constexpr size_t kHalfPatch = static_cast<size_t>(kPatchSide) / 2;
constexpr std::array<uint8_t, kTileSpan> QuarterRedTile()
{
    std::array<uint8_t, kTileSpan> t{};
    for (size_t row = 0; row != kHalfPatch; ++row)
    {
        std::fill_n(t.begin() + static_cast<std::ptrdiff_t>(row * kPageStride), static_cast<std::ptrdiff_t>(kHalfPatch),
                    uint8_t{1});
    }
    return t;
}
constexpr std::array<uint8_t, kTileSpan> kQuarterRed = QuarterRedTile();
constexpr Palette kRed = [] {
    Palette p{};
    p[1] = 0x00C00000U;
    return p;
}();
static_assert(PatchesOf(kQuarterRed, kRed)[0] == Patch{.colour = Rgba{0xFF0000C0U}, .covered = kPatchPixels / 4});
static_assert(PatchesOf(kQuarterRed, kRed)[1].covered == 0, "the patch beside it is transparent");

constexpr Patches kNumbered = [] {
    Patches p{};
    for (size_t i = 0; i < kPatches; ++i)
    {
        p[i] = {.colour = Rgba{static_cast<uint32_t>(i)}, .covered = kPatchPixels};
    }
    return p;
}();
static_assert(!Average(Patches{}));
static_assert(*Average(Patches{Patch{.colour = Rgba{0xFF000010U}, .covered = 1},
                               Patch{.colour = Rgba{0xFF0000F0U}, .covered = 0},
                               Patch{.colour = Rgba{0xFF000040U}, .covered = 2}}) == Rgba{0xFF000030U},
              "weighted by the pixels each covers");
static_assert(Oriented(kNumbered, 0) == kNumbered);
static_assert(Oriented(kNumbered, kLidFlip)[0].colour == Rgba{3}, "mirrored: the top-left takes the top-right");
static_assert(Oriented(kNumbered, 1U << kLidTurnShift)[0].colour == Rgba{12},
              "turned clockwise: the top-left takes the bottom-left");
static_assert(Oriented(kNumbered, 1U << kLidTurnShift)[3].colour == Rgba{0}, "and the top-right the top-left");
static_assert(Oriented(kNumbered, 2U << kLidTurnShift)[0].colour == Rgba{15});

constexpr Rgba kGrey{0xFF808080U};
constexpr Patch kWire{.colour = Rgba{0xFF000000U}, .covered = kPatchPixels / 16};
static_assert(Layered{}.Under(kWire).Over(kGrey) == Rgba{0xFF747474U}, "a thin wire only darkens the road a little");
static_assert(Layered{}.Under({.colour = kGrey, .covered = kPatchPixels}).Covered());
static_assert(Layered{}.Under({.colour = kGrey, .covered = kPatchPixels}).Over(Rgba{0xFF000000U}) == kGrey);
static_assert(!Layered{}.Under(kWire).Covered());
} // namespace Checks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

// Paints the level's map into out (kBytes, row by row from the north-west corner). Game thread, at a level's start.
void Build(const Map_0x370& map, const gtx_0x106C& style, std::span<uint8_t, kBytes> out);
} // namespace PortRadar::MapPicture
