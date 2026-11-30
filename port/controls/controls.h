#pragma once
// Per-frame hooks the game loop calls around each engine slice.
#include <jni.h>

namespace PortControls
{
// Applies the keys and stick moves the UI thread queued, then turns the analog stick into the game's direction keys,
// before the engine reads input.
void BeforeFrame();
// Releases every key and the stick, dropping input still queued, e.g. when the game pauses. Game thread.
void ReleaseAllKeys();
// Tells Kotlin when the player switches between menu, on foot and in a car.
void AfterFrame(JNIEnv* env);
// Forces the next AfterFrame to report the mode again, e.g. after a new GL surface.
void ResendControlMode();
} // namespace PortControls
