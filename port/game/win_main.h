#pragma once
// What the patched WinMain_5E53F0 returns once the game is set up and its loop is left to Gta2Port_RunLoopSlice.
// Its other returns are the original exit codes (0, -1), which this must not equal.
constexpr int kGta2PortWinMainRunning = 0x7FFFFFFF;
