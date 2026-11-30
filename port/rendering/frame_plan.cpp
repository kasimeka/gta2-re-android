// The single-screen frame plan (see frame_plan.h).
#include "rendering/frame_plan.h"
#include "rendering/view.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <optional>

auto FitViewport(SurfaceSize surface, RefWidth refWidth) -> GlRect
{
    const float refW = refWidth.Units();
    const auto w = static_cast<float>(surface.W());
    const auto h = static_cast<float>(surface.H());
    const float scale = surface.Portrait() ? w / refW : std::min(w / refW, h / kRefH);
    const int32_t fitW = std::max(1, static_cast<int32_t>(std::lround(refW * scale)));
    const int32_t fitH = std::max(1, static_cast<int32_t>(std::lround(kRefH * scale)));
    return {.x = (surface.W() - fitW) / 2, .y = (surface.H() - fitH) / 2, .w = fitW, .h = fitH};
}

auto SingleScreenLayout(const FrameInputs& in) -> FramePlan
{
    return SingleScreenPlan(in.surface, in.refWidth, in.cmds.size());
}

auto SingleScreenPlan(SurfaceSize surface, RefWidth refWidth, size_t cmdCount) -> FramePlan
{
    const float refW = refWidth.Units();
    const GlRect vp = FitViewport(surface, refWidth);
    const ClearSpace clears{
        .viewport = vp, .scaleX = static_cast<float>(vp.w) / refW, .scaleY = static_cast<float>(vp.h) / kRefH};
    FramePlan plan(clears, kRefH);
    plan.Add({.viewport = vp,
              .view = {.scaleX = 2.0F / refW, .scaleY = -2.0F / kRefH, .offsetX = -1.0F, .offsetY = 1.0F},
              .scissor = std::nullopt,
              .clear = std::nullopt,
              .cmds = {.first = 0, .end = cmdCount}});
    return plan;
}
