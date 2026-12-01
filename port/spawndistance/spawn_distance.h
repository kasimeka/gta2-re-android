// The spawn-distance slice's facade: how far past the view's edges cars and peds spawn and despawn, as a multiple of
// the original distance (06-spawn-distance patch). Compiled out with GTA2_ENABLE_SPAWN_DISTANCE=OFF
// (GTA2_SPAWN_DISTANCE=0): the patch then leaves its hook out and spawn_distance_off.cpp binds nothing. The game's
// sources are gnu++17 and see only the first part.
#pragma once
#include <algorithm>

namespace PortSpawnDistance
{
// The view bounds that decide spawning grow by this: 1 is the original game, 2 twice as far.
class Multiple
{
  public:
    static constexpr float kMin = 1.0f;
    static constexpr float kMax = 2.0f;

    static constexpr Multiple Original()
    {
        return Multiple{kMin};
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

static_assert(Multiple::Nearest(0.5f).Value() == Multiple::kMin);
static_assert(Multiple::Nearest(1.5f).Value() == 1.5f);
static_assert(Multiple::Nearest(__builtin_nanf("")).Value() == 1.0f);

// The selected multiple (Kotlin sets it).
Multiple Selected();
} // namespace PortSpawnDistance

#if __cplusplus > 201703L
#include <jni.h>

namespace PortSpawnDistance
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortSpawnDistance
#endif
