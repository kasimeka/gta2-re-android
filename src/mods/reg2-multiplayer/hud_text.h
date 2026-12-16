// ASCII text drawn in the HUD's 640x480 units with the game's text font, as the netcode draws its own (the MP menu and
// the netcode's overlay as this port lays them out). Game thread, inside Game::Draw.
#pragma once
#include <cstdint>
#include <string_view>

namespace PortReg2Multiplayer::HudText
{
auto Width(std::string_view text) -> int32_t;
void Draw(std::string_view text, int32_t x, int32_t y);
// In one of the font's remaps (colours)
void DrawRemap(std::string_view text, int32_t x, int32_t y, uint16_t remap);
// At a place on the screen in pixels, <scale> pixels to the font's unit: not kept to the HUD layout's edges
void DrawAt(std::string_view text, float x, float y, float scale);
} // namespace PortReg2Multiplayer::HudText
