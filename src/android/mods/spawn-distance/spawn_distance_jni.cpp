// Natives of com.gta2.android.mods.spawndistance: the spawn distance Kotlin selects.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "spawn-distance/spawn_distance.h"

#include <jni.h>

#include <array>

namespace
{
void SetSpawnDistance(JNIEnv* /*unused*/, jobject /*unused*/, jfloat multiple)
{
    PortSpawnDistance::Select(PortSpawnDistance::Multiple::Nearest(multiple));
}
} // namespace

auto PortSpawnDistance::RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setSpawnDistance", "(F)V", SetSpawnDistance),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/mods/spawndistance/SpawnDistanceNative", kMethods);
}
