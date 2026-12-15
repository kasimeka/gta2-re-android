#include "radar/map/pause_map.h"
#include "radar/map/pause_map_layout.h"
#include "radar/view.h"
#include "radar/radar_layout.h"

#include "Camera.hpp"
#include "Game.hpp"
#include "Ped.hpp"
#include "Player.hpp"

#include <Fix16.hpp>
#include <atomic>
#include <cmath>
#include <optional>

#include "rendering/rendering.h"
#include "rendering/view.h"
#ifdef GTA2_DUAL_SCREEN
#include "dual-screen/dual_screen.h"
#endif

using PortRadarMap::Box;
using PortRadarMap::Sides;
using PortRadarMap::Window;

namespace
{
// Gestures from the UI thread since the last Draw: summed drags (surface pixels), summed pinches as logarithms (so
// they add) about the last pinch's focus, and whether to go back to the player.
std::atomic<float> gPanX{0.0F};
std::atomic<float> gPanY{0.0F};
std::atomic<float> gZoomLog{0.0F};
std::atomic<float> gFocusX{0.0F};
std::atomic<float> gFocusY{0.0F};
std::atomic<bool> gForcedOpen{false};
std::atomic<bool> gRecentre{false};

// What the map shows while it is open; none while closed.
std::optional<Window> gOpen;

// The view the map may take, in HUD draw units, and the room the rest of the HUD keeps in it: the frame, or in
// dual-screen the world view over the panels from under the status bar (where top-anchored HUD sits).
struct View
{
    Sides edges;
    Sides room;
};

auto ViewOf(const Camera& camera) -> View
{
    const auto width = static_cast<float>(camera.field_68_screen_px_width);
    View view{};
#ifdef GTA2_DUAL_SCREEN
    if (PortDualScreen::Active())
    {
        view = {.edges = {.left = -PortDualScreen::ViewportHudRightGap(),
                          .top = -PortDualScreen::ViewportHudTopLift(),
                          .right = width + PortDualScreen::ViewportHudRightGap(),
                          .bottom = static_cast<float>(kRefRows) + PortDualScreen::ViewportHudBottomGap()},
                .room = PortRadarMap::kDualScreenRoom};
    }
    else
#endif
    {
        view = {.edges = {.left = 0,
                          .top = 0,
                          .right = width,
                          .bottom = static_cast<float>(camera.field_6C_screen_px_height)},
                .room = PortRadarMap::kSingleScreenRoom};
    }
    if (gForcedOpen.load(std::memory_order_acquire))
    {
        // Under a menu over the top half (the multiplayer scoreboard), with a small margin round it
        constexpr float kMenuShare = 0.5F;
        constexpr float kRoomTop = 4.0F;
        constexpr float kRoomBottom = 6.0F;
        view.edges.top += (view.edges.bottom - view.edges.top) * kMenuShare;
        view.room.top = kRoomTop;
        view.room.bottom = kRoomBottom;
    }
    return view;
}

void DropGestures()
{
    gPanX = 0.0F;
    gPanY = 0.0F;
    gZoomLog = 0.0F;
    gRecentre = false;
}

// The window after the gestures since the last frame.
auto Moved(const Window& window, const Box& box, PortRadarMap::Blocks player) -> Window
{
    if (gRecentre.exchange(false))
    {
        DropGestures();
        return PortRadarMap::WindowFor(player, PortRadarMap::kOpenHalf, box);
    }
    const PortRendering::HudOnSurface hud = PortRendering::HudPlacement();
    const Window panned = PortRadarMap::Panned(
        window, box, {.dx = gPanX.exchange(0.0F) / hud.perUnitX, .dy = gPanY.exchange(0.0F) / hud.perUnitY});
    const std::optional<PortRadarMap::ZoomFactor> zoom =
        PortRadarMap::ZoomFactor::Of(std::exp(gZoomLog.exchange(0.0F)));
    if (!zoom)
    {
        return panned;
    }
    const PortRadarMap::HudPoint focus{.x = (gFocusX.load() - hud.originX) / hud.perUnitX,
                                       .y = (gFocusY.load() - hud.originY) / hud.perUnitY};
    return PortRadarMap::ZoomedAbout(panned, box, *zoom, focus);
}
} // namespace

void PortRadarMap::SetForcedOpen(bool open)
{
    gForcedOpen.store(open, std::memory_order_release);
}

auto PortRadarMap::Wanted() -> bool
{
    const Game* game = gGame_0x40_67E008;
    return game != nullptr && (game->IsPaused_416BC0() || gForcedOpen.load(std::memory_order_acquire)) &&
           !game->field_38_local_player->field_78A_show_quit_message;
}

void PortRadarMap::Draw(const Hud_Arrow_7C_Array& arrows, const Camera& camera, const Ped& player)
{
    const float uiScale = camera.field_A8_ui_scale.ToFloat();
    const View view = ViewOf(camera);
    const std::optional<Box> box = BoxIn(view.edges, view.room, uiScale);
    if (!box)
    {
        return;
    }
    const Blocks here{.x = player.get_cam_x().ToFloat(), .y = player.get_cam_y().ToFloat()};
    const Window opened = gOpen ? WindowFor(gOpen->centre, gOpen->half.y, *box) : WindowFor(here, kOpenHalf, *box);
    gOpen = Moved(opened, *box, here);
    PortRadar::DrawView(arrows, player, *gOpen, *box, uiScale);
}

void PortRadarMap::Close()
{
    if (gOpen)
    {
        gOpen.reset();
        DropGestures();
    }
}

void PortRadarMap::Pan(float dxPixels, float dyPixels)
{
    gPanX.fetch_add(dxPixels);
    gPanY.fetch_add(dyPixels);
}

void PortRadarMap::Zoom(ZoomFactor factor, float focusXPixels, float focusYPixels)
{
    gFocusX = focusXPixels;
    gFocusY = focusYPixels;
    gZoomLog.fetch_add(std::log(factor.Value()));
}

void PortRadarMap::Recentre()
{
    gRecentre = true;
}
