// The rendering slice's facade: everything other slices, the host and the patched game call. The game's sources are
// gnu++17 and see only the first part.
#pragma once
#include "rendering/view.h"

namespace PortRendering
{
// The game's HUD calls this once its lower part is drawn (05-dual-screen patch): what follows is the viewport HUD.
void MarkHudEnd();
} // namespace PortRendering

#if __cplusplus > 201703L
#include <jni.h>
#include <stdint.h>
#include <windows.h>

#include "rendering/frame_plan.h"
#include "rendering/scene_lights.h"

namespace PortRendering
{
bool RegisterNatives(JNIEnv* env);

// The port's function for a name the game looks up in d3ddll.dll or dmavideo.dll; nullptr if there is none.
FARPROC FindExport(const char* name);

// Drawn over every finished frame in the renderer's GL context: the touch controls, defined by the controls slice.
namespace Overlay
{
void InitGl();
void LoseGl();
void Draw(SurfaceSize surface); // viewport set to the surface
} // namespace Overlay

// The game's thread, which owns the GL context: a new context, the surface's size, the context's end.
void InitGl();
void Resize(int width, int height);
void ShutdownGl();
// The drawing surface, as last resized.
SurfaceSize Surface();

// Before each refresh of play: the frame's width and how far its HUD moves right; reset after each present.
void SetFrameLayout(RefWidth width, int32_t hudOffsetX);
// The last presented frame again (the game showed nothing new this refresh).
void RePresent();
// Frames presented so far (the main loop yields after each one).
uint32_t PresentCount();
} // namespace PortRendering
#endif
