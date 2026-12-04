#pragma once
// The game's own thread: it owns the EGL context and the window's surface, runs every call into the game (Kotlin
// posts them, GameThread.kt), and draws one refresh at a time paced by Swappy (games-frame-pacing), which shows each
// frame on the refresh it was drawn for and reports when that is (gta2_port_frame_time_ms).
#include <android/native_window.h>
#include <jni.h>

#include <string>

#include "game/pacing.h"

namespace GameThread
{
using Pacing::Fps;
using Pacing::FrameCap;
using Pacing::Uncapped;

// UI thread, once: frame pacing for this activity, and the thread, which starts the engine in gameDir when it first
// has a window. A later call comes from a new activity (the system recreated it, e.g. for a new navigation mode): the
// thread tells it again how the start went, the screen shown, the control mode and the HUD's extents.
void Start(JNIEnv* env, jobject activity, const std::string& gameDir);
// UI thread: the window to draw into (a reference is kept), its size, and its end; ClearWindow returns once the
// thread no longer touches it, as SurfaceHolder.Callback.surfaceDestroyed requires.
void SetWindow(ANativeWindow* window);
void Resize(int width, int height);
void ClearWindow();
// Any thread: Kotlin posted calls for the game (GameThread.runPending runs them on this thread).
void WakeForTasks();
// Any thread.
void SetFrameCap(FrameCap cap);
// UI thread: ends the thread (the engine's sound and GL with it) and waits for it.
void Stop();
} // namespace GameThread
