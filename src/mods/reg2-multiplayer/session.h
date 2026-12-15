#pragma once
#include "mods/reg2-multiplayer/types.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wold-style-cast"
#pragma clang diagnostic ignored "-Wunused-parameter"
#include <reg2_net/protocol.hpp>
#include <reg2_net/snapshot.hpp>
#pragma clang diagnostic pop

#include <cstdint>
#include <string>
#include <vector>

namespace PortMultiplayer {

enum class SessionEventKind : int {
    HostStarted = 1,
    Joined = 2,
    PeersUpdated = 3,
    Failed = 4,
    Left = 5,
};

using SessionEventCallback =
    void (*)(SessionEventKind kind, int port, const std::string& host, bool isHost,
             const std::vector<std::string>& peers);

void SetSessionEventCallback(SessionEventCallback cb);
void StartHostSession(int port, const std::string& playerName);
void StartJoinSession(const std::string& host, int port, const std::string& playerName);
void StopSession();

bool HasPendingWelcome();
bool TakePendingWelcome(net::Welcome& out);
bool HasPendingMapChange();
bool TakePendingMapChange(net::MapChange& out);
void EnqueueLocalInput(uint32_t tick, uint32_t buttons);
bool PopWorld(WorldFrame& out);
bool PopLatestWorld(WorldFrame& out);
uint32_t LatestSnapTick();
uint32_t LastAckedCmdTick();
uint32_t CurrentRttMs();
SessionPhase CurrentPhase();
uint8_t LocalSlot();
uint8_t PoliceEnabled();
uint8_t GameType();
uint32_t FragLimit();
uint16_t TimeLimitMin();
struct ScoreboardRow {
    char name[20]{};
    char frags[12]{};
    char money[16]{};
    char status[16]{};
    bool isLocal = false;
    bool isDead = false;
};

struct ScoreboardSnapshot {
    char headerLeft[96]{};
    char headerRight[16]{};
    std::array<ScoreboardRow, net::kMaxPlayers> rows{};
    size_t rowCount = 0;
};

inline constexpr size_t kMaxChatLines = 5;

struct ChatLine {
    char text[96]{};
    uint8_t senderSlot = 0xFF;
    bool isNotice = false;
};

struct ChatSnapshot {
    std::array<ChatLine, kMaxChatLines> lines{};
    size_t lineCount = 0;
};

void SnapshotScoreboard(ScoreboardSnapshot& out);
void SnapshotChat(ChatSnapshot& out);
void SendChatMessage(const std::string& text);
void FormatScoreboard(std::string& out);
void FormatObjective(uint8_t gameType, uint32_t fragLimit, uint16_t timeLimitMin, char* out, size_t outSize);
void GameObjective(char* out, size_t outSize);

void ExtractWorldFrame(const net::Snapshot& snap, WorldFrame& out);

}  // namespace PortMultiplayer
