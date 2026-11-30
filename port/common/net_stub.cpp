// Offline stubs for NetPlay and NetUi.
#include <windows.h>
#include "NetUi.hpp"
#include "NetPlay.hpp"

NetPlay gNetPlay_7071E8;

NetPlay::NetPlay()
{
}
NetPlay::~NetPlay()
{
}

NetUi::NetUi()
{
}
NetUi::~NetUi()
{
}
s32 NetUi::cb_FillSessionList_519D30(NetUi*, Network_NameList*)
{
    return 0;
}
s32 NetUi::ShowNetworkUiBlocking_519BD0(HINSTANCE)
{
    return 0;
}
void NetUi::CopyGameSettings_51C7F0(NetworkGameSettings*)
{
}
char_type* NetUi::GetMapName_51CA10()
{
    return nullptr;
}
char_type* NetUi::GetMapStyName_51CA50()
{
    return nullptr;
}
char_type* NetUi::GetMapScrName_51CA90()
{
    return nullptr;
}

s32 NetPlay::InitializeConnection_51E5C0()
{
    return 0;
}
bool NetPlay::WaitForPlayersSync_5213E0()
{
    return true;
}
s32 NetPlay::DeletePlayerFromGroup_521000(u32)
{
    return 0;
}
void NetPlay::Disconnect_520D10()
{
}
s32 NetPlay::CountActivePlayers_521350()
{
    return 1;
}
void NetPlay::GetPlayerName_521100(wchar_t* out, u32)
{
    if (out)
        out[0] = 0;
}
bool NetPlay::ReceiveGameMessage_521890(Network_Buffer*, s32*, u32*)
{
    return false;
}
s32 NetPlay::SendGiveUp_521DB0(s32)
{
    return 0;
}
s32 NetPlay::SendPlayerIsQuitting_521D20()
{
    return 0;
}
void NetPlay::SendToAll_521B20(Network_Buffer*)
{
}
s32 NetPlay::SendToPlayer_521630(Network_Buffer*, s32, char_type)
{
    return 0;
}
void NetPlay::SetExitGameCallBack_521330(s32, Game*)
{
}
s32 NetPlay::SetProtoAndConnection_51DAE0(GUID*, Network_Buffer*)
{
    return 0;
}
