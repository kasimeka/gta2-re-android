// Portrait dual-screen toggle, panel geometry, viewport-HUD scale, and HUD extents reported to Kotlin.
#include <cmath>
#include <jni.h>
#include <optional>

#include "android/common/jni_registry.h"
#include "android/natives.h"

#include <array>
#include "dual-screen/dual_screen_internal.h"

using PortDualScreen::HudExtents;

namespace
{
constexpr const char* kClass = "com/gta2/android/features/dualscreen/DualScreenNative";
// What DualScreenNative.onHudContentChanged takes for a side with no HUD drawn.
constexpr jfloat kNoHudBottom = -1.0F;

jclass gDualScreenClass = nullptr;
jmethodID gOnHudContentChanged = nullptr;
std::optional<HudExtents> gSent;

// Moves of less than a pixel are not worth a new panel layout.
auto SameSide(std::optional<float> a, std::optional<float> b) -> bool
{
    return a && b ? std::fabs(*a - *b) < 1.0F : a.has_value() == b.has_value();
}

auto Same(const HudExtents& a, const HudExtents& b) -> bool
{
    return SameSide(a.left, b.left) && SameSide(a.right, b.right);
}

void SetEnabledNative(JNIEnv* /*unused*/, jobject /*unused*/, jboolean enabled)
{
    PortDualScreen::SetEnabled(enabled != 0);
}

void SetPanelsNative(JNIEnv* /*unused*/, jobject /*unused*/, jfloat leftL, jfloat leftT, jfloat leftR, jfloat leftB,
                     jfloat rightL, jfloat rightT, jfloat rightR, jfloat rightB)
{
    PortDualScreen::SetPanels(leftL, leftT, leftR, leftB, rightL, rightT, rightR, rightB);
}

void SetViewportHudScaleNative(JNIEnv* /*unused*/, jobject /*unused*/, jfloat scale)
{
    PortDualScreen::SetViewportHudScale(scale);
}

void SetTopInsetNative(JNIEnv* /*unused*/, jobject /*unused*/, jfloat pixels)
{
    PortDualScreen::SetTopInset(pixels);
}
} // namespace

namespace PortDualScreen
{
void AfterFrame(JNIEnv* env)
{
    if ((gDualScreenClass == nullptr) || (gOnHudContentChanged == nullptr))
    {
        return;
    }
    const HudExtents hud = MeasuredHud();
    if (gSent && Same(*gSent, hud))
    {
        return;
    }
    gSent = hud;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): JNI calls Java methods through varargs
    env->CallStaticVoidMethod(gDualScreenClass, gOnHudContentChanged, hud.left.value_or(kNoHudBottom),
                              hud.right.value_or(kNoHudBottom));
}

void ResendHudContent()
{
    gSent.reset();
}

auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setEnabled", "(Z)V", SetEnabledNative),
        Jni::Native("setPanels", "(FFFFFFFF)V", SetPanelsNative),
        Jni::Native("setViewportHudScale", "(F)V", SetViewportHudScaleNative),
        Jni::Native("setTopInset", "(F)V", SetTopInsetNative),
    });
    if (!Jni::RegisterNatives(env, kClass, kMethods))
    {
        return false;
    }
    gDualScreenClass = Jni::GlobalClass(env, kClass);
    gOnHudContentChanged = (gDualScreenClass != nullptr)
                               ? env->GetStaticMethodID(gDualScreenClass, "onHudContentChanged", "(FF)V")
                               : nullptr;
    return gOnHudContentChanged != nullptr;
}
} // namespace PortDualScreen
