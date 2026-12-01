// GPU time per frame (EXT_disjoint_timer_query) for the GTA2_PERF log: a ring of queries, each read back a few frames
// later so measuring never stalls the pipeline.
#pragma once
#include <optional>

namespace GpuTimer
{
// A new GL context: look for the extension, make the queries.
void InitGl();
// Around one frame's drawing.
void Begin();
void End();
// The latest finished frame's GPU time; none without the extension or before a result came back.
std::optional<double> LastMs();
} // namespace GpuTimer
