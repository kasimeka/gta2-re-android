// Inside the radar slice: what the radar and the pause map (radar/map) both draw, a view of the level's map with the
// HUD's blips on it. Game thread.
#pragma once
#include <array>
#include <cstddef>
#include <optional>

#include "radar/colour.h"
#include "radar/places.h"
#include "radar/radar_layout.h"
#include "rendering/texture_pool.h"

class Hud_Arrow_7C_Array;
class Ped;

namespace PortRadar
{
// The HUD's arrow sprites: 1 to 7, one per colour a gang's arrow can have (Gang::field_138_arrow_colour).
inline constexpr size_t kArrowColours = 8;

// What a view draws for the running level, painted the first time one shows in it.
struct Picture
{
    TextureId texture{};
    // Each arrow sprite's main colour in the level's style; none where the style has no such sprite colour.
    std::array<std::optional<Rgba>, kArrowColours> arrowColours;
    Places places;
};

// Frees the level's picture (the radar is switched off).
void ForgetPicture();

// The window's part of the level's map in box, with the places, the arrows' targets and the player over it; blips
// at the HUD's size (uiScale).
void DrawView(const Hud_Arrow_7C_Array& arrows, const Ped& player, const Window& window, const Box& box, float uiScale);
} // namespace PortRadar
