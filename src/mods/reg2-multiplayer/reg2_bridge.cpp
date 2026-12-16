#include "mods/reg2-multiplayer/reg2_bridge.h"

#include "mods/reg2-multiplayer/adapter.h"
#include "mods/reg2-multiplayer/menu.h"
#include "mods/reg2-multiplayer/overlay.h"
#include "mods/reg2-multiplayer/quit_prompt.h"
#include "mods/reg2-multiplayer/smoothing.h"
#include "common/alloc_check.h"
#include "common/log.h"
#include "common/triple_buffer.h"
#include "controls/controls.h"
#include "reg2client/game_generated.hpp"
#include "reg2client/hooks.hpp"
#include "reg2client/session.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

namespace PortReg2Multiplayer
{
namespace
{

// The UI's last word to the game thread, which takes it on its next poll
enum class Command : uint8_t
{
    None,
    Join, // the request in gRequests
    Leave,
};

// Where a join is, the game thread's alone
enum class JoinPhase : uint8_t
{
    Idle,
    Polling,
    InGame,
};

std::atomic<SessionEventCallback> gEventCb{nullptr};
std::atomic<Command> gCommand{Command::None};
TripleBuffer<reg2client::JoinRequest> gRequests; // UI thread to the game thread
JoinPhase gPhase = JoinPhase::Idle;
std::string gActiveHost;
int gActivePort = 0;
constexpr int32_t kUsPerMs = 1000;
// What the steps so far fell short of the netcode's pace, under a millisecond (the game's clock counts whole ones)
int32_t gPaceCarryUs = 0;

void EmitState(SessionEventKind kind, int port, const std::string& host)
{
    if (const SessionEventCallback emit = gEventCb.load(std::memory_order_acquire))
    {
        emit(kind, port, host, false, {});
    }
}

// Game thread: the join's every change of phase, and what the app is told of it
void MoveTo(JoinPhase phase, SessionEventKind kind, const std::string& message)
{
    gPhase = phase;
    EmitState(kind, kind == SessionEventKind::Connected || kind == SessionEventKind::Error ? gActivePort : 0, message);
}

} // namespace

void SetSessionEventCallback(SessionEventCallback callback)
{
    gEventCb.store(callback, std::memory_order_release);
}

void StartHostSession(int port, const std::string& /*playerName*/)
{
    EmitState(SessionEventKind::Error, port, "reg2client is client-only; join a reG2 server");
}

void StartJoinSession(const std::string& host, int port, const std::string& playerName)
{
    gRequests.Back() = reg2client::JoinRequest{
        .host = host,
        .port = static_cast<uint16_t>(port > 0 && std::cmp_less_equal(port, std::numeric_limits<uint16_t>::max()) ? port
                                                                                                                  : 0),
        .name = playerName,
    };
    gRequests.Publish();
    gCommand.store(Command::Join, std::memory_order_release);
}

void StopSession()
{
    gCommand.store(Command::Leave, std::memory_order_release);
    EmitState(SessionEventKind::Idle, 0, "");
}

auto PollPendingJoin() -> bool
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    InitReg2Client();

    switch (gCommand.exchange(Command::None, std::memory_order_acq_rel))
    {
    case Command::Leave:
        reg2client::CancelJoin();
        gPhase = JoinPhase::Idle;
        return false;
    case Command::Join:
    {
        if (gPhase == JoinPhase::Polling)
        {
            reg2client::CancelJoin();
        }
        const reg2client::JoinRequest& req = gRequests.Latest();
        gActiveHost = req.host;
        gActivePort = req.port;
        std::string err;
        if (!reg2client::Join(req, &err))
        {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): printf-style log
            PortLog::Print(PortLog::Level::Error, "GTA2_MP", "reg2client::Join failed: %s", err.c_str());
            MoveTo(JoinPhase::Idle, SessionEventKind::Error, err.empty() ? "Join failed" : err);
            return false;
        }
        gPhase = JoinPhase::Polling;
        break;
    }
    case Command::None:
        break;
    }

    if (gPhase != JoinPhase::Polling)
    {
        return false;
    }
    std::string err;
    switch (reg2client::PollJoin(nullptr, &err)) // Play boots the welcomed game itself
    {
    case reg2client::JoinStatus::Waiting:
        return false;
    case reg2client::JoinStatus::Failed:
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): printf-style log
        PortLog::Print(PortLog::Level::Error, "GTA2_MP", "reg2client::PollJoin failed: %s", err.c_str());
        MoveTo(JoinPhase::Idle, SessionEventKind::Error, err.empty() ? "Connection failed" : err);
        return false;
    case reg2client::JoinStatus::Welcomed:
        break;
    }
    Smoothing::Clear();
    QuitPrompt::Clear();
    reg2client::Play();
    MoveTo(JoinPhase::InGame, SessionEventKind::Connected, gActiveHost);
    return true;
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
    // The results' map vote takes the arrows and Enter (reG2 turns a gamepad's d-pad and A into them): the touch
    // controls show the menu's arrows and OK while it is open
    PortControls::SetMenuOverGame(reg2client::gPortNetRoundPad == 2);
    if (reg2client::gPortDrawOverlay != nullptr) // set while a network game plays
    {
        DrawNetOverlay();
        QuitPrompt::Draw();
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
    QuitPrompt::Clear();
    const std::string& why = reg2client::LeftWhy();
    MoveTo(JoinPhase::Idle, why.empty() ? SessionEventKind::Idle : SessionEventKind::Error, why);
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

void SetOverlayOpen(bool open)
{
    SetMenuOpen(open);
}

} // namespace PortReg2Multiplayer
