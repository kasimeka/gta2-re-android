// What the netcode shows over the frame, laid out for this port: its round and ping lines above the radar, its round
// panel, notices and connection warning as reG2 draws them, and its chat lines handed to the app, which shows them over
// the chat input.
#pragma once
#include <string>

namespace PortReg2Multiplayer
{
// Game::Draw, through DrawOverlay
void DrawNetOverlay();
// UI thread: the chat lines still showing, the oldest first, one a line ("" none)
void ChatLines(std::string& out);
} // namespace PortReg2Multiplayer
