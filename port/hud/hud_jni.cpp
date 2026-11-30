// In-game HUD scale and anchoring to the screen edges.
#include <algorithm>

#include "Game.hpp"
#include "common/jni_registry.h"
#include "dualscreen/dual_screen.h"
#include "hud/hud.h"
#include "rendering/rendering.h"

namespace
{
constexpr float kMinHudScale = 0.5f;
constexpr float kMaxHudScale = 3.0f;

float gScale = 1.0f;
// Kotlin's "anchor the HUD to the screen edges" setting; nothing reads it (the HUD patches always anchor).
bool gEdges = true;

void SetHudScale(JNIEnv*, jobject, jfloat scale)
{
    const float clamped = std::clamp(scale, kMinHudScale, kMaxHudScale);
    if (clamped != gScale)
    {
        // The dual-screen panels size themselves from the HUD's measured extents.
        PortDualScreen::ResetHudContent();
    }
    gScale = clamped;
    if (gGame_0x40_67E008)
    {
        gGame_0x40_67E008->SetScreenSize_4B8E00(static_cast<u32>(PortView::Width().Pixels()), kRefRows);
    }
}

void SetHudEdges(JNIEnv*, jobject, jboolean on)
{
    gEdges = on != 0;
}
} // namespace

namespace PortHud
{
float Scale()
{
    return gScale;
}

bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setHudScale", "(F)V", reinterpret_cast<void*>(SetHudScale)},
        {"setHudEdges", "(Z)V", reinterpret_cast<void*>(SetHudEdges)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/hud/HudNative", kMethods);
}
} // namespace PortHud
