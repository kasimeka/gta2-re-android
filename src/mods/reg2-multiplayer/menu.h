// The in-game MP menu (the MP button): the scoreboard in the top half, the radar's map forced open below it.
#pragma once

namespace PortReg2Multiplayer
{
// UI thread (the MP button) or game thread
void SetMenuOpen(bool open);
// Game::Draw, through DrawOverlay: the scoreboard while the menu is open
void DrawMenu();
} // namespace PortReg2Multiplayer
