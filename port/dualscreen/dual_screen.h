// The dual-screen slice's facade. Portrait dual-screen mode: the 3D world renders in the top half of the screen, the
// HUD in solid panels between it and the touch controls; the slice also owns the viewport-HUD pass (subtitles etc.)
// and lays out every frame (FrameLayout::Plan). Compiled out with GTA2_ENABLE_DUAL_SCREEN=OFF (GTA2_DUAL_SCREEN=0):
// the game's hooks are then left out of the 05-dual-screen patches and dual_screen_off.cpp keeps the rest. The game's
// sources are gnu++17 and see only the first part.
#pragma once

namespace PortDualScreen
{
// Forgets the measured HUD extents, e.g. after the HUD scale changes.
void ResetHudContent();
} // namespace PortDualScreen

#if GTA2_DUAL_SCREEN
namespace PortDualScreen
{
// Read by the game's HUD (05-dual-screen patches): dual-screen portrait is on.
bool Active();
// Space below the centred viewport HUD in reference units; 0 when not Active.
float ViewportHudBottomGap();
// How far to raise top-anchored viewport HUD (zone names) to sit just under the top inset, in HUD draw units (divide
// by the UI scale before offsetting game coordinates); 0 when not Active.
float ViewportHudTopLift();
// Lowest reference row the right HUD panel holds even while nothing is drawn there (the weapon slot); each frame.
void ReserveHudRightBottom(float y);
} // namespace PortDualScreen
#endif

#if __cplusplus > 201703L
#include <jni.h>

namespace PortDualScreen
{
bool RegisterNatives(JNIEnv* env);
// After each refresh, on the game's thread: tells Kotlin when the HUD's measured extents moved.
void AfterFrame(JNIEnv* env);
} // namespace PortDualScreen
#endif
