#include "lighting.hpp"
#include "rng.hpp"

extern "C" void gta2_port_set_ambient_rgb(float r, float g, float b, float lights);

namespace PortLighting
{
namespace
{
bool sFancyLighting = true;
bool sDayNightCycle = true;

constexpr u32 kTicksPerMinute = 60000 / 33;
constexpr u32 kDayMinutes = 12;
constexpr u32 kStartHour = 0;

f32 SmoothStep(f32 from, f32 to, f32 x)
{
    f32 t = (x - from) / (to - from);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

struct AmbientState
{
    f32 r;
    f32 g;
    f32 b;
    f32 lights;
};

f32 DaylightAtTick(u32 tick)
{
    const u32 dayTicks = kDayMinutes * kTicksPerMinute;
    const u32 wrapped = (tick + kStartHour * dayTicks / 24) % dayTicks;
    const f32 hour = 24.0f * static_cast<f32>(wrapped) / static_cast<f32>(dayTicks);
    return SmoothStep(5.0f, 7.0f, hour) - SmoothStep(18.0f, 20.0f, hour);
}

AmbientState ComputeAmbientState(f32 baseAmbient, u32 tick, bool cycleEnabled, bool duskLighting)
{
    const f32 nightAmb = (baseAmbient > 0.05f && baseAmbient < 0.7f) ? baseAmbient : 0.25f;
    if (!cycleEnabled)
    {
        // Always dusk: the game's dim light with every light showing. Always noon: full daylight.
        return duskLighting ? AmbientState{nightAmb, nightAmb, nightAmb, 1.0f} : AmbientState{1.0f, 1.0f, 1.0f, 0.0f};
    }
    const f32 day = DaylightAtTick(tick);
    const f32 night = 1.0f - day;
    const f32 warm = 4.0f * day * night;
    const f32 level = nightAmb * night + day;
    return {
        level * (1.0f + 0.10f * warm - 0.05f * night),
        level * (1.0f - 0.01f * warm - 0.02f * night),
        level * (1.0f - 0.12f * warm + 0.06f * night),
        night
    };
}
} // namespace

void SetFancyLightingEnabled(bool enabled)
{
    sFancyLighting = enabled;
}

bool IsFancyLightingEnabled()
{
    return sFancyLighting;
}

void SetDayNightCycleEnabled(bool enabled)
{
    sDayNightCycle = enabled;
}

FrameLighting LightingForFrame(bool duskLighting)
{
    return {duskLighting || sDayNightCycle || sFancyLighting, duskLighting || sFancyLighting};
}

float NightAmount()
{
    if (!sDayNightCycle || !gpRng_67AB34)
    {
        return 0.0f;
    }
    const u32 tick = static_cast<u32>(gpRng_67AB34->get_cur_rng_41CFE0());
    return 1.0f - DaylightAtTick(tick);
}

void SetAmbient(float ambient, bool duskLighting)
{
    const u32 tick = gpRng_67AB34 ? static_cast<u32>(gpRng_67AB34->get_cur_rng_41CFE0()) : 0u;
    const AmbientState s = ComputeAmbientState(ambient, tick, sDayNightCycle && gpRng_67AB34 != nullptr, duskLighting);
    gta2_port_set_ambient_rgb(s.r, s.g, s.b, s.lights);
}
} // namespace PortLighting
