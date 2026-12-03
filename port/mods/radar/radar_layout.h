// Where the radar goes on the HUD, what part of the map it shows and where a map point lands on it: pure maths over
// plain values, which radar.cpp gathers from the game.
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

// The radar's square on the HUD.
struct Square
{
    HudPoint topLeft;
    float side;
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
constexpr Square UnderWeapon(const PortHud::Screen<float>& screen, float size)
{
    const float side = kSide * size * screen.scale;
    const float right = PortHud::AnchorX(static_cast<float>(PortHud::kRefW) - kMargin, screen);
    return {.topLeft = {.x = right - side, .y = PortHud::AnchorY(kTopUnderPowerups, screen)}, .side = side};
}

// Dual-screen: in the bottom-right corner of the world view, given in the same units.
constexpr Square InCorner(HudPoint corner, float uiScale, float size)
{
    const float side = kDualScreenSide * size * uiScale;
    const float margin = kMargin * uiScale;
    return {.topLeft = {.x = corner.x - margin - side, .y = corner.y - margin - side}, .side = side};
}

// The part of the map shown: a square of 2 * halfSide blocks around centre.
struct Window
{
    Blocks centre;
    float halfSide;
};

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
    const auto axis = [half](float v) { return std::clamp(v, half, kMapBlocks - half); };
    return {.centre = {.x = axis(player.x), .y = axis(player.y)}, .halfSide = half};
}

// Where a map point is drawn on the radar. One past its edge sticks to the edge, inset so a blip drawn there stays
// inside the square.
constexpr HudPoint OnRadar(const Window& window, const Square& square, Blocks p, float inset)
{
    const float perBlock = square.side / (2.0F * window.halfSide);
    const auto axis = [&](float v, float centre, float origin) {
        const float at = origin + (square.side * 0.5F) + ((v - centre) * perBlock);
        return std::clamp(at, origin + inset, origin + square.side - inset);
    };
    return {.x = axis(p.x, window.centre.x, square.topLeft.x), .y = axis(p.y, window.centre.y, square.topLeft.y)};
}

// Where a map point is drawn when the window shows it; none past the radar's edge.
constexpr std::optional<HudPoint> WithinRadar(const Window& window, const Square& square, Blocks p)
{
    const auto inside = [&](float v, float centre) {
        return v - centre <= window.halfSide && centre - v <= window.halfSide;
    };
    if (!inside(p.x, window.centre.x) || !inside(p.y, window.centre.y))
    {
        return std::nullopt;
    }
    return OnRadar(window, square, p, 0.0F);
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

// The window's part of the map picture (which covers the whole map) over the square, tinted rgba.
constexpr Quad MapQuad(const Window& window, const Square& square, uint32_t rgba)
{
    const auto texel = [](float blocks) { return blocks / kMapBlocks; };
    const Blocks c = window.centre;
    const float h = window.halfSide;
    return QuadOf(square.topLeft, {.x = square.topLeft.x + square.side, .y = square.topLeft.y + square.side},
                  {.u0 = texel(c.x - h), .v0 = texel(c.y - h), .u1 = texel(c.x + h), .v1 = texel(c.y + h)}, rgba);
}

// A plain square width wider than the radar's on every side, drawn under it as its border.
constexpr Quad BorderQuad(const Square& square, float width, uint32_t rgba)
{
    const HudPoint tl = square.topLeft;
    return QuadOf({.x = tl.x - width, .y = tl.y - width},
                  {.x = tl.x + square.side + width, .y = tl.y + square.side + width},
                  {.u0 = 0, .v0 = 0, .u1 = 1, .v1 = 1}, rgba);
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace Checks
{
constexpr PortHud::Screen<float> kWide{.width = 2000.0F, .height = 900.0F, .scale = 2.0F};
static_assert(UnderWeapon(kWide, 1.0F).topLeft.x == 2000.0F - (2.0F * (kMargin + kSide)), "kept to the right edge");
static_assert(UnderWeapon(kWide, 1.0F).topLeft.y == 2.0F * kTopUnderPowerups &&
              UnderWeapon(kWide, 1.0F).side == 2.0F * kSide);
static_assert(UnderWeapon(kWide, 2.0F).topLeft.x == 2000.0F - (2.0F * (kMargin + (2.0F * kSide))), "grows to the left");
static_assert(InCorner({.x = 640, .y = 600}, 1.0F, 1.0F).topLeft.x == 640 - kMargin - kDualScreenSide);
static_assert(InCorner({.x = 640, .y = 600}, 1.0F, 0.5F).side == kDualScreenSide / 2);

constexpr Window kMiddle = WindowFor({.x = 100, .y = 100}, 8.0F);
static_assert(kMiddle.halfSide == 20.0F && kMiddle.centre.x == 100, "a view 8 blocks either side shows 20");
static_assert(WindowFor({.x = 3, .y = 250}, 8.0F).centre.x == 20.0F, "stops at the west edge");
static_assert(WindowFor({.x = 3, .y = 250}, 8.0F).centre.y == 236.0F, "stops at the south edge");
static_assert(WindowFor({.x = 100, .y = 100}, 100.0F).halfSide == kMaxHalfSide);

constexpr Square kSquare{.topLeft = {.x = 10, .y = 20}, .side = 80};
static_assert(OnRadar(kMiddle, kSquare, {.x = 100, .y = 100}, 4).x == 50 &&
                  OnRadar(kMiddle, kSquare, {.x = 100, .y = 100}, 4).y == 60,
              "the centre is the square's middle");
static_assert(OnRadar(kMiddle, kSquare, {.x = 110, .y = 100}, 4).x == 70, "10 blocks east is a quarter side right");
static_assert(OnRadar(kMiddle, kSquare, {.x = 500, .y = -500}, 4).x == 86 &&
                  OnRadar(kMiddle, kSquare, {.x = 500, .y = -500}, 4).y == 24,
              "past the edge sticks to it, inset");

static_assert(WithinRadar(kMiddle, kSquare, {.x = 110, .y = 100})->x == 70);
static_assert(!WithinRadar(kMiddle, kSquare, {.x = 121, .y = 100}), "past the edge it is not drawn");
static_assert(MapQuad(kMiddle, kSquare, 0).at(0).u == 80.0F / 256.0F &&
              MapQuad(kMiddle, kSquare, 0).at(2).v == 120.0F / 256.0F);
static_assert(BorderQuad(kSquare, 2, 0).at(0).x == 8 && BorderQuad(kSquare, 2, 0).at(2).y == 102);
} // namespace Checks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)
} // namespace PortRadar
