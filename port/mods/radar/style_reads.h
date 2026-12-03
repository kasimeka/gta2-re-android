// What the radar reads from the level's style: palettes and sprites, found the way the game finds them.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

#include "radar/colour.h"

class gtx_0x106C;

namespace PortRadar
{
// A physical palette's colours (gbh_RegisterPalette's layout).
Palette PaletteOf(const gtx_0x106C& style, uint16_t physicalPalette);

// A sprite of the HUD's own (sprite type user_6): its pixels, rows kPageStride apart, and its palette.
struct UserSprite
{
    std::span<const uint8_t> pixels;
    size_t width{};
    size_t height{};
    Palette palette{};
};
UserSprite UserSpriteOf(const gtx_0x106C& style, int16_t sprite);
} // namespace PortRadar
