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

auto SingleScreenLayout(const FrameInputs& inputs) -> FramePlan
{
    return SingleScreenPlan(inputs.surface, inputs.refWidth, inputs.cmds.size());
}

auto SingleScreenPlan(SurfaceSize surface, RefWidth refWidth, size_t cmdCount) -> FramePlan
{
    const float refW = refWidth.Units();
    const GlRect viewport = FitViewport(surface, refWidth);
    const ClearSpace clears{.viewport = viewport,
                            .scaleX = static_cast<float>(viewport.w) / refW,
                            .scaleY = static_cast<float>(viewport.h) / kRefH};
    FramePlan plan(clears, kRefH);
    plan.Add({.viewport = viewport,
              .view = {.scaleX = kClipSpan / refW, .scaleY = -kClipSpan / kRefH, .offsetX = -1.0F, .offsetY = 1.0F},
              .scissor = std::nullopt,
              .clear = std::nullopt,
              .cmds = {.first = 0, .end = cmdCount}});
    return plan;
}
