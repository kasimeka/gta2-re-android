// Internal interfaces between the port's platform, input and render layers.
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

// exports.cpp: name -> renderer/video function, for GetProcAddress.
FARPROC gta2_port_find_export(const char* name);

// render: frames presented so far (the main loop yields after each one).
uint32_t gta2_port_present_count();
double gta2_port_now_ms();
}
