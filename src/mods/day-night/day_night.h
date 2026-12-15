// The day and night every lighting mod shares (built whenever the mods are): how each frame is lit, how dark it is at
// each tick, and the level's ambient light through it. The map draw asks it how to light each frame (day-night patch);
// the time of day slice tells it whether the cycle runs, the lighting slice whether its dynamic lights are on, and the
// lighting slice asks it how dark it is. It depends on neither.
#pragma once
#include <stdint.h>
#include <utility>

namespace PortDayNight
{
// How the map draw lights this frame. Worked out every frame, so any switch takes effect at once.
enum class FrameLighting
{
    FullBright,       // everything draws at full brightness
    AmbientOnly,      // the ambient applies, no lights are gathered
    AmbientAndLights, // the ambient applies, and the game's and the port's lights
};
// duskLighting, here and below: the game's dusk (its LIGHTING option); without it and without the cycle, it is full
// daylight.
FrameLighting ForFrame(bool duskLighting);

constexpr bool AppliesAmbient(FrameLighting lighting)
{
    switch (lighting)
    {
    case FrameLighting::FullBright:
        return false;
    case FrameLighting::AmbientOnly:
    case FrameLighting::AmbientAndLights:
        return true;
    }
    std::unreachable();
}

constexpr bool CollectsLights(FrameLighting lighting)
{
    switch (lighting)
    {
    case FrameLighting::FullBright:
    case FrameLighting::AmbientOnly:
        return false;
    case FrameLighting::AmbientAndLights:
        return true;
    }
    std::unreachable();
}

// The time of day slice: day and night follow the game's tick. Off (and so when that slice is compiled out), it is the
// game's dusk or full daylight.
void SetCycle(bool enabled);
// The lighting slice: its dynamic lights are on, which gathers lights in daylight too.
void SetDynamicLights(bool enabled);

// ambient: the level's own ambient light (MapRenderer's).
void SetAmbient(float ambient, bool duskLighting);

enum class TimeOfDay
{
    Cycle,      // day and night follow the game's tick
    AlwaysDusk, // the game's dim light, with every light showing
    AlwaysNoon, // full daylight
};

// What the day/night maths needs, read once per call.
struct Clock
{
    TimeOfDay timeOfDay;
    uint32_t tick; // the game's tick (its RNG counter, one per logic step); 0 before a game has one
};
Clock ReadClock(bool duskLighting);

// 0 in daylight up to 1 at night.
float NightAmount(Clock clock);
} // namespace PortDayNight
