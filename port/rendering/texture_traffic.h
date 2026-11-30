#pragma once
// What one frame's draw commands cost in texture and blend switches, and what sharing one atlas page would leave
// (GTA2_PERF), to size texture atlases. With the atlas built in, commands are already merged per page and atlas UVs
// are page UVs: switches count each draw call's first texture, and repeating vertices count only off-page textures.
#include "rendering/frame.h"
#include "rendering/game_textures.h"

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace TextureTraffic
{
struct Counts
{
    uint32_t textureSwitches{};
    uint32_t blendSwitches{};
    uint32_t distinctTextures{};
    // Commands left if every texture shared one page: runs of consecutive triangles with one blend, plus clears.
    uint32_t onePageCommands{};
    // Textured vertices whose UV leaves [0, 1]: such a draw relies on repeat and can't live in an atlas.
    uint32_t repeatingVertices{};
};

// UVs this far past an edge still count as inside: the game's texel-centre offsets.
inline constexpr float kUvSlack = 1.0F / 512.0F;

constexpr auto OutsideUnit(float c) -> bool
{
    return c < -kUvSlack || c > 1.0F + kUvSlack;
}

constexpr auto Measure(std::span<const FrameCommand> cmds, std::span<const FrameVertex> verts) -> Counts
{
    Counts counts{};
    std::bitset<GameTextures::Pool::kSlots> seen;
    std::optional<std::optional<TextureId>> lastTexture;
    std::optional<Blend> lastBlend;
    for (const FrameCommand& command : cmds)
    {
        const auto* tris = std::get_if<FrameTriangles>(&command);
        if (tris == nullptr)
        {
            ++counts.onePageCommands;
            lastBlend.reset();
            continue;
        }
        counts.textureSwitches += static_cast<uint32_t>(lastTexture && *lastTexture != tris->texture);
        const bool blendChanged = !lastBlend || *lastBlend != tris->blend;
        counts.blendSwitches += static_cast<uint32_t>(lastBlend && blendChanged);
        counts.onePageCommands += static_cast<uint32_t>(blendChanged);
        lastTexture = tris->texture;
        lastBlend = tris->blend;
        if (!tris->texture)
        {
            continue;
        }
        if (!seen.test(tris->texture->slot))
        {
            seen.set(tris->texture->slot);
            ++counts.distinctTextures;
        }
        for (const FrameVertex& v : verts.subspan(tris->first, tris->count))
        {
            counts.repeatingVertices += static_cast<uint32_t>(OutsideUnit(v.u) || OutsideUnit(v.v));
        }
    }
    return counts;
}
namespace detail
{
constexpr FrameVertex kInside{
    .x = 0, .y = 0, .w = 1, .u = 0.5F, .v = 0.5F, .rgba = 0, .wx = 0, .wy = 0, .wz = 0, .lit = LitKind::Unlit};
constexpr FrameVertex kOutside{
    .x = 0, .y = 0, .w = 1, .u = 2.0F, .v = 0.5F, .rgba = 0, .wx = 0, .wy = 0, .wz = 0, .lit = LitKind::Unlit};
constexpr std::array kVerts{kInside, kInside, kInside, kOutside, kInside, kInside};
constexpr TextureId kA{.slot = 1, .generation = 1};
constexpr TextureId kB{.slot = 2, .generation = 1};
constexpr std::array<FrameCommand, 4> kCmds{
    FrameTriangles{.texture = kA, .blend = Blend::Opaque, .first = 0, .count = 3},
    FrameTriangles{.texture = kB, .blend = Blend::Opaque, .first = 3, .count = 3},
    FrameTriangles{.texture = kA, .blend = Blend::Additive, .first = 0, .count = 3},
    FrameTriangles{.texture = kA, .blend = Blend::Additive, .first = 0, .count = 3},
};
constexpr Counts kMeasured = Measure(kCmds, kVerts);
static_assert(kMeasured.textureSwitches == 2);
static_assert(kMeasured.blendSwitches == 1);
static_assert(kMeasured.distinctTextures == 2);
static_assert(kMeasured.onePageCommands == 2);
static_assert(kMeasured.repeatingVertices == 1);
} // namespace detail
} // namespace TextureTraffic
