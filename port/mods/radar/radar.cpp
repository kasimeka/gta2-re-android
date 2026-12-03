#include "radar/radar.h"
#include "radar/map_picture.h"
#include "radar/radar_layout.h"

#include "Camera.hpp"
#include "Draw.hpp"
#include "Game.hpp"
#include "GameSession.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "gtx_0x106C.hpp"
#include "map_0x370.hpp"
#include "rng.hpp"

#include <array>
#include <cstring>
#include <optional>
#include <span>
#include <string_view>

#include "hud/hud_layout.h"
#include "rendering/rendering.h"
#if GTA2_DUAL_SCREEN
#include "dualscreen/dual_screen.h"
#endif

using PortRadar::HudPoint;
using PortRadar::RadarMode;
using PortRadar::Square;

namespace
{
// Arrow blips are the HUD arrows' own sprites at this share of the HUD's size; the player is the under-roof marker.
constexpr float kBlipScale = 0.5F;
constexpr float kPlayerScale = 0.6F;
// Half an arrow sprite at kBlipScale (they are about 24 pixels): how far in from the edge a blip past it sits.
constexpr float kBlipInset = 6.0F;
constexpr float kBorderWidth = 2.0F;
constexpr uint32_t kMapTint = 0xD8FFFFFFU;
constexpr uint32_t kBorderColour = 0xC0000000U;
// Hud_Arrow::DrawArrow_5D0C90's: colour 5 (the player's own) flickers between its sprite palette and a remap.
constexpr int32_t kFlickeringColour = 5;
constexpr uint8_t kFigureFlags = 14;

RadarMode gMode = RadarMode::Hidden;
PortRadar::RadarSize gSize = PortRadar::RadarSize::Usual();

// Which level a map picture shows: its map and style files.
struct LevelKey
{
    std::array<char, 32> map{};
    std::array<char, 32> style{};
    bool operator==(const LevelKey&) const = default;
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
    TextureId texture;
};
std::optional<Picture> gPicture;
// Painted here, then copied into the renderer. All zero until used, so it stays in .bss.
alignas(16) std::array<uint8_t, PortRadar::MapPicture::kBytes> gPixels{};

void Forget()
{
    if (gPicture)
    {
        PortRendering::ReleaseTexture(gPicture->texture);
        gPicture.reset();
    }
}

// The current level's picture, painted the first time the radar shows in it.
auto PictureOfLevel() -> TextureId
{
    const LevelKey level = KeyOf(gGameSession_67E8E0);
    if (!gPicture || gPicture->level != level)
    {
        Forget();
        PortRadar::MapPicture::Build(*gMap_0x370_6F6268, *gGtx_0x106C_703DD4, gPixels);
        gPicture = Picture{.level = level, .texture = PortRendering::CreateMapTexture(gPixels)};
    }
    return gPicture->texture;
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

void DrawFigureAt(s16 sprite, HudPoint at, Ang16 rotation, float scale, s32 paletteType)
{
    DrawFigure_5D7EC0(sprite_types_enum::user_6, sprite, Fix16(at.x), Fix16(at.y), rotation, Fix16(scale), paletteType,
                      0, 1, kFigureFlags, true);
}

// Each arrow the HUD shows, at its target and pointing as it does.
void DrawArrowBlips(const Hud_Arrow_7C_Array& arrows, const PortRadar::Window& window, const Square& square,
                    float uiScale)
{
    for (const Hud_Arrow& arrow : arrows.field_0_array)
    {
        const Hud_ArrowTargets& targets = arrow.field_18_targets;
        const ArrowTrace* target =
            targets.field_60_curr_target != nullptr ? targets.field_60_curr_target : &targets.field_18_primary_target;
        if (arrow.IsType0_4C6F80() || !arrow.IsVisible_4C7050() || target->HasNoTarget_4C6F20())
        {
            continue;
        }
        const HudPoint at = PortRadar::OnRadar(
            window, square, {.x = target->field_14_aim_x.ToFloat(), .y = target->field_18_aim_y.ToFloat()},
            kBlipInset * uiScale);
        const bool remapped = targets.field_28_arrow_colour == kFlickeringColour &&
                              (static_cast<u32>(gpRng_67AB34->get_cur_rng_41CFE0()) % 6) < 3;
        DrawFigureAt(targets.field_2C_arrow_sprt_idx, at, arrow.field_8_rotation, kBlipScale * uiScale,
                     remapped ? palette_types_enum::user_remaps_7 : palette_types_enum::sprites_2);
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
    Camera* camera = gViewCamera_676978;
    Ped* ped = (gGame_0x40_67E008 != nullptr) ? gGame_0x40_67E008->field_38_local_player->GetCameraModePed() : nullptr;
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

    PortRendering::DrawTriangles(std::nullopt, Blend::Alpha, BorderQuad(square, kBorderWidth * uiScale, kBorderColour));
    PortRendering::DrawTriangles(PictureOfLevel(), Blend::Alpha, MapQuad(window, square, kMapTint));
    DrawArrowBlips(arrows, window, square, uiScale);
    // The under-roof marker points the opposite way to the player (Hud_UnderRoofArrowMarker::Update_5CF730).
    DrawFigureAt(0, OnRadar(window, square, player, kBlipInset * uiScale), ped->GetRotation() + kAng180_669156,
                 kPlayerScale * uiScale, palette_types_enum::sprites_2);
}
