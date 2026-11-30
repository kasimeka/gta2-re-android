// The single-screen frame plan (see frame_plan.h).
#include "rendering/frame_plan.h"

#include <cmath>

GlRect FitViewport(SurfaceSize surface, RefWidth refWidth)
{
    const float refW = refWidth.Units();
    const float w = static_cast<float>(surface.W());
    const float h = static_cast<float>(surface.H());
    const float scale = surface.Portrait() ? w / refW : std::min(w / refW, h / kRefH);
    const int32_t fitW = std::max(1, static_cast<int32_t>(std::lround(refW * scale)));
    const int32_t fitH = std::max(1, static_cast<int32_t>(std::lround(kRefH * scale)));
    return {(surface.W() - fitW) / 2, (surface.H() - fitH) / 2, fitW, fitH};
}

FramePlan SingleScreenLayout(const FrameInputs& in)
{
    return SingleScreenPlan(in.surface, in.refWidth, in.cmds.size());
}

FramePlan SingleScreenPlan(SurfaceSize surface, RefWidth refWidth, size_t cmdCount)
{
    const float refW = refWidth.Units();
    const GlRect vp = FitViewport(surface, refWidth);
    const ClearSpace clears{vp, static_cast<float>(vp.w) / refW, static_cast<float>(vp.h) / kRefH};
    FramePlan plan(clears, kRefH);
    plan.Add({vp, {2.0f / refW, -2.0f / kRefH, -1.0f, 1.0f}, std::nullopt, std::nullopt, {0, cmdCount}});
    return plan;
}
