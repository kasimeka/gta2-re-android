#include "lighting.hpp"
#include "Car.hpp"
#include "Explosion.hpp"
#include "Object_5C.hpp"
#include "Particle_4C.hpp"
#include "ParticleManager.hpp"
#include "ang16.hpp"
#include "explosion_type.hpp"
#include "sprite.hpp"
#include "lighting/day_night.h"
#include "rendering/rendering.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <span>
#include <utility>
#include <variant>

#include "common/overloaded.h"

namespace PortLighting
{
namespace
{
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

constexpr u32 kHalogen = 0xFFFFDCA0u;
constexpr u32 kRed = 0xFFFF5038u;
constexpr u32 kFire = 0xFFFF9030u;
constexpr u32 kElectric = 0xFF80B0FFu;
constexpr u32 kBlast = 0xFFFFB050u;
// Lamps sit at the car's corners: at the bumpers, about half a car length (in tiles) from its centre, and
// a little in from its sides.
constexpr f32 kBumper = 0.45f;
constexpr f32 kLampSide = 0.15f;
constexpr f32 kLampBeamWidth = 0.06f;
// Beams light the ground up to this far above their lamp, not the walls and roofs over it.
constexpr f32 kBeamCeilingAbove = 0.5f;
// Radii are set in 1/32 tile steps (8 bits, as the game's own lights carry them).
constexpr f32 kRadiusSteps = 32.0f;
constexpr f32 kMaxRadius = static_cast<f32>(SceneLights::kMaxRadiusSteps) / kRadiusSteps;
// Lights are gathered this many tiles past the drawn area, so they reach in from just off screen.
constexpr f32 kCullMargin = 2.0f;

// A light of the given radius, colour and level; none when its level is 0 or below.
std::optional<Light> LightAt(WorldPos at, f32 radius, s32 level, u32 colour, SceneLights::Shape shape,
                             std::optional<f32> ceiling)
{
    if (level <= 0)
    {
        return std::nullopt;
    }
    GTA2_ASSERT(radius >= 0.0f && radius <= kMaxRadius, "light radius %f past kMaxRadius", static_cast<double>(radius));
    return Light{at.x,
                 at.y,
                 at.z,
                 SceneLights::RadiusFromSteps(static_cast<u32>(radius * kRadiusSteps)),
                 SceneLights::ColourAt(colour, std::min(static_cast<u32>(level), SceneLights::kMaxLevel)),
                 shape,
                 ceiling};
}

std::optional<Light> PointLight(WorldPos at, f32 radius, s32 level, u32 colour)
{
    return LightAt(at, radius, level, colour, SceneLights::Point{}, std::nullopt);
}

std::optional<Light> BeamLight(WorldPos at, f32 radius, s32 level, u32 colour, SceneLights::Beam beam)
{
    return LightAt(at, radius, level, colour, beam, at.z + kBeamCeilingAbove);
}

f32 Hash01(u32 seed, u32 i)
{
    u32 h = seed * 0x9E3779B1u ^ i * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return static_cast<f32>(h & 0xFFFFu) / 65535.0f;
}

f32 Noise01(u32 seed, f32 t)
{
    const u32 i = static_cast<u32>(t);
    const f32 f = t - static_cast<f32>(i);
    const f32 a = Hash01(seed, i);
    return a + (Hash01(seed, i + 1) - a) * f * f * (3.0f - 2.0f * f);
}

f32 Flame(u32 seed, u32 step)
{
    const f32 t = static_cast<f32>(step);
    const f32 v =
        0.5f * Noise01(seed, t / 9.0f) + 0.3f * Noise01(seed + 1, t / 4.0f) + 0.2f * Noise01(seed + 2, t / 1.7f);
    return 0.6f + 0.8f * v;
}

// Each lamp is its own beam. Its bit is a sprite overlay ("delta") bit: set means that lamp is drawn lit, and damage
// clears it, so a broken lamp leaves its side dark.
enum class Lamp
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
    {CarDeltaBitsEnum::FrontRightHeadlight_6, kBumper, kLampSide, Lamp::Head},
    {CarDeltaBitsEnum::FrontLeftHeadlight_23, kBumper, -kLampSide, Lamp::Head},
    {CarDeltaBitsEnum::BackRightBrakeLight_5, -kBumper, kLampSide, Lamp::Brake},
    {CarDeltaBitsEnum::BackLeftBrakeLight_22, -kBumper, -kLampSide, Lamp::Brake},
}};

// A lit lamp's beam: headlights grow with the night, brake lights stay as they are.
std::optional<Light> LampLight(WorldPos at, Facing beam, Lamp lamp, f32 night)
{
    const SceneLights::Beam shape{beam.x, beam.y, kLampBeamWidth};
    switch (lamp)
    {
    case Lamp::Head:
        return BeamLight(at, 1.2f + 1.8f * night, static_cast<s32>(80.0f * night), kHalogen, shape);
    case Lamp::Brake:
        return BeamLight(at, 0.45f, 80, kRed, shape);
    }
    std::unreachable();
}

// overlayBits: the car's sprite overlay bits (Car::field_8_damaged_areas).
LightSet<kLampSpots.size()> CarLamps(WorldPos centre, Facing facing, u32 overlayBits, f32 night)
{
    // The car's right, for the lamps at its corners (checked against the lit-lamp overlays).
    const Facing right{facing.y, -facing.x};
    LightSet<kLampSpots.size()> lights{};
    std::ranges::transform(kLampSpots, lights.begin(), [&](const LampSpot& spot) -> std::optional<Light> {
        if (((overlayBits >> spot.overlayBit) & 1u) == 0)
        {
            return std::nullopt;
        }
        const f32 dir = spot.along > 0.0f ? 1.0f : -1.0f;
        const WorldPos at{centre.x + facing.x * spot.along + right.x * spot.side,
                          centre.y + facing.y * spot.along + right.y * spot.side, centre.z};
        return LampLight(at, {facing.x * dir, facing.y * dir}, spot.lamp, night);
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

std::optional<Glow> GlowOf(const Particle_4C& p, const Sprite& sprite)
{
    switch (p.field_38_state)
    {
    case kMuzzleFlashState:
    case kMuzzleFlashOtherState:
        return MuzzleFlash{{Ang16::sine_40F500(sprite.field_0_rotation).ToFloat(),
                            Ang16::cosine_40F520(sprite.field_0_rotation).ToFloat()},
                           p.field_46_sub_state};
    case kFlameStreamState:
        return FlameStream{};
    case kElectricArcState:
        if (p.field_2E_initial_counter == 0)
        {
            return std::nullopt;
        }
        return ElectricArc{p.field_2C_counter, p.field_2E_initial_counter};
    default:
        return std::nullopt;
    }
}

LightSet<2> ParticleLights(WorldPos at, u32 seed, const Glow& glow, u32 step)
{
    return std::visit(
        Overloaded{
            [&](const MuzzleFlash& m) -> LightSet<2> {
                const s32 level = 220 - 45 * m.step;
                return {BeamLight(at, 2.6f, level, kFire, {m.facing.x, m.facing.y, 0.25f}),
                        PointLight(at, 0.9f, level / 2, kFire)};
            },
            [&](FlameStream) -> LightSet<2> {
                return {PointLight(at, 1.2f, static_cast<s32>(40 * Flame(seed, step)), kFire), std::nullopt};
            },
            [&](const ElectricArc& e) -> LightSet<2> {
                return {PointLight(at, 1.2f, static_cast<s32>(30 * Flame(seed, step) * e.counter / e.initialCounter),
                                   kElectric),
                        std::nullopt};
            },
        },
        glow);
}

// explosionType: Explosion::field_10_type; timer: its field_1A_timer.
std::optional<Light> ExplosionLight(WorldPos at, s32 explosionType, u16 timer, u32 seed, u32 step)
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
        const u32 g = static_cast<u32>(0x80 + 0x38 * (Flame(seed + 4, step) - 0.6f));
        return PointLight(at, 2.3f + 0.3f * k, static_cast<s32>(160 * k), 0xFFFF0000u | (g << 8) | 0x28u);
    }
    case explosion_type::small_18:
    case explosion_type::item_19:
    case explosion_type::large_20:
    case explosion_type::building_45_22:
    case explosion_type::building_225_23:
    case explosion_type::building_135_24:
    case explosion_type::building_315_25:
        return timer > 70 ? PointLight(at, 3.5f, 220, kBlast) : std::nullopt;
    default:
        return std::nullopt;
    }
}

WorldPos PositionOf(const Sprite& sprite)
{
    return {sprite.field_14_xy.x.ToFloat(), sprite.field_14_xy.y.ToFloat(), sprite.field_1C_zpos.ToFloat()};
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

void SubmitDynamicLights(int min_x, int min_y, int max_x, int max_y, bool duskLighting)
{
    if (!IsFancyLightingEnabled())
    {
        return;
    }

    const Clock clock = ReadClock(duskLighting);
    const f32 night = NightAmount(clock);
    const WorldRect area{static_cast<f32>(min_x) - kCullMargin, static_cast<f32>(min_y) - kCullMargin,
                         static_cast<f32>(max_x) + kCullMargin, static_cast<f32>(max_y) + kCullMargin};

    if (gCar_BC_Pool_67792C)
    {
        for (Car* pCar = gCar_BC_Pool_67792C->GetFirstCar_420E50(); pCar; pCar = pCar->mpNext)
        {
            const Sprite* pSprite = pCar->field_50_car_sprite;
            if (!pSprite)
            {
                continue;
            }
            const WorldPos at = PositionOf(*pSprite);
            if (!area.Contains(at.x, at.y))
            {
                continue;
            }
            const Facing facing{Ang16::sine_40F500(pSprite->field_0_rotation).ToFloat(),
                                Ang16::cosine_40F520(pSprite->field_0_rotation).ToFloat()};
            AddLights(CarLamps(at, facing, pCar->field_8_damaged_areas.GetRaw_4A5190(), night));
        }
    }

    if (gParticle_4C_Pool_6FD5E4)
    {
        for (Particle_4C* p = gParticle_4C_Pool_6FD5E4->GetFirstUsed_4B8FD0(); p; p = p->mpNext)
        {
            const Sprite* pSprite = p->field_30_pOwnSprite;
            if (!pSprite)
            {
                continue;
            }
            const WorldPos at = PositionOf(*pSprite);
            if (!area.Contains(at.x, at.y))
            {
                continue;
            }
            if (const std::optional<Glow> glow = GlowOf(*p, *pSprite))
            {
                AddLights(ParticleLights(at, static_cast<u32>(p->field_0_id) * 8u, *glow, clock.tick));
            }
        }
    }

    if (gExplosionPool_7A8_6FD5F0)
    {
        const auto& pool = *gExplosionPool_7A8_6FD5F0;
        for (u32 i = 0; i < std::size(pool.field_780_bUsed); ++i)
        {
            if (!pool.field_780_bUsed[i])
            {
                continue;
            }
            const Explosion& ex = pool.field_0_explosions[i];
            if (!ex.field_14_pObj2C || !ex.field_14_pObj2C->field_4_sprite)
            {
                continue;
            }
            const WorldPos at = PositionOf(*ex.field_14_pObj2C->field_4_sprite);
            if (!area.Contains(at.x, at.y))
            {
                continue;
            }
            if (const std::optional<Light> light =
                    ExplosionLight(at, ex.field_10_type, ex.field_1A_timer, i * 8u, clock.tick))
            {
                SceneLights::Add(*light);
            }
        }
    }
}
} // namespace PortLighting
