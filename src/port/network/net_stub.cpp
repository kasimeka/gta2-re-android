// NetPlay and NetUi: delegates to reg2client when REG2_MULTIPLAYER is on, offline stubs when off.
// NOLINTBEGIN(readability-convert-member-functions-to-static,cppcoreguidelines-pro-type-member-init,cppcoreguidelines-pro-bounds-pointer-arithmetic):
// upstream declares these classes and members
#include <types.hpp>
#include <windows.h>
#include "NetUi.hpp"
#include "NetPlay.hpp"

#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
#include "common/alloc_check.h"
#include "mods/reg2-multiplayer/adapter.h"
#include "reg2client/netplay.hpp"
#endif

NetPlay gNetPlay_7071E8;

NetPlay::NetPlay()
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    PortReg2Multiplayer::InitReg2Client();
    reg2client::GameNetPlay::Construct(reg2client::NetPlayPtr(this));
#endif
}
NetPlay::~NetPlay() = default;

NetUi::NetUi() = default;
NetUi::~NetUi() = default;

auto NetUi::cb_FillSessionList_519D30(NetUi* ui, Network_NameList* names) -> s32
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::cb_FillSessionList(ui, names);
#else
    (void)ui;
    (void)names;
    return 0;
#endif
}
auto NetUi::ShowNetworkUiBlocking_519BD0(HINSTANCE instance) -> s32
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::ShowNetworkUiBlocking(instance);
#else
    (void)instance;
    return 0;
#endif
}
void NetUi::CopyGameSettings_51C7F0(NetworkGameSettings* settings)
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    reg2client::GameNetUi::CopyGameSettings(reg2client::NetworkGameSettingsPtr(settings));
#else
    (void)settings;
#endif
}
auto NetUi::GetMapName_51CA10() -> char_type*
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::GetMapName();
#else
    return nullptr;
#endif
}
auto NetUi::GetMapStyName_51CA50() -> char_type*
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::GetMapStyName();
#else
    return nullptr;
#endif
}
auto NetUi::GetMapScrName_51CA90() -> char_type*
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetUi::GetMapScrName();
#else
    return nullptr;
#endif
}

auto NetPlay::InitializeConnection_51E5C0() -> s32
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::InitializeConnection();
#else
    return 0;
#endif
}
auto NetPlay::WaitForPlayersSync_5213E0() -> bool
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::WaitForPlayersSync();
#else
    return true;
#endif
}
auto NetPlay::DeletePlayerFromGroup_521000(u32 player) -> s32
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::DeletePlayerFromGroup(player);
#else
    (void)player;
    return 0;
#endif
}
void NetPlay::Disconnect_520D10()
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    reg2client::GameNetPlay::Disconnect();
#endif
}
auto NetPlay::CountActivePlayers_521350() -> s32
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::CountActivePlayers();
#else
    s32 count = 0;
    for (u32 i = 0; i < GTA2_COUNTOF(field_758_n2.field_10_players); ++i)
    {
        if (field_758_n2.field_10_players[i].field_0_in_use != 0)
        {
            ++count;
        }
    }
    return count > 0 ? count : 1;
#endif
}
void NetPlay::GetPlayerName_521100(wchar_t* Destination, u32 player)
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    reg2client::GameNetPlay::GetPlayerName(Destination, player);
#else
    (void)player;
    if (Destination != nullptr)
    {
        Destination[0] = 0;
    }
#endif
}
auto NetPlay::ReceiveGameMessage_521890(Network_Buffer* buffer, s32* from, u32* size) -> bool
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::ReceiveGameMessage(buffer, from, size);
#else
    (void)buffer;
    (void)from;
    (void)size;
    return false;
#endif
}
auto NetPlay::SendGiveUp_521DB0(s32 player) -> s32
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::SendGiveUp(player);
#else
    (void)player;
    return 0;
#endif
}
auto NetPlay::SendPlayerIsQuitting_521D20() -> s32
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::SendPlayerIsQuitting();
#else
    return 0;
#endif
}
void NetPlay::SendToAll_521B20(Network_Buffer* buffer)
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    reg2client::GameNetPlay::SendToAll(buffer);
#else
    (void)buffer;
#endif
}
auto NetPlay::SendToPlayer_521630(Network_Buffer* buffer, s32 player, char_type flags) -> s32
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::SendToPlayer(buffer, player, flags);
#else
    (void)buffer;
    (void)player;
    (void)flags;
    return 0;
#endif
}
void NetPlay::SetExitGameCallBack_521330(s32 kind, Game* game)
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    reg2client::GameNetPlay::SetExitGameCallBack(kind, reg2client::GamePtr(game));
#else
    (void)kind;
    (void)game;
#endif
}
auto NetPlay::SetProtoAndConnection_51DAE0(GUID* guid, Network_Buffer* buffer) -> s32
{
#if defined(GTA2_REG2_MULTIPLAYER) && GTA2_REG2_MULTIPLAYER
    const AllocCheck::Exempt netcode;
    return reg2client::GameNetPlay::SetProtoAndConnection(guid, buffer);
#else
    (void)guid;
    (void)buffer;
    return 0;
#endif
}
// NOLINTEND(readability-convert-member-functions-to-static,cppcoreguidelines-pro-type-member-init,cppcoreguidelines-pro-bounds-pointer-arithmetic)
