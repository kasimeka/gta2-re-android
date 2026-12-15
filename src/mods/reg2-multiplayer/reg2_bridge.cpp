#include "mods/reg2-multiplayer/reg2_bridge.h"

#include "mods/reg2-multiplayer/adapter.h"
#include "mods/reg2-multiplayer/menu.h"
#include "mods/reg2-multiplayer/overlay.h"
#include "mods/reg2-multiplayer/smoothing.h"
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
    [[maybe_unused]] const AllocCheck::Exempt netcode;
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
        std::string err;
        const auto status = reg2client::PollJoin(nullptr, &err); // Play boots the welcomed game itself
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
        Smoothing::Clear();
        reg2client::Play();
        EmitState(SessionEventKind::Connected, port, host, false, {});
        return true;
    }

    return false;
}

void OnAfterTick()
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    if (reg2client::gPortNetAfterTickHook != nullptr)
    {
        reg2client::gPortNetAfterTickHook();
    }
}

void OnIdle()
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    if (reg2client::gPortIdleHook != nullptr)
    {
        reg2client::gPortIdleHook();
    }
}

void DrawOverlay()
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    if (reg2client::gPortDrawOverlay != nullptr) // set while a network game plays
    {
        DrawNetOverlay();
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
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::gPortNextNetworkGame != nullptr && reg2client::gPortNextNetworkGame();
}

auto OnLeaveNetworkGame() -> int
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    const int page = reg2client::Leave();
    Smoothing::Clear();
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
    [[maybe_unused]] const AllocCheck::Exempt netcode;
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

void SetOverlayOpen(bool open)
{
    SetMenuOpen(open);
}

} // namespace PortReg2Multiplayer
