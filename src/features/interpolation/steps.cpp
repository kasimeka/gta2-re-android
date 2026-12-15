// The logic steps between draws, built with or without the interpolation itself: the loop counts them either way, and
// what the original advanced once a drawn frame (the map's light fade) advances that often.
#include "interpolation/interpolation.h"

namespace
{
unsigned sStepsSinceDraw = 1;
unsigned sTotalSteps = 0;
} // namespace

auto gta2_interp_steps_before_draw() -> unsigned
{
    return PortInterp::Enabled() ? sStepsSinceDraw : 1U;
}

void gta2_interp_count_step()
{
    ++sStepsSinceDraw;
    ++sTotalSteps;
}

auto gta2_interp_total_steps() -> unsigned
{
    return sTotalSteps;
}

void gta2_interp_count_draw()
{
    sStepsSinceDraw = 0;
}
