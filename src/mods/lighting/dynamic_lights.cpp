#include "lighting.hpp"
#include "Car.hpp"
#include "Explosion.hpp"
#include "Object_5C.hpp"
#include "Particle_4C.hpp"
#include "ParticleManager.hpp"
#include "ang16.hpp"
#include "explosion_type.hpp"
#include "rendering/scene_lights.h"
#include "sprite.hpp"
#include "time-of-day/time_of_day.h"

#include <algorithm>
#include <cstdint>
#include <array>
#include <cstddef>
#include <enums.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <types.hpp>
#include <utility>
#include <variant>

#include "common/overloaded.h"

namespace PortLighting
{
namespace
{
bool sFancyLighting = true;

using SceneLights::Light;
using SceneLights::WorldRect;

// A light source's lights, each there or not.
template <size_t N>
using LightSet = std::array<std::optional<Light>, N>;

struct WorldPos
{
    f32 x, y, z;
};

// Which way a sprite faces, a unit vector.
struct Facing
{
    f32 x, y;
};

constexpr u32 kHalogen = 0xFFFFDCA0U;
constexpr u32 kRed = 0xFFFF5038U;
constexpr u32 kFire = 0xFFFF9030U;
constexpr u32 kElectric = 0xFF80B0FFU;
constexpr u32 kBlast = 0xFFFFB050U;
// Lamps sit at the car's corners: at the bumpers, about half a car length (in tiles) from its centre, and
// a little in from its sides.
constexpr f32 kBumper = 0.45F;
constexpr f32 kLampSide = 0.15F;
constexpr f32 kLampBeamWidth = 0.06F;
// Beams light the ground up to this far above their lamp, not the walls and roofs over it.
constexpr f32 kBeamCeilingAbove = 0.5F;
// Radii are set in 1/32 tile steps (8 bits, as the game's own lights carry them).
constexpr f32 kRadiusSteps = 32.0F;
constexpr f32 kMaxRadius = static_cast<f32>(SceneLights::kMaxRadiusSteps) / kRadiusSteps;
// Lights are gathered this many tiles past the drawn area, so they reach in from just off screen.
constexpr f32 kCullMargin = 2.0F;

// A light of the given radius, colour and level; none when its level is 0 or below.
auto LightAt(WorldPos pos, f32 radius, s32 level, u32 colour, SceneLights::Shape shape, std::optional<f32> ceiling)
    -> std::optional<Light>
{
    if (level <= 0)
    {
        return std::nullopt;
    }
    GTA2_ASSERT(radius >= 0.0F && radius <= kMaxRadius, "light radius %f past kMaxRadius", static_cast<double>(radius));
    return Light{.x = pos.x,
                 .y = pos.y,
                 .z = pos.z,
                 .radius = SceneLights::RadiusFromSteps(static_cast<u32>(radius * kRadiusSteps)),
                 .colour = SceneLights::ColourAt(colour, std::min(static_cast<u32>(level), SceneLights::kMaxLevel)),
                 .shape = shape,
                 .ceiling = ceiling};
}

auto PointLight(WorldPos pos, f32 radius, s32 level, u32 colour) -> std::optional<Light>
{
    return LightAt(pos, radius, level, colour, SceneLights::Point{}, std::nullopt);
}

auto BeamLight(WorldPos pos, f32 radius, s32 level, u32 colour, SceneLights::Beam beam) -> std::optional<Light>
{
    return LightAt(pos, radius, level, colour, beam, pos.z + kBeamCeilingAbove);
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers,bugprone-easily-swappable-parameters):
// light tuning: hash constants, radii in blocks, 0-255 levels and colours, tuned by eye; seeds and steps are named at
// each call
auto Hash01(u32 seed, u32 i) -> f32
{
    u32 h = (seed * 0x9E3779B1U) ^ (i * 0x85EBCA77U);
    h ^= h >> 15;
    h *= 0x2C1B3C6DU;
    h ^= h >> 12;
    return static_cast<f32>(h & 0xFFFFU) / 65535.0F;
}

auto Noise01(u32 seed, f32 t) -> f32
{
    const u32 i = static_cast<u32>(t);
    const f32 frac = t - static_cast<f32>(i);
    const f32 a = Hash01(seed, i);
    return a + ((Hash01(seed, i + 1) - a) * frac * frac * (3.0F - 2.0F * frac));
}

auto Flame(u32 seed, u32 step) -> f32
{
    const f32 t = static_cast<f32>(step);
    const f32 v =
        (0.5F * Noise01(seed, t / 9.0F)) + (0.3F * Noise01(seed + 1, t / 4.0F)) + (0.2F * Noise01(seed + 2, t / 1.7F));
    return 0.6F + (0.8F * v);
}

// Each lamp is its own beam. Its bit is a sprite overlay ("delta") bit: set means that lamp is drawn lit, and damage
// clears it, so a broken lamp leaves its side dark.
enum class Lamp : uint8_t
{
    Head,
    Brake,
};
struct LampSpot
{
    u32 overlayBit;
    f32 along, side;
    Lamp lamp;
};
constexpr std::array<LampSpot, 4> kLampSpots{{
    {.overlayBit = CarDeltaBitsEnum::FrontRightHeadlight_6, .along = kBumper, .side = kLampSide, .lamp = Lamp::Head},
    {.overlayBit = CarDeltaBitsEnum::FrontLeftHeadlight_23, .along = kBumper, .side = -kLampSide, .lamp = Lamp::Head},
    {.overlayBit = CarDeltaBitsEnum::BackRightBrakeLight_5, .along = -kBumper, .side = kLampSide, .lamp = Lamp::Brake},
    {.overlayBit = CarDeltaBitsEnum::BackLeftBrakeLight_22, .along = -kBumper, .side = -kLampSide, .lamp = Lamp::Brake},
}};

// A lit lamp's beam: headlights grow with the night, brake lights stay as they are.
auto LampLight(WorldPos pos, Facing beam, Lamp lamp, f32 night) -> std::optional<Light>
{
    const SceneLights::Beam shape{.dx = beam.x, .dy = beam.y, .width = kLampBeamWidth};
    switch (lamp)
    {
    case Lamp::Head:
        return BeamLight(pos, 1.2F + (1.8F * night), static_cast<s32>(80.0F * night), kHalogen, shape);
    case Lamp::Brake:
        return BeamLight(pos, 0.45F, 80, kRed, shape);
    }
    std::unreachable();
}

// overlayBits: the car's sprite overlay bits (Car::field_8_damaged_areas).
auto CarLamps(WorldPos centre, Facing facing, u32 overlayBits, f32 night) -> LightSet<kLampSpots.size()>
{
    // The car's right, for the lamps at its corners (checked against the lit-lamp overlays).
    const Facing right{.x = facing.y, .y = -facing.x};
    LightSet<kLampSpots.size()> lights{};
    std::ranges::transform(kLampSpots, lights.begin(), [&](const LampSpot& spot) -> std::optional<Light> {
        if (((overlayBits >> spot.overlayBit) & 1U) == 0)
        {
            return std::nullopt;
        }
        const f32 dir = spot.along > 0.0F ? 1.0F : -1.0F;
        const WorldPos pos{.x = centre.x + (facing.x * spot.along) + (right.x * spot.side),
                           .y = centre.y + (facing.y * spot.along) + (right.y * spot.side),
                           .z = centre.z};
        return LampLight(pos, {.x = facing.x * dir, .y = facing.y * dir}, spot.lamp, night);
    });
    return lights;
}

// Particles that glow, from their Particle_4C::field_38_state. After reG2's lights.cpp.
// ParticleManager::GunMuzzelFlash_53E970: the sub-state counts its few steps.
constexpr s32 kMuzzleFlashState = 40;
constexpr s32 kMuzzleFlashOtherState = 41;
// ParticleManager::EmitFlameStreamSegment_53F4C0.
constexpr s32 kFlameStreamState = 31;
// ParticleManager::EmitElectricArcParticle: fades as its counter runs down.
constexpr s32 kElectricArcState = 37;

// A short wide beam the way the gun points.
struct MuzzleFlash
{
    Facing facing;
    u8 step;
};
struct FlameStream
{
};
struct ElectricArc
{
    u16 counter, initialCounter; // initialCounter > 0
};
using Glow = std::variant<MuzzleFlash, FlameStream, ElectricArc>;

auto GlowOf(const Particle_4C& particle, const Sprite& sprite) -> std::optional<Glow>
{
    switch (particle.field_38_state)
    {
    case kMuzzleFlashState:
    case kMuzzleFlashOtherState:
        return MuzzleFlash{.facing = {.x = Ang16::sine_40F500(sprite.field_0_rotation).ToFloat(),
                                      .y = Ang16::cosine_40F520(sprite.field_0_rotation).ToFloat()},
                           .step = particle.field_46_sub_state};
    case kFlameStreamState:
        return FlameStream{};
    case kElectricArcState:
        if (particle.field_2E_initial_counter == 0)
        {
            return std::nullopt;
        }
        return ElectricArc{.counter = particle.field_2C_counter, .initialCounter = particle.field_2E_initial_counter};
    default:
        return std::nullopt;
    }
}

auto ParticleLights(WorldPos pos, u32 seed, const Glow& glow, u32 step) -> LightSet<2>
{
    return std::visit(
        Overloaded{
            [&](const MuzzleFlash& flash) -> LightSet<2> {
                const s32 level = 220 - (45 * flash.step);
                return {
                    BeamLight(pos, 2.6F, level, kFire, {.dx = flash.facing.x, .dy = flash.facing.y, .width = 0.25F}),
                    PointLight(pos, 0.9F, level / 2, kFire)};
            },
            [&](FlameStream) -> LightSet<2> {
                return {PointLight(pos, 1.2F, static_cast<s32>(40 * Flame(seed, step)), kFire), std::nullopt};
            },
            [&](const ElectricArc& arc) -> LightSet<2> {
                return {PointLight(pos, 1.2F,
                                   static_cast<s32>(30 * Flame(seed, step) * static_cast<f32>(arc.counter) /
                                                    static_cast<f32>(arc.initialCounter)),
                                   kElectric),
                        std::nullopt};
            },
        },
        glow);
}

// explosionType: Explosion::field_10_type; timer: its field_1A_timer.
auto ExplosionLight(WorldPos pos, s32 explosionType, u16 timer, u32 seed, u32 step) -> std::optional<Light>
{
    switch (explosionType)
    {
    case explosion_type::fire_3:
    case explosion_type::car_fire_4:
    case explosion_type::car_fire_level1_12:
    case explosion_type::car_fire_level2_13:
    case explosion_type::car_fire_level3_14:
    {
        const f32 k = Flame(seed, step);
        const u32 g = static_cast<u32>(0x80 + (0x38 * (Flame(seed + 4, step) - 0.6F)));
        return PointLight(pos, 2.3F + (0.3F * k), static_cast<s32>(160 * k), 0xFFFF0000U | (g << 8) | 0x28U);
    }
    case explosion_type::small_18:
    case explosion_type::item_19:
    case explosion_type::large_20:
    case explosion_type::building_45_22:
    case explosion_type::building_225_23:
    case explosion_type::building_135_24:
    case explosion_type::building_315_25:
        return timer > 70 ? PointLight(pos, 3.5F, 220, kBlast) : std::nullopt;
    default:
        return std::nullopt;
    }
}
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers,bugprone-easily-swappable-parameters)

// Particles' and explosions' noise seeds lie this far apart, past the offsets Flame and its callers add.
constexpr u32 kParticleSeedStride = 8;
constexpr u32 kExplosionSeedStride = 8;

auto PositionOf(const Sprite& sprite) -> WorldPos
{
    return {
        .x = sprite.field_14_xy.x.ToFloat(), .y = sprite.field_14_xy.y.ToFloat(), .z = sprite.field_1C_zpos.ToFloat()};
}

void AddLights(std::span<const std::optional<Light>> lights)
{
    for (const std::optional<Light>& light : lights)
    {
        if (light)
        {
            SceneLights::Add(*light);
        }
    }
}
} // namespace

void SetFancyLightingEnabled(bool enabled)
{
    sFancyLighting = enabled;
}

auto IsFancyLightingEnabled() -> bool
{
    return sFancyLighting;
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity): one short guarded pass per game pool
void SubmitDynamicLights(int min_x, int min_y, int max_x, int max_y, bool duskLighting)
{
    if (!IsFancyLightingEnabled())
    {
        return;
    }

    const PortTimeOfDay::Clock clock = PortTimeOfDay::ReadClock(duskLighting);
    const f32 night = PortTimeOfDay::NightAmount(clock);
    const WorldRect area{.minX = static_cast<f32>(min_x) - kCullMargin,
                         .minY = static_cast<f32>(min_y) - kCullMargin,
                         .maxX = static_cast<f32>(max_x) + kCullMargin,
                         .maxY = static_cast<f32>(max_y) + kCullMargin};

    if (gCar_BC_Pool_67792C != nullptr)
    {
        for (Car* pCar = gCar_BC_Pool_67792C->GetFirstCar_420E50(); pCar != nullptr; pCar = pCar->mpNext)
        {
            const Sprite* pSprite = pCar->field_50_car_sprite;
            if (pSprite == nullptr)
            {
                continue;
            }
            const WorldPos pos = PositionOf(*pSprite);
            if (!area.Contains(pos.x, pos.y))
            {
                continue;
            }
            const Facing facing{.x = Ang16::sine_40F500(pSprite->field_0_rotation).ToFloat(),
                                .y = Ang16::cosine_40F520(pSprite->field_0_rotation).ToFloat()};
            AddLights(CarLamps(pos, facing, pCar->field_8_damaged_areas.GetRaw_4A5190(), night));
        }
    }

    if (gParticle_4C_Pool_6FD5E4 != nullptr)
    {
        for (const Particle_4C* particle = gParticle_4C_Pool_6FD5E4->GetFirstUsed_4B8FD0(); particle != nullptr;
             particle = particle->mpNext)
        {
            const Sprite* pSprite = particle->field_30_pOwnSprite;
            if (pSprite == nullptr)
            {
                continue;
            }
            const WorldPos pos = PositionOf(*pSprite);
            if (!area.Contains(pos.x, pos.y))
            {
                continue;
            }
            if (const std::optional<Glow> glow = GlowOf(*particle, *pSprite))
            {
                AddLights(ParticleLights(pos, static_cast<u32>(particle->field_0_id) * kParticleSeedStride, *glow,
                                         clock.tick));
            }
        }
    }

    if (gExplosionPool_7A8_6FD5F0 != nullptr)
    {
        const auto& pool = *gExplosionPool_7A8_6FD5F0;
        for (u32 i = 0; i < std::size(pool.field_780_bUsed); ++i)
        {
            if (!pool.field_780_bUsed[i])
            {
                continue;
            }
            const Explosion& explosion = pool.field_0_explosions[i];
            if ((explosion.field_14_pObj2C == nullptr) || (explosion.field_14_pObj2C->field_4_sprite == nullptr))
            {
                continue;
            }
            const WorldPos pos = PositionOf(*explosion.field_14_pObj2C->field_4_sprite);
            if (!area.Contains(pos.x, pos.y))
            {
                continue;
            }
            if (const std::optional<Light> light = ExplosionLight(
                    pos, explosion.field_10_type, explosion.field_1A_timer, i * kExplosionSeedStride, clock.tick))
            {
                SceneLights::Add(*light);
            }
        }
    }
}
} // namespace PortLighting
