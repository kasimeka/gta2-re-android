// Built instead of the dual-screen slice when GTA2_ENABLE_DUAL_SCREEN=OFF. The game's hooks are compiled out of the
// patches and every frame gets the single-screen plan, so the game draws its vanilla single-screen HUD.
#include "dual-screen/dual_screen.h"
#include "rendering/frame_plan.h"

auto FrameLayout::Plan(const FrameInputs& inputs) -> FramePlan
{
    return SingleScreenLayout(inputs);
}

namespace PortDualScreen
{
void ResetHudContent()
{
}
} // namespace PortDualScreen
