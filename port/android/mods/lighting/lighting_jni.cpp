// Dynamic lighting and day/night toggles (com.gta2.android.mods.lighting).
#include "android/common/jni_registry.h"
#include "android/natives.h"

#include <array>
#include "lighting/lighting.hpp"
#include <jni.h>

namespace
{
void SetFancyLighting(JNIEnv* /*unused*/, jobject /*unused*/, jboolean enabled)
{
    PortLighting::SetFancyLightingEnabled(enabled != 0);
}

void SetDayNightCycle(JNIEnv* /*unused*/, jobject /*unused*/, jboolean enabled)
{
    PortLighting::SetDayNightCycleEnabled(enabled != 0);
}
} // namespace

namespace PortLighting
{
auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setFancyLighting", "(Z)V", SetFancyLighting),
        Jni::Native("setDayNightCycle", "(Z)V", SetDayNightCycle),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/mods/lighting/LightingNative", kMethods);
}
} // namespace PortLighting
