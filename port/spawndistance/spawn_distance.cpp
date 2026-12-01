// The spawn distance Kotlin selects (com.gta2.android.spawndistance), read by the 06-spawn-distance patch.
#include "spawndistance/spawn_distance.h"

#include <jni.h>

#include <array>

#include "common/jni_registry.h"

using PortSpawnDistance::Multiple;

namespace
{
Multiple gMultiple = Multiple::Original();

void SetSpawnDistance(JNIEnv* /*unused*/, jobject /*unused*/, jfloat multiple)
{
    gMultiple = Multiple::Nearest(multiple);
}
} // namespace

auto PortSpawnDistance::Selected() -> Multiple
{
    return gMultiple;
}

auto PortSpawnDistance::RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setSpawnDistance", "(F)V", SetSpawnDistance),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/spawndistance/SpawnDistanceNative", kMethods);
}
