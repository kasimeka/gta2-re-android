// Inside the radar slice: the pause map, a tall map of the level in place of the pause screen's "PAUSED" pill, dragged
// and pinched with the fingers. The radar (radar.cpp) decides when it shows; it draws with radar_draws.
#pragma once
#include "radar/map/pause_map_layout.h"

class Camera;
class Hud_Arrow_7C_Array;
class Ped;

namespace PortRadarMap
{
// The game is paused without its quit question: the pause screen has room for the map. Game thread.
bool Wanted();
void SetForcedOpen(bool open);

// Draws the map; the first Draw after Close opens it on the player. Game thread.
void Draw(const Hud_Arrow_7C_Array& arrows, const Camera& camera, const Ped& player);
// A frame drawn without the map: the next Draw opens it afresh and gestures until then are dropped. Game thread.
void Close();

// A finger's drag and a pinch about a point (surface pixels, top-left origin), and a double tap back to the player;
// from any thread, applied by the next Draw.
void Pan(float dxPixels, float dyPixels);
void Zoom(ZoomFactor factor, float focusXPixels, float focusYPixels);
void Recentre();
} // namespace PortRadarMap
