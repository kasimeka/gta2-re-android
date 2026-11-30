// The lighting slice's facade: the game's map renderer and lights call it (04-lighting patch) to light each frame. The
// game's sources are gnu++17 and see only the first part.
#pragma once

namespace PortLighting
{
void SetFancyLightingEnabled(bool enabled);
bool IsFancyLightingEnabled();

void SetDayNightCycleEnabled(bool enabled);

// How the map draw lights this frame. Worked out every frame, so any switch takes effect at once.
enum class FrameLighting
{
    FullBright,       // everything draws at full brightness
    AmbientOnly,      // the ambient applies, no lights are gathered
    AmbientAndLights, // the ambient applies, and the game's and the port's lights
};
// duskLighting, here and below: the game's dusk (its LIGHTING option); without it and without the cycle, it is full
// daylight.
FrameLighting LightingForFrame(bool duskLighting);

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
// The port's lights in the tile area [min, max].
void SubmitDynamicLights(int min_x, int min_y, int max_x, int max_y, bool duskLighting);
} // namespace PortLighting

#if __cplusplus > 201703L
#include <jni.h>

namespace PortLighting
{
// Bound whether or not the slice's lighting is compiled in (GTA2_FANCY_LIGHTING).
bool RegisterNatives(JNIEnv* env);
} // namespace PortLighting
#endif
