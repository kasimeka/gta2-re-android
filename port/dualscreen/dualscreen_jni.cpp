// Portrait dual-screen toggle, panel geometry, viewport-HUD scale, and HUD extents reported to Kotlin.
#include <cmath>
#include <optional>

#include "common/jni_registry.h"
#include "dualscreen/dual_screen.h"
#include "dualscreen/dual_screen_internal.h"

using PortDualScreen::HudExtents;

namespace
{
constexpr const char* kClass = "com/gta2/android/dualscreen/DualScreenNative";
// What DualScreenNative.onHudContentChanged takes for a side with no HUD drawn.
constexpr jfloat kNoHudBottom = -1.0f;

jclass gDualScreenClass = nullptr;
jmethodID gOnHudContentChanged = nullptr;
std::optional<HudExtents> gSent;

// Moves of less than a pixel are not worth a new panel layout.
bool SameSide(std::optional<float> a, std::optional<float> b)
{
    return a && b ? std::fabs(*a - *b) < 1.0f : a.has_value() == b.has_value();
}

bool Same(const HudExtents& a, const HudExtents& b)
{
    return SameSide(a.left, b.left) && SameSide(a.right, b.right);
}

void SetEnabledNative(JNIEnv*, jobject, jboolean on)
{
    PortDualScreen::SetEnabled(on != 0);
}

void SetPanelsNative(JNIEnv*, jobject, jfloat leftL, jfloat leftT, jfloat leftR, jfloat leftB, jfloat rightL,
                     jfloat rightT, jfloat rightR, jfloat rightB)
{
    PortDualScreen::SetPanels(leftL, leftT, leftR, leftB, rightL, rightT, rightR, rightB);
}

void SetViewportHudScaleNative(JNIEnv*, jobject, jfloat scale)
{
    PortDualScreen::SetViewportHudScale(scale);
}

void SetTopInsetNative(JNIEnv*, jobject, jfloat px)
{
    PortDualScreen::SetTopInset(px);
}
} // namespace

namespace PortDualScreen
{
void AfterFrame(JNIEnv* env)
{
    if (!gDualScreenClass || !gOnHudContentChanged)
    {
        return;
    }
    const HudExtents hud = MeasuredHud();
    if (gSent && Same(*gSent, hud))
    {
        return;
    }
    gSent = hud;
    env->CallStaticVoidMethod(gDualScreenClass, gOnHudContentChanged, hud.left.value_or(kNoHudBottom),
                              hud.right.value_or(kNoHudBottom));
}

bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setEnabled", "(Z)V", reinterpret_cast<void*>(SetEnabledNative)},
        {"setPanels", "(FFFFFFFF)V", reinterpret_cast<void*>(SetPanelsNative)},
        {"setViewportHudScale", "(F)V", reinterpret_cast<void*>(SetViewportHudScaleNative)},
        {"setTopInset", "(F)V", reinterpret_cast<void*>(SetTopInsetNative)},
    };
    if (!Jni::RegisterNatives(env, kClass, kMethods))
    {
        return false;
    }
    gDualScreenClass = Jni::GlobalClass(env, kClass);
    gOnHudContentChanged =
        gDualScreenClass ? env->GetStaticMethodID(gDualScreenClass, "onHudContentChanged", "(FF)V") : nullptr;
    return gOnHudContentChanged != nullptr;
}
} // namespace PortDualScreen
