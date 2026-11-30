// Built instead of the dual-screen slice when GTA2_ENABLE_DUAL_SCREEN=OFF. The patch hooks only see "never
// active" and every frame gets the single-screen plan, so the game draws its vanilla single-screen HUD.
#include "common/jni_registry.h"
#include "dualscreen/dual_screen.h"

namespace
{
void IgnoreBool(JNIEnv*, jobject, jboolean) {}
void IgnoreFloat(JNIEnv*, jobject, jfloat) {}
void IgnorePanels(JNIEnv*, jobject, jfloat, jfloat, jfloat, jfloat, jfloat, jfloat, jfloat, jfloat) {}
} // namespace

namespace PortDualScreen
{
bool Active()
{
    return false;
}

float ViewportHudBottomGap()
{
    return 0.0f;
}

float ViewportHudTopLift()
{
    return 0.0f;
}

void ReserveHudRightBottom(float) {}

void ResetHudContent() {}

void AfterFrame(JNIEnv*) {}

FramePlanner Planner()
{
    return SingleScreenLayout;
}

// Kotlin hides dual-screen when BuildConfig.DUAL_SCREEN is false; the natives stay bound so nothing is left unregistered.
bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setEnabled", "(Z)V", reinterpret_cast<void*>(IgnoreBool)},
        {"setPanels", "(FFFFFFFF)V", reinterpret_cast<void*>(IgnorePanels)},
        {"setViewportHudScale", "(F)V", reinterpret_cast<void*>(IgnoreFloat)},
        {"setTopInset", "(F)V", reinterpret_cast<void*>(IgnoreFloat)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/dualscreen/DualScreenNative", kMethods);
}
} // namespace PortDualScreen
