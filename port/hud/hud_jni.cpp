// In-game HUD scale and anchoring to the screen edges.
#include "Game.hpp"
#include "common/jni_registry.h"

extern "C" int gta2_port_get_view_width();
extern "C" void gta2_port_set_hud_edges(int on);
extern "C" void gta2_gl_reset_hud_content();

// Read by the HUD patches (02-opengl, 05-dual-screen) when laying out and wrapping HUD text.
extern "C" float gGta2PortHudScale = 1.0f;

namespace
{
constexpr float kMinHudScale = 0.5f;
constexpr float kMaxHudScale = 3.0f;

void SetHudScale(JNIEnv*, jobject, jfloat scale)
{
    const float clamped = scale < kMinHudScale ? kMinHudScale : (scale > kMaxHudScale ? kMaxHudScale : scale);
    if (clamped != gGta2PortHudScale)
    {
        // The dual-screen panels size themselves from the HUD's measured extents.
        gta2_gl_reset_hud_content();
    }
    gGta2PortHudScale = clamped;
    if (gGame_0x40_67E008)
    {
        gGame_0x40_67E008->SetScreenSize_4B8E00(gta2_port_get_view_width(), 480);
    }
}

void SetHudEdges(JNIEnv*, jobject, jboolean on)
{
    gta2_port_set_hud_edges(on ? 1 : 0);
}
} // namespace

namespace PortHud
{
bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setHudScale", "(F)V", reinterpret_cast<void*>(SetHudScale)},
        {"setHudEdges", "(Z)V", reinterpret_cast<void*>(SetHudEdges)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/hud/HudNative", kMethods);
}
} // namespace PortHud
