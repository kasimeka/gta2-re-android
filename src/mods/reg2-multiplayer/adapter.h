// Boundary adapters bridging gta2-re-android's decomp and Android platform to reg2client.
#pragma once

#include "reg2client/reg2client.hpp"

namespace PortMultiplayer
{

auto BuildReg2Game() -> const reg2client::Game&;
auto BuildReg2Host() -> const reg2client::Host&;

// Calls reg2client::Init once and returns the library's Hooks table.
auto InitReg2Client() -> reg2client::Hooks&;

// Called once per rendered frame from the game loop to feed reg2client's clock.FrameCount().
void NotifyFrameRendered();

// Set by the Android UI overlay when the player holds/opens the scoreboard.
void SetScoresHeld(bool held);

// Enqueues a UTF-16 character from the Android inline chat input for reg2client's TypedChar().
void PushChatChar(uint16_t ch);

} // namespace PortMultiplayer
