// The scene's lights and ambient for the light shader: the game's lights (gbh_AddLight) and the port's own (the
// lighting slice) are added here, and the frame's lights are picked from them at the end of each scene (gbh.cpp).
#pragma once
#include <stdint.h>

#include <optional>
#include <variant>

namespace SceneLights
{
// Light levels, 0..1.
struct Rgb
{
    float r, g, b;
    constexpr bool operator==(const Rgb&) const = default;
};

// An area of the world, in blocks.
struct WorldRect
{
    float minX, minY, maxX, maxY;

    constexpr bool Contains(float x, float y) const
    {
        return x >= minX && x <= maxX && y >= minY && y <= maxY;
    }
    // Whether a circle at (x, y) reaches into the area.
    constexpr bool Reaches(float x, float y, float radius) const
    {
        return !(x + radius < minX || x - radius > maxX || y + radius < minY || y - radius > maxY);
    }
};

// Lights every way around.
struct Point
{
    constexpr bool operator==(const Point&) const = default;
};
// Lights the map ahead of (dx, dy), a unit vector, widening from width at the source.
struct Beam
{
    float dx, dy, width;
    constexpr bool operator==(const Beam&) const = default;
};
using Shape = std::variant<Point, Beam>;

struct Light
{
    float x{}, y{}, z{}, radius{};
    Rgb colour{};
    Shape shape;
    // The height above which it fades out; without one it lights every height.
    std::optional<float> ceiling;
    constexpr bool operator==(const Light&) const = default;
};

// The game's lights pack their level and radius into 8 bits each (SLight); the port's lights keep that precision.
constexpr float kLevelStep = 1.0f / 255.0f;
constexpr uint32_t kMaxLevel = 255;
constexpr uint32_t kMaxRadiusSteps = 255;
constexpr float RadiusFromSteps(uint32_t steps)
{
    return static_cast<float>(steps) * kLevelStep * 8.0f;
}
// An RGB colour's bytes at a level of 0..kMaxLevel.
constexpr Rgb ColourAt(uint32_t rgb, uint32_t level)
{
    const float brightness = static_cast<float>(level) * kLevelStep;
    return {static_cast<float>((rgb >> 16) & 0xFF) * kLevelStep * brightness,
            static_cast<float>((rgb >> 8) & 0xFF) * kLevelStep * brightness,
            static_cast<float>(rgb & 0xFF) * kLevelStep * brightness};
}

// Adds a light to the scene until the next gbh_ResetLights; a full scene refuses it.
void Add(const Light& light);
// The scene's ambient from here on, and how strongly lights show (0..1); ends the HUD pass.
void SetAmbient(Rgb ambient, float lightScale);
} // namespace SceneLights
