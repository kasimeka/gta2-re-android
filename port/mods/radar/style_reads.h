// What the radar reads from the level's style: palettes, found the way the game finds them.
#pragma once
#include <cstdint>

#include "radar/colour.h"

class gtx_0x106C;

namespace PortRadar
{
// A physical palette's colours (gbh_RegisterPalette's layout).
Palette PaletteOf(const gtx_0x106C& style, uint16_t physicalPalette);
} // namespace PortRadar
