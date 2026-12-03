// What the port itself draws into the game's frames, beside what the game draws through the GBH interface.
#include "rendering/frame.h"
#include "rendering/rendering.h"

#include "common/gta2_assert.h"
#include "gl/game_textures.h"
#include "rendering/frame_list.h"
#include <span>
#include <cstdint>
#include "rendering/texture_pool.h"
#include <optional>

static_assert(PortRendering::kMapSide == GameTextures::kMapSide);

auto PortRendering::CreateMapTexture(std::span<const uint8_t> rgba) -> TextureId
{
    constexpr TextureSize kSize{.w = kMapSide, .h = kMapSide};
    GTA2_ASSERT(rgba.size() == kSize.Bytes(), "map picture of %zu bytes", rgba.size());
    return GameTextures::Create(TextureClass::Map, kSize, rgba).id;
}

void PortRendering::ReleaseTexture(TextureId texture)
{
    GameTextures::Release(texture);
}

void PortRendering::DrawTriangles(std::optional<TextureId> texture, Blend blend, std::span<const FrameVertex> verts)
{
    gta2_frame_push_triangles(texture, blend, verts);
}
