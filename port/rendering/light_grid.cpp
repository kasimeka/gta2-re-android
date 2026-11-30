// Clustered lighting (see light_grid.h).
#include "rendering/light_grid.h"
#include "rendering/gl_renderer.h"

#include <android/log.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <span>
#include <utility>
#include <variant>

#include "common/overloaded.h"

namespace
{
using SceneLights::Light;

constexpr size_t kGridBytes = size_t{LightGrid::kCells} * LightGrid::kCells * LightGrid::kSlots;

// Per cell (laid out along x, then y), kSlots light numbers + 1; 0 ends a cell's list.
struct LightCells
{
    float originX = 0.0f;
    float originY = 0.0f;
    float cellsPerBlock = 1.0f;
    int cellsX = 0;
    std::array<uint8_t, kGridBytes> slots{};
    // Light-in-cell entries left out because their cell already listed kSlots lights.
    int dropped = 0;
};

// The shader's three vec4 arrays per light, in the layout glUniform4fv takes.
struct LightUniforms
{
    std::array<float, kMaxGlLights * 4> posRad{};
    std::array<float, kMaxGlLights * 4> colDx{};
    std::array<float, kMaxGlLights * 4> dyWbc{};
};

static_assert(kMaxGlLights < 255, "light numbers + 1 must fit a grid slot's byte");

// ---- core ----

LightCells BuildLightCells(std::span<const Light> lights)
{
    LightCells g;
    if (lights.empty())
    {
        return g;
    }
    const auto extent = [&](auto pick) {
        return std::accumulate(lights.begin(), lights.end(), std::pair{1e9f, -1e9f}, [&](auto acc, const Light& l) {
            return std::pair{std::min(acc.first, pick(l) - l.radius), std::max(acc.second, pick(l) + l.radius)};
        });
    };
    const auto [minX, maxX] = extent([](const Light& l) { return l.x; });
    const auto [minY, maxY] = extent([](const Light& l) { return l.y; });
    const float cellSize = std::max(1.0f, std::max(maxX - minX, maxY - minY) / LightGrid::kCells);
    g.originX = minX;
    g.originY = minY;
    g.cellsPerBlock = 1.0f / cellSize;
    g.cellsX = std::min(LightGrid::kCells, static_cast<int>(std::ceil((maxX - minX) / cellSize)) + 1);
    const int cellsY = std::min(LightGrid::kCells, static_cast<int>(std::ceil((maxY - minY) / cellSize)) + 1);
    const auto cellOf = [&](float v, float origin, int cells) {
        return std::clamp(static_cast<int>(std::floor((v - origin) / cellSize)), 0, cells - 1);
    };
    for (size_t i = 0; i < lights.size(); ++i)
    {
        const Light& l = lights[i];
        for (int cy = cellOf(l.y - l.radius, minY, cellsY); cy <= cellOf(l.y + l.radius, minY, cellsY); ++cy)
        {
            for (int cx = cellOf(l.x - l.radius, minX, g.cellsX); cx <= cellOf(l.x + l.radius, minX, g.cellsX); ++cx)
            {
                uint8_t* cell = &g.slots[(static_cast<size_t>(cy) * LightGrid::kCells + cx) * LightGrid::kSlots];
                uint8_t* free = std::find(cell, cell + LightGrid::kSlots, uint8_t{0});
                if (free != cell + LightGrid::kSlots)
                {
                    *free = static_cast<uint8_t>(i + 1);
                }
                else
                {
                    ++g.dropped;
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

constexpr BeamUniform BeamUniformOf(const SceneLights::Shape& shape)
{
    return std::visit(Overloaded{[](SceneLights::Point) { return BeamUniform{0.0f, 0.0f, 0.0f, 0.0f}; },
                                 [](const SceneLights::Beam& b) { return BeamUniform{b.dx, b.dy, b.width, 1.0f}; }},
                      shape);
}

// Above any map height: the shader's ceiling fade stays 1.
constexpr float kNoCeiling = 1e6f;

LightUniforms PackLightUniforms(std::span<const Light> lights)
{
    LightUniforms u;
    for (size_t i = 0; i < lights.size(); ++i)
    {
        const Light& l = lights[i];
        const BeamUniform beam = BeamUniformOf(l.shape);
        const size_t at = i * 4;
        u.posRad[at] = l.x, u.posRad[at + 1] = l.y, u.posRad[at + 2] = l.z, u.posRad[at + 3] = l.radius;
        u.colDx[at] = l.colour.r, u.colDx[at + 1] = l.colour.g, u.colDx[at + 2] = l.colour.b, u.colDx[at + 3] = beam.dx;
        u.dyWbc[at] = beam.dy, u.dyWbc[at + 1] = beam.width, u.dyWbc[at + 2] = beam.beam;
        u.dyWbc[at + 3] = l.ceiling.value_or(kNoCeiling);
    }
    return u;
}

// ---- state: set by the game once a frame, drawn by the scene ----

SceneLights::Rgb gAmbient{1.0f, 1.0f, 1.0f};
float gLightScale = 1.0f;
std::array<Light, kMaxGlLights> gLights{};
int gLightCount = 0;
LightUniforms gUniforms;
LightCells gCells;
bool gCellsDirty = true;

GLuint gCellsTex = 0;
GLint gLocAmbient = -1;
GLint gLocLightScale = -1;
GLint gLocLightCount = -1;
GLint gLocPosRad = -1;
GLint gLocColDx = -1;
GLint gLocDyWBeamCeil = -1;
GLint gLocGrid = -1;

// Texture unit 2 holds the light cells.
void SyncCells()
{
    constexpr GLsizei kTexW = LightGrid::kCells * LightGrid::kSlots;
    if (!gCellsTex)
    {
        glGenTextures(1, &gCellsTex);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, gCellsTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, kTexW, LightGrid::kCells, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gCellsDirty = true;
    }
    if (gCellsDirty)
    {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, gCellsTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kTexW, LightGrid::kCells, GL_RED_INTEGER, GL_UNSIGNED_BYTE,
                        gCells.slots.data());
        gCellsDirty = false;
    }
    glActiveTexture(GL_TEXTURE0);
    glUniform4f(gLocGrid, gCells.originX, gCells.originY, gCells.cellsPerBlock, static_cast<float>(gCells.cellsX));
}
} // namespace

namespace LightGrid
{
void InitGl(GLuint program)
{
    gLocAmbient = glGetUniformLocation(program, "uAmbient");
    gLocLightScale = glGetUniformLocation(program, "uLightScale");
    gLocLightCount = glGetUniformLocation(program, "uLightCount");
    gLocPosRad = glGetUniformLocation(program, "uLightPosRad");
    gLocColDx = glGetUniformLocation(program, "uLightColDx");
    gLocDyWBeamCeil = glGetUniformLocation(program, "uLightDyWBeamCeil");
    gLocGrid = glGetUniformLocation(program, "uLightGrid");
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "uLightCells"), 2);
    gCellsTex = 0; // a new context has none
}

void Apply()
{
    glUniform3f(gLocAmbient, gAmbient.r, gAmbient.g, gAmbient.b);
    glUniform1f(gLocLightScale, gLightScale);
    glUniform1i(gLocLightCount, gLightCount);
    SyncCells();
    if (gLightCount == 0)
    {
        return;
    }
    glUniform4fv(gLocPosRad, gLightCount, gUniforms.posRad.data());
    glUniform4fv(gLocColDx, gLightCount, gUniforms.colDx.data());
    glUniform4fv(gLocDyWBeamCeil, gLightCount, gUniforms.dyWbc.data());
}

int Count()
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
    // Lights crowding one place is a real scene, not a bug: each cell keeps its first kSlots; logged as crowding starts.
    if (cells.dropped > 0 && gCells.dropped == 0)
    {
        __android_log_print(ANDROID_LOG_WARN, "GTA2_GL", "light grid: %d light-cell entries past kSlots (%d) left out",
                            cells.dropped, LightGrid::kSlots);
    }
    if (cells.slots != gCells.slots)
    {
        gCellsDirty = true;
    }
    gCells = cells;
}
