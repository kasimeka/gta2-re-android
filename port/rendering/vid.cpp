// The DMA video driver interface (dmavideo.dll) for Android.
//
// One device and one 640x480 mode: the game renders in its reference space
// and the GLES3 renderer scales the result to the surface. For widescreen,
// Kotlin sets a wider view (RenderingNative.setViewWidth); the screen
// rectangle reported to the game is then that wide, still 480 high.
// Presenting a frame hands the draw list to the renderer (rendering/frame.cpp).
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <types.hpp>
#include <windows.h>

#include "3rdParty/GTA2Hax/DmaVideo/DmaVideo.hpp"
#include "rendering/frame_list.h"
#include "rendering/gl_renderer.h"
#include "rendering/view.h"
#include "rendering/view_settings.h"
#include "Game.hpp"
#include "winmain.hpp"

namespace
{
SVideo* gVideo = nullptr;
SVideoFunctions* gFuncs = nullptr;
s32 gEnumIdx = 0;
constexpr u32 kDriverVersion = 0x3FE7AE14;
SVidVersion gVersion = {.mVersion = kDriverVersion, .mVersionString = "GTA2 Android port video driver"};
constexpr s32 kModeId = 1;
// The one mode the game sees: the 640x480 reference box, 16-bit.
constexpr s32 kModeWidth = RefWidth::kMin;
constexpr s32 kModeBits = 16;
// Flag the original driver sets on every SVideo it creates.
constexpr u16 kInitFlags = 0x200;
// RGB 5:6:5 component widths, read by the Bink path.
constexpr u32 kRgb565Wide = 6;
constexpr u32 kRgb565Narrow = 5;
// Read-only, handed out through the driver's non-const pointers: the game only reads the device's flags
// (Vid_FindDevice_5D9290) and never asks for the mode.
constexpr SDisplayMode kMode = {
    .field_0_display_mode_idx = kModeId,
    .field_4_deviceId = 0,
    .field_8_width = kModeWidth,
    .field_C_height = kRefRows,
    .field_10_pitch = kModeWidth * (kModeBits / 8),
    .field_14_rgb_bit_count = kModeBits,
    .field_18 = {},
    .field_38_pnext = nullptr,
    .field_3C = 0,
};
constexpr SDevice kDevice = {
    .field_0_id = 1,
    .field_4_flags = 1, // keeps the game from minimising on focus loss
    .field_8_driver_name = nullptr,
    .field_C_driver_desc = nullptr,
    .field_10_next_ptr = nullptr,
    .field_14_pDeviceGuid = nullptr,
    .field_18_guid = {},
    .field_28_dwVidMemTotal = 0,
    .field_2C_end_buffer = 0,
};
RefWidth gViewWidth = RefWidth::Classic();
} // namespace

auto PortView::Width() -> RefWidth
{
    return gViewWidth;
}

// Can change at any time (window resize, full screen): the screen rectangle is updated and a running game re-applies
// its screen size, as the original does after a mode change. Called between frames.
void PortView::SetWidth(int32_t requested)
{
    const RefWidth width = RefWidth::Nearest(requested);
    if (width == gViewWidth)
    {
        return;
    }
    gViewWidth = width;
    if ((gVideo != nullptr) && (gVideo->field_48_rect_right != 0U))
    {
        gVideo->field_48_rect_right = static_cast<u32>(gViewWidth.Pixels());
    }
    if (gGame_0x40_67E008 != nullptr)
    {
        gCachedScreenDimension_706C58 = 0; // the original only re-applies on a height change
        UpdateGameScreenSize_5D8E00();
    }
}

extern "C" {

auto CC Vid_GetVersion() -> SVidVersion*
{
    return &gVersion;
}

auto CC Vid_InitDLL(HINSTANCE /*unused*/, SVideoFunctions* funcs) -> s32
{
    gFuncs = funcs;
    return 0;
}

auto CC Vid_Init_SYS(HINSTANCE param1, u16 flags) -> SVideo*
{
    // Ownership passes to the game, which hands the SVideo back to Vid_ShutDown_SYS.
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): a C struct of the driver API
    gVideo = static_cast<SVideo*>(calloc(1, sizeof(SVideo)));
    GTA2_ASSERT(gVideo != nullptr, "SVideo allocation failed");
    gVideo->field_0 = 1;
    gVideo->field_4_flags = flags | kInitFlags;
    gVideo->field_14_display_mode_count_2_q = 1;
    gVideo->field_18_num_guids = 2;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the driver keeps the 32-bit HINSTANCE
    gVideo->field_78 = static_cast<u32>(reinterpret_cast<uintptr_t>(param1));
    gVideo->field_84_from_initDLL = gFuncs;
    gVideo->field_1C_num_display_modes = 1;
    return gVideo;
}

void CC Vid_ShutDown_SYS(SVideo* video)
{
    if (video == gVideo)
    {
        gVideo = nullptr;
    }
    free(video); // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): allocated by Vid_Init_SYS
}

// cppcheck-suppress constParameterPointer ; the driver interface fixes the signature
auto CC Vid_CheckMode(SVideo* video, s32 width, s32 height, s32 /*unused*/) -> s32
{
    return (video != nullptr) && width == kModeWidth && height == kRefRows ? kModeId : 0;
}

auto CC Vid_FindDevice(SVideo* /*unused*/, s32 /*unused*/) -> SDevice*
{
    return const_cast<SDevice*>(&kDevice); // NOLINT(cppcoreguidelines-pro-type-const-cast): see kDevice
}

auto CC Vid_SetDevice(SVideo* /*unused*/, s32 /*unused*/) -> s32
{
    return 0;
}

// cppcheck-suppress constParameterPointer ; the driver interface fixes the signature
auto CC Vid_FindMode(SVideo* video, s32 modeId) -> SDisplayMode*
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): see kMode
    return (video != nullptr) && modeId == kModeId ? const_cast<SDisplayMode*>(&kMode) : nullptr;
}

auto CC Vid_FindFirstMode(SVideo* video, s32 /*unused*/) -> s32
{
    gEnumIdx = 0;
    return Vid_FindNextMode(video);
}

// cppcheck-suppress constParameterPointer ; the driver interface fixes the signature
auto CC Vid_FindNextMode(SVideo* video) -> s32
{
    if ((video == nullptr) || gEnumIdx >= 1)
    {
        return 0;
    }
    return ++gEnumIdx;
}

auto CC Vid_SetMode(SVideo* video, HWND hwnd, s32 /*unused*/) -> s32
{
    if (video == nullptr)
    {
        return 1;
    }
    video->field_8_found_width = kModeWidth;
    video->field_C_found_height = kRefRows;
    video->field_10_found_rgb_bit_count = kModeBits;
    video->field_48_rect_right = static_cast<u32>(gViewWidth.Pixels());
    video->field_4C_rect_bottom = kRefRows;
    video->field_5C = kRgb565Narrow;
    video->field_60_g = kRgb565Wide;
    video->field_64_r = kRgb565Narrow;
    video->field_68_b = kRgb565Narrow;
    video->field_6C = kRgb565Narrow;
    video->field_4C0_hwnd = hwnd;
    return 0;
}

void CC Vid_CloseScreen(SVideo* /*unused*/)
{
}
void CC Vid_GrabSurface(SVideo* /*unused*/)
{
}
void CC Vid_ReleaseSurface(SVideo* /*unused*/)
{
}
auto CC Vid_EnableWrites(SVideo* /*unused*/) -> s32
{
    return 0;
}
auto CC Vid_DisableWrites(SVideo* /*unused*/) -> s32
{
    return 0;
}
auto CC Vid_GetSurface(SVideo* /*unused*/) -> s32
{
    return 0;
}
auto CC Vid_FreeSurface(SVideo* /*unused*/) -> s32
{
    return 0;
}

void CC Vid_FlipBuffers(SVideo* /*unused*/)
{
    gta2_frame_present();
}

auto CC Vid_ClearScreen(SVideo* /*unused*/, u8 r, u8 g, u8 b, s32 left, s32 top, s32 right, s32 bottom) -> s32
{
    gta2_frame_clear(r, g, b, left, top, right, bottom);
    return 0;
}

// The game passes one value for all three channels (Frontend.cpp SetGamma_5D9910).
auto CC Vid_SetGamma(SVideo* /*unused*/, f32 gamma, f32 /*unused*/, f32 /*unused*/) -> s32
{
    gta2_gl_set_gamma(gamma);
    return 1;
}

auto CC Vid_WindowProc(SVideo* /*unused*/, HWND /*unused*/, u32 /*unused*/, WPARAM /*unused*/, LPARAM /*unused*/) -> s32
{
    return 0;
}

} // extern "C"
