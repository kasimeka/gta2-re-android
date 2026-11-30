#pragma once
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
