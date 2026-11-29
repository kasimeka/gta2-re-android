#pragma once

namespace PortLighting
{
void SetFancyLightingEnabled(bool enabled);
bool IsFancyLightingEnabled();

void SetDayNightCycleEnabled(bool enabled);

// How the map draw lights this frame. Worked out every frame, so any switch takes effect at once.
struct FrameLighting
{
    bool lit;           // ambient and lights apply; otherwise everything draws at full brightness
    bool collectLights; // gather the game's and the port's lights
};
FrameLighting LightingForFrame(bool duskLighting);

void SetAmbient(float ambient);
float NightAmount();
void SubmitDynamicLights(int min_x, int min_y, int max_x, int max_y);

// Keeps the renderer's solid-cell volume in step with the map (light_occlusion.cpp), or drops it.
void UpdateOcclusion();
void ClearOcclusion();
} // namespace PortLighting
