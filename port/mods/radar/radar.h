// The radar slice's facade: an option for a minimap of the level, with the HUD's arrows on it (mods/radar patch).
// Compiled out with GTA2_ENABLE_RADAR=OFF (GTA2_RADAR=0): the patch then leaves its hook out and
// port/android/mods/radar binds nothing. Included by upstream's Hud.cpp (gnu++17).
#pragma once
#include <stdint.h>

class Hud_Arrow_7C_Array;

namespace PortRadar
{
// Kotlin's RadarMode sends these ids.
enum class RadarMode : int32_t
{
    Hidden = 0, // the original HUD
    Shown = 1,
};

// The selected mode (Kotlin sets it through port/android/mods/radar, on the game's thread).
void SetMode(RadarMode mode);

// From Hud::DrawGui, after the HUD's lower part: draws the radar with the arrows the HUD shows.
void Draw(const Hud_Arrow_7C_Array& arrows);
} // namespace PortRadar
