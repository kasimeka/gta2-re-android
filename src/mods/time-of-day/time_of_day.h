// The time of day slice (com.gta2.android.mods.timeofday): always dusk, always noon, or a day and night that follow
// the game's tick. The game's map draw asks it how to light each frame (time-of-day patch) and the lighting slice how
// dark it is. Compiled out with GTA2_ENABLE_TIME_OF_DAY=OFF: there is no cycle, and dusk is the game's own switch.
// The game's sources are gnu++17 and see the first part.
#pragma once
#include <stdint.h>

namespace PortTimeOfDay
{
// How the map draw lights this frame. Worked out every frame, so any switch takes effect at once.
enum class FrameLighting
{
    FullBright,       // everything draws at full brightness
    AmbientOnly,      // the ambient applies, no lights are gathered
    AmbientAndLights, // the ambient applies, and the game's and the port's lights
};
// duskLighting, here and below: the game's dusk (its LIGHTING option); without it and without the cycle, it is full
// daylight. fancyLighting: the lighting slice's dynamic lights are on, which gathers lights in daylight too.
FrameLighting LightingForFrame(bool duskLighting, bool fancyLighting);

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
    __builtin_unreachable();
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
    __builtin_unreachable();
}

// ambient: the level's own ambient light (MapRenderer's).
void SetAmbient(float ambient, bool duskLighting);

enum class TimeOfDay
{
    Cycle,      // day and night follow the game's tick
    AlwaysDusk, // the game's dim light, with every light showing
    AlwaysNoon, // full daylight
};

// What the day/night maths needs, read once per call into the slice.
struct Clock
{
    TimeOfDay timeOfDay;
    uint32_t tick; // the game's tick (its RNG counter, one per logic step); 0 before a game has one
};
Clock ReadClock(bool duskLighting);

// 0 in daylight up to 1 at night.
float NightAmount(Clock clock);

// The setting, as the app sends it (TimeOfDay.id).
enum class Setting : uint8_t
{
    Cycle = 0,
    Dusk = 1,
    Noon = 2,
};

// Stores the game's dusk switch where the game reads it and applies it to a running game, and runs the cycle or not.
// Game thread.
void Set(Setting setting);

// Whether the cycle runs: the setting's, or never when the slice is compiled out.
bool CycleOn();
} // namespace PortTimeOfDay
