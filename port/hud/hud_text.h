// How the HUD places text the game laid out for its 640x480 frame. Included by upstream's Hud.hpp (gnu++17).
#pragma once
#include <stdint.h>

#include <optional>

namespace PortHud
{
// Where a line centred across the screen goes: at the row the game gave it, or near the top under the zone name.
enum class TextPlacement : uint8_t
{
    AtGivenRow,
    UnderZoneName,
};

// What a text entry's caller asked for (Hud_TextEntry::FormatAndSetupText_5D1B10): its own x, centred across the
// screen (x -1), or centred both ways (x and y -1, mission titles). Zero, so a zeroed entry draws where it says.
enum class TextAlign : uint8_t
{
    AsGiven,
    Centred,
    CentredTitle,
};

// Where text asked for that way goes when centred on the real screen; nothing for text drawn where it says.
constexpr std::optional<TextPlacement> CentredPlacement(TextAlign align)
{
    switch (align)
    {
        case TextAlign::AsGiven:
            return std::nullopt;
        case TextAlign::Centred:
            return TextPlacement::AtGivenRow;
        case TextAlign::CentredTitle:
            return TextPlacement::UnderZoneName;
    }
    __builtin_unreachable();
}
} // namespace PortHud
