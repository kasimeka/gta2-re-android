// Portrait dual-screen toggle, panel geometry, viewport-HUD scale, and HUD extents reported to Kotlin.
#include <cmath>

#include "common/jni_registry.h"
#include "dualscreen/dual_screen.h"
#include "rendering/gl_renderer.h"

namespace
{
constexpr const char* kClass = "com/gta2/android/dualscreen/DualScreenNative";

jclass gDualScreenClass = nullptr;
jmethodID gOnHudContentChanged = nullptr;
float gSentContentLeft = -2.0f;
float gSentContentRight = -2.0f;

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
    float left = -1.0f;
    float right = -1.0f;
    gta2_gl_hud_content_bottoms(&left, &right);
    if (std::fabs(left - gSentContentLeft) < 1.0f && std::fabs(right - gSentContentRight) < 1.0f)
    {
        return;
    }
    gSentContentLeft = left;
    gSentContentRight = right;
    env->CallStaticVoidMethod(gDualScreenClass, gOnHudContentChanged, static_cast<jfloat>(left), static_cast<jfloat>(right));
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
