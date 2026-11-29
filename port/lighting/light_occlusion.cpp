// Which map cells stop light, handed to the renderer so lights do not shine through walls. The cell
// classification follows reG2's ambient occlusion (port/src/ambient_occlusion.cpp in the reG2 project).
#include "lighting.hpp"
#include "block_face.hpp"
#include "map_0x370.hpp"
#include "rendering/gl_renderer.h"

#include <algorithm>
#include <array>

namespace PortLighting
{
namespace
{
constexpr int kSize = kOcclusionSize;
constexpr int kLevels = kOcclusionLevels;
// Rows classified again per frame, to follow the blocks scripts change (the whole map in about 4 seconds).
constexpr int kRowsPerFrame = 2;

using Column = std::array<u8, kLevels>;

u8 sCells[kLevels][kSize][kSize];
const void* sDmap = nullptr; // the map the volume was built from
int sNextRow = 0;

bool HasFace(u16 word)
{
    return (word & block_face::tile_idx_mask) != 0 && (word & block_face::flat) == 0;
}

// A cell stops light when it has a lid (the top of anything solid), is the inside of a building (under a
// roof with no ground lid below, unlike the street under a bridge), is walled on all four sides (a pillar)
// or is a diagonal wall. Ramps and part-filled blocks let light past.
bool StopsLight(const gmp_block_info* pBlock, bool lid, bool interior)
{
    if (!pBlock)
    {
        return interior;
    }
    const u8 slope = GET_SLOPE_BITS(pBlock->field_B_slope_type);
    const int walls = HasFace(pBlock->field_0_left) + HasFace(pBlock->field_2_right) + HasFace(pBlock->field_4_top) +
                      HasFace(pBlock->field_6_bottom);
    if (IS_GRADIENT_SLOPE(pBlock->field_B_slope_type) || IS_PARTIAL_BLOCK(slope))
    {
        return false;
    }
    if (slope >= DIAGONAL_WALL_UP_LEFT && slope <= TRIANGULAR_SIDES_DIAGONAL_DOWN_RIGHT)
    {
        return walls > 0 || lid;
    }
    return lid || interior || walls == 4;
}

Column ClassifyColumn(const Map_0x370& map, int x, int y)
{
    std::array<const gmp_block_info*, kLevels> blocks{};
    std::array<bool, kLevels> lids{};
    for (int z = 0; z < kLevels; ++z)
    {
        blocks[z] = map.GetBlockOrNull_452980(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(z));
        lids[z] = blocks[z] && HasFace(blocks[z]->field_8_lid);
    }
    const auto any = [](auto from, auto to) { return std::any_of(from, to, [](bool b) { return b; }); };
    Column out{};
    for (int z = 0; z < kLevels; ++z)
    {
        const bool interior = any(lids.begin() + z + 1, lids.end()) && !any(lids.begin(), lids.begin() + z);
        out[z] = StopsLight(blocks[z], lids[z], interior) ? 255 : 0;
    }
    return out;
}

// Writes row y into the volume; true when anything in it changed.
bool StoreRow(const Map_0x370& map, int y)
{
    bool changed = false;
    for (int x = 0; x < kSize; ++x)
    {
        const Column c = ClassifyColumn(map, x, y);
        for (int z = 0; z < kLevels; ++z)
        {
            changed |= sCells[z][y][x] != c[z];
            sCells[z][y][x] = c[z];
        }
    }
    return changed;
}
} // namespace

void UpdateOcclusion()
{
    const Map_0x370* pMap = gMap_0x370_6F6268;
    if (!pMap || !pMap->field_0_pDmap)
    {
        return;
    }
    bool changed = false;
    if (sDmap != pMap->field_0_pDmap)
    {
        sDmap = pMap->field_0_pDmap;
        for (int y = 0; y < kSize; ++y)
        {
            StoreRow(*pMap, y);
        }
        sNextRow = 0;
        changed = true;
    }
    else
    {
        for (int i = 0; i < kRowsPerFrame; ++i, sNextRow = (sNextRow + 1) % kSize)
        {
            changed |= StoreRow(*pMap, sNextRow);
        }
    }
    if (changed)
    {
        gta2_gl_set_occlusion(&sCells[0][0][0]);
    }
}

void ClearOcclusion()
{
    if (sDmap)
    {
        sDmap = nullptr;
        gta2_gl_set_occlusion(nullptr);
    }
}
} // namespace PortLighting
