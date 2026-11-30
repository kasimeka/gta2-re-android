// Built instead of the dual-screen slice when GTA2_ENABLE_DUAL_SCREEN=OFF. The patch hooks and the
// renderer only see "never active", so the game draws its vanilla single-screen HUD.
#include "common/jni_registry.h"
#include "dualscreen/dual_screen.h"

extern "C" void gta2_gl_set_dual_screen(int) {}
extern "C" void gta2_gl_set_dual_screen_panels(float, float, float, float, float, float, float, float) {}
extern "C" void gta2_gl_set_viewport_hud_scale(float) {}
extern "C" float gta2_gl_viewport_hud_bottom_gap()
{
    return 0.0f;
}
extern "C" void gta2_gl_set_top_inset(float) {}
extern "C" void gta2_gl_reserve_hud_right_bottom(float) {}
extern "C" float gta2_gl_viewport_hud_top_lift()
{
    return 0.0f;
}
extern "C" void gta2_gl_set_hud_cmd_range(int, int) {}
extern "C" void gta2_gl_hud_content_bottoms(float* left, float* right)
{
    *left = -1.0f;
    *right = -1.0f;
}
extern "C" void gta2_gl_reset_hud_content() {}
extern "C" void gta2_gl_set_surface_size(int, int) {}
extern "C" int gta2_gl_dual_screen_active()
{
    return 0;
}

namespace
{
void IgnoreBool(JNIEnv*, jobject, jboolean) {}
void IgnoreFloat(JNIEnv*, jobject, jfloat) {}
void IgnorePanels(JNIEnv*, jobject, jfloat, jfloat, jfloat, jfloat, jfloat, jfloat, jfloat, jfloat) {}
} // namespace

namespace PortDualScreen
{
bool Active(int)
{
    return false;
}
Viewport WorldViewport()
{
    return {};
}
float WorldViewRows(const Viewport&, float)
{
    return 480.0f;
}
void WorldViewUniform(int, const Viewport&, float, float) {}
void BeginHudPass(int, const Viewport&, float, float) {}
void BeginViewportHudPass(int, const Viewport&, float, float) {}
void MeasureHudContent(std::span<const FrameCommand>, std::span<const FrameVertex>, const Viewport&, float, float) {}
int HudStartIdx()
{
    return 0;
}
int HudEndIdx()
{
    return 0;
}
void AfterFrame(JNIEnv*) {}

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
