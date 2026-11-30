// GetProcAddress table: the names the game looks up in d3ddll.dll and
// dmavideo.dll, mapped to the port's implementations.
//
// Every entry is static_cast to the game's own function-pointer typedef, so a
// signature mismatch fails the build instead of corrupting the call at run time.
#include "rendering/rendering.h"

#include <3rdParty/GTA2Hax/d3ddll/d3ddll.hpp>
#include <3rdParty/GTA2Hax/DmaVideo/DmaVideo.hpp>
#include <algorithm>
#include <array>
#include <cstring>
#include <windows.h>
#include <types.hpp>

#include "gbh_graphics.hpp"

extern "C" {
void CC ConvertColourBank(BYTE*);
auto CC DrawLine(s32, s32, s32, s32, s32) -> s32;
void CC SetShadeTableA(s32, s32, s32, s32, s32);
auto CC MakeScreenTable(s32, s32, u32) -> s32*;
auto CC gbh_AddLight(SLight*) -> s32;
void CC gbh_AssignPalette(STexture*, s32);
void CC gbh_BeginLevel();
void CC gbh_BeginScene();
auto CC gbh_BlitBuffer(s32, s32, s32, s32, s32, s32) -> s32;
auto CC gbh_BlitImage(s32, s32, s32, s32, s32, s32, s32) -> s32;
void CC gbh_CloseDLL();
void CC gbh_CloseScreen(SVideo*);
auto CC gbh_Convert16BitGraphic(s32, u32, WORD*, s32) -> u32;
auto CC gbh_ConvertColour(u8, u8, u8) -> u32;
auto CC gbh_DrawFlatRect(Vert*, s32) -> s32;
void CC gbh_DrawQuad(s32, STexture*, Vert*, s32);
void CC gbh_DrawQuadClipped(s32, s32, s32, s32, s32);
auto CC gbh_DrawTile(u32, STexture*, Vert*, u8) -> s32;
auto CC gbh_DrawTilePart(u32, STexture*, Vert*, s32) -> s32;
void CC gbh_DrawTriangle(s32, STexture*, Vert*, u8);
void CC gbh_EndLevel();
void CC gbh_EndScene();
auto CC gbh_FreeImageTable() -> s32;
void CC gbh_FreePalette(s32);
void CC gbh_FreeTexture(STexture*);
auto CC gbh_GetGlobals() -> u32*;
auto CC gbh_GetUsedCache(s32) -> s32;
auto CC gbh_Init(s32) -> s32;
auto CC gbh_InitDLL(SVideo*) -> u32;
auto CC gbh_InitImageTable(s32) -> s32;
auto CC gbh_LoadImage(SImage*) -> s32;
auto CC gbh_LockTexture(STexture*) -> STexture*;
void CC gbh_Plot(f32, f32, s32, s32);
auto CC gbh_PrintBitmap(s32, s32) -> s32;
auto CC gbh_RegisterPalette(s32, DWORD*) -> u32;
auto CC gbh_RegisterTexture(s32, s32, BYTE*, s32, char_type) -> STexture*;
void CC gbh_ResetLights();
void CC gbh_SetAmbient(float);
auto CC gbh_SetCamera(float, float, float, float) -> s32;
auto CC gbh_SetColourDepth() -> s32;
void CC gbh_SetWindow(float, float, float, float);
auto CC gbh_UnlockTexture(STexture*) -> STexture*;
}

namespace
{
struct Export
{
    const char* name;
    FARPROC fn;
};

// FARPROC is Win32's untyped function pointer: the game casts each entry back to its own typedef before calling.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wcast-function-type-mismatch"
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): GetProcAddress hands out every export as a FARPROC
#define GBH(name, type)                                                                                                \
    Export                                                                                                             \
    {                                                                                                                  \
        #name, reinterpret_cast<FARPROC>(static_cast<type>(&(name)))                                                   \
    }

const auto kExports = std::to_array<Export>({
    GBH(ConvertColourBank, T_ConvertColourBank),
    GBH(DrawLine, T_DrawLine),
    GBH(SetShadeTableA, T_SetShadeTableA),
    GBH(MakeScreenTable, T_MakeScreenTable),
    GBH(gbh_AddLight, T_gbh_AddLight),
    GBH(gbh_AssignPalette, T_gbh_AssignPalette),
    GBH(gbh_BeginLevel, T_gbh_BeginLevel),
    GBH(gbh_BeginScene, T_gbh_BeginScene),
    GBH(gbh_BlitBuffer, T_gbh_BlitBuffer),
    GBH(gbh_BlitImage, T_gbh_BlitImage),
    GBH(gbh_CloseDLL, T_gbh_CloseDLL),
    GBH(gbh_CloseScreen, T_gbh_CloseScreen),
    GBH(gbh_Convert16BitGraphic, T_gbh_Convert16BitGraphic),
    GBH(gbh_ConvertColour, T_gbh_ConvertColour),
    GBH(gbh_DrawFlatRect, T_gbh_DrawFlatRect),
    GBH(gbh_DrawQuad, T_gbh_DrawQuad),
    GBH(gbh_DrawQuadClipped, T_gbh_DrawQuadClipped),
    GBH(gbh_DrawTile, T_gbh_DrawTile),
    GBH(gbh_DrawTilePart, T_gbh_DrawTilePart),
    GBH(gbh_DrawTriangle, T_gbh_DrawTriangle),
    GBH(gbh_EndLevel, T_gbh_EndLevel),
    GBH(gbh_EndScene, T_gbh_EndScene),
    GBH(gbh_FreeImageTable, T_gbh_FreeImageTable),
    GBH(gbh_FreePalette, T_gbh_FreePalette),
    GBH(gbh_FreeTexture, T_gbh_FreeTexture),
    GBH(gbh_GetGlobals, T_gbh_GetGlobals),
    GBH(gbh_GetUsedCache, T_gbh_GetUsedCache),
    GBH(gbh_Init, T_gbh_Init),
    GBH(gbh_InitDLL, T_gbh_InitDLL),
    GBH(gbh_InitImageTable, T_gbh_InitImageTable),
    GBH(gbh_LoadImage, T_gbh_LoadImage),
    GBH(gbh_LockTexture, T_gbh_LockTexture),
    GBH(gbh_Plot, T_gbh_Plot),
    GBH(gbh_PrintBitmap, T_gbh_PrintBitmap),
    GBH(gbh_RegisterPalette, T_gbh_RegisterPalette),
    GBH(gbh_RegisterTexture, T_gbh_RegisterTexture),
    GBH(gbh_ResetLights, T_gbh_ResetLights),
    GBH(gbh_SetAmbient, T_gbh_SetAmbient),
    GBH(gbh_SetCamera, T_gbh_SetCamera),
    GBH(gbh_SetColourDepth, T_gbh_SetColourDepth),
    GBH(gbh_SetWindow, T_gbh_SetWindow),
    GBH(gbh_UnlockTexture, T_gbh_UnlockTexture),
    GBH(Vid_GetVersion, T_Vid_GetVersion),
    GBH(Vid_Init_SYS, T_Vid_Init_SYS),
    GBH(Vid_CheckMode, T_Vid_CheckMode),
    GBH(Vid_FindMode, T_Vid_FindMode),
    GBH(Vid_FindFirstMode, T_Vid_FindFirstMode),
    GBH(Vid_FindNextMode, T_Vid_FindNextMode),
    GBH(Vid_CloseScreen, T_Vid_CloseScreen),
    GBH(Vid_SetMode, T_Vid_SetMode),
    GBH(Vid_FlipBuffers, T_Vid_FlipBuffers),
    GBH(Vid_ReleaseSurface, T_Vid_ReleaseSurface),
    GBH(Vid_GrabSurface, T_Vid_GrabSurface),
    GBH(Vid_ShutDown_SYS, T_Vid_ShutDown_SYS),
    GBH(Vid_EnableWrites, T_Vid_EnableWrites),
    GBH(Vid_DisableWrites, T_Vid_DisableWrites),
    GBH(Vid_GetSurface, T_Vid_GetSurface),
    GBH(Vid_FreeSurface, T_Vid_FreeSurface),
    GBH(Vid_ClearScreen, T_Vid_ClearScreen),
    GBH(Vid_InitDLL, T_Vid_InitDLL),
    GBH(Vid_FindDevice, T_Vid_FindDevice),
    GBH(Vid_SetDevice, T_Vid_SetDevice),
    GBH(Vid_WindowProc, T_Vid_WindowProc),
    GBH(Vid_SetGamma, T_Vid_SetGamma),
});
#undef GBH
// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
#pragma clang diagnostic pop
} // namespace

auto PortRendering::FindExport(const char* name) -> FARPROC
{
    const auto* const found =
        std::ranges::find_if(kExports, [name](const Export& entry) { return strcmp(entry.name, name) == 0; });
    return found == kExports.end() ? nullptr : found->fn;
}
