#include "radar/radar.h"
#include "radar/blips.h"
#include "radar/colour.h"
#include "radar/map_picture.h"
#include "radar/places.h"
#include "radar/radar_layout.h"
#include "radar/sprite_colour.h"
#include "radar/style_reads.h"

#include "Camera.hpp"
#include "Draw.hpp"
#include "Game.hpp"
#include "GameSession.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "Player.hpp"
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
#include "rendering/view.h"
#if GTA2_DUAL_SCREEN
#include "dualscreen/dual_screen.h"
#endif

using PortRadar::HudPoint;
using PortRadar::RadarMode;
using PortRadar::Square;

namespace
{
// Blip sizes, in the HUD's layout units (times the UI scale).
// Gangs are their logo (the respect bars' sprite) spot this share of its size; the player is the under-roof marker.
constexpr float kLogoScale = 0.55F;
constexpr float kPlayerScale = 0.6F;
// Half the player marker spot kPlayerScale: it stays wholly inside the radar.
constexpr float kPlayerInset = 6.0F;
// Mission targets, the church and the garages: shapes this far either side of their place, outlined.
constexpr float kBlipHalfSide = 2.5F;
constexpr float kPlaceHalfSide = 3.0F;
constexpr float kOutline = 1.0F;
constexpr PortRadar::Rgba kOutlineColour{0xFF000000U};
constexpr PortRadar::Rgba kChurchColour{0xFFFFFFFFU};
constexpr PortRadar::Rgba kGarageColour{0xFFC86EE6U};
// Hud_GangRespectBars::DrawGangRespectBars_5CFA70: a gang's logo is the HUD sprite after its arrow colour's.
constexpr s16 kLogoSprites = 63;
// The HUD's arrow sprites: 1 to 7, one per colour a gang's arrow can have (Gang::field_138_arrow_colour).
constexpr size_t kArrowColours = 8;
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

RadarMode gMode = RadarMode::Hidden;
PortRadar::RadarSize gSize = PortRadar::RadarSize::Usual();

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

struct Picture
{
    LevelKey level;
    TextureId texture{};
    // Each arrow sprite's main colour in the level's style; none where the style has no such sprite colour.
    std::array<std::optional<PortRadar::Rgba>, kArrowColours> arrowColours;
    PortRadar::Places places;
};
std::optional<Picture> gPicture;
// Painted here, then copied into the renderer. All zero until used, so it stays in .bss.
constexpr size_t kPixelsAlign = 16;
alignas(kPixelsAlign) std::array<uint8_t, PortRadar::MapPicture::kBytes> gPixels{};

void Forget()
{
    if (gPicture)
    {
        PortRendering::ReleaseTexture(gPicture->texture);
        gPicture.reset();
    }
}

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
        Forget();
        PortRadar::MapPicture::Build(*gMap_0x370_6F6268, *gGtx_0x106C_703DD4, gPixels);
        gPicture = Picture{.level = level,
                           .texture = PortRendering::CreateMapTexture(gPixels),
                           .arrowColours = ArrowColours(*gGtx_0x106C_703DD4),
                           .places = gScriptManager_6F8060 != nullptr ? PortRadar::PlacesOf(*gScriptManager_6F8060)
                                                                      : PortRadar::Places{}};
    }
    return *gPicture;
}

auto SquareFor(const Camera& camera, float uiScale) -> Square
{
    const auto width = static_cast<float>(camera.field_68_screen_px_width);
#if GTA2_DUAL_SCREEN
    if (PortDualScreen::Active())
    {
        const HudPoint corner{.x = width + PortDualScreen::ViewportHudRightGap(),
                              .y = static_cast<float>(kRefRows) + PortDualScreen::ViewportHudBottomGap()};
        return PortRadar::InCorner(corner, uiScale, gSize.Value());
    }
#endif
    return PortRadar::UnderWeapon(
        {.width = width, .height = static_cast<float>(camera.field_6C_screen_px_height), .scale = uiScale},
        gSize.Value());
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

// The church (on the radar's edge when past it), and the garages and the gangs' homes the radar covers.
void DrawPlaces(const PortRadar::Places& places, const PortRadar::Window& window, const Square& square, float unit)
{
    const float half = kPlaceHalfSide * unit;
    const float edge = half + (kOutline * unit);
    for (const PortRadar::Place& place : places.All())
    {
        std::visit(Overloaded{
                       [&](const PortRadar::Church& church) {
                           // Where to save is always worth finding: past the radar, the church stays on its edge.
                           const HudPoint spot = PortRadar::OnRadar(window, square, church.at, 0.0F);
                           DrawOutlined(PortRadar::CrossOf(spot, edge, kOutlineColour),
                                        PortRadar::CrossOf(spot, half, kChurchColour));
                       },
                       [&](const PortRadar::Garage& garage) {
                           if (const std::optional<HudPoint> spot = PortRadar::WithinRadar(window, square, garage.at))
                           {
                               DrawOutlined(PortRadar::DiamondOf(*spot, edge, kOutlineColour),
                                            PortRadar::DiamondOf(*spot, half, kGarageColour));
                           }
                       },
                       [&](const PortRadar::GangHome& home) {
                           if (const std::optional<HudPoint> spot = PortRadar::WithinRadar(window, square, home.at))
                           {
                               DrawLogo(home.arrowColour, *spot, unit);
                           }
                       },
                   },
                   place);
    }
}

// Each arrow the HUD shows, spot its target. A gang's (its phones) is its logo, where the radar covers it, and on the
// radar's edge for only the gang's nearest past it. The rest (missions) are a shape in the arrow's colour showing
// whether the target is above, below or level with the player, centred on the radar's edge when past it.
// unit: the UI scale.
void DrawArrowBlips(const Hud_Arrow_7C_Array& arrows, const Picture& picture, const PortRadar::Window& window,
                    const Square& square, float unit, PortRadar::Blocks player, float playerZ)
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
        // The HUD shows one gang arrow spot a time (the nearest phone's,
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
            if (const std::optional<HudPoint> spot = PortRadar::WithinRadar(window, square, aim))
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
        const HudPoint spot = PortRadar::OnRadar(window, square, aim, 0.0F);
        const PortRadar::Level level = PortRadar::LevelOf(target->field_1C_aim_z.ToFloat(), playerZ);
        const float half = kBlipHalfSide * unit;
        DrawOutlined(PortRadar::ShapeOf(level, spot, half + (kOutline * unit), kOutlineColour),
                     PortRadar::ShapeOf(level, spot, half, *colour));
    }
    for (size_t gangColour = 0; gangColour < nearest.size(); ++gangColour)
    {
        if (const std::optional<Nearest>& best = nearest[gangColour])
        {
            DrawLogo(static_cast<uint8_t>(gangColour), PortRadar::OnRadar(window, square, best->at, 0.0F), unit);
        }
    }
}
} // namespace

void PortRadar::SetMode(RadarMode mode)
{
    gMode = mode;
}

void PortRadar::SetSize(RadarSize size)
{
    gSize = size;
}

void PortRadar::Draw(const Hud_Arrow_7C_Array& arrows)
{
    if (gMode == RadarMode::Hidden)
    {
        Forget();
        return;
    }
    const Camera* camera = gViewCamera_676978;
    const Ped* ped =
        (gGame_0x40_67E008 != nullptr) ? gGame_0x40_67E008->field_38_local_player->GetCameraModePed() : nullptr;
    if (camera == nullptr || ped == nullptr || gMap_0x370_6F6268 == nullptr || !gGtx_0x106C_703DD4->has_tiles_4C2EE0())
    {
        return;
    }
    const float uiScale = camera->field_A8_ui_scale.ToFloat();
    const Square square = SquareFor(*camera, uiScale);
    Fix16 viewHalfWidth;
    Fix16 viewHalfHeight;
    camera->ViewHalfExtents_Port(viewHalfWidth, viewHalfHeight);
    const Blocks player{.x = ped->get_cam_x().ToFloat(), .y = ped->get_cam_y().ToFloat()};
    const Window window = WindowFor(player, viewHalfWidth.ToFloat());

    // Blips keep the HUD's size; only the map's square grows with the radar's size setting.
    const float unit = uiScale;

    const Picture& picture = PictureOfLevel();
    PortRendering::DrawTriangles(std::nullopt, Blend::Alpha, BorderQuad(square, kBorderWidth * uiScale, kBorderColour));
    PortRendering::DrawTriangles(picture.texture, Blend::Alpha, MapQuad(window, square, kMapTint));
    DrawPlaces(picture.places, window, square, unit);
    DrawArrowBlips(arrows, picture, window, square, unit, player, ped->get_cam_z().ToFloat());
    // The under-roof marker points the opposite way to the player (Hud_UnderRoofArrowMarker::Update_5CF730).
    DrawFigureAt(0, OnRadar(window, square, player, kPlayerInset * unit), ped->GetRotation() + kAng180_669156,
                 kPlayerScale * unit, palette_types_enum::sprites_2, Look::SeeThrough);
}
