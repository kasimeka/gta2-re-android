// Bink video stand-in. Opening a movie fails, which makes the game skip the intro and cut-scene movies the same way
// it does when a .bik file is missing; the intro is also switched off in the registry (settings/game_registry.h).
#include <types.hpp>
#include <windows.h>
#define BUILD_BINK
#include "3rdParty/bink.h"

extern "C" {
auto __stdcall BinkOpen(const char* /*unused*/, s32 /*unused*/) -> BINK*
{
    return nullptr;
}
void __stdcall BinkClose(BINK* /*unused*/)
{
}
void __stdcall BinkGetSummary(BINK* /*unused*/, void* /*unused*/)
{
}
auto __stdcall BinkDoFrame(BINK* /*unused*/) -> s32
{
    return 0;
}
void __stdcall BinkNextFrame(BINK* /*unused*/)
{
}
auto __stdcall BinkWait(BINK* /*unused*/) -> s32
{
    return 0;
}
auto __stdcall BinkCopyToBuffer(BINK* /*unused*/, void* /*unused*/, s32 /*unused*/, s32 /*unused*/, s32 /*unused*/,
                                s32 /*unused*/, s32 /*unused*/) -> s32
{
    return 0;
}
void __stdcall BinkSetSoundSystem(void* /*unused*/, s32 /*unused*/)
{
}
void __stdcall BinkSetIOSize(s32 /*unused*/)
{
}
auto __stdcall BinkOpenMiles(s32 /*unused*/) -> void*
{
    return nullptr;
}
auto __stdcall BinkBufferOpen(HWND /*unused*/, s32 /*unused*/, s32 /*unused*/, s32 /*unused*/) -> BINKBUFFER*
{
    return nullptr;
}
void __stdcall BinkBufferClose(BINKBUFFER* /*unused*/)
{
}
auto __stdcall BinkBufferLock(BINKBUFFER* /*unused*/) -> void*
{
    return nullptr;
}
void __stdcall BinkBufferUnlock(BINKBUFFER* /*unused*/)
{
}
void __stdcall BinkBufferBlit(BINKBUFFER* /*unused*/, void* /*unused*/, s32 /*unused*/)
{
}
void __stdcall BinkBufferSetDDPrimary(void* /*unused*/)
{
}
void __stdcall BinkBufferCheckWinPos(BINKBUFFER* /*unused*/, s32* /*unused*/, s32* /*unused*/)
{
}
void __stdcall BinkBufferSetOffset(BINKBUFFER* /*unused*/, s32 /*unused*/, s32 /*unused*/)
{
}
}
