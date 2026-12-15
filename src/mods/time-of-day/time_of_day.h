// The time of day slice (com.gta2.android.mods.timeofday): always dusk, always noon, or a day and night that follow
// the game's tick (day-night/day_night.h does the maths). Compiled out with GTA2_ENABLE_TIME_OF_DAY=OFF: there is no
// cycle, and dusk is the game's own switch.
#pragma once
#include <stdint.h>

namespace PortTimeOfDay
{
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
} // namespace PortTimeOfDay
