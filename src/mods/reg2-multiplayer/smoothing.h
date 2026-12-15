// A network client's corrections smoothed in the drawing only, as reG2's interpolation does for its netcode
// (port/src/interpolation.cpp there): the game keeps the corrected places, and the frames drawn between two steps show
// a sprite gliding there, eased off an offset, or a late shot sliding from its gun. Only while the interpolation
// feature draws between steps: the loop calls these around its own (interpolation patch, reg2-multiplayer loop patch).
#pragma once

class Sprite;

namespace PortReg2Multiplayer::Smoothing
{
// The netcode's side (reg2client's Host::interp), game thread:
// drawn (dx, dy) blocks and rot (Ang16) off the game's place after this step, eased out with a time constant of <ease>
// steps (0: held until set again)
void SetOffset(const Sprite* sprite, float dx, float dy, int rot, float ease);
bool OffsetOf(const Sprite* sprite, float* dx, float* dy, int* rot);
// moved by (-dx, -dy) blocks: drawn from where it was, gliding to its place over <steps>
void GlideFrom(const Sprite* sprite, float dx, float dy, double steps);
bool GlideOffset(const Sprite* sprite, float* dx, float* dy);
// a shot first shown late: drawn from <from>'s gun (<muzzle> blocks ahead of it), sliding to its own place (slide
// false: only measured)
void SlideFrom(Sprite* sprite, const Sprite* from, float muzzle, bool slide);
bool TakeSlideMeasure(float* wouldBe, float* drawn);
// a rollback, before the resimulation's last step: where each sprite is in the corrected game
void SnapshotResim();

// The loop's side, game thread, in a network game while the interpolation feature draws:
// before each logic step
void BeforeStep();
// before the feature places the sprites for a draw
void DrawBegin();
// after it: alpha in [0, 1] is how far the draw is from the step before the last to the last
void DrawApply(float alpha);
// before the feature puts them back
void DrawRestore();
// nothing to smooth from (a load, a game's end)
void Clear();
} // namespace PortReg2Multiplayer::Smoothing
