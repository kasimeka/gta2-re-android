#pragma once
// Frame pacing maths: how often a frame cap lets frames be drawn on a display's refresh periods, and when the frame
// being drawn will be shown. The platform's frame pacer (on Android, Swappy) supplies the periods and times.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

#include "common/overloaded.h"

namespace Pacing
{
struct Uncapped
{
};
// A positive frame rate; Of is the only way in.
class Fps
{
  public:
    static constexpr std::optional<Fps> Of(int fps)
    {
        return fps > 0 ? std::optional{Fps{fps}} : std::nullopt;
    }
    constexpr int Value() const
    {
        return fps_;
    }

  private:
    constexpr explicit Fps(int fps) : fps_(fps)
    {
    }
    int fps_;
};
// How often frames may be drawn.
using FrameCap = std::variant<Uncapped, Fps>;

// A presentation time further ahead than this is not believed (a stall, a mismatch): the frame is drawn for now.
constexpr double kMaxAheadMs = 100.0;
// Refresh rates the display offers, at most.
constexpr int kMaxRefreshRates = 16;

constexpr uint64_t kNsPerSecond = 1'000'000'000;

// The shortest time between frames a cap allows, given the display's refresh periods (shortest first).
constexpr auto SwapIntervalNs(const FrameCap& cap, uint64_t shortestRefreshNs) -> uint64_t
{
    return std::visit(Overloaded{
                          [&](Uncapped) { return shortestRefreshNs; },
                          [](Fps fps) { return kNsPerSecond / static_cast<uint64_t>(fps.Value()); },
                      },
                      cap);
}

// The refresh periods the display offers, as the frame pacer reports them.
class RefreshPeriods
{
  public:
    using Array = std::array<uint64_t, kMaxRefreshRates>;
    // reported is what the frame pacer returned: how many it wrote, or a negative error.
    constexpr RefreshPeriods(const Array& periodsNs, int reported)
        : ns_(periodsNs), count_(static_cast<size_t>(std::clamp(reported, 0, kMaxRefreshRates)))
    {
    }
    [[nodiscard]] constexpr auto All() const -> std::span<const uint64_t>
    {
        return std::span{ns_}.first(count_);
    }

  private:
    Array ns_;
    size_t count_;
};

constexpr auto Shortest(const RefreshPeriods& periods) -> std::optional<uint64_t>
{
    const std::span<const uint64_t> all = periods.All();
    return all.empty() ? std::nullopt : std::optional{*std::ranges::min_element(all)};
}

// When the frame being drawn will be shown, in ms: the frame pacer's presentation time when it is believable, else
// now.
constexpr auto FrameTimeMs(double nowMs, std::optional<double> presentMs) -> uint32_t
{
    const bool believable = presentMs && *presentMs >= nowMs && *presentMs - nowMs <= kMaxAheadMs;
    return static_cast<uint32_t>(believable ? *presentMs : nowMs);
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
static_assert(FrameTimeMs(1000.0, std::nullopt) == 1000);
static_assert(FrameTimeMs(1000.0, 1016.0) == 1016);
static_assert(FrameTimeMs(1000.0, 1000.0 + kMaxAheadMs + 1.0) == 1000);
static_assert(FrameTimeMs(1000.0, 990.0) == 1000);
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

} // namespace Pacing
