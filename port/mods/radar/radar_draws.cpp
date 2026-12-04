#include "radar/radar_draws.h"
#include "radar/blips.h"
#include "radar/colour.h"
#include "radar/map_picture.h"
#include "radar/places.h"
#include "radar/radar_layout.h"
#include "radar/sprite_colour.h"
#include "radar/style_reads.h"

#include "Draw.hpp"
#include "Frontend.hpp"
#include "GameSession.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "ScriptManager.hpp"
#include "gtx_0x106C.hpp"
#include "map_0x370.hpp"

#include <algorithm>
#include <ang16.hpp>
#include <Fix16.hpp>
#include <array>
#include <cstdint>
#include <cstring>
#include <enums.hpp>
#include <optional>
#include <span>
#include <string_view>
#include <types.hpp>
#include <variant>

#include "common/overloaded.h"

#include "rendering/frame.h"
#include "rendering/rendering.h"
#include "rendering/texture_pool.h"

using PortRadar::Box;
using PortRadar::HudPoint;
using PortRadar::Picture;

// The zone names' font (Hud.cpp): white letters with a dark outline drawn into them.
EXTERN_GLOBAL(u16, gZoneNameFont_706618);

namespace
{
// Blip sizes, in the HUD's layout units (times the UI scale).
// Gangs are their logo (the respect bars' sprite) at this share of its size; the player is the under-roof marker.
constexpr float kLogoScale = 0.55F;
constexpr float kPlayerScale = 0.6F;
// Half the player marker at kPlayerScale: it stays wholly inside the radar.
constexpr float kPlayerInset = 6.0F;
// Mission targets, the church and the garages: shapes this far either side of their place, outlined.
constexpr float kBlipHalfSide = 2.5F;
constexpr float kPlaceHalfSide = 3.0F;
// Garages are a plate with a G over it in the zone names' font, whose letters come outlined; the letter is taller than
// the plate.
constexpr float kGarageHalfSide = 5.0F;
constexpr float kGarageLetterHalf = 10.0F;
constexpr wchar_t kGarageLetter = L'G';
constexpr float kOutline = 1.0F;
constexpr PortRadar::Rgba kOutlineColour{0xFF000000U};
constexpr PortRadar::Rgba kChurchColour{0xFFFFFFFFU};
constexpr PortRadar::Rgba kGarageColour{0xFFB469FFU};
// Hud_GangRespectBars::DrawGangRespectBars_5CFA70: a gang's logo is the HUD sprite after its arrow colour's.
constexpr s16 kLogoSprites = 63;
using PortRadar::kArrowColours;
constexpr float kBorderWidth = 2.0F;
constexpr uint32_t kMapTint = 0xD8FFFFFFU;
constexpr uint32_t kBorderColour = 0xC0000000U;
// How a sprite blip is drawn: see-through as the HUD's arrows (Hud_Arrow::DrawArrow_5D0C90), or solid as the respect
// bars' gang logos (Hud_GangRespectBars::DrawGangRespectBars_5CFA70).
enum class Look : uint8_t
{
    SeeThrough,
    Solid,
};

// Which level a map picture shows: its map and style files.
// GameSession keeps file names in fields this long.
constexpr size_t kNameChars = 32;
struct LevelKey
{
    std::array<char, kNameChars> map{};
    std::array<char, kNameChars> style{};
    auto operator==(const LevelKey&) const -> bool = default;
};

auto KeyOf(GameSession& session) -> LevelKey
{
    LevelKey key{};
    const std::string_view map(session.GetMapName_4C5940());
    const std::string_view style(session.GetStyleName_4C5950());
    std::memcpy(key.map.data(), map.data(), std::min(map.size(), key.map.size() - 1));
    std::memcpy(key.style.data(), style.data(), std::min(style.size(), key.style.size() - 1));
    return key;
}

struct Painted
{
    LevelKey level;
    Picture picture;
};
std::optional<Painted> gPicture;
// Painted here, then copied into the renderer. All zero until used, so it stays in .bss.
constexpr size_t kPixelsAlign = 16;
alignas(kPixelsAlign) std::array<uint8_t, PortRadar::MapPicture::kBytes> gPixels{};

auto ArrowColours(const gtx_0x106C& style) -> std::array<std::optional<PortRadar::Rgba>, kArrowColours>
{
    std::array<std::optional<PortRadar::Rgba>, kArrowColours> colours{};
    for (size_t i = 1; i < colours.size(); ++i)
    {
        const PortRadar::UserSprite arrow = PortRadar::UserSpriteOf(style, static_cast<int16_t>(i));
        colours[i] = PortRadar::MainColour(arrow.pixels, arrow.width, arrow.height, arrow.palette);
    }
    return colours;
}

// The current level's picture, painted the first time the radar shows in it.
auto PictureOfLevel() -> const Picture&
{
    const LevelKey level = KeyOf(gGameSession_67E8E0);
    if (!gPicture || gPicture->level != level)
    {
        PortRadar::ForgetPicture();
        PortRadar::MapPicture::Build(*gMap_0x370_6F6268, *gGtx_0x106C_703DD4, gPixels);
        gPicture =
            Painted{.level = level,
                    .picture = {.texture = PortRendering::CreateMapTexture(gPixels),
                                .arrowColours = ArrowColours(*gGtx_0x106C_703DD4),
                                .places = gScriptManager_6F8060 != nullptr ? PortRadar::PlacesOf(*gScriptManager_6F8060)
                                                                           : PortRadar::Places{}}};
    }
    return gPicture->picture;
}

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

// A garage: a plate with the letter G over it, the font drawing its own outline.
void DrawGarage(HudPoint spot, float unit)
{
    const float half = kGarageHalfSide * unit;
    PortRendering::DrawTriangles(std::nullopt, Blend::Alpha,
                                 PortRadar::ShapeOf(PortRadar::Level::Same, spot, half, kGarageColour).Verts());
    std::array<wchar_t, 2> letter{kGarageLetter, L'\0'};
    const auto width = static_cast<float>(Frontend::GetMaxTextWidth_5D8990(letter.data(), gZoneNameFont_706618));
    const auto height = static_cast<float>(GetLineSpacingFromFontType_5D7700(gZoneNameFont_706618));
    const float scale = height > 0 ? 2 * kGarageLetterHalf * unit / height : unit;
    DrawText_5D8A10(letter.data(), Fix16(spot.x - (width * scale / 2)), Fix16(spot.y - (height * scale / 2)),
                    gZoneNameFont_706618, Fix16(scale), palette_types_enum::sprites_2, 0, 0, 0);
}

// The church (on the radar's edge when past it), and the garages and the gangs' homes the radar covers.
void DrawPlaces(const PortRadar::Places& places, const PortRadar::Window& window, const Box& box, float unit)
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

// Each arrow the HUD shows, at its target. A gang's (its phones) is its logo, where the radar covers it, and on the
// radar's edge for only the gang's nearest past it. The rest (missions) are a shape in the arrow's colour showing
// whether the target is above, below or level with the player, centred on the radar's edge when past it.
// unit: the UI scale.
void DrawArrowBlips(const Hud_Arrow_7C_Array& arrows, const Picture& picture, const PortRadar::Window& window,
                    const Box& box, float unit, PortRadar::Blocks player, float playerZ)
{
    // Each gang's nearest phone past the radar's edge, kept on the edge as the HUD keeps one arrow per gang.
    struct Nearest
    {
        PortRadar::Blocks at;
        float distance2;
    };
    std::array<std::optional<Nearest>, kArrowColours> nearest{};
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
        if (arrow.IsType0_4C6F80() || !shown || target->HasNoTarget_4C6F20() || sprite >= picture.arrowColours.size())
        {
            continue;
        }
        const std::optional<PortRadar::Rgba>& colour = picture.arrowColours[sprite];
        if (!colour)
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
            const float dx = aim.x - player.x;
            const float dy = aim.y - player.y;
            const float distance2 = (dx * dx) + (dy * dy);
            std::optional<Nearest>& best = nearest[sprite];
            if (!best || distance2 < best->distance2)
            {
                best = Nearest{.at = aim, .distance2 = distance2};
            }
            continue;
        }
        const HudPoint spot = PortRadar::InView(window, box, aim, 0.0F);
        const PortRadar::Level level = PortRadar::LevelOf(target->field_1C_aim_z.ToFloat(), playerZ);
        const float half = kBlipHalfSide * unit;
        DrawOutlined(PortRadar::ShapeOf(level, spot, half + (kOutline * unit), kOutlineColour),
                     PortRadar::ShapeOf(level, spot, half, *colour));
    }
    for (size_t gangColour = 0; gangColour < nearest.size(); ++gangColour)
    {
        if (const std::optional<Nearest>& best = nearest[gangColour])
        {
            DrawLogo(static_cast<uint8_t>(gangColour), PortRadar::InView(window, box, best->at, 0.0F), unit);
        }
    }
}
} // namespace

void PortRadar::ForgetPicture()
{
    if (gPicture)
    {
        PortRendering::ReleaseTexture(gPicture->picture.texture);
        gPicture.reset();
    }
}

void PortRadar::DrawView(const Hud_Arrow_7C_Array& arrows, const Ped& player, const Window& window, const Box& box,
                         float uiScale)
{
    const Picture& picture = PictureOfLevel();
    const Blocks at{.x = player.get_cam_x().ToFloat(), .y = player.get_cam_y().ToFloat()};
    PortRendering::DrawTriangles(std::nullopt, Blend::Alpha, BorderQuad(box, kBorderWidth * uiScale, kBorderColour));
    PortRendering::DrawTriangles(picture.texture, Blend::Alpha, MapQuad(window, box, kMapTint));
    DrawPlaces(picture.places, window, box, uiScale);
    DrawArrowBlips(arrows, picture, window, box, uiScale, at, player.get_cam_z().ToFloat());
    // The under-roof marker points the opposite way to the player (Hud_UnderRoofArrowMarker::Update_5CF730).
    DrawFigureAt(0, InView(window, box, at, kPlayerInset * uiScale), player.GetRotation() + kAng180_669156,
                 kPlayerScale * uiScale, palette_types_enum::sprites_2, Look::SeeThrough);
}
