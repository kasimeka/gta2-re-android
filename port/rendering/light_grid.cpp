// Clustered lighting (see light_grid.h).
#include "rendering/light_grid.h"
#include "rendering/gl_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numeric>
#include <utility>

namespace
{
constexpr size_t kGridBytes = size_t{LightGrid::kCells} * LightGrid::kCells * LightGrid::kSlots;

// Per cell (laid out along x, then y), kSlots light numbers + 1; 0 ends a cell's list.
struct LightCells
{
    float originX = 0.0f;
    float originY = 0.0f;
    float cellsPerBlock = 1.0f;
    int cellsX = 0;
    std::array<uint8_t, kGridBytes> slots{};
};

static_assert(kMaxGlLights < 255, "light numbers + 1 must fit a grid slot's byte");

// ---- core ----

LightCells BuildLightCells(const GLLight* lights, int count)
{
    LightCells g;
    if (count <= 0)
    {
        return g;
    }
    const auto extent = [&](auto pick) {
        return std::accumulate(lights, lights + count, std::pair{1e9f, -1e9f}, [&](auto acc, const GLLight& l) {
            return std::pair{std::min(acc.first, pick(l) - l.radius), std::max(acc.second, pick(l) + l.radius)};
        });
    };
    const auto [minX, maxX] = extent([](const GLLight& l) { return l.x; });
    const auto [minY, maxY] = extent([](const GLLight& l) { return l.y; });
    const float cellSize = std::max(1.0f, std::max(maxX - minX, maxY - minY) / LightGrid::kCells);
    g.originX = minX;
    g.originY = minY;
    g.cellsPerBlock = 1.0f / cellSize;
    g.cellsX = std::min(LightGrid::kCells, static_cast<int>(std::ceil((maxX - minX) / cellSize)) + 1);
    const int cellsY = std::min(LightGrid::kCells, static_cast<int>(std::ceil((maxY - minY) / cellSize)) + 1);
    const auto cellOf = [&](float v, float origin, int cells) {
        return std::clamp(static_cast<int>(std::floor((v - origin) / cellSize)), 0, cells - 1);
    };
    for (int i = 0; i < count; ++i)
    {
        const GLLight& l = lights[i];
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
            }
        }
    }
    return g;
}

// ---- state: set by the game once a frame, drawn by the scene ----

float gAmbR = 1.0f, gAmbG = 1.0f, gAmbB = 1.0f, gLightScale = 1.0f;
std::array<GLLight, kMaxGlLights> gLights{};
int gLightCount = 0;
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
    glUniform3f(gLocAmbient, gAmbR, gAmbG, gAmbB);
    glUniform1f(gLocLightScale, gLightScale);
    glUniform1i(gLocLightCount, gLightCount);
    SyncCells();
    if (gLightCount == 0)
    {
        return;
    }
    std::array<float, kMaxGlLights * 4> posRad{};
    std::array<float, kMaxGlLights * 4> colDx{};
    std::array<float, kMaxGlLights * 4> dyWbc{};
    for (size_t i = 0; i < static_cast<size_t>(gLightCount); ++i)
    {
        const GLLight& l = gLights[i];
        const size_t at = i * 4;
        posRad[at] = l.x, posRad[at + 1] = l.y, posRad[at + 2] = l.z, posRad[at + 3] = l.radius;
        colDx[at] = l.r, colDx[at + 1] = l.g, colDx[at + 2] = l.b, colDx[at + 3] = l.dx;
        dyWbc[at] = l.dy, dyWbc[at + 1] = l.width, dyWbc[at + 2] = l.beam, dyWbc[at + 3] = l.ceiling;
    }
    glUniform4fv(gLocPosRad, gLightCount, posRad.data());
    glUniform4fv(gLocColDx, gLightCount, colDx.data());
    glUniform4fv(gLocDyWBeamCeil, gLightCount, dyWbc.data());
}

int Count()
{
    return gLightCount;
}
} // namespace LightGrid

extern "C" void gta2_gl_set_lighting(float ambR, float ambG, float ambB, float lightScale, const GLLight* lights, int count)
{
    gAmbR = ambR;
    gAmbG = ambG;
    gAmbB = ambB;
    gLightScale = lightScale;
    const int n = std::clamp(count, 0, static_cast<int>(kMaxGlLights));
    // The same lights as last frame (lamps that stay put, nothing moving): the same grid, nothing to rebuild.
    if (n == gLightCount && std::memcmp(lights, gLights.data(), sizeof(GLLight) * static_cast<size_t>(n)) == 0)
    {
        return;
    }
    gLightCount = n;
    std::copy_n(lights, gLightCount, gLights.begin());
    const LightCells cells = BuildLightCells(gLights.data(), gLightCount);
    if (cells.slots != gCells.slots)
    {
        gCellsDirty = true;
    }
    gCells = cells;
}
