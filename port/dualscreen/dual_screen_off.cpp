// Built instead of the dual-screen slice when GTA2_ENABLE_DUAL_SCREEN=OFF. The game's hooks are compiled out of the
// patches and every frame gets the single-screen plan, so the game draws its vanilla single-screen HUD.
#include "dualscreen/dual_screen.h"
#include "rendering/rendering.h"

FramePlan FrameLayout::Plan(const FrameInputs& in)
{
    return SingleScreenLayout(in);
}

namespace PortDualScreen
{
void ResetHudContent()
{
}

void AfterFrame(JNIEnv*)
{
}

// Kotlin builds its dual-screen stub without natives: nothing to bind.
bool RegisterNatives(JNIEnv*)
{
    return true;
}
} // namespace PortDualScreen
