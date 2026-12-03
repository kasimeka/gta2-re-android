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
// The share of the surface's height the world view takes at the top at least: the panels under it take at most half.
constexpr float kMinWorldFraction = 0.50F;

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
    float viewportHudScale{};
    // Status bar and display cutout height at the top of the screen, in pixels (from the activity's insets).
    float topInsetPx{};
};

// Where the game's HUD anchors itself in portrait dual-screen, from the viewport-HUD pass.
struct HudAnchors
{
    // Space below and right of the centred viewport HUD (its kRefH rows and the frame's width), in reference units.
    float bottomGapRef;
    float rightGapRef;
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
    // The panels' top in view pixels (top-left origin), the world view's bottom.
    float bandTopPx;
};

struct DualFrame
{
    FramePlan plan;
    LowerHud hud{};
    // Only when the frame has a viewport-HUD part.
    std::optional<HudAnchors> anchors;
};

// Until Kotlin sends its panels: both start halfway down, split at kPanelSplit of the width.
constexpr float kPanelTop = 0.5F;
constexpr float kPanelSplit = 0.42F;
constexpr float kLeftPanelBottom = 0.8F;
constexpr float kRightPanelBottom = 0.67F;

auto DefaultPanels(SurfaceSize surface) -> Panels
{
    const auto w = static_cast<float>(surface.W());
    const auto h = static_cast<float>(surface.H());
    return {.left = {.left = 0.0F, .top = h * kPanelTop, .right = w * kPanelSplit, .bottom = h * kLeftPanelBottom},
            .right = {.left = w * kPanelSplit, .top = h * kPanelTop, .right = w, .bottom = h * kRightPanelBottom}};
}

// Same toning as the Kotlin panels (PanelStyle): toward grey, then darker.
constexpr auto Muted(float r, float g, float b) -> ClearColour
{
    constexpr float kSaturation = 0.4F;
    constexpr float kBrightness = 0.75F;
    const float luma = (0.299F * r) + (0.587F * g) + (0.114F * b);
    constexpr float kChannelMax = 255.0F;
    const auto channel = [luma](float value) {
        return (luma + (value - luma) * kSaturation) * kBrightness / kChannelMax;
    };
    return {.r = channel(r), .g = channel(g), .b = channel(b)};
}
constexpr ClearColour kLeftPanelColour = Muted(110.0F, 34.0F, 48.0F);
constexpr ClearColour kRightPanelColour = Muted(42.0F, 60.0F, 110.0F);

// The world view fills the surface down to the panels, which Kotlin sizes to the controls and HUD they hold.
auto WorldViewport(SurfaceSize surface, const Panels& panels) -> GlRect
{
    const auto surfaceH = static_cast<float>(surface.H());
    const float top = std::clamp(std::min(panels.left.top, panels.right.top), surfaceH * kMinWorldFraction, surfaceH);
    const int32_t h = std::max(1, static_cast<int32_t>(std::lround(top)));
    return {.x = 0, .y = surface.H() - h, .w = surface.W(), .h = h};
}

// Reference rows the world viewport shows when the frame fills its width (more than 480 when it is tall).
auto WorldViewRows(SurfaceSize surface, const GlRect& world, float refW) -> float
{
    return static_cast<float>(world.h) * refW / static_cast<float>(surface.W());
}

auto WorldView(float viewRows, float refW) -> ViewTransform
{
    const float yOff = (viewRows - kRefH) * 0.5F;
    return {.scaleX = kClipSpan / refW,
            .scaleY = -kClipSpan / viewRows,
            .offsetX = -1.0F,
            .offsetY = 1.0F - (kClipSpan * yOff / viewRows)};
}

// Where the lower HUD is drawn: full reference space scaled to the width, just under the world view.
auto HudViewport(SurfaceSize surface, const GlRect& world, float refW) -> GlRect
{
    const float portraitScale = static_cast<float>(surface.W()) / refW;
    const int32_t hudH = std::max(1, static_cast<int32_t>(std::lround(kRefH * portraitScale)));
    const int32_t padTop = std::max(4, static_cast<int32_t>(std::lround(static_cast<float>(surface.H()) * 0.015F)));
    const int32_t hudY = std::max(0, world.y - hudH - padTop);
    const int32_t padX = std::max(0, static_cast<int32_t>(std::lround(static_cast<float>(surface.W()) * 0.03F)));
    return {.x = padX, .y = hudY, .w = std::max(1, surface.W() - 2 * padX), .h = hudH};
}

// A top-left-origin panel as a GL scissor box.
auto ScissorOf(SurfaceSize surface, const PanelRect& panel) -> GlRect
{
    const auto x = static_cast<int32_t>(std::lround(panel.left));
    const auto top = static_cast<int32_t>(std::lround(panel.top));
    const auto bottom = static_cast<int32_t>(std::lround(panel.bottom));
    return {.x = x,
            .y = surface.H() - bottom,
            .w = std::max(0, static_cast<int32_t>(std::lround(panel.right)) - x),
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
auto ViewportHudPass(SurfaceSize surface, const GlRect& world, float refW, const DualSettings& settings) -> ViewportHud
{
    const float portraitScale = static_cast<float>(surface.W()) / refW;
    const float viewH = static_cast<float>(world.h) / portraitScale;
    const float scale = settings.viewportHudScale;
    const float yOff = (viewH - kRefH * scale) * 0.5F;
    return {.view = {.scaleX = (kClipSpan / refW) * scale,
                     .scaleY = (-kClipSpan / viewH) * scale,
                     .offsetX = -scale,
                     .offsetY = 1.0F - (kClipSpan * yOff / viewH)},
            .anchors = {.bottomGapRef = yOff / scale,
                        .rightGapRef = refW * ((1.0F / scale) - 1.0F) * 0.5F,
                        .topLift = (yOff - settings.topInsetPx / portraitScale) / scale}};
}

// The world at the top, the HUD panels and the lower HUD under it, the viewport HUD over the world again.
// None when the frame is not a portrait one with a HUD.
auto PlanDual(const FrameInputs& inputs, const DualSettings& settings) -> std::optional<DualFrame>
{
    const std::optional<CmdRange> hud = HudCommands(inputs.hud, inputs.cmds.size());
    if (!inputs.surface.Portrait() || !hud)
    {
        return std::nullopt;
    }
    const SurfaceSize surface = inputs.surface;
    const float refW = inputs.refWidth.Units();
    const size_t cmdCount = inputs.cmds.size();
    const Panels panels = settings.panels.value_or(DefaultPanels(surface));
    const GlRect world = WorldViewport(surface, panels);
    const GlRect fit = FitViewport(surface, inputs.refWidth);
    const float viewRows = WorldViewRows(surface, world, refW);
    const GlRect hudVp = HudViewport(surface, world, refW);
    const ViewTransform hudView{
        .scaleX = kClipSpan / refW, .scaleY = -kClipSpan / kRefH, .offsetX = -1.0F, .offsetY = 1.0F};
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
              .scissor = ScissorOf(surface, panels.left),
              .clear = kLeftPanelColour,
              .cmds = none})
        .Add({.viewport = hudVp,
              .view = hudView,
              .scissor = ScissorOf(surface, panels.right),
              .clear = kRightPanelColour,
              .cmds = none})
        // HUD content is clipped to the area covered by both quadrants.
        .Add({.viewport = hudVp,
              .view = hudView,
              .scissor = ScissorOf(surface, Union(panels.left, panels.right)),
              .clear = std::nullopt,
              .cmds = *hud});
    const LowerHud lower{
        .cmds = *hud, .viewport = hudVp, .splitPx = panels.left.right, .bandTopPx = static_cast<float>(world.h)};
    if (hud->end == cmdCount)
    {
        return DualFrame{.plan = plan, .hud = lower, .anchors = std::nullopt};
    }
    const ViewportHud vpHud = ViewportHudPass(surface, world, refW, settings);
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

// How far below the panels' top the lower HUD's draws reach left and right of its panels' split, in view pixels; the
// panels' height follows from it, so it must not depend on where they start. The right side reaches at least
// reservedRightRef (reference rows) once anything is drawn there.
auto MeasureHud(std::span<const FrameCommand> cmds, std::span<const FrameVertex> verts, const LowerHud& lower,
                SurfaceSize surface, float refW, std::optional<float> reservedRightRef) -> HudExtents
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
    for (const FrameCommand& command : cmds.subspan(range.first, range.end - range.first))
    {
        std::visit(Overloaded{reach, [](const FrameClear&) {}}, command);
    }
    const auto hudTop = static_cast<float>(surface.H() - hud.y - hud.h);
    const auto toPixels = [&](float y) { return hudTop - lower.bandTopPx + (y * static_cast<float>(hud.h) / kRefH); };
    const auto reserved = [&](float y) { return std::max(y, reservedRightRef.value_or(y)); };
    return {.left = left.transform(toPixels), .right = right.transform(reserved).transform(toPixels)};
}

bool gEnabled = false;
DualSettings gSettings{.panels = std::nullopt, .viewportHudScale = 1.0F, .topInsetPx = 0.0F};
// Lowest reference row the right HUD panel must hold even when nothing is drawn there yet (the weapon slot);
// set by the game's HUD each frame.
std::optional<float> gReservedRightRef;
HudAnchors gAnchors{.bottomGapRef = 0.0F, .rightGapRef = 0.0F, .topLift = 0.0F};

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

void SetTopInset(float pixels)
{
    gSettings.topInsetPx = pixels > 0.0F ? pixels : 0.0F;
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

auto ViewportHudRightGap() -> float
{
    return Active() ? gAnchors.rightGapRef : 0.0F;
}

void SetEnabled(bool enabled)
{
    if (gEnabled != enabled)
    {
        ResetHudContent();
    }
    gEnabled = enabled;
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

auto FrameLayout::Plan(const FrameInputs& inputs) -> FramePlan
{
    if (gMeasured && gMeasured->surface != inputs.surface)
    {
        PortDualScreen::ResetHudContent();
    }
    const std::optional<DualFrame> dual = gEnabled ? PlanDual(inputs, gSettings) : std::optional<DualFrame>{};
    if (!dual)
    {
        return SingleScreenLayout(inputs);
    }
    gAnchors = dual->anchors.value_or(gAnchors);
    const HudExtents measured =
        MeasureHud(inputs.cmds, inputs.verts, dual->hud, inputs.surface, inputs.refWidth.Units(), gReservedRightRef);
    gMeasured =
        Measured{.surface = inputs.surface, .extents = Merge(gMeasured ? gMeasured->extents : HudExtents{}, measured)};
    return dual->plan;
}
