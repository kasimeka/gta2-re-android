#pragma once
// The game slice's facade: engine lifecycle state that other slices read or change.
#include <jni.h>

#include <expected>
#include <string>

namespace PortGame
{
bool RegisterNatives(JNIEnv* env);

// The engine was started: the game's objects and sound exist (also after its loop ended).
bool IsStarted();
// Game's thread: the app went to the background or opened a dialog over the game.
void Pause();
// Game's thread: the app came back.
void Resume();

// What a refresh showed; matches GameScreen ids in Kotlin, which picks each one's frame cap.
enum class GameScreen : jint
{
    Play = 0,
    Menus = 1, // the frontend: steps every 33 ms (Frontend::Run_4AEDB0) and draws nothing in between
};

// Why the engine did not start.
enum class StartError
{
    NoGameDir,       // chdir into the game's data failed
    GameExitedEarly, // WinMain_5E53F0 returned before its loop (logged with its code)
};

// How a start went, as it crosses to Kotlin; matches EngineStart there.
enum class EngineStartId : jint
{
    Running = 0,
    NoGameDir = 1,
    GameExitedEarly = 2,
};

constexpr EngineStartId StartId(const std::expected<void, StartError>& started)
{
    if (started)
    {
        return EngineStartId::Running;
    }
    switch (started.error())
    {
    case StartError::NoGameDir:
        return EngineStartId::NoGameDir;
    case StartError::GameExitedEarly:
        return EngineStartId::GameExitedEarly;
    }
    return EngineStartId::GameExitedEarly;
}

// Called by the game's thread (game_thread.cpp), which owns the GL context; all on that thread.
// A GL context became current (the first, or one replacing a lost one).
void OnGlContext();
// The window's size in pixels.
void OnResize(int width, int height);
// Starts the engine in gameDir once; later calls (a new thread) only bring an already started one back.
std::expected<void, StartError> StartEngine(const std::string& gameDir);
// One refresh: the game runs until it shows a frame, or the last one is shown again.
GameScreen Refresh(JNIEnv* env);
// The thread is ending: sound and GL go.
void Shutdown();
} // namespace PortGame
