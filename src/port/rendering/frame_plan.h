// How a frame's commands reach the surface: a few passes, each with its viewport, view transform, scissor and an
// optional clear, drawing a range of the frame's commands. Planned without GL; the renderer (gl_renderer.cpp) is the
// only code that executes a plan.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <optional>
#include <span>

#include "rendering/frame.h"
#include "rendering/view.h"

// The drawing surface in pixels, at least 1x1.
class SurfaceSize
{
  public:
    static constexpr SurfaceSize Of(int32_t width, int32_t height)
    {
        return SurfaceSize{std::max(1, width), std::max(1, height)};
    }
    constexpr int32_t W() const
    {
        return mW;
    }
    constexpr int32_t H() const
    {
        return mH;
    }
    constexpr bool Portrait() const
    {
        return mH > mW;
    }
    constexpr bool operator==(const SurfaceSize&) const = default;

  private:
    constexpr SurfaceSize(int32_t width, int32_t height) : mW(width), mH(height)
    {
    }
    int32_t mW, mH;
};

// GL pixels, origin bottom-left.
struct GlRect
{
    int32_t x, y, w, h;
};

// GL clip space runs from -1 to 1.
inline constexpr float kClipSpan = 2.0F;

// The vertex shader's uView: clip position = reference position * scale + offset.
struct ViewTransform
{
    float scaleX, scaleY, offsetX, offsetY;
};

// Commands [first, end) of a frame.
struct CmdRange
{
    size_t first;
    size_t end;
};

// Where a frame's HUD sits in its commands: from start, up to end when the frame marked one.
struct HudRange
{
    size_t start{};
    std::optional<size_t> end;
};

// 0..1 per channel.
struct ClearColour
{
    float r, g, b;
};

struct FramePass
{
    GlRect viewport{};
    ViewTransform view{};
    // Without one the scissor test is off.
    std::optional<GlRect> scissor;
    // Applied to the scissor box (the whole surface without one) before the pass draws.
    std::optional<ClearColour> clear;
    CmdRange cmds{};
};

// Where clear commands' reference rects land: an origin and reference-to-pixel scales.
struct ClearSpace
{
    GlRect viewport;
    float scaleX, scaleY;
};

// The world, the two dual-screen HUD panels' clears, the lower HUD and the viewport HUD.
inline constexpr size_t kMaxFramePasses = 5;

class FramePlan
{
  public:
    FramePlan(ClearSpace clears, float viewRows) : mClears(clears), mViewRows(viewRows)
    {
    }

    FramePlan& Add(const FramePass& pass)
    {
        GTA2_ASSERT(mCount < kMaxFramePasses, "frame plan full (%zu passes)", kMaxFramePasses);
        mPasses[mCount++] = pass;
        return *this;
    }
    std::span<const FramePass> Passes() const
    {
        return std::span(mPasses).first(mCount);
    }
    const ClearSpace& Clears() const
    {
        return mClears;
    }
    // Reference rows the world view shows (kRefH unless a tall viewport shows more); read by the game's camera.
    float ViewRows() const
    {
        return mViewRows;
    }

  private:
    std::array<FramePass, kMaxFramePasses> mPasses{};
    size_t mCount = 0;
    ClearSpace mClears;
    float mViewRows;
};

// What a frame plan is made from.
struct FrameInputs
{
    SurfaceSize surface;
    RefWidth refWidth;
    std::optional<HudRange> hud;
    std::span<const FrameCommand> cmds;
    std::span<const FrameVertex> verts;
};

// Where a refW x 480 frame goes on the surface: in portrait the full width, centred vertically (the HUD stays inside
// the screen); in landscape as large as fits, centred.
GlRect FitViewport(SurfaceSize surface, RefWidth refWidth);

// The frame fitted to the surface, all commands in one pass.
FramePlan SingleScreenPlan(SurfaceSize surface, RefWidth refWidth, size_t cmdCount);
FramePlan SingleScreenLayout(const FrameInputs& in);

namespace FrameLayout
{
// Lays each frame out over the surface. Defined by the dual-screen slice, which may use the screen's halves, or by its
// off stub as SingleScreenLayout.
FramePlan Plan(const FrameInputs& in);
} // namespace FrameLayout
