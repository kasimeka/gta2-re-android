#pragma once

namespace PortLighting
{
void SetFancyLightingEnabled(bool enabled);
bool IsFancyLightingEnabled();

void SetDayNightCycleEnabled(bool enabled);
bool IsDayNightCycleEnabled();

void SetAmbient(float ambient);
float NightAmount();
void SubmitDynamicLights(int min_x, int min_y, int max_x, int max_y);
} // namespace PortLighting
