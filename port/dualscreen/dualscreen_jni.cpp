// Portrait dual-screen toggle, panel geometry, viewport-HUD scale, and HUD extents reported to Kotlin.
#include <cmath>
#include <optional>

#include "common/jni_registry.h"
#include "dualscreen/dual_screen.h"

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

void SetEnabled(JNIEnv*, jobject, jboolean on)
{
    gta2_gl_set_dual_screen(on ? 1 : 0);
}

void SetPanels(JNIEnv*, jobject, jfloat leftL, jfloat leftT, jfloat leftR, jfloat leftB, jfloat rightL, jfloat rightT, jfloat rightR, jfloat rightB)
{
    gta2_gl_set_dual_screen_panels(leftL, leftT, leftR, leftB, rightL, rightT, rightR, rightB);
}

void SetViewportHudScale(JNIEnv*, jobject, jfloat scale)
{
    gta2_gl_set_viewport_hud_scale(scale);
}

void SetTopInset(JNIEnv*, jobject, jfloat px)
{
    gta2_gl_set_top_inset(px);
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
        {"setEnabled", "(Z)V", reinterpret_cast<void*>(SetEnabled)},
        {"setPanels", "(FFFFFFFF)V", reinterpret_cast<void*>(SetPanels)},
        {"setViewportHudScale", "(F)V", reinterpret_cast<void*>(SetViewportHudScale)},
        {"setTopInset", "(F)V", reinterpret_cast<void*>(SetTopInset)},
    };
    if (!Jni::RegisterNatives(env, kClass, kMethods))
    {
        return false;
    }
    gDualScreenClass = Jni::GlobalClass(env, kClass);
    gOnHudContentChanged = gDualScreenClass ? env->GetStaticMethodID(gDualScreenClass, "onHudContentChanged", "(FF)V") : nullptr;
    return gOnHudContentChanged != nullptr;
}
} // namespace PortDualScreen
