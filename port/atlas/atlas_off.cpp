#include "atlas/atlas.h"

#include <GLES3/gl3.h>

#include <cstdint>
#include <span>

#include "common/gta2_assert.h"

// Compiled out: GameTextures never places a texture on a page, so none of these is reached.
namespace Atlas
{
void InitGl(uint32_t /*pages*/)
{
}

void LoseGl()
{
}

auto PageName(uint32_t page) -> GLuint
{
    GTA2_ASSERT(false, "atlas page %u asked for with the atlas compiled out", page);
    return 0;
}

void Upload(uint32_t cellIndex, Extent /*size*/, std::span<const uint8_t> /*rgba*/)
{
    GTA2_ASSERT(false, "atlas cell %u written with the atlas compiled out", cellIndex);
}
} // namespace Atlas
