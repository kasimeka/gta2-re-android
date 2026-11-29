#include "lighting.hpp"
#include "Car.hpp"
#include "Explosion.hpp"
#include "Object_5C.hpp"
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
// Beams start at the bumpers, about half a car length (in tiles) from its centre, not inside the car.
constexpr f32 kBumper = 0.45f;

void AddLight(f32 x, f32 y, f32 z, f32 radius, s32 intensity, u32 colour, f32 dx = 0.0f, f32 dy = 0.0f, f32 width = 0.0f)
{
    if (intensity <= 0)
    {
        return;
    }
    SLight light;
    light.field_0 = 0x10000u | (static_cast<u32>(radius * 32.0f) << 8) | static_cast<u32>(intensity > 255 ? 255 : intensity);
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
            BitSet32& bits = pCar->field_8_damaged_areas;
            // These are sprite overlay ("delta") bits: set means the lit headlight is drawn; damage clears it.
            const bool headlightLit = bits.mask_bit(CarDeltaBitsEnum::FrontRightHeadlight_6) || bits.mask_bit(CarDeltaBitsEnum::FrontLeftHeadlight_23);
            if (night > 0.0f && headlightLit)
            {
                AddLight(cx + fx * kBumper, cy + fy * kBumper, z, 1.2f + 1.8f * night, static_cast<s32>(110.0f * night), kHalogen, fx, fy, 0.06f);
            }
            if (bits.mask_bit(CarDeltaBitsEnum::BackRightBrakeLight_5) || bits.mask_bit(CarDeltaBitsEnum::BackLeftBrakeLight_22))
            {
                AddLight(cx - fx * kBumper, cy - fy * kBumper, z, 0.45f, 105, kRed, -fx, -fy, 0.06f);
            }
        }
    }

    const u32 step = gpRng_67AB34 ? static_cast<u32>(gpRng_67AB34->get_cur_rng_41CFE0()) : 0u;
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
