#pragma once
// Engine lifecycle state that other slices read or change.
#include <jni.h>

#include <string>

namespace PortGame
{
bool IsStarted();
void SetPaused(bool paused);

// What a refresh showed; matches GameScreen ids in Kotlin, which picks each one's frame cap.
enum class GameScreen : jint
{
    Play = 0,
    Menus = 1, // the frontend: steps every 33 ms (Frontend::Run_4AEDB0) and draws nothing in between
};

// Called by the game's thread (game_thread.cpp), which owns the GL context; all on that thread.
// A GL context became current (the first, or one replacing a lost one).
void OnGlContext();
// The window's size in pixels.
void OnResize(int width, int height);
// Starts the engine in gameDir once; 0 when it runs, else the code it stopped with.
int StartEngine(const std::string& gameDir);
// One refresh: the game runs until it shows a frame, or the last one is shown again.
GameScreen Refresh(JNIEnv* env);
// The thread is ending: sound and GL go.
void Shutdown();
} // namespace PortGame
