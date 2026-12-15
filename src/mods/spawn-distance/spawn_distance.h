// The spawn-distance slice's facade: where cars and peds spawn and despawn, as a multiple of the original distance
// from the camera, which is just past the frame's edges at any zoom (spawn-distance patch). Compiled out with
// GTA2_ENABLE_SPAWN_DISTANCE=OFF (GTA2_SPAWN_DISTANCE undefined): the patch then leaves its hook out and
// src/android/mods/spawn-distance binds nothing.
#pragma once
#include <algorithm>

namespace PortSpawnDistance
{
// The camera's spawn bounds scale by this: 1 is the original game, 2 twice as far, 0.5 inside the frame.
class Multiple
{
  public:
    static constexpr float kMin = 0.5f;
    static constexpr float kMax = 2.0f;

    static constexpr Multiple Original()
    {
        return Multiple{1.0f};
    }
    // The valid multiple nearest a requested one; not a number is the original.
    static constexpr Multiple Nearest(float requested)
    {
        return requested == requested ? Multiple{std::clamp(requested, kMin, kMax)} : Original();
    }

    constexpr float Value() const
    {
        return mValue;
    }

  private:
    explicit constexpr Multiple(float value) : mValue(value)
    {
    }
    float mValue;
};

static_assert(Multiple::Nearest(0.1f).Value() == Multiple::kMin);
static_assert(Multiple::Nearest(1.5f).Value() == 1.5f);
static_assert(Multiple::Nearest(__builtin_nanf("")).Value() == 1.0f);

// The selected multiple (Kotlin sets it through src/android/mods/spawn-distance).
Multiple Selected();
void Select(Multiple multiple);
} // namespace PortSpawnDistance
