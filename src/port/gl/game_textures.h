// The game's textures (the GBH driver's uploads): a fixed pool of slots, each holding a CPU copy of its texture, kept
// to upload again into a new GL context, and its GL name in the current one. Uploads that arrive without a context go
// up when one exists.
#pragma once
#include <GLES3/gl3.h>
#include <stdint.h>

#include <array>
#include <optional>
#include <span>
#include <variant>

#include "atlas/atlas.h"
#include "rendering/texture_pool.h"

struct TextureSize
{
    uint16_t w;
    uint16_t h;
    constexpr uint32_t Bytes() const
    {
        return static_cast<uint32_t>(w) * h * 4;
    }
};

namespace GameTextures
{
// Paletted textures are at most a style page (256x256); front-end images at most the 640x480 screen, one slot per
// entry of the game's image table; the radar's picture of the level's map (4 texels per block) one slot.
inline constexpr uint32_t kMaxImages = 25;
inline constexpr uint16_t kMapSide = 1024;
inline constexpr TextureClassSpecs kClasses{{
    {64 * 64 * 4, 2048, Eviction::WhenUnused},
    {128 * 128 * 4, 512, Eviction::WhenUnused},
    {256 * 256 * 4, 64, Eviction::WhenUnused},
    {640 * 480 * 4, kMaxImages, Eviction::Never},
    {static_cast<uint32_t>(kMapSide) * kMapSide * 4, 1, Eviction::Never},
}};
using Pool = TexturePool<kClasses>;
inline constexpr uint32_t kMaxContentTextures = Pool::FirstSlot(TextureClass::Image);
inline constexpr uint32_t kMaxTextureBytes = kClasses[static_cast<size_t>(TextureClass::Image)].maxBytes;

// Small textures also fit a kSmallSide square, so each can take an atlas cell; a strip of as few bytes but wider
// (128x16) goes to Medium.
inline constexpr uint16_t kSmallSide = 64;

constexpr bool Fits(TextureClass textureClass, TextureSize size)
{
    const bool square = textureClass != TextureClass::Small || (size.w <= kSmallSide && size.h <= kSmallSide);
    return square && size.Bytes() <= kClasses[static_cast<size_t>(textureClass)].maxBytes;
}

// The smallest content-addressed class that holds a texture this size.
constexpr std::optional<TextureClass> PalettedClassFor(TextureSize size)
{
    for (const TextureClass c : {TextureClass::Small, TextureClass::Medium, TextureClass::Large})
    {
        if (Fits(c, size))
        {
            return c;
        }
    }
    return std::nullopt;
}

// A new GL context: the white fallback, and every live texture uploaded again.
void InitGl();
// The context is gone: its names with it.
void LoseGl();
// Uploads that arrived without a context and have not gone up yet.
int PendingCount();
void FlushPending();

// Asserts the class has room: every slot of it in use by the last two frames means its bound is too small. An
// evicted texture's slot and GL name carry the new one.
Pool::Acquired Create(TextureClass textureClass, TextureSize size, std::span<const uint8_t> rgba);
void Release(TextureId id);
bool Live(TextureId id);
// Drawn by the frame being recorded: not evicted until two presents later.
void MarkUsed(TextureId id);
// Textures made per class since the last call (GTA2_PERF), then zeroed.
std::array<uint32_t, kTextureClassCount> TakeCreatedCounts();
// What a draw binds: the white fallback, an atlas page shared by many small textures, or a texture of its own.
// Consecutive draws with one binding and blend merge into one draw call.
struct WhiteBinding
{
    bool operator==(const WhiteBinding&) const = default;
};
struct PageBinding
{
    uint32_t page;
    bool operator==(const PageBinding&) const = default;
};
struct OwnBinding
{
    uint32_t slot;
    bool operator==(const OwnBinding&) const = default;
};
using Binding = std::variant<WhiteBinding, PageBinding, OwnBinding>;
// A draw's texture looked up once: its binding and, on an atlas page, where it sits to map its 0..1 UVs there.
struct Resolved
{
    Binding binding;
    std::optional<Atlas::UvMap> onPage;
};
Resolved Resolve(std::optional<TextureId> id);
// With a GL context: the GL name to draw with, a 1x1 white texture for untextured primitives and stale ids.
GLuint GlName(std::optional<TextureId> id);
} // namespace GameTextures
