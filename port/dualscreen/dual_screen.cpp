#include "dualscreen/dual_screen.h"

#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <span>
#include <variant>

#include "common/overloaded.h"

namespace
{
constexpr float kMinViewportHudScale = 0.5f;
constexpr float kMaxViewportHudScale = 1.5f;

int gEnabled = 0;
float gViewportHudScale = 1.0f;
// HUD quadrant backgrounds in view pixels (top-left origin), sent by the Kotlin overlay.
struct PanelRect
{
    float left;
    float top;
    float right;
    float bottom;
};
PanelRect gHudLeft{};
PanelRect gHudRight{};
bool gHasPanels = false;
// Lowest HUD pixel ever drawn on each side of the quadrant split (view pixels, top-left origin); -1 = nothing yet.
// Kept as a running maximum so bobbing or intermittent elements (the wanted-level cop heads) never move the layout.
float gContentBottomLeft = -1.0f;
float gContentBottomRight = -1.0f;

void ResetHudContent()
{
    gContentBottomLeft = -1.0f;
    gContentBottomRight = -1.0f;
}
int gHudStartIdx = 0;
int gHudEndIdx = 0;
int gSurfaceW = 1280;
int gSurfaceH = 720;
// Space below the centered viewport HUD, in reference units, from the last viewport-HUD pass.
float gBottomGapRef = 0.0f;
// Status bar and display cutout height at the top of the screen, in pixels (from the activity's insets).
float gTopInsetPx = 0.0f;
// How far to raise top-anchored viewport HUD so it sits just under that inset instead of where the
// centred pass puts it, in HUD draw units; from the last viewport-HUD pass.
float gTopLift = 0.0f;
// Lowest reference row the right HUD panel must hold even when nothing is drawn there yet (the weapon slot);
// -1 = no reservation. Set by the game's HUD each frame.
float gReservedRightRef = -1.0f;
} // namespace

extern "C" void gta2_gl_reserve_hud_right_bottom(float y)
{
    gReservedRightRef = y;
}

extern "C" void gta2_gl_set_top_inset(float px)
{
    gTopInsetPx = px > 0.0f ? px : 0.0f;
}

extern "C" float gta2_gl_viewport_hud_top_lift()
{
    return gta2_gl_dual_screen_active() ? gTopLift : 0.0f;
}

extern "C" void gta2_gl_set_dual_screen(int on)
{
    if (gEnabled != (on ? 1 : 0))
    {
        ResetHudContent();
    }
    gEnabled = on ? 1 : 0;
}

extern "C" void gta2_gl_reset_hud_content()
{
    ResetHudContent();
}

extern "C" void gta2_gl_set_dual_screen_panels(float leftL, float leftT, float leftR, float leftB,
                                               float rightL, float rightT, float rightR, float rightB)
{
    // Only a moved split changes which side an element counts toward; panel heights must not reset the
    // measurement, since they are derived from it.
    if (!gHasPanels || std::fabs(leftR - gHudLeft.right) > 1.0f)
    {
        ResetHudContent();
    }
    gHudLeft = {leftL, leftT, leftR, leftB};
    gHudRight = {rightL, rightT, rightR, rightB};
    gHasPanels = true;
}

extern "C" void gta2_gl_set_viewport_hud_scale(float scale)
{
    gViewportHudScale = std::clamp(scale, kMinViewportHudScale, kMaxViewportHudScale);
}

extern "C" void gta2_gl_set_hud_cmd_range(int hudStart, int hudEnd)
{
    gHudStartIdx = hudStart > 0 ? hudStart : 0;
    gHudEndIdx = hudEnd > gHudStartIdx ? hudEnd : 0;
}

extern "C" void gta2_gl_set_surface_size(int width, int height)
{
    if (width != gSurfaceW || height != gSurfaceH)
    {
        ResetHudContent();
    }
    gSurfaceW = std::max(1, width);
    gSurfaceH = std::max(1, height);
}

extern "C" int gta2_gl_dual_screen_active()
{
    return (gEnabled != 0 && gSurfaceH > gSurfaceW) ? 1 : 0;
}

extern "C" void gta2_gl_hud_content_bottoms(float* left, float* right)
{
    *left = gContentBottomLeft;
    *right = gContentBottomRight;
}

extern "C" float gta2_gl_viewport_hud_bottom_gap()
{
    return gta2_gl_dual_screen_active() ? gBottomGapRef : 0.0f;
}

namespace PortDualScreen
{
bool Active(int cmdCount)
{
    return gta2_gl_dual_screen_active() && gHudStartIdx > 0 && gHudStartIdx < cmdCount;
}

Viewport WorldViewport()
{
    const int h = std::max(1, static_cast<int>(std::lround(gSurfaceH * 0.50f)));
    return {0, gSurfaceH - h, gSurfaceW, h};
}

float WorldViewRows(const Viewport& vp, float refW)
{
    return static_cast<float>(vp.h) * refW / static_cast<float>(gSurfaceW);
}

void WorldViewUniform(int viewLoc, const Viewport& vp, float refW, float refH)
{
    const float viewH = WorldViewRows(vp, refW);
    const float yOff = (viewH - refH) * 0.5f;
    glUniform4f(viewLoc, 2.0f / refW, -2.0f / viewH, -1.0f, 1.0f - 2.0f * yOff / viewH);
}

// Same toning as the Kotlin panels (TouchControlsOverlay.muted): toward grey, then darker.
void ClearMuted(float r, float g, float b)
{
    constexpr float kSaturation = 0.4f;
    constexpr float kBrightness = 0.75f;
    const float luma = 0.299f * r + 0.587f * g + 0.114f * b;
    const auto channel = [&](float c) { return (luma + (c - luma) * kSaturation) * kBrightness / 255.0f; };
    glClearColor(channel(r), channel(g), channel(b), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

// Converts a top-left-origin panel to a GL scissor box and clears it.
void ScissorPanel(const PanelRect& p)
{
    const int x = static_cast<int>(std::lround(p.left));
    const int top = static_cast<int>(std::lround(p.top));
    const int bottom = static_cast<int>(std::lround(p.bottom));
    glScissor(x, gSurfaceH - bottom, std::max(0, static_cast<int>(std::lround(p.right)) - x), std::max(0, bottom - top));
}

// Until the overlay reports its panels, split the band under the world view like the old fixed layout.
PanelRect DefaultLeft()
{
    return {0.0f, gSurfaceH * 0.5f, gSurfaceW * 0.42f, gSurfaceH * 0.8f};
}

PanelRect DefaultRight()
{
    return {gSurfaceW * 0.42f, gSurfaceH * 0.5f, static_cast<float>(gSurfaceW), gSurfaceH * 0.67f};
}

// Where the lower HUD is drawn: full reference space scaled to the width, just under the world view.
Viewport HudViewport(const Viewport& vp, float refW, float refH)
{
    const float portraitScale = static_cast<float>(gSurfaceW) / refW;
    const int hudH = std::max(1, static_cast<int>(std::lround(refH * portraitScale)));
    const int padTop = std::max(4, static_cast<int>(std::lround(gSurfaceH * 0.015f)));
    const int hudY = std::max(0, vp.y - hudH - padTop);
    const int padX = std::max(0, static_cast<int>(std::lround(gSurfaceW * 0.03f)));
    return {padX, hudY, std::max(1, gSurfaceW - 2 * padX), hudH};
}

void MeasureHudContent(std::span<const FrameCommand> cmds, std::span<const FrameVertex> verts, const Viewport& vp, float refW,
                       float refH)
{
    const Viewport hud = HudViewport(vp, refW, refH);
    const PanelRect left = gHasPanels ? gHudLeft : DefaultLeft();
    const float splitRef = (left.right - hud.x) * refW / hud.w;
    const auto start = static_cast<size_t>(gHudStartIdx);
    const size_t end = gHudEndIdx > 0 ? std::min(static_cast<size_t>(gHudEndIdx), cmds.size()) : cmds.size();
    GTA2_ASSERT(start <= end, "HUD commands start at %zu past their end %zu", start, end);
    float maxLeft = -1.0f;
    float maxRight = -1.0f;
    const auto reach = [&](const FrameTriangles& t) {
        GTA2_ASSERT(t.first <= verts.size() && t.count <= verts.size() - t.first,
                    "HUD command's vertices %u+%u past the frame's %zu", t.first, t.count, verts.size());
        for (const FrameVertex& v : verts.subspan(t.first, t.count))
        {
            float& side = v.x < splitRef ? maxLeft : maxRight;
            side = std::max(side, v.y);
        }
    };
    for (const FrameCommand& c : cmds.subspan(start, end - start))
    {
        std::visit(Overloaded{reach, [](const FrameClear&) {}}, c);
    }
    if (maxRight >= 0.0f)
    {
        maxRight = std::max(maxRight, gReservedRightRef);
    }
    const float hudTop = static_cast<float>(gSurfaceH - hud.y - hud.h);
    const auto toPixels = [&](float y) { return y < 0.0f ? -1.0f : hudTop + y * hud.h / refH; };
    gContentBottomLeft = std::max(gContentBottomLeft, toPixels(maxLeft));
    gContentBottomRight = std::max(gContentBottomRight, toPixels(maxRight));
}

void BeginHudPass(int viewLoc, const Viewport& vp, float refW, float refH)
{
    const PanelRect left = gHasPanels ? gHudLeft : DefaultLeft();
    const PanelRect right = gHasPanels ? gHudRight : DefaultRight();
    glEnable(GL_SCISSOR_TEST);
    ScissorPanel(left);
    ClearMuted(110.0f, 34.0f, 48.0f);
    ScissorPanel(right);
    ClearMuted(42.0f, 60.0f, 110.0f);
    // HUD content is clipped to the area covered by both quadrants.
    ScissorPanel({std::min(left.left, right.left), std::min(left.top, right.top),
                  std::max(left.right, right.right), std::max(left.bottom, right.bottom)});

    const Viewport hud = HudViewport(vp, refW, refH);
    glViewport(hud.x, hud.y, hud.w, hud.h);
    glUniform4f(viewLoc, 2.0f / refW, -2.0f / refH, -1.0f, 1.0f);
}

void BeginViewportHudPass(int viewLoc, const Viewport& vp, float refW, float refH)
{
    const float portraitScale = static_cast<float>(gSurfaceW) / refW;
    glEnable(GL_SCISSOR_TEST);
    glScissor(vp.x, vp.y, vp.w, vp.h);
    glViewport(vp.x, vp.y, vp.w, vp.h);
    const float viewH = static_cast<float>(vp.h) / portraitScale;
    const float s = gViewportHudScale;
    const float yOff = (viewH - refH * s) * 0.5f;
    gBottomGapRef = yOff / s;
    gTopLift = (yOff - gTopInsetPx / portraitScale) / s;
    glUniform4f(viewLoc, (2.0f / refW) * s, (-2.0f / viewH) * s, -s, 1.0f - 2.0f * yOff / viewH);
}

int HudStartIdx()
{
    return gHudStartIdx;
}

int HudEndIdx()
{
    return gHudEndIdx;
}
} // namespace PortDualScreen
