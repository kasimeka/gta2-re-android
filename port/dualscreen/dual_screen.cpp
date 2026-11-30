#include "dualscreen/dual_screen.h"
#include "dualscreen/dual_screen_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <optional>
#include <span>
#include <variant>

#include "common/overloaded.h"
#include "rendering/frame_plan.h"
#include "rendering/frame.h"
#include "rendering/rendering.h"
#include "rendering/view.h"

using PortDualScreen::HudExtents;

namespace
{
constexpr float kMinViewportHudScale = 0.5F;
constexpr float kMaxViewportHudScale = 1.5F;
// The share of the surface's height the world view takes, at the top.
constexpr float kWorldFraction = 0.50F;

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
    // Sent by the Kotlin overlay; until then DefaultPanels splits the band under the world view.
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

auto DefaultPanels(SurfaceSize s) -> Panels
{
    const auto w = static_cast<float>(s.W());
    const auto h = static_cast<float>(s.H());
    return {.left = {.left = 0.0F, .top = h * 0.5F, .right = w * 0.42F, .bottom = h * 0.8F},
            .right = {.left = w * 0.42F, .top = h * 0.5F, .right = w, .bottom = h * 0.67F}};
}

// Same toning as the Kotlin panels (PanelStyle): toward grey, then darker.
constexpr auto Muted(float r, float g, float b) -> ClearColour
{
    constexpr float kSaturation = 0.4F;
    constexpr float kBrightness = 0.75F;
    const float luma = (0.299F * r) + (0.587F * g) + (0.114F * b);
    const auto channel = [luma](float c) { return (luma + (c - luma) * kSaturation) * kBrightness / 255.0F; };
    return {.r = channel(r), .g = channel(g), .b = channel(b)};
}
constexpr ClearColour kLeftPanelColour = Muted(110.0F, 34.0F, 48.0F);
constexpr ClearColour kRightPanelColour = Muted(42.0F, 60.0F, 110.0F);

auto WorldViewport(SurfaceSize s) -> GlRect
{
    const int32_t h = std::max(1, static_cast<int32_t>(std::lround(static_cast<float>(s.H()) * kWorldFraction)));
    return {.x = 0, .y = s.H() - h, .w = s.W(), .h = h};
}

// Reference rows the world viewport shows when the frame fills its width (more than 480 when it is tall).
auto WorldViewRows(SurfaceSize s, const GlRect& world, float refW) -> float
{
    return static_cast<float>(world.h) * refW / static_cast<float>(s.W());
}

auto WorldView(float viewRows, float refW) -> ViewTransform
{
    const float yOff = (viewRows - kRefH) * 0.5F;
    return {.scaleX = 2.0F / refW,
            .scaleY = -2.0F / viewRows,
            .offsetX = -1.0F,
            .offsetY = 1.0F - (2.0F * yOff / viewRows)};
}

// Where the lower HUD is drawn: full reference space scaled to the width, just under the world view.
auto HudViewport(SurfaceSize s, const GlRect& world, float refW) -> GlRect
{
    const float portraitScale = static_cast<float>(s.W()) / refW;
    const int32_t hudH = std::max(1, static_cast<int32_t>(std::lround(kRefH * portraitScale)));
    const int32_t padTop = std::max(4, static_cast<int32_t>(std::lround(static_cast<float>(s.H()) * 0.015F)));
    const int32_t hudY = std::max(0, world.y - hudH - padTop);
    const int32_t padX = std::max(0, static_cast<int32_t>(std::lround(static_cast<float>(s.W()) * 0.03F)));
    return {.x = padX, .y = hudY, .w = std::max(1, s.W() - 2 * padX), .h = hudH};
}

// A top-left-origin panel as a GL scissor box.
auto ScissorOf(SurfaceSize s, const PanelRect& p) -> GlRect
{
    const auto x = static_cast<int32_t>(std::lround(p.left));
    const auto top = static_cast<int32_t>(std::lround(p.top));
    const auto bottom = static_cast<int32_t>(std::lround(p.bottom));
    return {.x = x,
            .y = s.H() - bottom,
            .w = std::max(0, static_cast<int32_t>(std::lround(p.right)) - x),
            .h = std::max(0, bottom - top)};
}

auto Union(const PanelRect& a, const PanelRect& b) -> PanelRect
{
    return {.left = std::min(a.left, b.left),
            .top = std::min(a.top, b.top),
            .right = std::max(a.right, b.right),
            .bottom = std::max(a.bottom, b.bottom)};
}

// The lower HUD's commands: from its start (past the world, before the frame's end) to its marked end, or the frame's.
auto HudCommands(const std::optional<HudRange>& hud, size_t cmdCount) -> std::optional<CmdRange>
{
    if (!hud || hud->start == 0 || hud->start >= cmdCount)
    {
        return std::nullopt;
    }
    const size_t end = hud->end && *hud->end > hud->start ? std::min(*hud->end, cmdCount) : cmdCount;
    return CmdRange{.first = hud->start, .end = end};
}

struct ViewportHud
{
    ViewTransform view;
    HudAnchors anchors;
};

// The viewport HUD (subtitles, zone names...) centred in the world view at its own scale.
auto ViewportHudPass(SurfaceSize s, const GlRect& world, float refW, const DualSettings& settings) -> ViewportHud
{
    const float portraitScale = static_cast<float>(s.W()) / refW;
    const float viewH = static_cast<float>(world.h) / portraitScale;
    const float scale = settings.viewportHudScale;
    const float yOff = (viewH - kRefH * scale) * 0.5F;
    return {.view = {.scaleX = (2.0F / refW) * scale,
                     .scaleY = (-2.0F / viewH) * scale,
                     .offsetX = -scale,
                     .offsetY = 1.0F - (2.0F * yOff / viewH)},
            .anchors = {.bottomGapRef = yOff / scale, .topLift = (yOff - settings.topInsetPx / portraitScale) / scale}};
}

// The world in the top half, the HUD panels and the lower HUD under it, the viewport HUD over the world again.
// None when the frame is not a portrait one with a HUD.
auto PlanDual(const FrameInputs& in, const DualSettings& settings) -> std::optional<DualFrame>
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
    const ViewTransform hudView{.scaleX = 2.0F / refW, .scaleY = -2.0F / kRefH, .offsetX = -1.0F, .offsetY = 1.0F};
    const Panels panels = settings.panels.value_or(DefaultPanels(s));
    const CmdRange none{.first = hud->first, .end = hud->first};

    FramePlan plan(
        {.viewport = world, .scaleX = static_cast<float>(fit.w) / refW, .scaleY = static_cast<float>(fit.h) / kRefH},
        viewRows);
    plan.Add({.viewport = world,
              .view = WorldView(viewRows, refW),
              .scissor = std::nullopt,
              .clear = std::nullopt,
              .cmds = {.first = 0, .end = hud->first}})
        .Add({.viewport = hudVp,
              .view = hudView,
              .scissor = ScissorOf(s, panels.left),
              .clear = kLeftPanelColour,
              .cmds = none})
        .Add({.viewport = hudVp,
              .view = hudView,
              .scissor = ScissorOf(s, panels.right),
              .clear = kRightPanelColour,
              .cmds = none})
        // HUD content is clipped to the area covered by both quadrants.
        .Add({.viewport = hudVp,
              .view = hudView,
              .scissor = ScissorOf(s, Union(panels.left, panels.right)),
              .clear = std::nullopt,
              .cmds = *hud});
    const LowerHud lower{.cmds = *hud, .viewport = hudVp, .splitPx = panels.left.right};
    if (hud->end == cmdCount)
    {
        return DualFrame{.plan = plan, .hud = lower, .anchors = std::nullopt};
    }
    const ViewportHud vpHud = ViewportHudPass(s, world, refW, settings);
    plan.Add({.viewport = world,
              .view = vpHud.view,
              .scissor = world,
              .clear = std::nullopt,
              .cmds = {.first = hud->end, .end = cmdCount}});
    return DualFrame{.plan = plan, .hud = lower, .anchors = vpHud.anchors};
}

auto Max(std::optional<float> a, std::optional<float> b) -> std::optional<float>
{
    if (a && b)
    {
        return std::max(*a, *b);
    }
    return a ? a : b;
}

auto Merge(const HudExtents& a, const HudExtents& b) -> HudExtents
{
    return {.left = Max(a.left, b.left), .right = Max(a.right, b.right)};
}

// How far down the lower HUD's draws reach left and right of its panels' split, in view pixels. The right side
// reaches at least reservedRightRef (reference rows) once anything is drawn there.
auto MeasureHud(std::span<const FrameCommand> cmds, std::span<const FrameVertex> verts, const LowerHud& lower,
                SurfaceSize s, float refW, std::optional<float> reservedRightRef) -> HudExtents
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
            if (v.y >= 0.0F)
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
    const auto hudTop = static_cast<float>(s.H() - hud.y - hud.h);
    const auto toPixels = [&](float y) { return hudTop + (y * static_cast<float>(hud.h) / kRefH); };
    const auto reserved = [&](float y) { return std::max(y, reservedRightRef.value_or(y)); };
    return {.left = left.transform(toPixels), .right = right.transform(reserved).transform(toPixels)};
}

bool gEnabled = false;
DualSettings gSettings{.panels = std::nullopt, .viewportHudScale = 1.0F, .topInsetPx = 0.0F};
// Lowest reference row the right HUD panel must hold even when nothing is drawn there yet (the weapon slot);
// set by the game's HUD each frame.
std::optional<float> gReservedRightRef;
HudAnchors gAnchors{.bottomGapRef = 0.0F, .topLift = 0.0F};

// The HUD extents and the surface they were measured on; empty after a reset.
struct Measured
{
    SurfaceSize surface;
    HudExtents extents;
};
std::optional<Measured> gMeasured;
} // namespace

namespace PortDualScreen
{
void ReserveHudRightBottom(float y)
{
    gReservedRightRef = y;
}

void SetTopInset(float px)
{
    gSettings.topInsetPx = px > 0.0F ? px : 0.0F;
}

auto Active() -> bool
{
    return gEnabled && PortRendering::Surface().Portrait();
}

auto ViewportHudTopLift() -> float
{
    return Active() ? gAnchors.topLift : 0.0F;
}

auto ViewportHudBottomGap() -> float
{
    return Active() ? gAnchors.bottomGapRef : 0.0F;
}

void SetEnabled(bool on)
{
    if (gEnabled != on)
    {
        ResetHudContent();
    }
    gEnabled = on;
}

void ResetHudContent()
{
    gMeasured.reset();
}

void SetPanels(float leftL, float leftT, float leftR, float leftB, float rightL, float rightT, float rightR,
               float rightB)
{
    // Only a moved split changes which side an element counts toward; panel heights must not reset the
    // measurement, since they are derived from it.
    if (!gSettings.panels || std::fabs(leftR - gSettings.panels->left.right) > 1.0F)
    {
        ResetHudContent();
    }
    gSettings.panels = Panels{.left = {.left = leftL, .top = leftT, .right = leftR, .bottom = leftB},
                              .right = {.left = rightL, .top = rightT, .right = rightR, .bottom = rightB}};
}

void SetViewportHudScale(float scale)
{
    gSettings.viewportHudScale = std::clamp(scale, kMinViewportHudScale, kMaxViewportHudScale);
}

auto MeasuredHud() -> HudExtents
{
    return gMeasured ? gMeasured->extents : HudExtents{};
}
} // namespace PortDualScreen

auto FrameLayout::Plan(const FrameInputs& in) -> FramePlan
{
    if (gMeasured && gMeasured->surface != in.surface)
    {
        PortDualScreen::ResetHudContent();
    }
    const std::optional<DualFrame> dual = gEnabled ? PlanDual(in, gSettings) : std::optional<DualFrame>{};
    if (!dual)
    {
        return SingleScreenLayout(in);
    }
    gAnchors = dual->anchors.value_or(gAnchors);
    const HudExtents measured =
        MeasureHud(in.cmds, in.verts, dual->hud, in.surface, in.refWidth.Units(), gReservedRightRef);
    gMeasured =
        Measured{.surface = in.surface, .extents = Merge(gMeasured ? gMeasured->extents : HudExtents{}, measured)};
    return dual->plan;
}
