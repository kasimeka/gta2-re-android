#include "radar/picture/style_reads.h"

#include "gtx_0x106C.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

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
