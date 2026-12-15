// The lighting slice's facade: the game's lights call it (lighting patch) to add the port's dynamic lights; whether
// they are on, it tells the shared day and night (day-night/day_night.h), which the map draw asks.
#pragma once

namespace PortLighting
{
void SetFancyLightingEnabled(bool enabled);

// The port's lights in the tile area [min, max]. duskLighting: the game's dusk (its LIGHTING option).
void SubmitDynamicLights(int min_x, int min_y, int max_x, int max_y, bool duskLighting);
} // namespace PortLighting
