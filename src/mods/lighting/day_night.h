// The day/night cycle inside the lighting slice: what the time of day is, and how dark it is.
#pragma once
#include <stdint.h>

namespace PortLighting
{
enum class TimeOfDay
{
    Cycle,      // day and night follow the game's tick
    AlwaysDusk, // the game's dim light, with every light showing
    AlwaysNoon, // full daylight
};

// The settings and the game's state the day/night maths needs, read once per call into the slice.
struct Clock
{
    TimeOfDay timeOfDay;
    uint32_t tick; // the game's tick (its RNG counter, one per logic step); 0 before a game has one
};
Clock ReadClock(bool duskLighting);

// 0 in daylight up to 1 at night.
float NightAmount(Clock clock);
} // namespace PortLighting
