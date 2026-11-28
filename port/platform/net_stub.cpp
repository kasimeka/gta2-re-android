// Offline stubs for NetPlay, ImGuiDebugDraw, and a few Win32 helpers.
#include <windows.h>
#include <cstring>
#include "Network_20324.hpp"
#include "NetPlay.hpp"

NetPlay gNetPlay_7071E8;
extern "C" s32 gGta2PortHideHudArrows = 0;

void ImGuiDebugDraw() {}

NetPlay::NetPlay() {}
NetPlay::~NetPlay() {}

Network_20324::Network_20324() {}
Network_20324::~Network_20324() {}
s32 Network_20324::cb_FillSessionList_519D30(Network_20324*, Network_NameList*) { return 0; }
s32 Network_20324::ShowNetworkUiBlocking_519BD0(HINSTANCE) { return 0; }
void Network_20324::CopyGameSettings_51C7F0(NetworkGameSettings*) {}
char_type* Network_20324::GetMapName_51CA10() { return nullptr; }
char_type* Network_20324::GetMapStyName_51CA50() { return nullptr; }
char_type* Network_20324::GetMapScrName_51CA90() { return nullptr; }

s32 NetPlay::InitializeConnection_51E5C0() { return 0; }
bool NetPlay::WaitForPlayersSync_5213E0() { return true; }

s32 NetPlay::DeletePlayerFromGroup_521000(u32) { return 0; }
void NetPlay::Disconnect_520D10() {}
s32 NetPlay::GetMaxPlayers_521350() { return 1; }
void NetPlay::GetPlayerName_521100(wchar_t* out, u32)
{
    if (out) out[0] = 0;
}
char_type NetPlay::ReceiveGameMessage_521890(Network_8*, s32*, u32*) { return 0; }
s32 NetPlay::SendGiveUp_521DB0(s32) { return 0; }
s32 NetPlay::SendKeepAlive_521D20() { return 0; }
void NetPlay::SendToAll_521B20(Network_8*) {}
s32 NetPlay::SendToPlayer_521630(Network_8*, s32, char_type) { return 0; }
void NetPlay::SetExitGameCallBack_521330(s32, Game_0x40*) {}
s32 NetPlay::SetProtoAndConnection_51DAE0(GUID*, Connection_Unknown*) { return 0; }

extern "C" {

HRESULT CoCreateInstance(REFCLSID, void*, DWORD, REFIID, LPVOID* ppv)
{
    if (ppv) *ppv = nullptr;
    return -1;
}

UINT GetDriveTypeA(LPCSTR)
{
    return 3; // DRIVE_FIXED
}

int WideCharToMultiByte(UINT, DWORD, LPCWSTR src, int srcLen, LPSTR dst, int dstLen, LPCSTR, LPBOOL)
{
    if (!src) return 0;
    int n = 0;
    while ((srcLen < 0 ? src[n] != 0 : n < srcLen))
    {
        if (dst && dstLen > 0 && n < dstLen)
        {
            dst[n] = static_cast<char>(src[n] & 0x7F);
        }
        ++n;
    }
    if (srcLen < 0)
    {
        if (dst && dstLen > 0 && n < dstLen) dst[n] = 0;
        ++n;
    }
    return n;
}

LPSTR lstrcatA(LPSTR dst, LPCSTR src)
{
    return strcat(dst, src);
}

} // extern "C"
