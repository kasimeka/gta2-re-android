// Drawing between two logic steps: the game steps every 33 ms as it always did, but a frame is drawn on every
// display refresh, with every moving sprite and the view camera put partway between their places before and after
// the last step, then put back exactly, so the logic only ever sees whole steps. After reG2's interpolation
// (port/src/interpolation.cpp in the reG2 project).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Before a logic step: the places it starts from.
void gta2_interp_snapshot();
// Nothing to draw from (a load, a long stall).
void gta2_interp_clear();
// Around a draw; alpha in [0, 1] is how far the draw is from the step before the last to the last.
void gta2_interp_apply(float alpha);
void gta2_interp_restore();
// Logic steps run since the previous draw: what the original advanced once per drawn frame advances that often.
unsigned gta2_interp_steps_before_draw();
void gta2_interp_count_step();
void gta2_interp_count_draw();
// Logic steps run since start (wraps); the difference across a refresh is the steps it ran (hitch log).
unsigned gta2_interp_total_steps();

#ifdef __cplusplus
}
#endif
