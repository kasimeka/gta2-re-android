#pragma once
// The game slice's side of the patched game loop (winmain.cpp, 03-android and 07-interpolation patches). The game's
// sources are gnu++17.
#include <stdint.h>

// What the patched WinMain_5E53F0 returns once the game is set up and its loop is left to Gta2Port_RunLoopSlice.
// Its other returns are the original exit codes (0, -1), which this must not equal.
constexpr int kGta2PortWinMainRunning = 0x7FFFFFFF;

// Where one Gta2Port_RunLoopSlice call left the game's loop. Ended is the loop seeing WM_QUIT; the game posts it
// only with code 0 (PostQuitMessage in winmain.cpp), so no code is carried.
enum class Gta2PortLoopStatus : int
{
    Running,
    Ended,
};

// One pass of the game's loop (03-android patch): a frontend or game frame, after any stage setup it is due.
extern "C" Gta2PortLoopStatus Gta2Port_RunLoopSlice();
// Before WinMain_5E53F0.
extern "C" void Gta2Port_StaticInit();
// The time the frame being drawn will be shown, in timeGetTime's milliseconds (both CLOCK_MONOTONIC): Swappy's
// presentation time, else now (game_thread.cpp). The interpolated loop steps the logic up to then and draws there, so
// motion keeps pace with the display rather than the draw.
extern "C" uint32_t gta2_port_frame_time_ms();

// The game is in its frontend (winmain.cpp).
extern bool bDoFrontEnd_626B68;
