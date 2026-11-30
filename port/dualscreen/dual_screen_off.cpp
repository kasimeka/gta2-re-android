// Built instead of the dual-screen slice when GTA2_ENABLE_DUAL_SCREEN=OFF. The game's hooks are compiled out of the
// patches and every frame gets the single-screen plan, so the game draws its vanilla single-screen HUD.
#include "dualscreen/dual_screen.h"
#include "rendering/frame_plan.h"
#include <jni.h>

auto FrameLayout::Plan(const FrameInputs& inputs) -> FramePlan
{
    return SingleScreenLayout(inputs);
}

namespace PortDualScreen
{
void ResetHudContent()
{
}

void AfterFrame(JNIEnv* /*unused*/)
{
}

// Kotlin builds its dual-screen stub without natives: nothing to bind.
auto RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
} // namespace PortDualScreen
