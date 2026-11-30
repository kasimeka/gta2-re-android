// Drawing between two logic steps: the game steps every 33 ms as it always did, but a frame is drawn on every
// display refresh, with every moving sprite and the view camera put partway between their places before and after
// the last step, then put back exactly, so the logic only ever sees whole steps. After reG2's interpolation
// (port/src/interpolation.cpp in the reG2 project).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Before a logic step: the places it starts from.
void gta2_interp_snapshot();
// Nothing to draw from (a load, a long stall).
void gta2_interp_clear();
// Around a draw; alpha in [0, 1] is how far the draw is from the step before the last to the last.
void gta2_interp_apply(float alpha);
void gta2_interp_restore();
// Logic steps run since the previous draw: what the original advanced once per drawn frame advances that often.
unsigned gta2_interp_steps_before_draw();
void gta2_interp_count_step();
void gta2_interp_count_draw();
// Logic steps run since start (wraps); the difference across a refresh is the steps it ran (hitch log).
unsigned gta2_interp_total_steps();

#ifdef __cplusplus
}

#include <stdint.h>

#include <algorithm>
#include <optional>

// Also included by upstream sources (gnu++17): keep this C++17.
namespace PortInterp
{
// Display-rate interpolation on (the default) or off (Kotlin's setting, Interpolation.setEnabled): the game's
// loop (07-interpolation patch) then draws once per logic step, as the original.
bool Enabled();
void SetEnabled(bool enabled);

// The most logic steps one refresh runs to catch up; further behind than that, stepping restarts from now (a load,
// the app paused). The frontend's own catch-up (03-android frontend-frame-catch-up) uses the same bound.
inline constexpr uint32_t kMaxCatchUpSteps = 4;

// The length of one logic step in milliseconds, never zero.
class StepMs
{
  public:
    static constexpr std::optional<StepMs> Of(int32_t ms)
    {
        return ms > 0 ? std::optional<StepMs>(StepMs(static_cast<uint32_t>(ms))) : std::nullopt;
    }
    // cppcheck-suppress functionStatic ; false positive: it reads mMs
    constexpr uint32_t Ms() const
    {
        return mMs;
    }

  private:
    explicit constexpr StepMs(uint32_t ms) : mMs(ms)
    {
    }
    uint32_t mMs;
};

enum class Resync : uint8_t
{
    IfFarBehind,
    Now, // the game asked for it (bForceGameUpdate_6F5880)
};

// What one display refresh does. Times are the game's wrapping millisecond clock.
struct StepPlan
{
    std::optional<uint32_t> restartAt; // the next step becomes due at this time, nothing left to draw from
    uint32_t steps{};
    float alpha{}; // for gta2_interp_apply, once the steps ran
};

// now: when the frame will be on screen; nextStepAt: when the next logic step is due (gMatchStartTime_6F5A28). The
// steps run up to now and the draw sits between the last two.
constexpr StepPlan Plan(uint32_t now, uint32_t nextStepAt, StepMs step, Resync resync)
{
    const uint32_t frameMs = step.Ms();
    const bool restart = resync == Resync::Now ||
                         static_cast<int32_t>(now - nextStepAt) > static_cast<int32_t>(kMaxCatchUpSteps * frameMs);
    const uint32_t start = restart ? now : nextStepAt;
    const int32_t due = static_cast<int32_t>(now - start);
    const uint32_t steps = due < 0 ? 0 : std::min(kMaxCatchUpSteps, static_cast<uint32_t>(due) / frameMs + 1);
    const float ahead =
        static_cast<float>(static_cast<int32_t>(start + steps * frameMs - now)) / static_cast<float>(frameMs);
    return StepPlan{
        restart ? std::optional<uint32_t>(now) : std::nullopt,
        steps,
        std::clamp(1.0f - ahead, 0.0f, 1.0f),
    };
}
} // namespace PortInterp

#if __cplusplus > 201703L
#include <jni.h>

namespace PortInterp
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortInterp
#endif
#endif
