// Built instead of the interpolation when it is compiled out (GTA2_ENABLE_INTERPOLATION=OFF): never on, so the loop
// draws once a logic step, as the original.
#include "interpolation/interpolation.h"

void gta2_interp_snapshot()
{
}

void gta2_interp_clear()
{
}

void gta2_interp_apply(float /*alpha*/)
{
}

void gta2_interp_restore()
{
}

auto PortInterp::Enabled() -> bool
{
    return false;
}

void PortInterp::SetEnabled(bool /*enabled*/)
{
}
