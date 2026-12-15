#include "mods/reg2-multiplayer/reg2_bridge.h"

#include "mods/reg2-multiplayer/adapter.h"
#include "mods/reg2-multiplayer/menu.h"
#include "common/alloc_check.h"
#include "common/log.h"
#include "reg2client/hooks.hpp"
#include "reg2client/session.hpp"

#include <windows.h>
#include <types.hpp>
#include "Game.hpp"
#include "GameSession.hpp"
#include "Player.hpp"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace net::engine
{
struct NetworkGame
{
    char storage[256];
};
} // namespace net::engine

namespace PortReg2Multiplayer
{
namespace
{

enum class JoinPhase : uint8_t
{
    Idle,
    RequestPending,
    Polling,
    InGame,
    LeavePending,
};

std::mutex gMutex;
SessionEventCallback gEventCb = nullptr;
JoinPhase gPhase = JoinPhase::Idle;
reg2client::JoinRequest gPendingReq{};
constexpr int32_t kUsPerMs = 1000;
// What the steps so far fell short of the netcode's pace, under a millisecond (the game's clock counts whole ones)
int32_t gPaceCarryUs = 0;
std::string gActiveHost;
int gActivePort = 0;

void EmitState(SessionEventKind kind, int port, const std::string& host, bool isHost,
               const std::vector<std::string>& peers)
{
    SessionEventCallback cb = nullptr;
    {
        std::lock_guard<std::mutex> lock(gMutex);
        cb = gEventCb;
    }
    if (cb != nullptr)
    {
        cb(kind, port, host, isHost, peers);
    }
}

void WideToUtf8(const wchar_t* src, std::string& out)
{
    if (src == nullptr)
    {
        return;
    }
    for (const wchar_t* p = src; *p != 0; ++p)
    {
        const uint16_t ch = static_cast<uint16_t>(*p);
        if (ch < 0x80)
        {
            out.push_back(static_cast<char>(ch));
        }
        else if (ch < 0x800)
        {
            out.push_back(static_cast<char>(0xC0 | (ch >> 6)));
            out.push_back(static_cast<char>(0x80 | (ch & 0x3F)));
        }
        else
        {
            out.push_back(static_cast<char>(0xE0 | (ch >> 12)));
            out.push_back(static_cast<char>(0x80 | ((ch >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (ch & 0x3F)));
        }
    }
}

} // namespace

void SetSessionEventCallback(SessionEventCallback cb)
{
    std::lock_guard<std::mutex> lock(gMutex);
    gEventCb = cb;
}

void StartHostSession(int port, const std::string& /*playerName*/)
{
    EmitState(SessionEventKind::Error, port, "reg2client is client-only; join a reG2 server", false, {});
}

void StartJoinSession(const std::string& host, int port, const std::string& playerName)
{
    {
        std::lock_guard<std::mutex> lock(gMutex);
        gPendingReq = reg2client::JoinRequest{
            .host = host,
            .port = static_cast<uint16_t>(port > 0 && port <= 65535 ? port : 0),
            .name = playerName,
        };
        gActiveHost = host;
        gActivePort = port;
        gPhase = JoinPhase::RequestPending;
    }
}

void StopSession()
{
    {
        std::lock_guard<std::mutex> lock(gMutex);
        gPhase = JoinPhase::LeavePending;
    }
    EmitState(SessionEventKind::Idle, 0, "", false, {});
}

auto PollPendingJoin() -> bool
{
    const AllocCheck::Exempt netcode;
    InitReg2Client();

    JoinPhase phase = JoinPhase::Idle;
    reg2client::JoinRequest req{};
    std::string host;
    int port = 0;
    {
        std::lock_guard<std::mutex> lock(gMutex);
        phase = gPhase;
        req = gPendingReq;
        host = gActiveHost;
        port = gActivePort;
    }

    if (phase == JoinPhase::LeavePending)
    {
        reg2client::CancelJoin();
        std::lock_guard<std::mutex> lock(gMutex);
        gPhase = JoinPhase::Idle;
        return false;
    }

    if (phase == JoinPhase::RequestPending)
    {
        std::string err;
        if (!reg2client::Join(req, &err))
        {
            PortLog::Print(PortLog::Level::Error, "GTA2_MP", "reg2client::Join failed: %s", err.c_str());
            {
                std::lock_guard<std::mutex> lock(gMutex);
                gPhase = JoinPhase::Idle;
            }
            EmitState(SessionEventKind::Error, port, err.empty() ? "Join failed" : err, false, {});
            return false;
        }
        std::lock_guard<std::mutex> lock(gMutex);
        gPhase = JoinPhase::Polling;
        phase = JoinPhase::Polling;
    }

    if (phase == JoinPhase::Polling)
    {
        alignas(16) unsigned char welcomedBuf[4096]{};
        auto* gameOut = reinterpret_cast<net::engine::NetworkGame*>(welcomedBuf);
        std::string err;
        const auto status = reg2client::PollJoin(gameOut, &err);
        if (status == reg2client::JoinStatus::Waiting)
        {
            return false;
        }
        if (status == reg2client::JoinStatus::Failed)
        {
            PortLog::Print(PortLog::Level::Error, "GTA2_MP", "reg2client::PollJoin failed: %s", err.c_str());
            {
                std::lock_guard<std::mutex> lock(gMutex);
                gPhase = JoinPhase::Idle;
            }
            EmitState(SessionEventKind::Error, port, err.empty() ? "Connection failed" : err, false, {});
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(gMutex);
            gPhase = JoinPhase::InGame;
        }
        reg2client::Play();
        EmitState(SessionEventKind::Connected, port, host, false, {});
        return true;
    }

    return false;
}

void OnAfterTick()
{
    const AllocCheck::Exempt netcode;
    if (reg2client::gPortNetAfterTickHook != nullptr)
    {
        reg2client::gPortNetAfterTickHook();
    }
}

void OnIdle()
{
    const AllocCheck::Exempt netcode;
    if (reg2client::gPortIdleHook != nullptr)
    {
        reg2client::gPortIdleHook();
    }
}

void DrawOverlay()
{
    const AllocCheck::Exempt netcode;
    if (reg2client::gPortDrawOverlay != nullptr)
    {
        reg2client::gPortDrawOverlay();
    }
    DrawMenu();
}

void FrameDrawn()
{
    NotifyFrameRendered();
}

auto PacedStepMs(int32_t gameMs) -> int32_t
{
    const int32_t paceUs = reg2client::gPortNetPaceUs;
    return paceUs > 0 ? std::max(1, (paceUs + kUsPerMs / 2) / kUsPerMs) : gameMs;
}

auto NextStepMs(uint32_t gameMs) -> uint32_t
{
    const int32_t paceUs = reg2client::gPortNetPaceUs;
    if (paceUs <= 0)
    {
        gPaceCarryUs = 0;
        return gameMs;
    }
    const int32_t dueUs = paceUs + gPaceCarryUs;
    gPaceCarryUs = dueUs % kUsPerMs;
    return static_cast<uint32_t>(dueUs / kUsPerMs);
}

auto OnNextNetworkGame() -> bool
{
    const AllocCheck::Exempt netcode;
    return reg2client::gPortNextNetworkGame != nullptr && reg2client::gPortNextNetworkGame();
}

auto OnLeaveNetworkGame() -> int
{
    const AllocCheck::Exempt netcode;
    const int page = reg2client::Leave();
    {
        std::lock_guard<std::mutex> lock(gMutex);
        gPhase = JoinPhase::Idle;
    }
    const std::string& why = reg2client::LeftWhy();
    if (!why.empty())
    {
        EmitState(SessionEventKind::Error, 0, why, false, {});
    }
    else
    {
        EmitState(SessionEventKind::Idle, 0, "", false, {});
    }
    return page;
}

auto UseNetFrameLoop() -> bool
{
    return reg2client::gPortNetFrameLoop;
}

void ExtraPlayerPeds()
{
    const AllocCheck::Exempt netcode;
    if (reg2client::gPortExtraPlayerPeds != nullptr)
    {
        reg2client::gPortExtraPlayerPeds();
    }
}

auto ScriptCommandRuns(uint16_t opcode) -> bool
{
    return reg2client::gPortScriptCommandRuns == nullptr || reg2client::gPortScriptCommandRuns(opcode);
}

auto PedMayDie(void* ped) -> bool
{
    return reg2client::gPortPedMayDie == nullptr || reg2client::gPortPedMayDie(reg2client::PedPtr(ped));
}

auto ServerKillNotices() -> bool
{
    return reg2client::gPortServerKillNotices;
}

} // namespace PortReg2Multiplayer

extern "C++" auto PortReg2Multiplayer_ServerKillNotices() -> bool
{
    return PortReg2Multiplayer::ServerKillNotices();
}

namespace PortReg2Multiplayer
{

void FormatScoreboard(std::string& out)
{
    out.clear();
    if (gGame_0x40_67E008 == nullptr)
    {
        return;
    }
    const int numPlayers = static_cast<int>(gGame_0x40_67E008->field_23_num_players);
    for (int i = 0; i < numPlayers && i < MAX_PLAYERS; ++i)
    {
        const Player* p = gGame_0x40_67E008->field_4_players[i];
        if (p == nullptr)
        {
            continue;
        }
        std::string name;
        WideToUtf8(gGameSession_67E8E0.field_4B4_player_names[i].field_0_name, name);
        if (name.empty())
        {
            name = "Player " + std::to_string(i + 1);
        }
        const int frags = static_cast<int>(gGameSession_67E8E0.field_490_frags_list[i]);
        const int points = static_cast<int>(gGameSession_67E8E0.field_49C_points_list[i]);
        out += name;
        out += "  ";
        out += std::to_string(frags);
        out += " frags  $";
        out += std::to_string(points);
        out += '\n';
    }
}

void SetOverlayOpen(bool open)
{
    SetMenuOpen(open);
}

void SendChatMessage(const std::string& text)
{
    for (const char ch : text)
    {
        if (ch >= 0x20 && ch < 0x7F)
        {
            PushChatChar(static_cast<uint16_t>(ch));
        }
    }
    PushChatChar('\r');
}

} // namespace PortReg2Multiplayer
