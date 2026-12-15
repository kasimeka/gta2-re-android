// Public facade for the reg2-multiplayer slice (JNI, game loop, and engine hooks).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace PortMultiplayer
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
void OnNetworkGameStarted();
void OnAfterTick();
void OnIdle();
void DrawOverlay();
auto OnNextNetworkGame() -> bool;
auto OnLeaveNetworkGame() -> int;
auto UseNetFrameLoop() -> bool;

// Engine hook queries called from patches/multiplayer/.
auto ScriptCommandRuns(uint16_t opcode) -> bool;
auto PedMayDie(void* ped) -> bool;
auto PedMayFire(void* ped) -> bool;
auto PedMayGo(void* ped) -> bool;
auto CarMayExplode(void* car) -> bool;
auto ServerKillNotices() -> bool;
auto ServerKillAwards() -> bool;

// Android UI glue (scoreboard overlay, inline chat).
void FormatScoreboard(std::string& out);
void SetOverlayOpen(bool open);
void SendChatMessage(const std::string& text);

} // namespace PortMultiplayer
