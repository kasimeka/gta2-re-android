#pragma once
#include <cstdint>

namespace PortMultiplayer {

void ApplyPendingWelcome();
bool HasPendingMapChange();
void ApplyPendingMapChange();
void PollFrame(uint32_t localButtons);
void OnExitGame();
void ResetWorldSync();
void SetOverlayOpen(bool open);
void DrawOverlay();
bool AllowPlayerKill();
bool AllowKillNotice();
bool ShouldRunScriptCommand(uint16_t opcode);

}  // namespace PortMultiplayer
