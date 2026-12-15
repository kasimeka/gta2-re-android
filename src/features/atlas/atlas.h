#pragma once
// Texture atlas pages for the game's small textures (at most 64x64): each small slot of the texture pool owns one
// fixed cell, so a frame's draws share a few GL textures and the frame recording merges them into few draw calls.
// Built at runtime from what the game registers; nothing is stored. Compiled out with GTA2_ENABLE_TEXTURE_ATLAS=OFF.
#include <GLES3/gl3.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "common/gta2_assert.h"

namespace Atlas
{
#ifdef GTA2_TEXTURE_ATLAS
inline constexpr bool kEnabled = true;
#else
inline constexpr bool kEnabled = false;
#endif

// A cell holds the largest small texture plus a one-texel border copied from its edge, so nearest sampling at a
// UV of exactly 0 or 1 never reads a neighbour.
inline constexpr uint32_t kCellTexels = 64;
inline constexpr uint32_t kBorder = 1;
inline constexpr uint32_t kCellPitch = kCellTexels + (2 * kBorder);
inline constexpr uint32_t kCellsPerSide = 32;
inline constexpr uint32_t kCellsPerPage = kCellsPerSide * kCellsPerSide;
inline constexpr uint32_t kPageSide = kCellsPerSide * kCellPitch;
inline constexpr size_t kRgbaBytes = 4;

// The pages one GL context makes at most.
inline constexpr uint32_t kMaxPages = 2;

constexpr auto PagesFor(uint32_t cells) -> uint32_t
{
    return (cells + kCellsPerPage - 1) / kCellsPerPage;
}

// A cell's number across all pages, page by page.
struct CellIndex
{
    uint32_t v;
};

// Where a cell's texture starts on its page, past the border.
struct Cell
{
    uint32_t page;
    uint32_t x;
    uint32_t y;
};

constexpr auto CellOf(CellIndex index) -> Cell
{
    const uint32_t onPage = index.v % kCellsPerPage;
    return {.page = index.v / kCellsPerPage,
            .x = ((onPage % kCellsPerSide) * kCellPitch) + kBorder,
            .y = ((onPage / kCellsPerSide) * kCellPitch) + kBorder};
}

// A texture's size in texels, at most a cell.
struct Extent
{
    uint32_t w;
    uint32_t h;
};

// A texture's 0..1 UVs become page UVs: u' = u0 + u * du.
struct UvMap
{
    float u0;
    float v0;
    float du;
    float dv;
};

constexpr auto UvMapOf(Cell cell, Extent size) -> UvMap
{
    constexpr auto kSide = static_cast<float>(kPageSide);
    return {.u0 = static_cast<float>(cell.x) / kSide,
            .v0 = static_cast<float>(cell.y) / kSide,
            .du = static_cast<float>(size.w) / kSide,
            .dv = static_cast<float>(size.h) / kSide};
}

inline constexpr uint32_t kBorderedBytes = kCellPitch * kCellPitch * kRgbaBytes;

// The w x h texture with its edge texels repeated one texel outward on every side, (w + 2) x (h + 2) texels.
constexpr void WithBorder(std::span<const uint8_t> rgba, Extent size, std::span<uint8_t> out)
{
    const uint32_t w = size.w;
    const uint32_t h = size.h;
    GTA2_ASSERT(w > 0 && h > 0 && w <= kCellTexels && h <= kCellTexels, "atlas texture %ux%u past a cell", w, h);
    const uint32_t outW = w + (2 * kBorder);
    GTA2_ASSERT(rgba.size() >= static_cast<size_t>(w) * h * kRgbaBytes &&
                    out.size() >= static_cast<size_t>(outW) * (h + (2 * kBorder)) * kRgbaBytes,
                "atlas border of %ux%u given %zu bytes in, %zu out", w, h, rgba.size(), out.size());
    for (uint32_t y = 0; y < h + (2 * kBorder); ++y)
    {
        const uint32_t sy = y == 0 ? 0 : (y > h ? h - 1 : y - 1);
        for (uint32_t x = 0; x < outW; ++x)
        {
            const uint32_t sx = x == 0 ? 0 : (x > w ? w - 1 : x - 1);
            const size_t from = ((static_cast<size_t>(sy) * w) + sx) * kRgbaBytes;
            const size_t to = ((static_cast<size_t>(y) * outW) + x) * kRgbaBytes;
            for (size_t c = 0; c < kRgbaBytes; ++c)
            {
                out[to + c] = rgba[from + c];
            }
        }
    }
}

namespace Checks
{
static_assert(kPageSide == 2112);
static_assert(PagesFor(2048) == 2 && PagesFor(1) == 1 && PagesFor(1025) == 2);
static_assert(CellOf({0}).page == 0 && CellOf({0}).x == 1 && CellOf({0}).y == 1);
static_assert(CellOf({33}).x == kCellPitch + 1 && CellOf({33}).y == kCellPitch + 1);
static_assert(CellOf({1024}).page == 1 && CellOf({1024}).x == 1);
static_assert(UvMapOf(CellOf({0}), {.w = 64, .h = 64}).du == 64.0F / 2112.0F);

constexpr auto BorderRepeatsEdges() -> bool
{
    // 2x1 texels A, B become a 4x3 block whose border repeats them: A A B B on every row.
    const std::array<uint8_t, 8> in{1, 1, 1, 1, 2, 2, 2, 2};
    std::array<uint8_t, 4 * 3 * 4> out{};
    WithBorder(in, {.w = 2, .h = 1}, out);
    for (size_t row = 0; row < 3; ++row)
    {
        const size_t at = row * 4 * kRgbaBytes;
        if (out[at] != 1 || out[at + 4] != 1 || out[at + 8] != 2 || out[at + 12] != 2)
        {
            return false;
        }
    }
    return true;
}
static_assert(BorderRepeatsEdges());
} // namespace Checks

// One GL context's pages: created whole, `pages` of them, page side kPageSide.
void InitGl(uint32_t pages);
void LoseGl();
// The page's GL name; asserts a context and the page.
auto PageName(uint32_t page) -> GLuint;
// Writes the texture with its border into its cell; asserts a context.
void Upload(CellIndex index, Extent size, std::span<const uint8_t> rgba);
} // namespace Atlas
