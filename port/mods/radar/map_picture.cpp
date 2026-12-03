#include "radar/map_picture.h"

#include "block_face.hpp"
#include "gtx_0x106C.hpp"
#include "map_0x370.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <optional>
#include <ranges>
#include <span>

#include "common/gta2_assert.h"

namespace
{
using PortRadar::MapPicture::Patches;
using PortRadar::MapPicture::Rgba;

// A style's TILE chunk holds 62 pages of 16 tiles (TextureCache::CreateTileTextures's kStyleTiles).
constexpr uint16_t kStyleTiles = 992;
// The physical palettes keep each colour kPaletteStride 32-bit words after the previous one (gbh_RegisterPalette).
constexpr size_t kPaletteStride = 64;
// Where no block has a lid.
constexpr Rgba kNothing{.value = 0xFF101010U};

// Each tile's patches, worked out the first time a lid shows it. All zero until used, so it stays in .bss.
std::array<Patches, kStyleTiles> gTilePatches{};
std::bitset<kStyleTiles> gTileDone;

auto TilePatches(const gtx_0x106C& style, uint16_t tile) -> const Patches&
{
    if (!gTileDone.test(tile))
    {
        // gtx_0x106C indexes its tiles and palettes this way for every tile the map draws (TextureCache).
        const std::span<const uint8_t, PortRadar::MapPicture::kTileSpan> pixels(style.get_tile_4C2EB0(tile),
                                                                                PortRadar::MapPicture::kTileSpan);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the style keeps palettes as 32-bit colours
        const auto* palette =
            reinterpret_cast<const uint32_t*>(style.GetPalData_5AA6A0(style.get_phys_pal_5AA6F0(tile)));
        std::array<uint32_t, PortRadar::MapPicture::kPaletteColours> argb{};
        for (size_t i = 0; i < argb.size(); ++i)
        {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic): a palette column of 256 colours
            argb[i] = palette[i * kPaletteStride];
        }
        gTilePatches[tile] = PortRadar::MapPicture::PatchesOf(pixels, argb);
        gTileDone.set(tile);
    }
    return gTilePatches[tile];
}

// A column's top from above: each patch from the highest lid showing something there.
auto ColumnPatches(const Map_0x370& map, const gtx_0x106C& style, int32_t x, int32_t y)
    -> std::array<Rgba, PortRadar::MapPicture::kPatches>
{
    std::array<std::optional<Rgba>, PortRadar::MapPicture::kPatches> top{};
    for (int32_t z = PortRadar::MapPicture::kTopLevel;
         z >= 0 && std::ranges::any_of(top, [](const auto& p) { return !p; }); --z)
    {
        const gmp_block_info* block = map.GetBlock_4DFE10(x, y, z);
        const uint16_t lid = (block != nullptr) ? block->field_8_lid : 0;
        const auto tile = static_cast<uint16_t>(style.GetTile_5AA870(lid & block_face::tile_idx_mask));
        if ((lid & block_face::tile_idx_mask) == 0 || tile >= kStyleTiles)
        {
            continue;
        }
        const Patches seen = PortRadar::MapPicture::Oriented(TilePatches(style, tile), lid);
        for (size_t i = 0; i < top.size(); ++i)
        {
            if (!top[i] && seen[i])
            {
                top[i] = PortRadar::MapPicture::Shaded(*seen[i], z);
            }
        }
    }
    std::array<Rgba, PortRadar::MapPicture::kPatches> out{};
    std::ranges::transform(top, out.begin(), [](const std::optional<Rgba>& p) { return p.value_or(kNothing); });
    return out;
}
} // namespace

void PortRadar::MapPicture::Build(const Map_0x370& map, const gtx_0x106C& style, std::span<uint8_t, kBytes> out)
{
    GTA2_ASSERT(style.has_tiles_4C2EE0(), "the radar's map built before the style's tiles");
    gTileDone.reset();
    for (int32_t y = 0; y < kMapBlocks; ++y)
    {
        for (int32_t x = 0; x < kMapBlocks; ++x)
        {
            const std::array<Rgba, kPatches> column = ColumnPatches(map, style, x, y);
            for (size_t patch = 0; patch < kPatches; ++patch)
            {
                const size_t texelX = (static_cast<size_t>(x) * kTexelsPerBlock) + (patch % kTexelsPerBlock);
                const size_t texelY = (static_cast<size_t>(y) * kTexelsPerBlock) + (patch / kTexelsPerBlock);
                const uint32_t v = column[patch].value;
                const std::span<uint8_t, 4> texel = out.subspan(((texelY * kSide) + texelX) * 4).first<4>();
                texel[0] = v & 0xFFU;
                texel[1] = (v >> 8U) & 0xFFU;
                texel[2] = (v >> 16U) & 0xFFU;
                texel[3] = (v >> 24U) & 0xFFU;
            }
        }
    }
}
