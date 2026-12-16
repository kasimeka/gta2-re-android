// The netcode's pause menu (reg2client's Host::menu) as this port has it: the game's quit prompt. In a network game the
// netcode keeps Escape from the game, whose own prompt the snapshots would undo, and hands it here instead: Escape
// opens the prompt, Return then leaves the game (the netcode's own way out), Escape again closes it. Game thread.
#pragma once
#include <cstdint>

namespace PortReg2Multiplayer::QuitPrompt
{
auto IsOpen() -> bool;
// A key pressed while it is open, or Escape while it is not; true when it was the prompt's
auto HandleKey(int32_t dik, uint16_t typed) -> bool;
// What was chosen, once: reg2client's menu choice (1: leave), 0 for nothing
auto TakeChoice() -> int32_t;
// Inside Game::Draw: the game's quit message, while open
void Draw();
// A game's end: closed, nothing chosen
void Clear();
} // namespace PortReg2Multiplayer::QuitPrompt
