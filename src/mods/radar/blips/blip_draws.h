// Inside the radar slice: the blips a view draws over the level's map, at the HUD's size (unit: the UI scale). Game
// thread.
#pragma once
#include "radar/blips/places.h"
#include "radar/radar_layout.h"

class Hud_Arrow_7C_Array;
class Ped;

namespace PortRadar
{
// The church (on the radar's edge when past it), and the garages and the gangs' homes the view covers.
void DrawPlaces(const Places& places, const Window& window, const Box& box, float unit);

// Each arrow the HUD shows, at its target. A gang's (its phones) is its logo, where the view covers it, and on its edge
// for only the gang's nearest past it. The rest (missions) are a purple shape showing whether the target is above,
// below or level with the player, kept on the edge when past it, and drawn over everything else.
// An arrow aimed at the church (the church arrow's) is left to the church's own blip.
void DrawArrowBlips(const Hud_Arrow_7C_Array& arrows, const Places& places, const Ped& player, const Window& window,
                    const Box& box, float unit);

// The player, kept wholly inside the view.
void DrawPlayer(const Ped& player, const Window& window, const Box& box, float unit);
} // namespace PortRadar
