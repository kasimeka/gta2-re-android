#pragma once
// The controls slice's facade: per-frame hooks the game loop calls around each engine slice, and the touch controls'
// GPU layer, which the renderer draws over each frame.
#include <jni.h>

#include "rendering/rendering.h"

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
// The touch controls' layer, for PortRendering::SetOverlay.
PortRendering::Overlay Overlay();
bool RegisterNatives(JNIEnv* env);
} // namespace PortControls
