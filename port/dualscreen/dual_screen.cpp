#include "dualscreen/dual_screen.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <variant>

#include "common/overloaded.h"
#include "rendering/frame_plan.h"
#include "rendering/gl_renderer.h"

using PortDualScreen::HudExtents;

namespace
{
constexpr float kMinViewportHudScale = 0.5f;
constexpr float kMaxViewportHudScale = 1.5f;
// The share of the surface's height the world view takes, at the top.
constexpr float kWorldFraction = 0.50f;

// ---- core ----

// A HUD quadrant background in view pixels, top-left origin.
struct PanelRect
{
    float left;
    float top;
    float right;
    float bottom;
};

struct Panels
{
    PanelRect left;
    PanelRect right;
};

struct DualSettings
{
    // Sent by the Kotlin overlay; until then the band under the world view is split like the old fixed layout.
    std::optional<Panels> panels;
    float viewportHudScale;
    // Status bar and display cutout height at the top of the screen, in pixels (from the activity's insets).
    float topInsetPx;
};

// Where the game's HUD anchors itself in portrait dual-screen, from the viewport-HUD pass.
struct HudAnchors
{
    // Space below the centred viewport HUD, in reference units.
    float bottomGapRef;
    // How far to raise top-anchored viewport HUD so it sits just under the top inset instead of where the
    // centred pass puts it, in HUD draw units.
    float topLift;
};

// The lower HUD's commands, where they are drawn and the view pixel column splitting its two panels.
struct LowerHud
{
    CmdRange cmds;
    GlRect viewport;
    float splitPx;
};

struct DualFrame
{
    FramePlan plan;
    LowerHud hud;
    // Only when the frame has a viewport-HUD part.
    std::optional<HudAnchors> anchors;
};

Panels DefaultPanels(SurfaceSize s)
{
    const auto w = static_cast<float>(s.W());
    const auto h = static_cast<float>(s.H());
    return {{0.0f, h * 0.5f, w * 0.42f, h * 0.8f}, {w * 0.42f, h * 0.5f, w, h * 0.67f}};
}

// Same toning as the Kotlin panels (PanelStyle): toward grey, then darker.
constexpr ClearColour Muted(float r, float g, float b)
{
    constexpr float kSaturation = 0.4f;
    constexpr float kBrightness = 0.75f;
    const float luma = 0.299f * r + 0.587f * g + 0.114f * b;
    const auto channel = [luma](float c) { return (luma + (c - luma) * kSaturation) * kBrightness / 255.0f; };
    return {channel(r), channel(g), channel(b)};
}
constexpr ClearColour kLeftPanelColour = Muted(110.0f, 34.0f, 48.0f);
constexpr ClearColour kRightPanelColour = Muted(42.0f, 60.0f, 110.0f);

GlRect WorldViewport(SurfaceSize s)
{
    const int32_t h = std::max(1, static_cast<int32_t>(std::lround(static_cast<float>(s.H()) * kWorldFraction)));
    return {0, s.H() - h, s.W(), h};
}

// Reference rows the world viewport shows when the frame fills its width (more than 480 when it is tall).
float WorldViewRows(SurfaceSize s, const GlRect& world, float refW)
{
    return static_cast<float>(world.h) * refW / static_cast<float>(s.W());
}

ViewTransform WorldView(float viewRows, float refW)
{
    const float yOff = (viewRows - kRefH) * 0.5f;
    return {2.0f / refW, -2.0f / viewRows, -1.0f, 1.0f - 2.0f * yOff / viewRows};
}

// Where the lower HUD is drawn: full reference space scaled to the width, just under the world view.
GlRect HudViewport(SurfaceSize s, const GlRect& world, float refW)
{
    const float portraitScale = static_cast<float>(s.W()) / refW;
    const int32_t hudH = std::max(1, static_cast<int32_t>(std::lround(kRefH * portraitScale)));
    const int32_t padTop = std::max(4, static_cast<int32_t>(std::lround(static_cast<float>(s.H()) * 0.015f)));
    const int32_t hudY = std::max(0, world.y - hudH - padTop);
    const int32_t padX = std::max(0, static_cast<int32_t>(std::lround(static_cast<float>(s.W()) * 0.03f)));
    return {padX, hudY, std::max(1, s.W() - 2 * padX), hudH};
}

// A top-left-origin panel as a GL scissor box.
GlRect ScissorOf(SurfaceSize s, const PanelRect& p)
{
    const auto x = static_cast<int32_t>(std::lround(p.left));
    const auto top = static_cast<int32_t>(std::lround(p.top));
    const auto bottom = static_cast<int32_t>(std::lround(p.bottom));
    return {x, s.H() - bottom, std::max(0, static_cast<int32_t>(std::lround(p.right)) - x), std::max(0, bottom - top)};
}

PanelRect Union(const PanelRect& a, const PanelRect& b)
{
    return {std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom)};
}

// The lower HUD's commands: from its start (past the world, before the frame's end) to its marked end, or the frame's.
std::optional<CmdRange> HudCommands(const std::optional<HudRange>& hud, size_t cmdCount)
{
    if (!hud || hud->start == 0 || hud->start >= cmdCount)
    {
        return std::nullopt;
    }
    const size_t end = hud->end && *hud->end > hud->start ? std::min(*hud->end, cmdCount) : cmdCount;
    return CmdRange{hud->start, end};
}

struct ViewportHud
{
    ViewTransform view;
    HudAnchors anchors;
};

// The viewport HUD (subtitles, zone names...) centred in the world view at its own scale.
ViewportHud ViewportHudPass(SurfaceSize s, const GlRect& world, float refW, const DualSettings& settings)
{
    const float portraitScale = static_cast<float>(s.W()) / refW;
    const float viewH = static_cast<float>(world.h) / portraitScale;
    const float scale = settings.viewportHudScale;
    const float yOff = (viewH - kRefH * scale) * 0.5f;
    return {{(2.0f / refW) * scale, (-2.0f / viewH) * scale, -scale, 1.0f - 2.0f * yOff / viewH},
            {yOff / scale, (yOff - settings.topInsetPx / portraitScale) / scale}};
}

// The world in the top half, the HUD panels and the lower HUD under it, the viewport HUD over the world again.
// None when the frame is not a portrait one with a HUD.
std::optional<DualFrame> PlanDual(const FrameInputs& in, const DualSettings& settings)
{
    const std::optional<CmdRange> hud = HudCommands(in.hud, in.cmds.size());
    if (!in.surface.Portrait() || !hud)
    {
        return std::nullopt;
    }
    const SurfaceSize s = in.surface;
    const float refW = in.refWidth.Units();
    const size_t cmdCount = in.cmds.size();
    const GlRect world = WorldViewport(s);
    const GlRect fit = FitViewport(s, in.refWidth);
    const float viewRows = WorldViewRows(s, world, refW);
    const GlRect hudVp = HudViewport(s, world, refW);
    const ViewTransform hudView{2.0f / refW, -2.0f / kRefH, -1.0f, 1.0f};
    const Panels panels = settings.panels.value_or(DefaultPanels(s));
    const CmdRange none{hud->first, hud->first};

    FramePlan plan({world, static_cast<float>(fit.w) / refW, static_cast<float>(fit.h) / kRefH}, viewRows);
    plan.Add({world, WorldView(viewRows, refW), std::nullopt, std::nullopt, {0, hud->first}})
        .Add({hudVp, hudView, ScissorOf(s, panels.left), kLeftPanelColour, none})
        .Add({hudVp, hudView, ScissorOf(s, panels.right), kRightPanelColour, none})
        // HUD content is clipped to the area covered by both quadrants.
        .Add({hudVp, hudView, ScissorOf(s, Union(panels.left, panels.right)), std::nullopt, *hud});
    const LowerHud lower{*hud, hudVp, panels.left.right};
    if (hud->end == cmdCount)
    {
        return DualFrame{plan, lower, std::nullopt};
    }
    const ViewportHud vpHud = ViewportHudPass(s, world, refW, settings);
    plan.Add({world, vpHud.view, world, std::nullopt, {hud->end, cmdCount}});
    return DualFrame{plan, lower, vpHud.anchors};
}

std::optional<float> Max(std::optional<float> a, std::optional<float> b)
{
    if (a && b)
    {
        return std::max(*a, *b);
    }
    return a ? a : b;
}

HudExtents Merge(const HudExtents& a, const HudExtents& b)
{
    return {Max(a.left, b.left), Max(a.right, b.right)};
}

// How far down the lower HUD's draws reach left and right of its panels' split, in view pixels. The right side
// reaches at least reservedRightRef (reference rows) once anything is drawn there.
HudExtents MeasureHud(std::span<const FrameCommand> cmds, std::span<const FrameVertex> verts, const LowerHud& lower,
                      SurfaceSize s, float refW, std::optional<float> reservedRightRef)
{
    const CmdRange range = lower.cmds;
    const GlRect& hud = lower.viewport;
    GTA2_ASSERT(range.first <= range.end && range.end <= cmds.size(), "HUD commands %zu..%zu past the frame's %zu",
                range.first, range.end, cmds.size());
    const float splitRef = (lower.splitPx - static_cast<float>(hud.x)) * refW / static_cast<float>(hud.w);
    std::optional<float> left;
    std::optional<float> right;
    const auto reach = [&](const FrameTriangles& t) {
        GTA2_ASSERT(t.first <= verts.size() && t.count <= verts.size() - t.first,
                    "HUD command's vertices %u+%u past the frame's %zu", t.first, t.count, verts.size());
        for (const FrameVertex& v : verts.subspan(t.first, t.count))
        {
            // Rows above the HUD's top reach nothing.
            if (v.y >= 0.0f)
            {
                std::optional<float>& side = v.x < splitRef ? left : right;
                side = std::max(side.value_or(v.y), v.y);
            }
        }
    };
    for (const FrameCommand& c : cmds.subspan(range.first, range.end - range.first))
    {
        std::visit(Overloaded{reach, [](const FrameClear&) {}}, c);
    }
    const float hudTop = static_cast<float>(s.H() - hud.y - hud.h);
    const auto toPixels = [&](float y) { return hudTop + y * static_cast<float>(hud.h) / kRefH; };
    const auto reserved = [&](float y) { return std::max(y, reservedRightRef.value_or(y)); };
    return {left.transform(toPixels), right.transform(reserved).transform(toPixels)};
}

// ---- shell ----

bool gEnabled = false;
DualSettings gSettings{std::nullopt, 1.0f, 0.0f};
// Lowest reference row the right HUD panel must hold even when nothing is drawn there yet (the weapon slot);
// set by the game's HUD each frame.
std::optional<float> gReservedRightRef;
HudAnchors gAnchors{0.0f, 0.0f};

// The HUD extents and the surface they were measured on; empty after a reset.
struct Measured
{
    SurfaceSize surface;
    HudExtents extents;
};
std::optional<Measured> gMeasured;

void ResetHudContent()
{
    gMeasured.reset();
}
} // namespace

extern "C" void gta2_gl_reserve_hud_right_bottom(float y)
{
    gReservedRightRef = y;
}

extern "C" void gta2_gl_set_top_inset(float px)
{
    gSettings.topInsetPx = px > 0.0f ? px : 0.0f;
}

extern "C" int gta2_gl_dual_screen_active()
{
    return (gEnabled && PortRendering::Surface().Portrait()) ? 1 : 0;
}

extern "C" float gta2_gl_viewport_hud_top_lift()
{
    return gta2_gl_dual_screen_active() ? gAnchors.topLift : 0.0f;
}

extern "C" float gta2_gl_viewport_hud_bottom_gap()
{
    return gta2_gl_dual_screen_active() ? gAnchors.bottomGapRef : 0.0f;
}

extern "C" void gta2_gl_set_dual_screen(int on)
{
    if (gEnabled != (on != 0))
    {
        ResetHudContent();
    }
    gEnabled = on != 0;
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
    if (!gSettings.panels || std::fabs(leftR - gSettings.panels->left.right) > 1.0f)
    {
        ResetHudContent();
    }
    gSettings.panels = Panels{{leftL, leftT, leftR, leftB}, {rightL, rightT, rightR, rightB}};
}

extern "C" void gta2_gl_set_viewport_hud_scale(float scale)
{
    gSettings.viewportHudScale = std::clamp(scale, kMinViewportHudScale, kMaxViewportHudScale);
}

FramePlan FrameLayout::Plan(const FrameInputs& in)
{
    if (gMeasured && gMeasured->surface != in.surface)
    {
        ResetHudContent();
    }
    const std::optional<DualFrame> dual = gEnabled ? PlanDual(in, gSettings) : std::optional<DualFrame>{};
    if (!dual)
    {
        return SingleScreenPlan(in.surface, in.refWidth, in.cmds.size());
    }
    gAnchors = dual->anchors.value_or(gAnchors);
    const HudExtents measured =
        MeasureHud(in.cmds, in.verts, dual->hud, in.surface, in.refWidth.Units(), gReservedRightRef);
    gMeasured = Measured{in.surface, Merge(gMeasured ? gMeasured->extents : HudExtents{}, measured)};
    return dual->plan;
}

namespace PortDualScreen
{
HudExtents MeasuredHud()
{
    return gMeasured ? gMeasured->extents : HudExtents{};
}
} // namespace PortDualScreen
