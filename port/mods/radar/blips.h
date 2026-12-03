// What a radar blip looks like: a square for a place on the player's level, a triangle pointing up or down for one
// above or below, as GTA San Andreas draws them; each outlined so it shows on any part of the map.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "radar/colour.h"
#include "radar/radar_layout.h"

namespace PortRadar
{
enum class Level : uint8_t
{
    Same,
    Above,
    Below,
};

// Blocks up or down before a place counts as above or below: a storey.
inline constexpr float kStorey = 1.0F;

constexpr Level LevelOf(float placeZ, float playerZ)
{
    return placeZ > playerZ + kStorey ? Level::Above : placeZ < playerZ - kStorey ? Level::Below : Level::Same;
}

// A blip's triangles: up to a cross's four.
struct BlipShape
{
    std::array<FrameVertex, 12> verts;
    size_t count;
    std::span<const FrameVertex> Verts() const
    {
        return std::span(verts).first(count);
    }
};

// The blip's shape, half wide either side of at.
constexpr BlipShape ShapeOf(Level level, HudPoint at, float half, Rgba colour)
{
    const auto vertex = [&](float x, float y) {
        return FrameVertex{.x = x,
                           .y = y,
                           .w = 1.0F,
                           .u = 0,
                           .v = 0,
                           .rgba = colour.value,
                           .wx = 0,
                           .wy = 0,
                           .wz = 0,
                           .lit = LitKind::Unlit};
    };
    const float l = at.x - half;
    const float r = at.x + half;
    const float t = at.y - half;
    const float b = at.y + half;
    switch (level)
    {
    case Level::Same:
        return {.verts = {vertex(l, t), vertex(r, t), vertex(r, b), vertex(l, t), vertex(r, b), vertex(l, b)},
                .count = 6};
    case Level::Above:
        return {.verts = {vertex(at.x, t), vertex(r, b), vertex(l, b)}, .count = 3};
    case Level::Below:
        return {.verts = {vertex(l, t), vertex(r, t), vertex(at.x, b)}, .count = 3};
    }
    std::unreachable();
}

// The church: a cross, its bars a third as thick as it is wide.
constexpr BlipShape CrossOf(HudPoint at, float half, Rgba colour)
{
    const float bar = half / 3.0F;
    const auto rect = [&](float l, float t, float r, float b) {
        return QuadOf({.x = l, .y = t}, {.x = r, .y = b}, {.u0 = 0, .v0 = 0, .u1 = 0, .v1 = 0}, colour.value);
    };
    const Quad upright = rect(at.x - bar, at.y - half, at.x + bar, at.y + half);
    const Quad beam = rect(at.x - half, at.y - bar, at.x + half, at.y + bar);
    BlipShape shape{.verts = {}, .count = 12};
    std::ranges::copy(upright, shape.verts.begin());
    std::ranges::copy(beam, shape.verts.begin() + 6);
    return shape;
}

// A garage: a square turned on its corner.
constexpr BlipShape DiamondOf(HudPoint at, float half, Rgba colour)
{
    const auto vertex = [&](float x, float y) {
        return FrameVertex{.x = x,
                           .y = y,
                           .w = 1.0F,
                           .u = 0,
                           .v = 0,
                           .rgba = colour.value,
                           .wx = 0,
                           .wy = 0,
                           .wz = 0,
                           .lit = LitKind::Unlit};
    };
    const FrameVertex top = vertex(at.x, at.y - half);
    const FrameVertex right = vertex(at.x + half, at.y);
    const FrameVertex bottom = vertex(at.x, at.y + half);
    const FrameVertex left = vertex(at.x - half, at.y);
    return {.verts = {top, right, bottom, top, bottom, left}, .count = 6};
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
static_assert(LevelOf(5.0F, 2.0F) == Level::Above && LevelOf(2.0F, 5.0F) == Level::Below &&
              LevelOf(2.5F, 2.0F) == Level::Same);
static_assert(ShapeOf(Level::Same, {.x = 10, .y = 10}, 2, Rgba{1}).count == 6);
static_assert(ShapeOf(Level::Above, {.x = 10, .y = 10}, 2, Rgba{1}).verts[0].y == 8, "points up");
static_assert(ShapeOf(Level::Below, {.x = 10, .y = 10}, 2, Rgba{1}).verts[2].y == 12, "points down");
static_assert(CrossOf({.x = 10, .y = 10}, 3, Rgba{1}).verts[6].x == 7 &&
              CrossOf({.x = 10, .y = 10}, 3, Rgba{1}).verts[0].x == 9);
static_assert(DiamondOf({.x = 10, .y = 10}, 2, Rgba{1}).verts[1].x == 12);
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)
} // namespace PortRadar
