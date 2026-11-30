// The game's reference space: frames are laid out kRefRows high and a RefWidth across, then scaled to the surface.
// Also included by upstream sources (gnu++17): keep it C++17.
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
    static constexpr RefWidth Classic()
    {
        return RefWidth{kMin};
    }
    // The valid width nearest a requested one.
    static constexpr RefWidth Nearest(int32_t requested)
    {
        return RefWidth{std::clamp(requested, kMin, kMax) & ~1};
    }

    // cppcheck-suppress functionStatic ; false positive: it reads mPixels
    constexpr int32_t Pixels() const
    {
        return mPixels;
    }
    // cppcheck-suppress functionStatic ; false positive: it reads mPixels
    constexpr float Units() const
    {
        return static_cast<float>(mPixels);
    }
    constexpr bool operator==(const RefWidth& other) const
    {
        return mPixels == other.mPixels;
    }

  private:
    explicit constexpr RefWidth(int32_t pixels) : mPixels(pixels)
    {
    }
    int32_t mPixels;
};

static_assert(RefWidth::Nearest(0) == RefWidth::Classic());
static_assert(RefWidth::Nearest(853).Pixels() == 852);
static_assert(RefWidth::Nearest(5000).Pixels() == RefWidth::kMax);

// How much further out than the original the game camera sees, as a multiple of its zoom: 0.5 to 4.
class CameraZoom
{
  public:
    static constexpr float kMin = 0.5f;
    static constexpr float kMax = 4.0f;

    static constexpr CameraZoom Original()
    {
        return CameraZoom{1.0f};
    }
    // The valid zoom nearest a requested one; not a number is the original.
    static constexpr CameraZoom Nearest(float requested)
    {
        return requested == requested ? CameraZoom{std::clamp(requested, kMin, kMax)} : Original();
    }

    constexpr float Multiple() const
    {
        return mMultiple;
    }

  private:
    explicit constexpr CameraZoom(float multiple) : mMultiple(multiple)
    {
    }
    float mMultiple;
};

static_assert(CameraZoom::Nearest(0.1f).Multiple() == CameraZoom::kMin);
static_assert(CameraZoom::Nearest(2.0f).Multiple() == 2.0f);
static_assert(CameraZoom::Nearest(__builtin_nanf("")).Multiple() == 1.0f);

namespace PortView
{
// The selected view's width (vid.cpp; Kotlin sets it with RenderingNative.setViewWidth).
RefWidth Width();
// The selected camera zoom (camera.cpp; Kotlin sets it with RenderingNative.setCameraZoom).
CameraZoom Zoom();
// Reference rows the last frame's world view showed: kRefH at 4:3, more in a tall portrait viewport. The game's
// camera sizes its view bounds from it (02-opengl camera-view-bounds patch).
float Rows();

// Rows a map layer's columns span per unit of its row width: the original's 3/4 covers a 4:3 frame, a taller view
// (viewRows reference rows on screen) shows more. In N: Fix16 in the game, plain numbers in checks.
template <typename N>
N ColumnWidth(N rowWidth, float viewRows)
{
    constexpr float kClassicRowsPerWidth = static_cast<float>(kRefRows) / static_cast<float>(RefWidth::kMin);
    return rowWidth * N(std::max(kClassicRowsPerWidth, viewRows / static_cast<float>(RefWidth::kMin)));
}
} // namespace PortView
