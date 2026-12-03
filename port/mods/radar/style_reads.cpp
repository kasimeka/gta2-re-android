#include "radar/style_reads.h"

#include "enums.hpp"
#include "gtx_0x106C.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <types.hpp>

#include "common/gta2_assert.h"
#include "radar/colour.h"

namespace
{
// The physical palettes keep each colour this many 32-bit words after the previous one.
constexpr size_t kPaletteStride = 64;
} // namespace

auto PortRadar::PaletteOf(const gtx_0x106C& style, uint16_t physicalPalette) -> Palette
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the style keeps palettes as 32-bit colours
    const auto* column = reinterpret_cast<const uint32_t*>(style.GetPalData_5AA6A0(physicalPalette));
    GTA2_ASSERT(column != nullptr, "palette %u has no colours", physicalPalette);
    const std::span<const uint32_t> colours(column, ((kPaletteColours - 1) * kPaletteStride) + 1);
    Palette palette{};
    for (size_t i = 0; i < palette.size(); ++i)
    {
        palette[i] = colours[i * kPaletteStride];
    }
    return palette;
}

auto PortRadar::UserSpriteOf(const gtx_0x106C& style, int16_t sprite) -> UserSprite
{
    // RemapTextureSet::LoadTextures_5B8F00: the sprite's index, then its palette.
    const u16 index = style.GetSpriteTrueIndex_5AA460(sprite_types_enum::user_6, sprite);
    const sprite_index* entry = style.get_sprite_index_5AA440(index);
    GTA2_ASSERT(entry != nullptr && entry->field_0_pData != nullptr, "user sprite %d has no pixels", sprite);
    const auto palette =
        static_cast<u16>(style.GetTruePalette_5AA5F0(palette_types_enum::sprites_2, static_cast<s16>(index)));
    const size_t width = entry->field_4_width;
    const size_t height = entry->field_5_height;
    const size_t span = height == 0 ? 0 : ((height - 1) * kPageStride) + width;
    return {.pixels = std::span<const uint8_t>(entry->field_0_pData, span),
            .width = width,
            .height = height,
            .palette = PaletteOf(style, style.get_phys_pal_5AA6F0(palette))};
}
