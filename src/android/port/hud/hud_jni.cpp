// In-game HUD scale.
#include <algorithm>
#include <jni.h>
#include <types.hpp>

#include "Game.hpp"
#include "android/natives.h"
#include "android/common/jni_registry.h"

#include <array>
#include "dual-screen/dual_screen.h"
#include "hud/hud.h"
#include "rendering/view.h"

namespace
{
constexpr float kMinHudScale = 0.5F;
constexpr float kMaxHudScale = 3.0F;

float gScale = 1.0F;

void SetHudScale(JNIEnv* /*unused*/, jobject /*unused*/, jfloat scale)
{
    const float clamped = std::clamp(scale, kMinHudScale, kMaxHudScale);
    if (clamped != gScale)
    {
        // The dual-screen panels size themselves from the HUD's measured extents.
        PortDualScreen::ResetHudContent();
    }
    gScale = clamped;
    if (gGame_0x40_67E008 != nullptr)
    {
        gGame_0x40_67E008->SetScreenSize_4B8E00(static_cast<u32>(PortView::Width().Pixels()), kRefRows);
    }
}
} // namespace

namespace PortHud
{
auto Scale() -> float
{
    return gScale;
}

auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setHudScale", "(F)V", SetHudScale),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/port/hud/HudNative", kMethods);
}
} // namespace PortHud
