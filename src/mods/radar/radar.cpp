#include "radar/radar.h"
#include "radar/map/pause_map.h"
#include "radar/map/pause_map_layout.h"
#include "radar/view.h"
#include "radar/radar_layout.h"

#include "Camera.hpp"
#include "Game.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "gtx_0x106C.hpp"
#include "map_0x370.hpp"

#include <Fix16.hpp>
#include <cstdint>
#include <utility>
#include <optional>

#include "hud/hud_layout.h"
#include "rendering/view.h"
#ifdef GTA2_DUAL_SCREEN
#include "dual-screen/dual_screen.h"
#endif

using PortRadar::Box;
using PortRadar::HudArrows;
using PortRadar::HudPoint;
using PortRadar::RadarMode;

namespace
{
RadarMode gMode = RadarMode::Hidden;
PortRadar::RadarSize gSize = PortRadar::RadarSize::Usual();
HudArrows gHudArrows = HudArrows::Shown;

auto SquareFor(const Camera& camera, float uiScale) -> Box
{
    const auto width = static_cast<float>(camera.field_68_screen_px_width);
#ifdef GTA2_DUAL_SCREEN
    if (PortDualScreen::Active())
    {
        const HudPoint corner{.x = -PortDualScreen::ViewportHudRightGap(),
                              .y = static_cast<float>(kRefRows) + PortDualScreen::ViewportHudBottomGap()};
        return PortRadar::InCorner(corner, uiScale, gSize.Value());
    }
#endif
    return PortRadar::UnderPager(
        {.width = width, .height = static_cast<float>(camera.field_6C_screen_px_height), .scale = uiScale},
        gSize.Value());
}

// Who the radar follows, when the level has what a view needs (its map and style loaded).
auto Followed() -> const Ped*
{
    const Ped* ped =
        (gGame_0x40_67E008 != nullptr) ? gGame_0x40_67E008->field_38_local_player->GetCameraModePed() : nullptr;
    const bool levelLoaded = gViewCamera_676978 != nullptr && gMap_0x370_6F6268 != nullptr &&
                             gGtx_0x106C_703DD4 != nullptr && gGtx_0x106C_703DD4->has_tiles_4C2EE0();
    return levelLoaded ? ped : nullptr;
}
} // namespace

void PortRadar::SetMode(RadarMode mode)
{
    gMode = mode;
}

auto PortRadar::ShownBox(const Camera& camera) -> std::optional<Box>
{
    return gMode == RadarMode::Shown ? std::optional{SquareFor(camera, camera.field_A8_ui_scale.ToFloat())}
                                     : std::nullopt;
}

void PortRadar::SetSize(RadarSize size)
{
    gSize = size;
}

void PortRadar::SetHudArrows(HudArrows arrows)
{
    gHudArrows = arrows;
}

auto PortRadar::PauseMapShown() -> bool
{
    return gMode == RadarMode::Shown && PortRadarMap::Wanted() && Followed() != nullptr;
}

auto PortRadar::DrawsHudArrow(ArrowTarget target) -> bool
{
    if (PauseMapShown())
    {
        return false;
    }
    switch (gHudArrows)
    {
    case HudArrows::Shown:
        return true;
    case HudArrows::Hidden:
        return target == ArrowTarget::OnScreen;
    }
    std::unreachable();
}

auto PortRadar::ShowsPausePill() -> bool
{
    return !PauseMapShown();
}

auto PortRadar::PauseStatsDrop() -> int32_t
{
    if (!PauseMapShown())
    {
        return 0;
    }
#ifdef GTA2_DUAL_SCREEN
    // As the brief's subtitle drops into the space below the world view's HUD (Hud_Brief::DrawBrief_5D3B80).
    const std::optional<PortHud::UiScale> uiScale =
        PortHud::UiScale::Of(gViewCamera_676978->field_A8_ui_scale.ToFloat());
    const int32_t drop =
        uiScale ? PortHud::SubtitleDrop(PortHud::SurfacePx{PortDualScreen::ViewportHudBottomGap()}, *uiScale).rows : 0;
    return PortRadarMap::kStatsRowOffset + drop;
#else
    return PortRadarMap::kStatsRowOffset;
#endif
}

void PortRadar::Draw(const Hud_Arrow_7C_Array& arrows)
{
    if (gMode == RadarMode::Hidden)
    {
        PortRadarMap::Close();
        ForgetPicture();
        return;
    }
    const Ped* ped = Followed();
    if (ped == nullptr)
    {
        PortRadarMap::Close();
        return;
    }
    const Camera& camera = *gViewCamera_676978;
    if (PortRadarMap::Wanted())
    {
        PortRadarMap::Draw(arrows, camera, *ped);
        return;
    }
    PortRadarMap::Close();
    const float uiScale = camera.field_A8_ui_scale.ToFloat();
    Fix16 viewHalfWidth;
    Fix16 viewHalfHeight;
    camera.ViewHalfExtents_Port(viewHalfWidth, viewHalfHeight);
    const Blocks player{.x = ped->get_cam_x().ToFloat(), .y = ped->get_cam_y().ToFloat()};
    // Blips keep the HUD's size; only the map's square grows with the radar's size setting.
    DrawView(arrows, *ped, WindowFor(player, viewHalfWidth.ToFloat()), SquareFor(camera, uiScale), uiScale);
}
