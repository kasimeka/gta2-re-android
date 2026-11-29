#include "dual-screen/dual_screen.h"

#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>

namespace
{
int gEnabled = 0;
float gViewportHudScale = 1.0f;
int gHudStartIdx = 0;
int gHudEndIdx = 0;
int gSurfaceW = 1280;
int gSurfaceH = 720;
} // namespace

extern "C" void gta2_gl_set_dual_screen(int on)
{
    gEnabled = on ? 1 : 0;
}

extern "C" void gta2_gl_set_viewport_hud_scale(float scale)
{
    gViewportHudScale = scale < 0.5f ? 0.5f : (scale > 1.5f ? 1.5f : scale);
}

extern "C" void gta2_gl_set_hud_cmd_range(int hudStart, int hudEnd)
{
    gHudStartIdx = hudStart > 0 ? hudStart : 0;
    gHudEndIdx = hudEnd > gHudStartIdx ? hudEnd : 0;
}

extern "C" void gta2_gl_set_surface_size(int width, int height)
{
    gSurfaceW = std::max(1, width);
    gSurfaceH = std::max(1, height);
}

extern "C" int gta2_gl_dual_screen_active()
{
    return (gEnabled != 0 && gSurfaceH > gSurfaceW) ? 1 : 0;
}

namespace DualScreen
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

void WorldViewUniform(int viewLoc, const Viewport& vp, float refW, float refH)
{
    const float portraitScale = static_cast<float>(gSurfaceW) / refW;
    const float viewH = static_cast<float>(vp.h) / portraitScale;
    const float yOff = (viewH - refH) * 0.5f;
    glUniform4f(viewLoc, 2.0f / refW, -2.0f / viewH, -1.0f, 1.0f - 2.0f * yOff / viewH);
}

void BeginHudPass(int viewLoc, const Viewport& vp, float refW, float refH)
{
    const float portraitScale = static_cast<float>(gSurfaceW) / refW;
    const int hudPanelH = static_cast<int>(std::lround(gSurfaceH * 0.17f));
    const int hudPanelY = std::max(0, vp.y - hudPanelH);
    const int splitX = static_cast<int>(std::lround(gSurfaceW * 0.42f));
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, hudPanelY, splitX, hudPanelH);
    glClearColor(110.0f / 255.0f, 34.0f / 255.0f, 48.0f / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissor(splitX, hudPanelY, gSurfaceW - splitX, hudPanelH);
    glClearColor(42.0f / 255.0f, 60.0f / 255.0f, 110.0f / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissor(0, hudPanelY, gSurfaceW, hudPanelH);

    const int hudH = std::max(1, static_cast<int>(std::lround(refH * portraitScale)));
    const int padTop = std::max(4, static_cast<int>(std::lround(gSurfaceH * 0.015f)));
    const int hudY = std::max(0, vp.y - hudH - padTop);
    const int padX = std::max(0, static_cast<int>(std::lround(gSurfaceW * 0.03f)));
    glViewport(padX, hudY, std::max(1, gSurfaceW - 2 * padX), hudH);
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
} // namespace DualScreen
