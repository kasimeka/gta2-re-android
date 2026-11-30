#pragma once

// Portrait dual-screen mode: the 3D world renders in the top 50% of the screen, the HUD in solid
// panels between it and the touch controls. Also owns the viewport-HUD pass (subtitles etc.).
// Lays out every frame (FrameLayout::Plan, rendering/frame_plan.h).
// Compiled out with GTA2_ENABLE_DUAL_SCREEN=OFF; dual_screen_off.cpp then keeps these entry points as no-ops.

#ifdef __cplusplus
extern "C" {
#endif

void gta2_gl_set_dual_screen(int on);
// HUD quadrant backgrounds in view pixels, top-left origin: left panel, then right panel.
void gta2_gl_set_dual_screen_panels(float leftL, float leftT, float leftR, float leftB,
                                    float rightL, float rightT, float rightR, float rightB);
void gta2_gl_set_viewport_hud_scale(float scale);
// Space below the centered viewport HUD in reference units; 0 outside portrait dual-screen.
float gta2_gl_viewport_hud_bottom_gap();
// Status bar and display cutout height at the top of the screen, in pixels.
void gta2_gl_set_top_inset(float px);
// How far to raise top-anchored viewport HUD (zone names) to sit just under the top inset, in HUD draw
// units (divide by the UI scale before offsetting game coordinates); 0 outside portrait dual-screen.
float gta2_gl_viewport_hud_top_lift();
// Forgets the measured HUD extents, e.g. after the HUD scale changes.
void gta2_gl_reset_hud_content();
// Read by the game's HUD (Hud.cpp, dual-screen patch): 1 when dual-screen portrait is active.
int gta2_gl_dual_screen_active();

#ifdef __cplusplus
}

#include <optional>

namespace PortDualScreen
{
// Lowest HUD pixel drawn left and right of the quadrant split, in view pixels (top-left origin); none on a side
// where nothing was drawn. Kept as a running maximum so bobbing or intermittent elements (the wanted-level cop
// heads) never move the layout.
struct HudExtents
{
    std::optional<float> left;
    std::optional<float> right;
};

// The extents measured since the last reset.
HudExtents MeasuredHud();
} // namespace PortDualScreen
#endif
