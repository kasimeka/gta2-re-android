// The church arrow slice's facade: an option for an extra HUD arrow pointing at the district's church, where the game
// saves (church-arrow patch). Compiled out with GTA2_ENABLE_CHURCH_ARROW=OFF (GTA2_CHURCH_ARROW undefined): the patch
// then leaves its hook out and src/android/mods/church-arrow binds nothing.
#pragma once
#include <stdint.h>

class Hud_Arrow_7C_Array;

namespace PortChurchArrow
{
// Kotlin's ChurchArrowMode sends these ids.
enum class ChurchArrowMode : int32_t
{
    Hidden = 0, // the original HUD
    Shown = 1,
};

// The selected mode (Kotlin sets it through src/android/mods/church-arrow, on the game's thread).
void SetMode(ChurchArrowMode mode);

// Once per game step, from Hud_Arrow_7C_Array::UpdateArrows_5D0FD0: places or removes the arrow so it matches the
// mode, and places it again after the game releases the HUD's arrows (a new level).
void Update(Hud_Arrow_7C_Array& arrows);
} // namespace PortChurchArrow
