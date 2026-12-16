// See quit_prompt.h.
#include "mods/reg2-multiplayer/quit_prompt.h"

#include "Game.hpp"
#include "Hud.hpp"
#include "Player.hpp"

#include <cstdint>

namespace PortReg2Multiplayer::QuitPrompt
{
namespace
{
// DirectInput codes
constexpr int32_t kEscape = 0x01;
constexpr int32_t kReturn = 0x1C;
constexpr int32_t kPadEnter = 0x9C;
// reg2client's menu choices (net::engine::MenuChoice)
constexpr int32_t kChoiceNothing = 0;
constexpr int32_t kChoiceLeave = 1;

bool gOpen = false;
int32_t gChoice = kChoiceNothing;
} // namespace

auto IsOpen() -> bool
{
    return gOpen;
}

auto HandleKey(int32_t dik, uint16_t /*typed*/) -> bool
{
    if (dik == kEscape)
    {
        gOpen = !gOpen;
        return true;
    }
    if (gOpen && (dik == kReturn || dik == kPadEnter))
    {
        gOpen = false;
        gChoice = kChoiceLeave;
        return true;
    }
    return gOpen;
}

auto TakeChoice() -> int32_t
{
    const int32_t choice = gChoice;
    gChoice = kChoiceNothing;
    return choice;
}

void Draw()
{
    if (!gOpen || gHud_2B00_706620 == nullptr || gGame_0x40_67E008 == nullptr ||
        gGame_0x40_67E008->field_38_local_player == nullptr)
    {
        return;
    }
    // The game's own prompt draws while its player's flag is up: up for this draw alone, as the netcode keeps the
    // game's flag to itself
    Player& player = *gGame_0x40_67E008->field_38_local_player;
    const bool shown = player.field_78A_show_quit_message;
    player.field_78A_show_quit_message = true;
    gHud_2B00_706620->field_12EC_quit_message.DrawQuitMessage_5D1430();
    player.field_78A_show_quit_message = shown;
}

void Clear()
{
    gOpen = false;
    gChoice = kChoiceNothing;
}
} // namespace PortReg2Multiplayer::QuitPrompt
