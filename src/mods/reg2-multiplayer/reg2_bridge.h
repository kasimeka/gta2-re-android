// Public facade for the reg2-multiplayer slice (JNI, game loop, and engine hooks).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace PortReg2Multiplayer
{

enum class SessionEventKind : int
{
    // The ids Reg2MultiplayerBridge.onNativeState reads (EVENT_*)
    Idle = 0,
    Hosting = 1,
    Connected = 2,
    PeersUpdated = 3,
    Error = 4,
};

using SessionEventCallback = void (*)(SessionEventKind kind, int port, const std::string& host, bool isHost,
                                      const std::vector<std::string>& peers);

void SetSessionEventCallback(SessionEventCallback cb);
void StartHostSession(int port, const std::string& playerName);
void StartJoinSession(const std::string& host, int port, const std::string& playerName);
void StopSession();

// Game-thread lifecycle hooks called from winmain.cpp.
auto PollPendingJoin() -> bool;
void OnAfterTick();
void OnIdle();
// Game::Draw, before the frame ends: the netcode's overlay (the ping, an outage) and, while open, the MP menu
void DrawOverlay();
// The loop, after each frame drawn in a network game
void FrameDrawn();
// A network game's step length: the netcode's pace (reG2's gPortNetPaceUs) in whole milliseconds, else gameMs.
// PacedStepMs for planning a refresh's steps; NextStepMs for each step taken, carrying the pace's fractions over
auto PacedStepMs(int32_t gameMs) -> int32_t;
auto NextStepMs(uint32_t gameMs) -> uint32_t;
auto OnNextNetworkGame() -> bool;
auto OnLeaveNetworkGame() -> int;
auto UseNetFrameLoop() -> bool;
// Game::BootGame, before the players' states: a ped for each network player the map's script gave none
void ExtraPlayerPeds();

// Engine hook queries called from patches/reg2-multiplayer/.
auto ScriptCommandRuns(uint16_t opcode) -> bool;
auto PedMayDie(void* ped) -> bool;
auto ServerKillNotices() -> bool;

// Android UI glue (scoreboard overlay, inline chat).
void FormatScoreboard(std::string& out);
void SetOverlayOpen(bool open);
void SendChatMessage(const std::string& text);

} // namespace PortReg2Multiplayer
