// The shared Win32 shim and clock, as the port's slices call them.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <windows.h>

// Messages waiting for the game's next PeekMessage loop, at most. Every loop slice empties the queue; before a
// refresh's first slice the controls slice posts a bounded number (it checks its bound against this one); the rest
// is slack for the game's own few.
constexpr size_t kMaxMessages = 1024;

extern "C" {
// win32_shim.cpp: game thread only; asserts the queue holds fewer than kMaxMessages.
void gta2_port_post_message(UINT msg, WPARAM wp, LPARAM lp);

// win32_shim.cpp: the in-memory registry the game reads.
void gta2_port_reg_set_dword(const char* path, const char* name, DWORD value);
void gta2_port_reg_set_string(const char* path, const char* name, const char* value);
void gta2_port_reg_delete(const char* path, const char* name);
// win32_shim.cpp: the keyboard layout GetKeyboardLayoutNameA reports, as a Windows language id; US English until set.
void gta2_port_set_keyboard_layout(uint16_t languageId);

// crt_compat.cpp: monotonic milliseconds.
double gta2_port_now_ms();
}

namespace Win32Shim
{
// Name -> function, for GetProcAddress on the game's renderer and video DLLs; nullptr if not exported.
using ExportLookup = FARPROC (*)(const char* name);

// Called once by the host at load, before the game can call GetProcAddress.
void SetExportLookup(ExportLookup lookup);
} // namespace Win32Shim
