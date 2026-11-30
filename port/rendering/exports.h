#pragma once
#include <windows.h>

namespace PortRendering
{
// The port's function for a name the game looks up in d3ddll.dll or dmavideo.dll; nullptr if there is none.
FARPROC FindExport(const char* name);
} // namespace PortRendering
