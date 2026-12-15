// NetPlay and NetUi offline, built when no netcode is (the reg2-multiplayer mod's net_classes.cpp delegates them to
// reg2client): no session to join, one player, nothing sent or received.
// NOLINTBEGIN(readability-convert-member-functions-to-static,cppcoreguidelines-pro-type-member-init):
// upstream declares these classes and members
// cppcheck-suppress-file functionStatic ; upstream declares them members
#include <types.hpp>
#include <windows.h>
#include "NetUi.hpp"
#include "NetPlay.hpp"

#include <algorithm>

NetPlay gNetPlay_7071E8;

NetPlay::NetPlay() = default;
NetPlay::~NetPlay() = default;

NetUi::NetUi() = default;
NetUi::~NetUi() = default;

auto NetUi::cb_FillSessionList_519D30(NetUi* /*pThis*/, Network_NameList* /*pSessions*/) -> s32
{
    return 0;
}
auto NetUi::ShowNetworkUiBlocking_519BD0(HINSTANCE /*hInstance*/) -> s32
{
    return 0;
}
void NetUi::CopyGameSettings_51C7F0(NetworkGameSettings* /*pSettings*/)
{
}
auto NetUi::GetMapName_51CA10() -> char_type*
{
    return nullptr;
}
auto NetUi::GetMapStyName_51CA50() -> char_type*
{
    return nullptr;
}
auto NetUi::GetMapScrName_51CA90() -> char_type*
{
    return nullptr;
}

auto NetPlay::InitializeConnection_51E5C0() -> s32
{
    return 0;
}
auto NetPlay::WaitForPlayersSync_5213E0() -> bool
{
    return true;
}
auto NetPlay::DeletePlayerFromGroup_521000(u32 /*idx*/) -> s32
{
    return 0;
}
void NetPlay::Disconnect_520D10()
{
}
auto NetPlay::CountActivePlayers_521350() -> s32
{
    const auto inUse = std::ranges::count_if(field_758_n2.field_10_players,
                                             [](const Network_Player& player) { return player.field_0_in_use != 0; });
    return std::max(static_cast<s32>(inUse), 1);
}
void NetPlay::GetPlayerName_521100(wchar_t* Destination, u32 /*idx*/)
{
    if (Destination != nullptr)
    {
        *Destination = 0;
    }
}
auto NetPlay::ReceiveGameMessage_521890(Network_Buffer* /*pOut*/, s32* /*pPlayerIdx*/, u32* /*packet_subtype*/) -> bool
{
    return false;
}
auto NetPlay::SendGiveUp_521DB0(s32 /*value*/) -> s32
{
    return 0;
}
auto NetPlay::SendPlayerIsQuitting_521D20() -> s32
{
    return 0;
}
void NetPlay::SendToAll_521B20(Network_Buffer* /*pSendData*/)
{
}
auto NetPlay::SendToPlayer_521630(Network_Buffer* /*pSendData*/, s32 /*player_idx*/, char_type /*delayed_ticks*/) -> s32
{
    return 0;
}
void NetPlay::SetExitGameCallBack_521330(s32 /*pFunc*/, Game* /*pGame*/)
{
}
auto NetPlay::SetProtoAndConnection_51DAE0(GUID* /*pProtocolGuid*/, Network_Buffer* /*pUseThisConnection*/) -> s32
{
    return 0;
}
// NOLINTEND(readability-convert-member-functions-to-static,cppcoreguidelines-pro-type-member-init)
