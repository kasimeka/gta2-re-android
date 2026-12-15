// Boundary adapters bridging gta2-re-android's decomp and Android platform to reg2client.
#pragma once

#include "reg2client/reg2client.hpp"

namespace PortReg2Multiplayer
{

auto BuildReg2Game() -> const reg2client::Game&;
auto BuildReg2Host() -> const reg2client::Host&;

// Calls reg2client::Init once and returns the library's Hooks table.
auto InitReg2Client() -> reg2client::Hooks&;

// Called once per rendered frame from the game loop to feed reg2client's clock.FrameCount().
void NotifyFrameRendered();

// The netcode's own log (its "net:" lines, printed to stdout as reG2 does) into the app's log, GTA2_NET, from then on
void RouteStdoutToLog();

// UI thread, before it presses the key: the character a chat key's press types (the netcode's TypedChar)
void NoteTyped(uint8_t dik, uint16_t typed);

} // namespace PortReg2Multiplayer
