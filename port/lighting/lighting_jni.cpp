// Dynamic lighting and day/night toggles. With GTA2_FANCY_LIGHTING=0 the slice's other sources are
// left out and these natives do nothing; Kotlin hides the settings when BuildConfig.FANCY_LIGHTING is false.
#include "common/jni_registry.h"
#if GTA2_FANCY_LIGHTING
#include "lighting/lighting.hpp"
#endif

namespace
{
void SetFancyLighting(JNIEnv*, jobject, jboolean on)
{
#if GTA2_FANCY_LIGHTING
    PortLighting::SetFancyLightingEnabled(on != 0);
#else
    (void)on;
#endif
}

void SetDayNightCycle(JNIEnv*, jobject, jboolean on)
{
#if GTA2_FANCY_LIGHTING
    PortLighting::SetDayNightCycleEnabled(on != 0);
#else
    (void)on;
#endif
}
} // namespace

namespace PortLighting
{
bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setFancyLighting", "(Z)V", reinterpret_cast<void*>(SetFancyLighting)},
        {"setDayNightCycle", "(Z)V", reinterpret_cast<void*>(SetDayNightCycle)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/lighting/LightingNative", kMethods);
}
} // namespace PortLighting
