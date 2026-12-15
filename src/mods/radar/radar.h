// The radar slice's facade: an option for a minimap of the level, with the HUD's arrows on it, and a tall map of it on
// the pause screen (radar/map) (mods/radar patch).
// Compiled out with GTA2_ENABLE_RADAR=OFF (GTA2_RADAR undefined): the patch then leaves its hook out and
// src/android/mods/radar binds nothing. Included by upstream's Hud.cpp.
#pragma once
#include <stdint.h>

#include <algorithm>
#include <optional>

#include "radar/radar_layout.h"

class Camera;
class Hud_Arrow_7C_Array;

namespace PortRadar
{
// Kotlin's RadarMode sends these ids.
enum class RadarMode : int32_t
{
    Hidden = 0, // the original HUD
    Shown = 1,
};

// Kotlin's HudArrows sends these ids: whether the game's own arrows draw while the radar shows their targets.
enum class HudArrows : int32_t
{
    Shown = 0, // the original HUD
    Hidden = 1,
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

// The selected settings (Kotlin sets them through src/android/mods/radar, on the game's thread).
void SetMode(RadarMode mode);
void SetSize(RadarSize size);
void SetHudArrows(HudArrows arrows);

// From Hud::DrawGui, after the HUD's lower part: draws the radar, or while the game is paused the pause map, with the
// arrows the HUD shows.
void Draw(const Hud_Arrow_7C_Array& arrows);
// Where the radar's square sits in the HUD's units while it is shown, for what is laid out around it; none when hidden.
std::optional<Box> ShownBox(const Camera& camera);
// Where one of the game's arrows points: at its target on screen (it moves in over it), or towards one off screen.
enum class ArrowTarget : uint8_t
{
    OnScreen,
    OffScreen,
};
// Whether one of the game's own arrows draws: never under the pause map; switched off, only over a target on screen.
bool DrawsHudArrow(ArrowTarget target);
// The pause screen: whether its "PAUSED" pill shows, and how many rows down its stats line goes.
bool ShowsPausePill();
int32_t PauseStatsDrop();
// The pause map is up (src/android/mods/radar/map tells Kotlin, which then hands it the fingers). Game thread.
bool PauseMapShown();
} // namespace PortRadar
