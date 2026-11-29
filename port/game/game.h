#pragma once
// Engine lifecycle state that other slices read or change.

namespace PortGame
{
bool IsStarted();
void SetPaused(bool paused);
} // namespace PortGame
