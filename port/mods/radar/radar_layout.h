// Where the radar goes on the HUD, what part of the map a view of it shows and where a map point lands in that view:
// pure maths over plain values, which radar.cpp (and the pause map) gather from the game.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

#include "hud/hud_layout.h"
#include "rendering/frame.h"

namespace PortRadar
{
// A point on the level's map in blocks: x east, y south.
struct Blocks
{
    float x;
    float y;
};

// A point in the HUD's draw units (reference pixels, y down): what the game's HUD and the frame's vertices use.
struct HudPoint
{
    float x;
    float y;
};

inline constexpr float kMapBlocks = 256.0F;

// Where a view of the map sits on the HUD: the radar's square, the pause map's tall box.
struct Box
{
    HudPoint topLeft;
    float width;
    float height;
};

// Its usual side and the gap it keeps to the screen's edges, in the HUD's 640x480 layout (times the UI scale). The
// world view over the dual-screen panels is the phone's width: the radar there is larger.
inline constexpr float kSide = 80.0F;
inline constexpr float kDualScreenSide = 1.75F * kSide;
inline constexpr float kMargin = 8.0F;
// Below the power-up row (its icons are centred on row 117, the armour count reaches about 145).
inline constexpr float kTopUnderPowerups = 150.0F;

// Single screen: top right, under the weapon and the power-ups. Its right edge is kept to the screen's as theirs is;
// it grows to the left and down.
constexpr Box UnderWeapon(const PortHud::Screen<float>& screen, float size)
{
    const float side = kSide * size * screen.scale;
    const float right = PortHud::AnchorX(static_cast<float>(PortHud::kRefW) - kMargin, screen);
    return {.topLeft = {.x = right - side, .y = PortHud::AnchorY(kTopUnderPowerups, screen)},
            .width = side,
            .height = side};
}

// Dual-screen: in the bottom-right corner of the world view, given in the same units.
constexpr Box InCorner(HudPoint corner, float uiScale, float size)
{
    const float side = kDualScreenSide * size * uiScale;
    const float margin = kMargin * uiScale;
    return {.topLeft = {.x = corner.x - margin - side, .y = corner.y - margin - side}, .width = side, .height = side};
}

// The part of the map a view shows: half as many blocks across and down as it spans, around centre.
struct Window
{
    Blocks centre;
    Blocks half;
};

// Its centre moved as near to wanted as keeps the window on the map; one wider than the map is centred on it.
constexpr Blocks OnMap(Blocks wanted, Blocks half)
{
    const auto axis = [](float v, float h) {
        return h >= kMapBlocks / 2 ? kMapBlocks / 2 : std::clamp(v, h, kMapBlocks - h);
    };
    return {.x = axis(wanted.x, half.x), .y = axis(wanted.y, half.y)};
}

// The radar shows kViewMultiple times as far as the view does across, within these bounds.
inline constexpr float kViewMultiple = 2.5F;
inline constexpr float kMinHalfSide = 12.0F;
inline constexpr float kMaxHalfSide = 64.0F;
static_assert(kMinHalfSide <= kMaxHalfSide && kMaxHalfSide <= kMapBlocks / 2, "a window always fits the map");

// Around the player, from how far the view reaches either side of its centre (blocks); it stops at the map's edges
// rather than show past them.
constexpr Window WindowFor(Blocks player, float viewHalfWidth)
{
    const float half = std::clamp(viewHalfWidth * kViewMultiple, kMinHalfSide, kMaxHalfSide);
    const Blocks halves{.x = half, .y = half};
    return {.centre = OnMap(player, halves), .half = halves};
}

// Where a map point is drawn in a view. One past its edge sticks to the edge, inset so a blip drawn there stays inside
// the box.
constexpr HudPoint InView(const Window& window, const Box& box, Blocks p, float inset)
{
    const auto axis = [&](float v, float centre, float half, float origin, float span) {
        const float spot = origin + (span * 0.5F) + ((v - centre) * span / (2.0F * half));
        return std::clamp(spot, origin + inset, origin + span - inset);
    };
    return {.x = axis(p.x, window.centre.x, window.half.x, box.topLeft.x, box.width),
            .y = axis(p.y, window.centre.y, window.half.y, box.topLeft.y, box.height)};
}

// Where a map point is drawn when the window shows it; none past the view's edge.
constexpr std::optional<HudPoint> WithinView(const Window& window, const Box& box, Blocks p)
{
    const auto inside = [](float v, float centre, float half) { return v - centre <= half && centre - v <= half; };
    if (!inside(p.x, window.centre.x, window.half.x) || !inside(p.y, window.centre.y, window.half.y))
    {
        return std::nullopt;
    }
    return InView(window, box, p, 0.0F);
}

// Two triangles covering a rect.
using Quad = std::array<FrameVertex, 6>;

struct UvRect
{
    float u0, v0, u1, v1;
};

constexpr Quad QuadOf(HudPoint topLeft, HudPoint bottomRight, UvRect uv, uint32_t rgba)
{
    const auto at = [&](float x, float y, float u, float v) {
        return FrameVertex{
            .x = x, .y = y, .w = 1.0F, .u = u, .v = v, .rgba = rgba, .wx = 0, .wy = 0, .wz = 0, .lit = LitKind::Unlit};
    };
    const FrameVertex tl = at(topLeft.x, topLeft.y, uv.u0, uv.v0);
    const FrameVertex tr = at(bottomRight.x, topLeft.y, uv.u1, uv.v0);
    const FrameVertex br = at(bottomRight.x, bottomRight.y, uv.u1, uv.v1);
    const FrameVertex bl = at(topLeft.x, bottomRight.y, uv.u0, uv.v1);
    return {tl, tr, br, tl, br, bl};
}

// The map picture (which covers the whole map) where the window shows the map, over that part of the box, tinted rgba;
// past the map's edge the box shows what is under it.
constexpr Quad MapQuad(const Window& window, const Box& box, uint32_t rgba)
{
    const Blocks c = window.centre;
    const Blocks h = window.half;
    const Blocks from{.x = std::max(c.x - h.x, 0.0F), .y = std::max(c.y - h.y, 0.0F)};
    const Blocks to{.x = std::min(c.x + h.x, kMapBlocks), .y = std::min(c.y + h.y, kMapBlocks)};
    const auto texel = [](float blocks) { return blocks / kMapBlocks; };
    return QuadOf(InView(window, box, from, 0.0F), InView(window, box, to, 0.0F),
                  {.u0 = texel(from.x), .v0 = texel(from.y), .u1 = texel(to.x), .v1 = texel(to.y)}, rgba);
}

// A plain box width wider than the view's on every side, drawn under it as its border.
constexpr Quad BorderQuad(const Box& box, float width, uint32_t rgba)
{
    const HudPoint tl = box.topLeft;
    return QuadOf({.x = tl.x - width, .y = tl.y - width},
                  {.x = tl.x + box.width + width, .y = tl.y + box.height + width}, {.u0 = 0, .v0 = 0, .u1 = 1, .v1 = 1},
                  rgba);
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace Checks
{
constexpr PortHud::Screen<float> kWide{.width = 2000.0F, .height = 900.0F, .scale = 2.0F};
static_assert(UnderWeapon(kWide, 1.0F).topLeft.x == 2000.0F - (2.0F * (kMargin + kSide)), "kept to the right edge");
static_assert(UnderWeapon(kWide, 1.0F).topLeft.y == 2.0F * kTopUnderPowerups &&
              UnderWeapon(kWide, 1.0F).width == 2.0F * kSide);
static_assert(UnderWeapon(kWide, 2.0F).topLeft.x == 2000.0F - (2.0F * (kMargin + (2.0F * kSide))), "grows to the left");
static_assert(InCorner({.x = 640, .y = 600}, 1.0F, 1.0F).topLeft.x == 640 - kMargin - kDualScreenSide);
static_assert(InCorner({.x = 640, .y = 600}, 1.0F, 0.5F).height == kDualScreenSide / 2);

constexpr Window kMiddle = WindowFor({.x = 100, .y = 100}, 8.0F);
static_assert(kMiddle.half.x == 20.0F && kMiddle.centre.x == 100, "a view 8 blocks either side shows 20");
static_assert(WindowFor({.x = 3, .y = 250}, 8.0F).centre.x == 20.0F, "stops at the west edge");
static_assert(WindowFor({.x = 3, .y = 250}, 8.0F).centre.y == 236.0F, "stops at the south edge");
static_assert(WindowFor({.x = 100, .y = 100}, 100.0F).half.y == kMaxHalfSide);

constexpr Box kSquare{.topLeft = {.x = 10, .y = 20}, .width = 80, .height = 80};
constexpr Box kTall{.topLeft = {.x = 0, .y = 0}, .width = 40, .height = 80};
constexpr Window kTallWindow{.centre = {.x = 100, .y = 100}, .half = {.x = 10, .y = 20}};
static_assert(InView(kMiddle, kSquare, {.x = 100, .y = 100}, 4).x == 50 &&
                  InView(kMiddle, kSquare, {.x = 100, .y = 100}, 4).y == 60,
              "the centre is the square's middle");
static_assert(InView(kMiddle, kSquare, {.x = 110, .y = 100}, 4).x == 70, "10 blocks east is a quarter side right");
static_assert(InView(kMiddle, kSquare, {.x = 500, .y = -500}, 4).x == 86 &&
                  InView(kMiddle, kSquare, {.x = 500, .y = -500}, 4).y == 24,
              "past the edge sticks to it, inset");

static_assert(WithinView(kMiddle, kSquare, {.x = 110, .y = 100})->x == 70);
static_assert(!WithinView(kMiddle, kSquare, {.x = 121, .y = 100}), "past the edge it is not drawn");
static_assert(MapQuad(kMiddle, kSquare, 0).at(0).u == 80.0F / 256.0F &&
              MapQuad(kMiddle, kSquare, 0).at(2).v == 120.0F / 256.0F);
static_assert(BorderQuad(kSquare, 2, 0).at(0).x == 8 && BorderQuad(kSquare, 2, 0).at(2).y == 102);
static_assert(InView(kTallWindow, kTall, {.x = 105, .y = 110}, 0).x == 30 &&
                  InView(kTallWindow, kTall, {.x = 105, .y = 110}, 0).y == 60,
              "a tall box keeps blocks square when its window is as tall");
static_assert(MapQuad({.centre = {.x = 128, .y = 128}, .half = {.x = 256, .y = 128}}, kSquare, 0).at(0).x == 30 &&
                  MapQuad({.centre = {.x = 128, .y = 128}, .half = {.x = 256, .y = 128}}, kSquare, 0).at(0).u == 0,
              "a window wider than the map draws the map in its middle only");
static_assert(OnMap({.x = 3, .y = 3}, {.x = 200, .y = 10}).x == 128 &&
                  OnMap({.x = 3, .y = 3}, {.x = 200, .y = 10}).y == 10,
              "wider than the map: centred on it");
} // namespace Checks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)
} // namespace PortRadar
