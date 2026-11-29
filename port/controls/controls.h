#pragma once
// Per-frame hooks the game loop calls around each engine slice.
#include <jni.h>

namespace PortControls
{
// Turns the analog stick into the game's direction keys before the engine reads input.
void BeforeFrame();
// Tells Kotlin when the player switches between menu, on foot and in a car.
void AfterFrame(JNIEnv* env);
// Forces the next AfterFrame to report the mode again, e.g. after a new GL surface.
void ResendControlMode();
} // namespace PortControls
