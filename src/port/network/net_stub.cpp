// Offline stubs for NetPlay and NetUi.
// cppcheck-suppress-file functionStatic ; upstream declares these as members
// NOLINTBEGIN(readability-convert-member-functions-to-static,cppcoreguidelines-pro-type-member-init,cppcoreguidelines-pro-bounds-pointer-arithmetic):
// upstream declares these classes and members
#include <types.hpp>
#include <windows.h>
#include "NetUi.hpp"
#include "NetPlay.hpp"

NetPlay gNetPlay_7071E8;

NetPlay::NetPlay() = default;
NetPlay::~NetPlay() = default;

NetUi::NetUi() = default;
NetUi::~NetUi() = default;
auto NetUi::cb_FillSessionList_519D30(NetUi* /*unused*/, Network_NameList* /*unused*/) -> s32
{
    return 0;
}
auto NetUi::ShowNetworkUiBlocking_519BD0(HINSTANCE /*unused*/) -> s32
{
    return 0;
}
void NetUi::CopyGameSettings_51C7F0(NetworkGameSettings* /*unused*/)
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
auto NetPlay::DeletePlayerFromGroup_521000(u32 /*unused*/) -> s32
{
    return 0;
}
void NetPlay::Disconnect_520D10()
{
}
auto NetPlay::CountActivePlayers_521350() -> s32
{
    s32 count = 0;
    for (u32 i = 0; i < GTA2_COUNTOF(field_758_n2.field_10_players); ++i)
    {
        if (field_758_n2.field_10_players[i].field_0_in_use != 0)
        {
            ++count;
        }
    }
    return count > 0 ? count : 1;
}
void NetPlay::GetPlayerName_521100(wchar_t* Destination, u32 /*unused*/)
{
    if (Destination != nullptr)
    {
        Destination[0] = 0;
    }
}
auto NetPlay::ReceiveGameMessage_521890(Network_Buffer* /*unused*/, s32* /*unused*/, u32* /*unused*/) -> bool
{
    return false;
}
auto NetPlay::SendGiveUp_521DB0(s32 /*unused*/) -> s32
{
    return 0;
}
auto NetPlay::SendPlayerIsQuitting_521D20() -> s32
{
    return 0;
}
void NetPlay::SendToAll_521B20(Network_Buffer* /*unused*/)
{
}
auto NetPlay::SendToPlayer_521630(Network_Buffer* /*unused*/, s32 /*unused*/, char_type /*unused*/) -> s32
{
    return 0;
}
void NetPlay::SetExitGameCallBack_521330(s32 /*unused*/, Game* /*unused*/)
{
}
auto NetPlay::SetProtoAndConnection_51DAE0(GUID* /*unused*/, Network_Buffer* /*unused*/) -> s32
{
    return 0;
}
// NOLINTEND(readability-convert-member-functions-to-static,cppcoreguidelines-pro-type-member-init,cppcoreguidelines-pro-bounds-pointer-arithmetic)
