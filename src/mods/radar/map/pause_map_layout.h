// Where the pause map goes in the HUD over the world view, what part of the level it opens on, and how drags and
// pinches move it: pure maths over plain values, which pause_map.cpp gathers from the game and Kotlin.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "radar/radar_layout.h"

namespace PortRadarMap
{
using PortRadar::Blocks;
using PortRadar::Box;
using PortRadar::HudPoint;
using PortRadar::Window;

// A rect's four sides: the view's edges in HUD draw units, or what the rest of the HUD keeps at each in the HUD's
// 640x480 layout units.
struct Sides
{
    float left;
    float top;
    float right;
    float bottom;
};

// The pause screen draws its stats line at row 220 under the "PAUSED" pill; with the map it goes this far down, to
// row 400: above the brief's subtitle (row 443) and the screen's bottom edge.
inline constexpr int32_t kStatsRowOffset = 180;

// Single screen: the respect bars on the left, the weapon and power-ups on the right, the score above; below, the
// stats line.
inline constexpr Sides kSingleScreenRoom{.left = 100, .top = 40, .right = 90, .bottom = 90};
// Dual-screen: the world view holds only the zone name above (its HUD is in the panels) and the stats line below.
inline constexpr Sides kDualScreenRoom{.left = 8, .top = 48, .right = 8, .bottom = 90};

// The view less the room the HUD keeps, the room growing with the UI scale; none when nothing is left.
constexpr std::optional<Box> BoxIn(Sides view, Sides room, float uiScale)
{
    const float left = view.left + (room.left * uiScale);
    const float top = view.top + (room.top * uiScale);
    const float width = view.right - (room.right * uiScale) - left;
    const float height = view.bottom - (room.bottom * uiScale) - top;
    if (width <= 0 || height <= 0)
    {
        return std::nullopt;
    }
    return Box{.topLeft = {.x = left, .y = top}, .width = width, .height = height};
}

// A finger's move in HUD draw units.
struct HudDelta
{
    float dx;
    float dy;
};

// How much a pinch scales the map: above 1 the fingers spread and it zooms in. Positive and finite.
class ZoomFactor
{
  public:
    static constexpr std::optional<ZoomFactor> Of(float factor)
    {
        return std::isfinite(factor) && factor > 0 ? std::optional(ZoomFactor(factor)) : std::nullopt;
    }
    constexpr float Value() const
    {
        return mValue;
    }

  private:
    explicit constexpr ZoomFactor(float value) : mValue(value)
    {
    }
    float mValue;
};

// Blocks either side of the centre, down the box, that the map opens on; and the closest it zooms in.
inline constexpr float kOpenHalf = 16.0F;
inline constexpr float kMinHalf = 4.0F;

// A window of halfDown blocks either side down box (one from BoxIn) and as many across as keep blocks square, kept on
// the map; zoomed out no further than shows the whole map.
constexpr Window WindowFor(Blocks centre, float halfDown, const Box& box)
{
    constexpr float kMapHalf = PortRadar::kMapBlocks / 2;
    const float maxHalf = kMapHalf * std::max(1.0F, box.height / box.width);
    const float down = std::clamp(halfDown, kMinHalf, maxHalf);
    const Blocks half{.x = down * box.width / box.height, .y = down};
    return {.centre = PortRadar::OnMap(centre, half), .half = half};
}

// The map point at a HUD point in box (which need not be on the map).
constexpr Blocks BlocksAt(const Window& window, const Box& box, HudPoint at)
{
    return {.x = window.centre.x + ((at.x - box.topLeft.x - (box.width / 2)) * 2 * window.half.x / box.width),
            .y = window.centre.y + ((at.y - box.topLeft.y - (box.height / 2)) * 2 * window.half.y / box.height)};
}

// Dragged by a finger's move: the map follows the finger.
constexpr Window Panned(const Window& window, const Box& box, HudDelta moved)
{
    const Blocks centre{.x = window.centre.x - (moved.dx * 2 * window.half.x / box.width),
                        .y = window.centre.y - (moved.dy * 2 * window.half.y / box.height)};
    return WindowFor(centre, window.half.y, box);
}

// Pinched by factor about focus: the map point under the fingers stays under them.
constexpr Window ZoomedAbout(const Window& window, const Box& box, ZoomFactor factor, HudPoint focus)
{
    const Blocks under = BlocksAt(window, box, focus);
    const Window zoomed = WindowFor(window.centre, window.half.y / factor.Value(), box);
    const Blocks drift = BlocksAt(zoomed, box, focus);
    return WindowFor({.x = zoomed.centre.x + (under.x - drift.x), .y = zoomed.centre.y + (under.y - drift.y)},
                     zoomed.half.y, box);
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace Checks
{
constexpr Box kTall{.topLeft = {.x = 0, .y = 0}, .width = 100, .height = 200};
constexpr Window kOpen = WindowFor({.x = 100, .y = 100}, 16, kTall);
static_assert(BoxIn({.left = 0, .top = 0, .right = 640, .bottom = 480}, kSingleScreenRoom, 2.0F)->topLeft.x == 200 &&
                  BoxIn({.left = 0, .top = 0, .right = 640, .bottom = 480}, kSingleScreenRoom, 2.0F)->height == 220,
              "the room grows with the HUD's scale");
static_assert(!BoxIn({.left = 0, .top = 0, .right = 640, .bottom = 480}, kSingleScreenRoom, 5.0F), "no room: no box");
static_assert(ZoomFactor::Of(2.0F) && !ZoomFactor::Of(0.0F) && !ZoomFactor::Of(-1.0F));
static_assert(kOpen.half.x == 8, "blocks stay square");
static_assert(WindowFor({.x = 1, .y = 1}, 16, kTall).centre.y == 16, "kept on the map");
static_assert(Panned(kOpen, kTall, {.dx = 25, .dy = 0}).centre.x == 96,
              "a drag a quarter of the way right shows the map a quarter of its width further west");
static_assert(ZoomedAbout(kOpen, kTall, *ZoomFactor::Of(2.0F), {.x = 50, .y = 100}).half.y == 8);
static_assert(ZoomedAbout(kOpen, kTall, *ZoomFactor::Of(2.0F), {.x = 75, .y = 100}).centre.x == 102,
              "zooming in about a point right of centre keeps it under the fingers");
static_assert(ZoomedAbout(kOpen, kTall, *ZoomFactor::Of(100.0F), {.x = 50, .y = 100}).half.y == kMinHalf);
static_assert(ZoomedAbout(kOpen, kTall, *ZoomFactor::Of(0.001F), {.x = 50, .y = 100}).half.y == 256,
              "zoomed out until the whole map fits a box twice as tall as wide");
} // namespace Checks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)
} // namespace PortRadarMap
