// Inside the dual-screen slice: the settings Kotlin sends (dualscreen_jni.cpp) and the HUD extents it reports back.
#pragma once
#include <optional>

#include "rendering/rendering.h"

namespace PortDualScreen
{
void SetEnabled(bool enabled);
// HUD quadrant backgrounds in view pixels, top-left origin: left panel, then right panel.
void SetPanels(float leftL, float leftT, float leftR, float leftB, float rightL, float rightT, float rightR,
               float rightB);
void SetViewportHudScale(float scale);
// Status bar and display cutout height at the top of the screen, in pixels.
void SetTopInset(float pixels);

// How far below the panels' top the lowest HUD pixel drawn left and right of the quadrant split is, in view pixels;
// none on a side where nothing was drawn. Kept as a running maximum so bobbing or intermittent elements (the
// wanted-level cop heads) never move the layout.
struct HudExtents
{
    std::optional<float> left;
    std::optional<float> right;
};

// The extents measured since the last reset.
HudExtents MeasuredHud();
} // namespace PortDualScreen
