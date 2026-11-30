// The game's reference space: frames are laid out kRefRows high and a RefWidth across, then scaled to the surface.
#pragma once
#include <stdint.h>

#include <algorithm>

inline constexpr int32_t kRefRows = 480;
inline constexpr float kRefH = static_cast<float>(kRefRows);

// Width of a frame in reference pixels: 640 (4:3) up to 1280 (8:3), even.
class RefWidth
{
public:
    static constexpr int32_t kMin = 640;
    static constexpr int32_t kMax = 1280;

    // Menus, loading screens and movies: the 640x480 box, shown pillarboxed.
    static constexpr RefWidth Classic() { return RefWidth{kMin}; }
    // The valid width nearest a requested one.
    static constexpr RefWidth Nearest(int32_t requested) { return RefWidth{std::clamp(requested, kMin, kMax) & ~1}; }

    constexpr int32_t Pixels() const { return mPixels; }
    constexpr float Units() const { return static_cast<float>(mPixels); }
    constexpr bool operator==(const RefWidth&) const = default;

private:
    explicit constexpr RefWidth(int32_t pixels) : mPixels(pixels) {}
    int32_t mPixels;
};

static_assert(RefWidth::Nearest(0) == RefWidth::Classic());
static_assert(RefWidth::Nearest(853).Pixels() == 852);
static_assert(RefWidth::Nearest(5000).Pixels() == RefWidth::kMax);

namespace PortView
{
// The selected view's width (vid.cpp; Kotlin sets it with RenderingNative.setViewWidth).
RefWidth Width();
} // namespace PortView
