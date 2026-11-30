#pragma once

// Portrait dual-screen mode: the 3D world renders in the top 50% of the screen, the HUD in solid
// panels between it and the touch controls. Also owns the viewport-HUD pass (subtitles etc.).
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
void gta2_gl_set_hud_cmd_range(int hudStart, int hudEnd);
// Lowest HUD pixel left and right of the quadrant split from the last frame, view pixels; -1 = none.
void gta2_gl_hud_content_bottoms(float* left, float* right);
// Forgets the measured HUD extents, e.g. after the HUD scale changes.
void gta2_gl_reset_hud_content();
void gta2_gl_set_surface_size(int width, int height);
// Read by the game's HUD (Hud.cpp, dual-screen patch): 1 when dual-screen portrait is active.
int gta2_gl_dual_screen_active();

#ifdef __cplusplus
}

#include "rendering/frame.h"

#include <span>

namespace PortDualScreen
{
struct Viewport
{
    int x, y, w, h;
};

// True when dual-screen should drive this frame (portrait, enabled, HUD command range known).
bool Active(int cmdCount);
// Top-half world viewport.
Viewport WorldViewport();
// Reference rows the top-half viewport shows when the frame fills its width (more than 480 when it is tall).
float WorldViewRows(const Viewport& vp, float refW);
// Writes the world view uniform (vec4 scale/offset) for the top-half viewport.
void WorldViewUniform(int viewLoc, const Viewport& vp, float refW, float refH);
// First HUD command: draws the solid panels and sets viewport/uniform for the lower HUD band.
void BeginHudPass(int viewLoc, const Viewport& vp, float refW, float refH);
// After the lower HUD: scissored viewport-HUD pass (subtitles, zone names...).
void BeginViewportHudPass(int viewLoc, const Viewport& vp, float refW, float refH);
// Records how far down the lower HUD's draws reach on each side; call before drawing the frame.
void MeasureHudContent(std::span<const FrameCommand> cmds, std::span<const FrameVertex> verts, const Viewport& vp, float refW,
                       float refH);
int HudStartIdx();
int HudEndIdx();
} // namespace PortDualScreen
#endif
