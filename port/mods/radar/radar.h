// The radar slice's facade: an option for a minimap of the level, with the HUD's arrows on it (mods/radar patch).
// Compiled out with GTA2_ENABLE_RADAR=OFF (GTA2_RADAR=0): the patch then leaves its hook out and
// port/android/mods/radar binds nothing. Included by upstream's Hud.cpp (gnu++17).
#pragma once
#include <stdint.h>

#include <algorithm>

class Hud_Arrow_7C_Array;

namespace PortRadar
{
// Kotlin's RadarMode sends these ids.
enum class RadarMode : int32_t
{
    Hidden = 0, // the original HUD
    Shown = 1,
};

// The radar's size as a multiple of its usual one.
class RadarSize
{
  public:
    static constexpr float kMin = 0.5f;
    static constexpr float kMax = 2.0f;

    static constexpr RadarSize Usual()
    {
        return RadarSize{1.0f};
    }
    // The valid size nearest a requested one; not a number is the usual one.
    static constexpr RadarSize Nearest(float requested)
    {
        return requested == requested ? RadarSize{std::clamp(requested, kMin, kMax)} : Usual();
    }

    constexpr float Value() const
    {
        return mValue;
    }

  private:
    explicit constexpr RadarSize(float value) : mValue(value)
    {
    }
    float mValue;
};

static_assert(RadarSize::Nearest(5.0f).Value() == RadarSize::kMax);
static_assert(RadarSize::Nearest(__builtin_nanf("")).Value() == 1.0f);

// The selected mode and size (Kotlin sets them through port/android/mods/radar, on the game's thread).
void SetMode(RadarMode mode);
void SetSize(RadarSize size);

// From Hud::DrawGui, after the HUD's lower part: draws the radar with the arrows the HUD shows.
void Draw(const Hud_Arrow_7C_Array& arrows);
} // namespace PortRadar
