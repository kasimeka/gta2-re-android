// See hud_text.h.
#include "mods/reg2-multiplayer/hud_text.h"

#include <windows.h>
#include <types.hpp>
#include "Draw.hpp"
#include "Frontend.hpp"
#include "gtx_0x106C.hpp"

#include <algorithm>
#include <array>

namespace PortReg2Multiplayer::HudText
{
namespace
{
// The longest line drawn; longer is cut (wchar_t is 2 bytes here, -fshort-wchar: no std::wstring)
constexpr size_t kMaxChars = 127;
using Wide = std::array<wchar_t, kMaxChars + 1>;

auto Widen(std::string_view text) -> Wide
{
    Wide wide{};
    const size_t n = std::min(text.size(), kMaxChars);
    std::ranges::transform(text.substr(0, n), wide.begin(),
                           [](char c) { return static_cast<wchar_t>(static_cast<unsigned char>(c)); });
    return wide;
}

auto Font() -> u16
{
    return static_cast<u16>(gStyleTextFont_703BAA);
}
} // namespace

auto Width(std::string_view text) -> int32_t
{
    Wide wide = Widen(text);
    return Frontend::GetMaxTextWidth_5D8990(wide.data(), Font());
}

auto LineHeight() -> int32_t
{
    return GetLineSpacingFromFontType_5D7700(Font());
}

void Draw(std::string_view text, int32_t x, int32_t y)
{
    const Wide wide = Widen(text);
    DrawTextScaled_5D77A0(wide.data(), Fix16(x), Fix16(y), Font());
}

void DrawRemap(std::string_view text, int32_t x, int32_t y, uint16_t remap)
{
    const Wide wide = Widen(text);
    DrawText_5D7720(wide.data(), Fix16(x), Fix16(y), Font(), palette_types_enum::font_remaps_8, remap, 0, 0);
}
} // namespace PortReg2Multiplayer::HudText
