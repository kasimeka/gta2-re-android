#pragma once
// The game slice's facade: engine lifecycle state that other slices read or change.
#include <cstdint>

#include <expected>
#include <string>

namespace PortGame
{

// Why the engine is paused.
enum class PauseReason : uint8_t
{
    Overlay,    // a dialog over the game; play continues when it closes
    Background, // the app left the foreground; an active game enters its pause screen
};

// The engine was started: the game's objects and sound exist (also after its loop ended).
bool IsStarted();
// Game's thread: the app went to the background or opened a dialog over the game.
void Pause(PauseReason reason);
// Game's thread: true once when the game entered pause from backgrounding, so sound_obj skips "FREEZE!".
bool ConsumeSilentPause();
// Game's thread: the app came back.
void Resume();

// What a refresh showed; matches GameScreen ids in Kotlin, which picks each one's frame cap.
enum class GameScreen : int32_t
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
enum class EngineStartId : int32_t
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

// The platform's side of the engine (on Android, what src/android/port/game reports to the app). Game thread.
class PlatformHooks
{
  public:
    // After each active refresh's engine slices, before the frame is shown again or timed.
    virtual void AfterFrame() = 0;
    // The app must hear the control mode again: a new GL context, or the engine brought back.
    virtual void ControlModeStale() = 0;

  protected:
    PlatformHooks() = default;
    ~PlatformHooks() = default;
    PlatformHooks(const PlatformHooks&) = default;
    PlatformHooks& operator=(const PlatformHooks&) = default;
    PlatformHooks(PlatformHooks&&) = default;
    PlatformHooks& operator=(PlatformHooks&&) = default;
};

// Called by the game's thread (game_thread.cpp), which owns the GL context; all on that thread.
// The hooks the calls below use; set before the first, and kept alive while the thread makes them.
void SetPlatformHooks(PlatformHooks& hooks);
// A GL context became current (the first, or one replacing a lost one).
void OnGlContext();
// The window's size in pixels.
void OnResize(int width, int height);
// Starts the engine in gameDir once; later calls (a new thread) only bring an already started one back.
std::expected<void, StartError> StartEngine(const std::string& gameDir);
// One refresh: the game runs until it shows a frame, or the last one is shown again.
GameScreen Refresh();
// The thread is ending: sound and GL go.
void Shutdown();
} // namespace PortGame
