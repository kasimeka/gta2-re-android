// The day and night: how dark it is at each tick, the level's ambient light through it, and how each frame is lit.
#include "day-night/day_night.h"
#include "rendering/scene_lights.h"
#include "rng.hpp"

#include <algorithm>
#include <atomic>
#include <optional>
#include <types.hpp>
#include <utility>

namespace PortDayNight
{
namespace
{
constexpr u32 kTicksPerMinute = 60000 / 33;
constexpr u32 kDayMinutes = 12;

// Set from the settings, read by the map draw each frame
std::atomic<bool> gCycle{false};
std::atomic<bool> gDynamicLights{false};

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): the day curve and tints, tuned by eye
auto SmoothStep(f32 from, f32 until, f32 x) -> f32
{
    const f32 t = std::clamp((x - from) / (until - from), 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}

// The level's ambient as the cycle's night and the dusk's light: taken only inside (kMin, kMax), else Default().
class NightAmbient
{
  public:
    static constexpr f32 kMin = 0.05F;
    static constexpr f32 kMax = 0.7F;
    static constexpr auto Parse(f32 ambient) -> std::optional<NightAmbient>
    {
        return ambient > kMin && ambient < kMax ? std::optional{NightAmbient{ambient}} : std::nullopt;
    }
    static constexpr auto Default() -> NightAmbient
    {
        return NightAmbient{0.25F};
    }
    [[nodiscard]] constexpr auto Level() const -> f32
    {
        return mLevel;
    }

  private:
    explicit constexpr NightAmbient(f32 level) : mLevel(level)
    {
    }
    f32 mLevel;
};

struct AmbientState
{
    SceneLights::Rgb rgb;
    f32 lights;
};

auto DaylightAtTick(u32 tick) -> f32
{
    const u32 dayTicks = kDayMinutes * kTicksPerMinute;
    const u32 wrapped = tick % dayTicks;
    const f32 hour = 24.0F * static_cast<f32>(wrapped) / static_cast<f32>(dayTicks);
    return SmoothStep(5.0F, 7.0F, hour) - SmoothStep(18.0F, 20.0F, hour);
}

auto AmbientFor(NightAmbient nightAmbient, Clock clock) -> AmbientState
{
    const f32 nightAmb = nightAmbient.Level();
    switch (clock.timeOfDay)
    {
    case TimeOfDay::AlwaysDusk:
        return {.rgb = {.r = nightAmb, .g = nightAmb, .b = nightAmb}, .lights = 1.0F};
    case TimeOfDay::AlwaysNoon:
        return {.rgb = {.r = 1.0F, .g = 1.0F, .b = 1.0F}, .lights = 0.0F};
    case TimeOfDay::Cycle:
    {
        const f32 day = DaylightAtTick(clock.tick);
        const f32 night = 1.0F - day;
        const f32 warm = 4.0F * day * night;
        const f32 level = (nightAmb * night) + day;
        return {.rgb = {.r = level * (1.0F + 0.10F * warm - 0.05F * night),
                        .g = level * (1.0F - 0.01F * warm - 0.02F * night),
                        .b = level * (1.0F - 0.12F * warm + 0.06F * night)},
                .lights = night};
    }
    }
    std::unreachable();
}
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

// Cycling needs the setting and a game to take the tick from.
constexpr auto TimeOfDayFor(bool cycleEnabled, bool hasTick, bool duskLighting) -> TimeOfDay
{
    if (cycleEnabled && hasTick)
    {
        return TimeOfDay::Cycle;
    }
    return duskLighting ? TimeOfDay::AlwaysDusk : TimeOfDay::AlwaysNoon;
}

constexpr auto FrameLightingFor(bool dynamicLights, bool cycleEnabled, bool duskLighting) -> FrameLighting
{
    if (duskLighting || dynamicLights)
    {
        return FrameLighting::AmbientAndLights;
    }
    return cycleEnabled ? FrameLighting::AmbientOnly : FrameLighting::FullBright;
}
} // namespace

void SetCycle(bool enabled)
{
    gCycle.store(enabled, std::memory_order_relaxed);
}

void SetDynamicLights(bool enabled)
{
    gDynamicLights.store(enabled, std::memory_order_relaxed);
}

auto ForFrame(bool duskLighting) -> FrameLighting
{
    return FrameLightingFor(gDynamicLights.load(std::memory_order_relaxed), gCycle.load(std::memory_order_relaxed),
                            duskLighting);
}

auto ReadClock(bool duskLighting) -> Clock
{
    rng* const pRng = gpRng_67AB34;
    const u32 tick = (pRng != nullptr) ? static_cast<u32>(pRng->get_cur_rng_41CFE0()) : 0U;
    return {.timeOfDay = TimeOfDayFor(gCycle.load(std::memory_order_relaxed), pRng != nullptr, duskLighting),
            .tick = tick};
}

auto NightAmount(Clock clock) -> float
{
    switch (clock.timeOfDay)
    {
    case TimeOfDay::Cycle:
        return 1.0F - DaylightAtTick(clock.tick);
    case TimeOfDay::AlwaysDusk:
    case TimeOfDay::AlwaysNoon:
        return 0.0F;
    }
    std::unreachable();
}

void SetAmbient(float ambient, bool duskLighting)
{
    const AmbientState state =
        AmbientFor(NightAmbient::Parse(ambient).value_or(NightAmbient::Default()), ReadClock(duskLighting));
    SceneLights::SetAmbient(state.rgb, state.lights);
}
} // namespace PortDayNight
