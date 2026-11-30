// Per-frame draw list shared by the GBH renderer and the video driver, drawn
// by the GLES3 renderer (rendering/gl_renderer.cpp) when a frame is presented.
#pragma once
#include <stdint.h>

#include <optional>
#include <span>
#include <variant>

#include "rendering/texture_pool.h"
#include "rendering/view.h"

// The values are the shader's uBlend.
enum class Blend : uint8_t
{
    Opaque = 0,   // texture alpha 0 is discarded (palette colour 0)
    Alpha = 1,    // src-alpha / one-minus-src-alpha, alpha modulated by diffuse
    Additive = 2, // one / one
};

// How the light shader treats a vertex; the values are what it reads (vWorld.w).
enum class LitKind : uint32_t
{
    Unlit = 0,
    Tile = 1,   // a map tile: every light, beams included
    Sprite = 2, // point lights only
};

// 40 bytes. x/y are in the game's reference space (kRefRows high, a RefWidth
// across); w is the reciprocal-W the game supplies (used for perspective-correct texturing).
struct FrameVertex
{
    float x, y, w, u, v;
    uint32_t rgba; // little-endian R,G,B,A bytes
    float wx, wy, wz; // world position, for lit vertices
    LitKind lit;
};
static_assert(sizeof(FrameVertex) == 40);

// Vertices [first, first + count) as triangles with one texture (untextured ones draw white) and blend.
struct FrameTriangles
{
    std::optional<TextureId> texture;
    Blend blend;
    uint32_t first;
    uint32_t count;
};

struct Rgb8
{
    uint8_t r, g, b;
};

// A clear's region in reference pixels, never empty.
class ClearRect
{
public:
    static constexpr std::optional<ClearRect> Of(int32_t left, int32_t top, int32_t right, int32_t bottom)
    {
        if (right <= left || bottom <= top)
        {
            return std::nullopt;
        }
        return ClearRect{left, top, right, bottom};
    }
    constexpr int32_t Left() const { return mLeft; }
    constexpr int32_t Top() const { return mTop; }
    constexpr int32_t Right() const { return mRight; }
    constexpr int32_t Bottom() const { return mBottom; }

private:
    constexpr ClearRect(int32_t left, int32_t top, int32_t right, int32_t bottom)
        : mLeft(left), mTop(top), mRight(right), mBottom(bottom)
    {
    }
    int32_t mLeft, mTop, mRight, mBottom;
};

// Without a rect the whole viewport.
struct FrameClear
{
    Rgb8 colour;
    std::optional<ClearRect> rect;
};

// All zero bytes is an empty FrameTriangles, so all-zero command lists stay in .bss.
using FrameCommand = std::variant<FrameTriangles, FrameClear>;
static_assert(sizeof(FrameCommand) <= 32);

extern "C" {
void gta2_frame_push_triangles(std::optional<TextureId> texture, Blend blend, std::span<const FrameVertex> verts);
void gta2_frame_clear(uint8_t r, uint8_t g, uint8_t b, int32_t left, int32_t top, int32_t right, int32_t bottom);
void gta2_frame_present();
// The last presented frame again (the game showed nothing new this refresh).
void gta2_frame_re_present();
// Frames presented so far (the main loop yields after each one).
uint32_t gta2_port_present_count();
// Called before each game refresh; reset after each present.
void Gta2Port_SetFrameLayout(RefWidth width, int32_t hudOffsetX);
// Keep the HUD's commands of a full draw / replay them in an interpolated draw (D04).
void Gta2Port_HudBegin();
void Gta2Port_HudEnd();
void Gta2Port_HudReplay();
}
