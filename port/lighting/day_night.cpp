#include "lighting.hpp"
#include "lighting/day_night.h"
#include "rendering/scene_lights.h"
#include "rng.hpp"

#include <algorithm>
#include <optional>
#include <utility>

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
    const f32 t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The level's ambient as the cycle's night and the dusk's light: taken only inside (kMin, kMax), else Default().
class NightAmbient
{
public:
    static constexpr f32 kMin = 0.05f;
    static constexpr f32 kMax = 0.7f;
    static constexpr std::optional<NightAmbient> Parse(f32 ambient)
    {
        return ambient > kMin && ambient < kMax ? std::optional{NightAmbient{ambient}} : std::nullopt;
    }
    static constexpr NightAmbient Default() { return NightAmbient{0.25f}; }
    constexpr f32 Level() const { return mLevel; }

private:
    explicit constexpr NightAmbient(f32 level) : mLevel(level) {}
    f32 mLevel;
};

struct AmbientState
{
    SceneLights::Rgb rgb;
    f32 lights;
};

f32 DaylightAtTick(u32 tick)
{
    const u32 dayTicks = kDayMinutes * kTicksPerMinute;
    const u32 wrapped = (tick + kStartHour * dayTicks / 24) % dayTicks;
    const f32 hour = 24.0f * static_cast<f32>(wrapped) / static_cast<f32>(dayTicks);
    return SmoothStep(5.0f, 7.0f, hour) - SmoothStep(18.0f, 20.0f, hour);
}

AmbientState AmbientFor(NightAmbient nightAmbient, Clock clock)
{
    const f32 nightAmb = nightAmbient.Level();
    switch (clock.timeOfDay)
    {
    case TimeOfDay::AlwaysDusk:
        return {{nightAmb, nightAmb, nightAmb}, 1.0f};
    case TimeOfDay::AlwaysNoon:
        return {{1.0f, 1.0f, 1.0f}, 0.0f};
    case TimeOfDay::Cycle:
    {
        const f32 day = DaylightAtTick(clock.tick);
        const f32 night = 1.0f - day;
        const f32 warm = 4.0f * day * night;
        const f32 level = nightAmb * night + day;
        return {{level * (1.0f + 0.10f * warm - 0.05f * night), level * (1.0f - 0.01f * warm - 0.02f * night),
                 level * (1.0f - 0.12f * warm + 0.06f * night)},
                night};
    }
    }
    std::unreachable();
}

// Cycling needs the setting and a game to take the tick from.
constexpr TimeOfDay TimeOfDayFor(bool cycleEnabled, bool hasTick, bool duskLighting)
{
    if (cycleEnabled && hasTick)
    {
        return TimeOfDay::Cycle;
    }
    return duskLighting ? TimeOfDay::AlwaysDusk : TimeOfDay::AlwaysNoon;
}

constexpr FrameLighting FrameLightingFor(bool fancyLighting, bool cycleEnabled, bool duskLighting)
{
    if (duskLighting || fancyLighting)
    {
        return FrameLighting::AmbientAndLights;
    }
    return cycleEnabled ? FrameLighting::AmbientOnly : FrameLighting::FullBright;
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
    return FrameLightingFor(sFancyLighting, sDayNightCycle, duskLighting);
}

Clock ReadClock(bool duskLighting)
{
    rng* const pRng = gpRng_67AB34;
    const u32 tick = pRng ? static_cast<u32>(pRng->get_cur_rng_41CFE0()) : 0u;
    return {TimeOfDayFor(sDayNightCycle, pRng != nullptr, duskLighting), tick};
}

float NightAmount(Clock clock)
{
    switch (clock.timeOfDay)
    {
    case TimeOfDay::Cycle:
        return 1.0f - DaylightAtTick(clock.tick);
    case TimeOfDay::AlwaysDusk:
    case TimeOfDay::AlwaysNoon:
        return 0.0f;
    }
    std::unreachable();
}

void SetAmbient(float ambient, bool duskLighting)
{
    const AmbientState s = AmbientFor(NightAmbient::Parse(ambient).value_or(NightAmbient::Default()), ReadClock(duskLighting));
    SceneLights::SetAmbient(s.rgb, s.lights);
}
} // namespace PortLighting
