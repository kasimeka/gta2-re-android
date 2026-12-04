// The lighting slice's facade: the game's lights call it (lighting patch) to add the port's dynamic lights, and the map
// draw asks whether they are on (time-of-day patch). The game's sources are gnu++17.
#pragma once

namespace PortLighting
{
void SetFancyLightingEnabled(bool enabled);
// Always false when the slice is compiled out (lighting_off.cpp).
bool IsFancyLightingEnabled();

// The port's lights in the tile area [min, max]. duskLighting: the game's dusk (its LIGHTING option).
void SubmitDynamicLights(int min_x, int min_y, int max_x, int max_y, bool duskLighting);
} // namespace PortLighting
