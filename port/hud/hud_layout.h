// HUD layout maths for the patches that move the game's HUD (02-opengl, 05-dual-screen): pure functions of the
// values the patch reads at its edge. Included by upstream sources (gnu++17): keep it C++17.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <optional>

#include "rendering/rendering.h"

namespace PortHud
{
inline constexpr int32_t kRefW = RefWidth::Classic().Pixels();

// The camera's UI scale (field_A8_ui_scale): surface pixels per reference pixel, always positive.
class UiScale
{
  public:
    static constexpr std::optional<UiScale> Of(float scale)
    {
        return scale > 0.0f ? std::optional<UiScale>(UiScale(scale)) : std::nullopt;
    }
    constexpr float PxPerRow() const
    {
        return mScale;
    }

  private:
    explicit constexpr UiScale(float scale) : mScale(scale)
    {
    }
    float mScale;
};

// HUD draw coordinates in reference rows get multiplied by the UI scale into surface pixels (Draw.cpp's anchoring).
struct SurfacePx
{
    float px;
};
struct RefRows
{
    int32_t rows;
};

constexpr RefRows ToReferenceRows(SurfacePx px, UiScale scale)
{
    return RefRows{static_cast<int32_t>(px.px / scale.PxPerRow())};
}
constexpr SurfacePx ToSurfacePx(RefRows rows, UiScale scale)
{
    return SurfacePx{static_cast<float>(rows.rows) * scale.PxPerRow()};
}

// How far the brief subtitle drops into the free space below a dual-screen viewport's HUD, keeping a margin.
constexpr RefRows SubtitleDrop(SurfacePx bottomGap, UiScale scale)
{
    constexpr float kBottomMarginPx = 4.0f;
    const float gap = bottomGap.px - kBottomMarginPx;
    return gap > 0.0f ? ToReferenceRows(SurfacePx{gap}, scale) : RefRows{0};
}

// Width to wrap HUD text at so it still fits once drawn at the HUD scale (never wider than the game's own).
constexpr int32_t WrapWidth(int32_t maxWidth, float hudScale)
{
    constexpr int32_t kSideMargin = 48;
    return static_cast<int32_t>(static_cast<float>(maxWidth - kSideMargin) / std::max(hudScale, 1.0f));
}

inline constexpr size_t kQuitLines = 3;

struct WrappedText
{
    int32_t lines;
    int32_t width;
};

struct TextOrigin
{
    int32_t x;
    int32_t y;
};

// The quit prompt's lines, each centred across the frame and stacked centred down it, kept off the edges.
constexpr std::array<TextOrigin, kQuitLines> QuitLayout(const std::array<WrappedText, kQuitLines>& texts,
                                                        int32_t lineHeight)
{
    constexpr int32_t kEdgeMargin = 24;
    std::array<int32_t, kQuitLines> heights{};
    int32_t total = 0;
    for (size_t i = 0; i < kQuitLines; ++i)
    {
        heights[i] = std::max(texts[i].lines, 1) * lineHeight;
        total += heights[i];
    }
    std::array<TextOrigin, kQuitLines> origins{};
    int32_t y = std::max((kRefRows - total) / 2, kEdgeMargin);
    for (size_t i = 0; i < kQuitLines; ++i)
    {
        origins[i] = TextOrigin{std::max((kRefW - texts[i].width) / 2, kEdgeMargin), y};
        y += heights[i];
    }
    return origins;
}

static_assert(QuitLayout({{{1, 200}, {1, 600}, {0, 700}}}, 20)[0].x == 220);
static_assert(QuitLayout({{{1, 200}, {1, 600}, {0, 700}}}, 20)[1].x == 24);
static_assert(QuitLayout({{{1, 200}, {1, 600}, {0, 700}}}, 20)[2].y == 250);
static_assert(QuitLayout({{{30, 10}, {1, 10}, {1, 10}}}, 20)[0].y == 24);

struct SpriteSize
{
    int32_t width;
    int32_t height;
};

// Where the power-up icons start (their right edge, drawn leftwards) and how far their row sits from the game's.
struct PowerupRow
{
    int32_t rightX;
    int32_t yShift;
};

inline constexpr PowerupRow kClassicPowerupRow{639, 0};

// Dual-screen: the power-ups go left of the weapon icon on its row, or on the empty slot's row when no weapon is held.
constexpr PowerupRow PowerupRowBesideWeapon(std::optional<SpriteSize> weaponIcon)
{
    constexpr int32_t kIconRow = 117;
    constexpr int32_t kEmptySlotRow = 55;
    constexpr int32_t kWeaponTop = 44;
    constexpr int32_t kWeaponRight = 638;
    constexpr int32_t kGap = 6;
    return weaponIcon
               ? PowerupRow{kWeaponRight - weaponIcon->width - kGap, weaponIcon->height / 2 + kWeaponTop - kIconRow}
               : PowerupRow{kClassicPowerupRow.rightX, kEmptySlotRow - kIconRow};
}

static_assert(PowerupRowBesideWeapon(std::nullopt).yShift == -62);
static_assert(PowerupRowBesideWeapon(SpriteSize{40, 30}).rightX == 592);
static_assert(PowerupRowBesideWeapon(SpriteSize{40, 30}).yShift == -58);

// The surface the HUD is drawn on, in N (Fix16 in the game, plain numbers in checks): pixels and the UI scale.
template <typename N>
struct Screen
{
    N width;
    N height;
    N scale;
};

// Which edge a reference x or y keeps its distance to: the game's 640x480 HUD spread over a wider or taller screen.
enum class BandX : uint8_t
{
    Left,
    Centre,
    Right,
};
enum class BandY : uint8_t
{
    Top,
    Bottom,
};

template <typename N>
constexpr BandX BandOf(N x)
{
    constexpr int32_t kRightFrom = 500; // past this, kept to the right edge
    constexpr int32_t kCentreFrom = 140;
    return x > N(kRightFrom) ? BandX::Right : x >= N(kCentreFrom) ? BandX::Centre : BandX::Left;
}

template <typename N>
constexpr BandY BandOfY(N y)
{
    constexpr int32_t kBottomFrom = 320; // past this, kept to the bottom edge
    return y > N(kBottomFrom) ? BandY::Bottom : BandY::Top;
}

template <typename N>
constexpr N AnchorX(N x, const Screen<N>& screen)
{
    switch (BandOf(x))
    {
    case BandX::Right:
        return screen.width - (N(kRefW) - x) * screen.scale;
    case BandX::Centre:
        return (screen.width / 2) + (x - N(kRefW / 2)) * screen.scale;
    case BandX::Left:
        return x * screen.scale;
    }
    __builtin_unreachable();
}

template <typename N>
constexpr N AnchorY(N y, const Screen<N>& screen)
{
    switch (BandOfY(y))
    {
    case BandY::Bottom:
        return screen.height - (N(kRefRows) - y) * screen.scale;
    case BandY::Top:
        return y * screen.scale;
    }
    __builtin_unreachable();
}

static_assert(AnchorX(600.0f, Screen<float>{2000.0f, 900.0f, 2.0f}) == 1920.0f);
static_assert(AnchorX(320.0f, Screen<float>{2000.0f, 900.0f, 2.0f}) == 1000.0f);
static_assert(AnchorX(100.0f, Screen<float>{2000.0f, 900.0f, 2.0f}) == 200.0f);
static_assert(AnchorY(470.0f, Screen<float>{2000.0f, 900.0f, 2.0f}) == 880.0f);
static_assert(AnchorY(100.0f, Screen<float>{2000.0f, 900.0f, 2.0f}) == 200.0f);
} // namespace PortHud
