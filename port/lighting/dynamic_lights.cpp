#include "lighting.hpp"
#include "Car.hpp"
#include "Explosion.hpp"
#include "Object_5C.hpp"
#include "Particle_4C.hpp"
#include "ParticleManager.hpp"
#include "ang16.hpp"
#include "explosion_type.hpp"
#include "gbh_graphics.hpp"
#include "rng.hpp"
#include "sprite.hpp"
#include "3rdParty/GTA2Hax/d3ddll/d3ddll.hpp"

extern "C" void gta2_port_lamp_light(float dx, float dy, float width);

namespace PortLighting
{
namespace
{
constexpr u32 kHalogen = 0xFFFFDCA0u;
constexpr u32 kRed = 0xFFFF5038u;
constexpr u32 kFire = 0xFFFF9030u;
constexpr u32 kElectric = 0xFF80B0FFu;
// Lamps sit at the car's corners: at the bumpers, about half a car length (in tiles) from its centre, and
// a little in from its sides.
constexpr f32 kBumper = 0.45f;
constexpr f32 kLampSide = 0.15f;
// SLight packs the radius into 8 bits (bits 8-15) in 1/32 tile steps (gbh_AddLight unpacks it).
constexpr f32 kRadiusSteps = 32.0f;
constexpr f32 kMaxRadius = 255.0f / kRadiusSteps;

void AddLight(f32 x, f32 y, f32 z, f32 radius, s32 intensity, u32 colour, f32 dx = 0.0f, f32 dy = 0.0f, f32 width = 0.0f)
{
    if (intensity <= 0)
    {
        return;
    }
    GTA2_ASSERT(radius >= 0.0f && radius <= kMaxRadius, "light radius %f past kMaxRadius", static_cast<double>(radius));
    SLight light;
    light.field_0 = 0x10000u | (static_cast<u32>(radius * kRadiusSteps) << 8) | static_cast<u32>(intensity > 255 ? 255 : intensity);
    light.field_4_x = x;
    light.field_8_y = y;
    light.field_C_z = z;
    light.field_10_colour = colour;
    pgbh_AddLight(&light);
    if (width > 0.0f)
    {
        gta2_port_lamp_light(dx, dy, width);
    }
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
    const f32 v = 0.5f * Noise01(seed, step / 9.0f) + 0.3f * Noise01(seed + 1, step / 4.0f) + 0.2f * Noise01(seed + 2, step / 1.7f);
    return 0.6f + 0.8f * v;
}
} // namespace

void SubmitDynamicLights(int min_x, int min_y, int max_x, int max_y)
{
    if (!IsFancyLightingEnabled())
    {
        return;
    }

    const f32 night = NightAmount();
    const u32 step = gpRng_67AB34 ? static_cast<u32>(gpRng_67AB34->get_cur_rng_41CFE0()) : 0u;

    const f32 fMinX = static_cast<f32>(min_x) - 2.0f;
    const f32 fMinY = static_cast<f32>(min_y) - 2.0f;
    const f32 fMaxX = static_cast<f32>(max_x) + 2.0f;
    const f32 fMaxY = static_cast<f32>(max_y) + 2.0f;

    if (gCar_BC_Pool_67792C)
    {
        for (Car* pCar = gCar_BC_Pool_67792C->GetFirstCar_420E50(); pCar; pCar = pCar->mpNext)
        {
            Sprite* pSprite = pCar->field_50_car_sprite;
            if (!pSprite)
            {
                continue;
            }
            const f32 cx = pSprite->field_14_xy.x.ToFloat();
            const f32 cy = pSprite->field_14_xy.y.ToFloat();
            if (cx < fMinX || cx > fMaxX || cy < fMinY || cy > fMaxY)
            {
                continue;
            }
            const f32 fx = Ang16::sine_40F500(pSprite->field_0_rotation).ToFloat();
            const f32 fy = Ang16::cosine_40F520(pSprite->field_0_rotation).ToFloat();
            const f32 z = pSprite->field_1C_zpos.ToFloat();
            // The car's right, for the lamps at its corners (checked against the lit-lamp overlays).
            const f32 rx = fy;
            const f32 ry = -fx;
            BitSet32& bits = pCar->field_8_damaged_areas;
            // Each lamp is its own beam. These are sprite overlay ("delta") bits: set means that lamp is drawn
            // lit, and damage clears it, so a broken lamp leaves its side dark.
            const auto lamp = [&](s32 bit, f32 along, f32 side, f32 radius, s32 intensity, u32 colour) {
                if (bits.mask_bit(bit))
                {
                    const f32 dir = along > 0.0f ? 1.0f : -1.0f;
                    AddLight(cx + fx * along + rx * side, cy + fy * along + ry * side, z, radius, intensity, colour, fx * dir, fy * dir, 0.06f);
                }
            };
            if (night > 0.0f)
            {
                const f32 radius = 1.2f + 1.8f * night;
                const s32 intensity = static_cast<s32>(80.0f * night);
                lamp(CarDeltaBitsEnum::FrontRightHeadlight_6, kBumper, kLampSide, radius, intensity, kHalogen);
                lamp(CarDeltaBitsEnum::FrontLeftHeadlight_23, kBumper, -kLampSide, radius, intensity, kHalogen);
            }
            lamp(CarDeltaBitsEnum::BackRightBrakeLight_5, -kBumper, kLampSide, 0.45f, 80, kRed);
            lamp(CarDeltaBitsEnum::BackLeftBrakeLight_22, -kBumper, -kLampSide, 0.45f, 80, kRed);
        }
    }

    // Muzzle flashes (ParticleManager::GunMuzzelFlash_53E970: states 40 and 41, sub-state counting their few
    // steps) throw a short wide beam the way the gun points; flamethrower segments (EmitFlameStreamSegment_53F4C0:
    // state 31) and electro arcs (EmitElectricArcParticle: state 37) glow where they are. After reG2's lights.cpp.
    if (gParticle_4C_Pool_6FD5E4)
    {
        for (Particle_4C* p = gParticle_4C_Pool_6FD5E4->GetFirstUsed_4B8FD0(); p; p = p->mpNext)
        {
            const Sprite* pSprite = p->field_30_pOwnSprite;
            if (!pSprite)
            {
                continue;
            }
            const f32 x = pSprite->field_14_xy.x.ToFloat();
            const f32 y = pSprite->field_14_xy.y.ToFloat();
            if (x < fMinX || x > fMaxX || y < fMinY || y > fMaxY)
            {
                continue;
            }
            const f32 z = pSprite->field_1C_zpos.ToFloat();
            const u32 seed = static_cast<u32>(p->field_0_id) * 8u;
            if (p->field_38_state == 40 || p->field_38_state == 41)
            {
                const f32 dx = Ang16::sine_40F500(pSprite->field_0_rotation).ToFloat();
                const f32 dy = Ang16::cosine_40F520(pSprite->field_0_rotation).ToFloat();
                const s32 intensity = 220 - 45 * p->field_46_sub_state;
                AddLight(x, y, z, 2.6f, intensity, kFire, dx, dy, 0.25f);
                AddLight(x, y, z, 0.9f, intensity / 2, kFire);
            }
            else if (p->field_38_state == 31)
            {
                AddLight(x, y, z, 1.2f, static_cast<s32>(40 * Flame(seed, step)), kFire);
            }
            else if (p->field_38_state == 37 && p->field_2E_initial_counter)
            {
                AddLight(x, y, z, 1.2f, static_cast<s32>(30 * Flame(seed, step) * p->field_2C_counter / p->field_2E_initial_counter), kElectric);
            }
        }
    }

    if (gExplosionPool_7A8_6FD5F0)
    {
        for (s32 i = 0; i < 40; ++i)
        {
            if (!gExplosionPool_7A8_6FD5F0->field_780_bUsed[i])
            {
                continue;
            }
            const Explosion& ex = gExplosionPool_7A8_6FD5F0->field_0_explosions[i];
            if (!ex.field_14_pObj2C || !ex.field_14_pObj2C->field_4_sprite)
            {
                continue;
            }
            const Sprite* pSprite = ex.field_14_pObj2C->field_4_sprite;
            const f32 x = pSprite->field_14_xy.x.ToFloat();
            const f32 y = pSprite->field_14_xy.y.ToFloat();
            if (x < fMinX || x > fMaxX || y < fMinY || y > fMaxY)
            {
                continue;
            }
            const f32 z = pSprite->field_1C_zpos.ToFloat();
            switch (ex.field_10_type)
            {
                case explosion_type::fire_3:
                case explosion_type::car_fire_4:
                case explosion_type::car_fire_level1_12:
                case explosion_type::car_fire_level2_13:
                case explosion_type::car_fire_level3_14:
                {
                    const u32 seed = static_cast<u32>(i) * 8u;
                    const f32 k = Flame(seed, step);
                    const u32 g = static_cast<u32>(0x80 + 0x38 * (Flame(seed + 4, step) - 0.6f));
                    AddLight(x, y, z, 2.3f + 0.3f * k, static_cast<s32>(160 * k), 0xFFFF0000u | (g << 8) | 0x28u);
                    break;
                }
                case explosion_type::small_18:
                case explosion_type::item_19:
                case explosion_type::large_20:
                case explosion_type::building_45_22:
                case explosion_type::building_225_23:
                case explosion_type::building_135_24:
                case explosion_type::building_315_25:
                {
                    if (ex.field_1A_timer > 70)
                    {
                        AddLight(x, y, z, 3.5f, 220, 0xFFFFB050u);
                    }
                    break;
                }
                default:
                    break;
            }
        }
    }
}
} // namespace PortLighting
