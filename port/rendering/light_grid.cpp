// Clustered lighting (see light_grid.h).
#include "rendering/light_grid.h"
#include "rendering/gl_renderer.h"

#include <GLES3/gl3.h>
#include <android/log.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

#include "common/overloaded.h"
#include "rendering/scene_lights.h"

namespace
{
using SceneLights::Light;

constexpr size_t kGridBytes = size_t{LightGrid::kCells} * LightGrid::kCells * LightGrid::kSlots;

// Per cell (laid out along x, then y), kSlots light numbers + 1; 0 ends a cell's list.
struct LightCells
{
    float originX = 0.0F;
    float originY = 0.0F;
    float cellsPerBlock = 1.0F;
    int cellsX = 0;
    std::array<uint8_t, kGridBytes> slots{};
    // Light-in-cell entries left out because their cell already listed kSlots stronger lights.
    int dropped = 0;
};

// How much a light gives a cell at most: its brightness, faded by the distance to the cell's nearest point.
auto WeightIn(const Light& light, const SceneLights::WorldRect& cell) -> float
{
    const float dx = std::max({cell.minX - light.x, 0.0F, light.x - cell.maxX});
    const float dy = std::max({cell.minY - light.y, 0.0F, light.y - cell.maxY});
    const float reach = std::max(0.0F, 1.0F - (std::hypot(dx, dy) / std::max(light.radius, 1e-3F)));
    return (light.colour.r + light.colour.g + light.colour.b) * reach;
}

// Stronger first; equal weights by position, so which lights a crowded cell keeps never depends on the order the
// game listed them in (that order changes frame to frame, and a cell's lights would flicker with it).
auto Stronger(const Light& a, float weightA, const Light& b, float weightB) -> bool
{
    return std::tuple{weightA, a.x, a.y, a.z, a.radius} > std::tuple{weightB, b.x, b.y, b.z, b.radius};
}

// The shader's three vec4 arrays per light, in the layout glUniform4fv takes.
struct LightUniforms
{
    std::array<float, static_cast<size_t>(kMaxGlLights * 4)> posRad{};
    std::array<float, static_cast<size_t>(kMaxGlLights * 4)> colDx{};
    std::array<float, static_cast<size_t>(kMaxGlLights * 4)> dyWbc{};
};

static_assert(kMaxGlLights < std::numeric_limits<uint8_t>::max(), "light numbers + 1 must fit a grid slot's byte");

auto BuildLightCells(std::span<const Light> lights) -> LightCells
{
    LightCells g;
    if (lights.empty())
    {
        return g;
    }
    const auto extent = [&](auto pick) {
        return std::accumulate(lights.begin(), lights.end(),
                               std::pair{std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest()},
                               [&](auto acc, const Light& light) {
                                   return std::pair{std::min(acc.first, pick(light) - light.radius),
                                                    std::max(acc.second, pick(light) + light.radius)};
                               });
    };
    const auto [minX, maxX] = extent([](const Light& light) { return light.x; });
    const auto [minY, maxY] = extent([](const Light& light) { return light.y; });
    const float cellSize = std::max(1.0F, std::max(maxX - minX, maxY - minY) / LightGrid::kCells);
    g.originX = minX;
    g.originY = minY;
    g.cellsPerBlock = 1.0F / cellSize;
    g.cellsX = std::min(LightGrid::kCells, static_cast<int>(std::ceil((maxX - minX) / cellSize)) + 1);
    const int cellsY = std::min(LightGrid::kCells, static_cast<int>(std::ceil((maxY - minY) / cellSize)) + 1);
    const auto cellOf = [&](float v, float origin, int cells) {
        return std::clamp(static_cast<int>(std::floor((v - origin) / cellSize)), 0, cells - 1);
    };
    for (size_t i = 0; i < lights.size(); ++i)
    {
        const Light& light = lights[i];
        for (int cy = cellOf(light.y - light.radius, minY, cellsY); cy <= cellOf(light.y + light.radius, minY, cellsY);
             ++cy)
        {
            for (int cx = cellOf(light.x - light.radius, minX, g.cellsX);
                 cx <= cellOf(light.x + light.radius, minX, g.cellsX); ++cx)
            {
                const std::span<uint8_t> cell = std::span(g.slots).subspan(
                    (static_cast<size_t>(cy) * LightGrid::kCells + static_cast<size_t>(cx)) * LightGrid::kSlots,
                    LightGrid::kSlots);
                const auto free = std::ranges::find(cell, uint8_t{0});
                if (free != cell.end())
                {
                    *free = static_cast<uint8_t>(i + 1);
                    continue;
                }
                ++g.dropped;
                const SceneLights::WorldRect area{.minX = minX + (static_cast<float>(cx) * cellSize),
                                                  .minY = minY + (static_cast<float>(cy) * cellSize),
                                                  .maxX = minX + (static_cast<float>(cx + 1) * cellSize),
                                                  .maxY = minY + (static_cast<float>(cy + 1) * cellSize)};
                const auto weightOf = [&](uint8_t slot) { return WeightIn(lights[slot - 1U], area); };
                const auto weakest = std::ranges::min_element(cell, [&](uint8_t a, uint8_t b) {
                    return Stronger(lights[b - 1U], weightOf(b), lights[a - 1U], weightOf(a));
                });
                if (Stronger(light, WeightIn(light, area), lights[*weakest - 1U], weightOf(*weakest)))
                {
                    *weakest = static_cast<uint8_t>(i + 1);
                }
            }
        }
    }
    return g;
}

// A beam's direction and width, and the shader's beam flag (z > 0.5); all zero for a point light.
struct BeamUniform
{
    float dx, dy, width, beam;
};

constexpr auto BeamUniformOf(const SceneLights::Shape& shape) -> BeamUniform
{
    return std::visit(
        Overloaded{[](SceneLights::Point) { return BeamUniform{.dx = 0.0F, .dy = 0.0F, .width = 0.0F, .beam = 0.0F}; },
                   [](const SceneLights::Beam& b) {
                       return BeamUniform{.dx = b.dx, .dy = b.dy, .width = b.width, .beam = 1.0F};
                   }},
        shape);
}

// Above any map height: the shader's ceiling fade stays 1.
constexpr float kNoCeiling = 1e6F;

auto PackLightUniforms(std::span<const Light> lights) -> LightUniforms
{
    LightUniforms u;
    for (size_t i = 0; i < lights.size(); ++i)
    {
        const Light& light = lights[i];
        const BeamUniform beam = BeamUniformOf(light.shape);
        const size_t offset = i * 4;
        u.posRad[offset] = light.x, u.posRad[offset + 1] = light.y, u.posRad[offset + 2] = light.z,
        u.posRad[offset + 3] = light.radius;
        u.colDx[offset] = light.colour.r, u.colDx[offset + 1] = light.colour.g, u.colDx[offset + 2] = light.colour.b,
        u.colDx[offset + 3] = beam.dx;
        u.dyWbc[offset] = beam.dy, u.dyWbc[offset + 1] = beam.width, u.dyWbc[offset + 2] = beam.beam;
        u.dyWbc[offset + 3] = light.ceiling.value_or(kNoCeiling);
    }
    return u;
}

// Set by the game once a frame, drawn by the scene.
SceneLights::Rgb gAmbient{.r = 1.0F, .g = 1.0F, .b = 1.0F};
float gLightScale = 1.0F;
std::array<Light, kMaxGlLights> gLights{};
int gLightCount = 0;
LightUniforms gUniforms;
LightCells gCells;
bool gCellsDirty = false; // the cells changed since their last upload

constexpr GLsizei kCellsTexW = LightGrid::kCells * LightGrid::kSlots;

void UploadCells(GLuint cellsTex)
{
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, cellsTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kCellsTexW, LightGrid::kCells, GL_RED_INTEGER, GL_UNSIGNED_BYTE,
                    gCells.slots.data());
    glActiveTexture(GL_TEXTURE0);
    gCellsDirty = false;
}
} // namespace

namespace LightGrid
{
auto BuildGl(GLuint program) -> Gl
{
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "uLightCells"), 2);
    GLuint cellsTex = 0;
    glGenTextures(1, &cellsTex);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, cellsTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, kCellsTexW, LightGrid::kCells, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE,
                 nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    UploadCells(cellsTex);
    return {.cellsTex = cellsTex,
            .ambient = glGetUniformLocation(program, "uAmbient"),
            .lightScale = glGetUniformLocation(program, "uLightScale"),
            .lightCount = glGetUniformLocation(program, "uLightCount"),
            .posRad = glGetUniformLocation(program, "uLightPosRad"),
            .colDx = glGetUniformLocation(program, "uLightColDx"),
            .dyWBeamCeil = glGetUniformLocation(program, "uLightDyWBeamCeil"),
            .grid = glGetUniformLocation(program, "uLightGrid")};
}

void Apply(const Gl& state)
{
    glUniform3f(state.ambient, gAmbient.r, gAmbient.g, gAmbient.b);
    glUniform1f(state.lightScale, gLightScale);
    glUniform1i(state.lightCount, gLightCount);
    if (gCellsDirty)
    {
        UploadCells(state.cellsTex);
    }
    glUniform4f(state.grid, gCells.originX, gCells.originY, gCells.cellsPerBlock, static_cast<float>(gCells.cellsX));
    if (gLightCount == 0)
    {
        return;
    }
    glUniform4fv(state.posRad, gLightCount, gUniforms.posRad.data());
    glUniform4fv(state.colDx, gLightCount, gUniforms.colDx.data());
    glUniform4fv(state.dyWBeamCeil, gLightCount, gUniforms.dyWbc.data());
}

auto Count() -> int
{
    return gLightCount;
}
} // namespace LightGrid

void gta2_gl_set_lighting(SceneLights::Rgb ambient, float lightScale, std::span<const Light> lights)
{
    gAmbient = ambient;
    gLightScale = lightScale;
    GTA2_ASSERT(lights.size() <= kMaxGlLights, "%zu lights past kMaxGlLights", lights.size());
    // The same lights as last frame (lamps that stay put, nothing moving): the same grid, nothing to rebuild.
    if (std::ranges::equal(lights, std::span(gLights).first(static_cast<size_t>(gLightCount))))
    {
        return;
    }
    gLightCount = static_cast<int>(lights.size());
    std::ranges::copy(lights, gLights.begin());
    const std::span<const Light> frameLights = std::span(gLights).first(static_cast<size_t>(gLightCount));
    gUniforms = PackLightUniforms(frameLights);
    const LightCells cells = BuildLightCells(frameLights);
    // Lights crowding one place is a real scene, not a bug: each cell keeps its kSlots strongest; crowding is logged.
    if (cells.dropped > 0 && gCells.dropped == 0)
    {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): the Android log is printf-style
        __android_log_print(ANDROID_LOG_WARN, "GTA2_GL", "light grid: %d light-cell entries past kSlots (%d) left out",
                            cells.dropped, LightGrid::kSlots);
    }
    if (cells.slots != gCells.slots)
    {
        gCellsDirty = true;
    }
    gCells = cells;
}
