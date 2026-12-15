#include "radar/blips/blip_draws.h"
#include "radar/blips/blips.h"
#include "radar/blips/places.h"
#include "radar/colour.h"
#include "radar/radar_layout.h"

#include "Draw.hpp"
#include "Frontend.hpp"
#include "Hud.hpp"
#include "Ped.hpp"

#include <ang16.hpp>
#include <Fix16.hpp>
#include <Function.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <enums.hpp>
#include <optional>
#include <span>
#include <type_traits>
#include <types.hpp>
#include <variant>

#include "common/overloaded.h"

#include "rendering/frame.h"
#include "rendering/rendering.h"

using PortRadar::Box;
using PortRadar::HudPoint;

// The mission titles' font (Hud.cpp): big letters with their outline drawn into them.
EXTERN_GLOBAL(u16, gMessageFont_7062F0);

namespace
{
// Blip sizes, in the HUD's layout units (times the UI scale).
// Gangs are their logo (the respect bars' sprite) at this share of its size; the player is the under-roof marker.
constexpr float kLogoScale = 0.55F;
constexpr float kPlayerScale = 0.6F;
// Half the player marker at kPlayerScale: it stays wholly inside the radar.
constexpr float kPlayerInset = 6.0F;
// Mission targets, the church and the garages: shapes this far either side of their place, outlined.
// Mission targets: one purple, whatever the arrow's colour, larger than the places.
constexpr float kMissionHalfSide = 4.0F;
constexpr PortRadar::Rgba kMissionColour{0xFFFF40B0U};

PortRadar::Rgba ArrowBlipColour(const ArrowTrace& target, size_t sprite)
{
    if (target.field_10_target_type != ArrowTargetType::Player_6)
    {
        return kMissionColour;
    }
    switch (sprite)
    {
    case 1:
        return PortRadar::RgbaOf(0x0028D050U); // green
    case 2:
        return PortRadar::RgbaOf(0x003888FFU); // blue
    case 3:
        return PortRadar::RgbaOf(0x00D8D8E0U); // silver
    case 4:
        return PortRadar::RgbaOf(0x0020D8E8U); // cyan
    case 5:
        return PortRadar::RgbaOf(0x00FFE030U); // yellow
    case 6:
        return PortRadar::RgbaOf(0x00FF8820U); // orange
    case 7:
        return PortRadar::RgbaOf(0x00FF3838U); // red
    default:
        return kMissionColour;
    }
}
constexpr float kPlaceHalfSide = 3.0F;
// Garages are a G in the mission titles' font, whose letters come outlined; this tall either side of its middle.
constexpr float kGarageLetterHalf = 10.0F;
constexpr wchar_t kGarageLetter = L'G';
constexpr float kOutline = 1.0F;
constexpr PortRadar::Rgba kOutlineColour{0xFF000000U};
constexpr PortRadar::Rgba kChurchColour{0xFFFFFFFFU};
// Hud_GangRespectBars::DrawGangRespectBars_5CFA70: a gang's logo is the HUD sprite after its arrow colour's.
constexpr s16 kLogoSprites = 63;
// A gang's arrow sprite is its colour, 1 to 7 (Gang::field_138_arrow_colour); its logo is the HUD sprite after it.
constexpr size_t kGangColours = 8;
// How a sprite blip is drawn: see-through as the HUD's arrows (Hud_Arrow::DrawArrow_5D0C90), or solid as the respect
// bars' gang logos (Hud_GangRespectBars::DrawGangRespectBars_5CFA70).
enum class Look : uint8_t
{
    SeeThrough,
    Solid,
};

void DrawFigureAt(s16 sprite, HudPoint spot, Ang16 rotation, float scale, s32 paletteType, Look look)
{
    constexpr uint8_t kSeeThroughFlags = 14;
    const bool seeThrough = look == Look::SeeThrough;
    DrawFigure_5D7EC0(sprite_types_enum::user_6, sprite, Fix16(spot.x), Fix16(spot.y), rotation, Fix16(scale),
                      paletteType, 0, seeThrough ? 1 : 0, seeThrough ? kSeeThroughFlags : 0, seeThrough);
}

// A shape, drawn over a larger one in kOutlineColour.
void DrawOutlined(const PortRadar::BlipShape& outline, const PortRadar::BlipShape& shape)
{
    PortRendering::DrawTriangles(std::nullopt, Blend::Alpha, outline.Verts());
    PortRendering::DrawTriangles(std::nullopt, Blend::Alpha, shape.Verts());
}

void DrawLogo(uint8_t arrowColour, HudPoint spot, float unit)
{
    DrawFigureAt(static_cast<s16>(kLogoSprites + arrowColour), spot, Ang16(0), kLogoScale * unit,
                 palette_types_enum::sprites_2, Look::Solid);
}

// A garage: the letter G, the font drawing its own outline.
void DrawGarage(HudPoint spot, float unit)
{
    std::array<wchar_t, 2> letter{kGarageLetter, L'\0'};
    const auto width = static_cast<float>(Frontend::GetMaxTextWidth_5D8990(letter.data(), gMessageFont_7062F0));
    const auto height = static_cast<float>(GetLineSpacingFromFontType_5D7700(gMessageFont_7062F0));
    const float scale = height > 0 ? 2 * kGarageLetterHalf * unit / height : unit;
    DrawText_5D8A10(letter.data(), Fix16(spot.x - (width * scale / 2)), Fix16(spot.y - (height * scale / 2)),
                    gMessageFont_7062F0, Fix16(scale), palette_types_enum::sprites_2, 0, 0, 0);
}

} // namespace

void PortRadar::DrawPlaces(const Places& places, const Window& window, const Box& box, float unit)
{
    const float half = kPlaceHalfSide * unit;
    const float edge = half + (kOutline * unit);
    for (const PortRadar::Place& place : places.All())
    {
        std::visit(Overloaded{
                       [&](const PortRadar::Church& church) {
                           // Where to save is always worth finding: past the radar, the church stays on its edge.
                           const HudPoint spot = PortRadar::InView(window, box, church.at, 0.0F);
                           DrawOutlined(PortRadar::CrossOf(spot, edge, kOutlineColour),
                                        PortRadar::CrossOf(spot, half, kChurchColour));
                       },
                       [&](const PortRadar::Garage& garage) {
                           if (const std::optional<HudPoint> spot = PortRadar::WithinView(window, box, garage.at))
                           {
                               DrawGarage(*spot, unit);
                           }
                       },
                       [&](const PortRadar::GangHome& home) {
                           if (const std::optional<HudPoint> spot = PortRadar::WithinView(window, box, home.at))
                           {
                               DrawLogo(home.arrowColour, *spot, unit);
                           }
                       },
                   },
                   place);
    }
}

void PortRadar::DrawArrowBlips(const Hud_Arrow_7C_Array& arrows, const Places& places, const Ped& player,
                               const Window& window, const Box& box, float unit)
{
    const Blocks here{.x = player.get_cam_x().ToFloat(), .y = player.get_cam_y().ToFloat()};
    const float playerZ = player.get_cam_z().ToFloat();
    // Each gang's nearest phone past the radar's edge, kept on the edge as the HUD keeps one arrow per gang.
    struct Nearest
    {
        PortRadar::Blocks at;
        float distance2;
    };
    std::array<std::optional<Nearest>, kGangColours> nearest{};
    struct Mission
    {
        PortRadar::Blocks at;
        PortRadar::Level level;
        PortRadar::Rgba colour;
    };
    std::array<Mission, std::extent_v<decltype(arrows.field_0_array)>> missions{};
    size_t missionCount = 0;
    for (const Hud_Arrow& arrow : arrows.field_0_array)
    {
        const Hud_ArrowTargets& targets = arrow.field_18_targets;
        const ArrowTrace* target =
            targets.field_60_curr_target != nullptr ? targets.field_60_curr_target : &targets.field_18_primary_target;
        const auto sprite = static_cast<size_t>(targets.field_2C_arrow_sprt_idx);
        // The HUD shows one gang arrow at a time (the nearest phone's,
        // Hud_Arrow_7C_Array::FindVisibleGangArrow_5D0EF0); the radar shows every phone the game has placed.
        const bool gang = targets.field_10_gang_info.field_30_gang != nullptr;
        const bool shown = gang ? targets.field_10_gang_info.field_6_in_use != 0 : arrow.IsVisible_4C7050();
        if (arrow.HasNeitherTarget_4C6F80() || !shown || target->HasNoTarget_4C6F20() ||
            (gang && sprite >= kGangColours))
        {
            continue;
        }
        const PortRadar::Blocks aim{.x = target->field_14_aim_x.ToFloat(), .y = target->field_18_aim_y.ToFloat()};
        if (gang)
        {
            if (const std::optional<HudPoint> spot = PortRadar::WithinView(window, box, aim))
            {
                DrawLogo(static_cast<uint8_t>(sprite), *spot, unit);
                continue;
            }
            const float dx = aim.x - here.x;
            const float dy = aim.y - here.y;
            const float distance2 = (dx * dx) + (dy * dy);
            std::optional<Nearest>& best = nearest[sprite];
            if (!best || distance2 < best->distance2)
            {
                best = Nearest{.at = aim, .distance2 = distance2};
            }
            continue;
        }
        if (places.HasChurchAt(aim))
        {
            continue;
        }
        missions[missionCount++] = Mission{.at = aim,
                                           .level = PortRadar::LevelOf(target->field_1C_aim_z.ToFloat(), playerZ),
                                           .colour = ArrowBlipColour(*target, sprite)};
    }
    for (size_t gangColour = 0; gangColour < nearest.size(); ++gangColour)
    {
        if (const std::optional<Nearest>& best = nearest[gangColour])
        {
            DrawLogo(static_cast<uint8_t>(gangColour), PortRadar::InView(window, box, best->at, 0.0F), unit);
        }
    }
    const float half = kMissionHalfSide * unit;
    for (const Mission& mission : std::span(missions).first(missionCount))
    {
        const HudPoint spot = PortRadar::InView(window, box, mission.at, 0.0F);
        DrawOutlined(PortRadar::ShapeOf(mission.level, spot, half + (kOutline * unit), kOutlineColour),
                     PortRadar::ShapeOf(mission.level, spot, half, mission.colour));
    }
}

void PortRadar::DrawPlayer(const Ped& player, const Window& window, const Box& box, float unit)
{
    const Blocks here{.x = player.get_cam_x().ToFloat(), .y = player.get_cam_y().ToFloat()};
    // The under-roof marker points the opposite way to the player (Hud_UnderRoofArrowMarker::Update_5CF730).
    DrawFigureAt(0, InView(window, box, here, kPlayerInset * unit), player.GetRotation() + kAng180_669156,
                 kPlayerScale * unit, palette_types_enum::sprites_2, Look::SeeThrough);
}
