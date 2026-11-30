// Dynamic lighting and day/night toggles (com.gta2.android.lighting).
#include "common/jni_registry.h"
#include "lighting/lighting.hpp"
#include <jni.h>

namespace
{
void SetFancyLighting(JNIEnv* /*unused*/, jobject /*unused*/, jboolean on)
{
    PortLighting::SetFancyLightingEnabled(on != 0);
}

void SetDayNightCycle(JNIEnv* /*unused*/, jobject /*unused*/, jboolean on)
{
    PortLighting::SetDayNightCycleEnabled(on != 0);
}
} // namespace

namespace PortLighting
{
auto RegisterNatives(JNIEnv* env) -> bool
{
    static const JNINativeMethod kMethods[] = {
        {"setFancyLighting", "(Z)V", reinterpret_cast<void*>(SetFancyLighting)},
        {"setDayNightCycle", "(Z)V", reinterpret_cast<void*>(SetDayNightCycle)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/lighting/LightingNative", kMethods);
}
} // namespace PortLighting
