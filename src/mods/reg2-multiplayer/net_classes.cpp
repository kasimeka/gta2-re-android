// NetPlay and NetUi delegated to reg2client (port/network/net_stub.cpp is built instead without this slice).
// NOLINTBEGIN(readability-convert-member-functions-to-static,cppcoreguidelines-pro-type-member-init):
// upstream declares these classes and members
// cppcheck-suppress-file functionStatic ; upstream declares them members
#include <types.hpp>
#include <windows.h>
#include "NetUi.hpp"
#include "NetPlay.hpp"

#include "common/alloc_check.h"
#include "mods/reg2-multiplayer/adapter.h"
#include "reg2client/game_generated.hpp"
#include "reg2client/netplay.hpp"

NetPlay gNetPlay_7071E8;

NetPlay::NetPlay()
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    PortReg2Multiplayer::InitReg2Client();
    reg2client::GameNetPlay::Construct(reg2client::NetPlayPtr(this));
}
NetPlay::~NetPlay() = default;

NetUi::NetUi() = default;
NetUi::~NetUi() = default;

auto NetUi::cb_FillSessionList_519D30(NetUi* pThis, Network_NameList* pSessions) -> s32
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::cb_FillSessionList(pThis, pSessions);
}
auto NetUi::ShowNetworkUiBlocking_519BD0(HINSTANCE hInstance) -> s32
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::ShowNetworkUiBlocking(hInstance);
}
void NetUi::CopyGameSettings_51C7F0(NetworkGameSettings* pSettings)
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    reg2client::GameNetUi::CopyGameSettings(reg2client::NetworkGameSettingsPtr(pSettings));
}
auto NetUi::GetMapName_51CA10() -> char_type*
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::GetMapName();
}
auto NetUi::GetMapStyName_51CA50() -> char_type*
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::GetMapStyName();
}
auto NetUi::GetMapScrName_51CA90() -> char_type*
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::GetMapScrName();
}

auto NetPlay::InitializeConnection_51E5C0() -> s32
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::InitializeConnection();
}
auto NetPlay::WaitForPlayersSync_5213E0() -> bool
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::WaitForPlayersSync();
}
auto NetPlay::DeletePlayerFromGroup_521000(u32 idx) -> s32
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::DeletePlayerFromGroup(idx);
}
void NetPlay::Disconnect_520D10()
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    reg2client::GameNetPlay::Disconnect();
}
auto NetPlay::CountActivePlayers_521350() -> s32
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::CountActivePlayers();
}
void NetPlay::GetPlayerName_521100(wchar_t* Destination, u32 idx)
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    reg2client::GameNetPlay::GetPlayerName(Destination, idx);
}
auto NetPlay::ReceiveGameMessage_521890(Network_Buffer* pOut, s32* pPlayerIdx, u32* packet_subtype) -> bool
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::ReceiveGameMessage(pOut, pPlayerIdx, packet_subtype);
}
auto NetPlay::SendGiveUp_521DB0(s32 value) -> s32
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::SendGiveUp(value);
}
auto NetPlay::SendPlayerIsQuitting_521D20() -> s32
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::SendPlayerIsQuitting();
}
void NetPlay::SendToAll_521B20(Network_Buffer* pSendData)
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    reg2client::GameNetPlay::SendToAll(pSendData);
}
auto NetPlay::SendToPlayer_521630(Network_Buffer* pSendData, s32 player_idx, char_type delayed_ticks) -> s32
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::SendToPlayer(pSendData, player_idx, delayed_ticks);
}
void NetPlay::SetExitGameCallBack_521330(s32 pFunc, Game* pGame)
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    reg2client::GameNetPlay::SetExitGameCallBack(pFunc, reg2client::GamePtr(pGame));
}
auto NetPlay::SetProtoAndConnection_51DAE0(GUID* pProtocolGuid, Network_Buffer* pUseThisConnection) -> s32
{
    [[maybe_unused]] const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::SetProtoAndConnection(pProtocolGuid, pUseThisConnection);
}
// NOLINTEND(readability-convert-member-functions-to-static,cppcoreguidelines-pro-type-member-init)
