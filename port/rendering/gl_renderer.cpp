// Native OpenGL ES 3.0 renderer for GTA2 Android port.
//
// Consumes the per-frame draw list produced by gbh_android.cpp / frame_android.cpp:
// 24-byte FrameVertex entries in reference space (refW x 480) and 40-byte
// FrameCommand batches (triangles or clears). Renders directly on Android's
// hardware GPU at native display resolution and 60/120 Hz.
#include "rendering/gl_renderer.h"
#include "rendering/frame.h"
#include "dualscreen/dual_screen.h"

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <time.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numeric>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_GL", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_GL", __VA_ARGS__)

// Reference rows on screen: 480 for a 4:3 frame, more in a tall portrait viewport. Read by the game's camera.
extern "C" float gGta2PortViewRows = 480.0f;

namespace
{
constexpr float kRefH = 480.0f;

const char* kVertSrc = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in float aRhw;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec4 aColour;
layout(location = 4) in vec4 aWorld;
uniform vec4 uView;
out vec2 vUv;
out vec4 vColour;
out vec4 vWorld;
void main() {
    float w = 1.0 / max(aRhw, 1e-6);
    vec2 ndc = aPos * uView.xy + uView.zw;
    gl_Position = vec4(ndc * w, 0.0, w);
    vUv = aUv;
    vColour = aColour;
    vWorld = aWorld;
}
)";

const char* kFragSrc = R"(#version 300 es
precision highp float;
in vec2 vUv;
in vec4 vColour;
in vec4 vWorld;
uniform sampler2D uTexture;
uniform int uBlend;
uniform vec3 uAmbient;
uniform float uLightScale;
uniform float uGamma;
uniform int uLightCount;
uniform vec4 uLightPosRad[MAX_LIGHTS];
uniform vec4 uLightColDx[MAX_LIGHTS];
uniform vec4 uLightDyWBeamCeil[MAX_LIGHTS];
// Which lights reach each cell of a world grid over this frame's lights: GRID_SLOTS light numbers + 1 per cell
// (0 ends a list), cells laid out along x. uLightGrid.xy: the grid's origin in blocks, z: cells per block,
// w: cells across.
uniform highp usampler2D uLightCells;
uniform vec4 uLightGrid;
out vec4 outColour;

float smooth01(float t) {
    t = clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

void main() {
    vec4 t = texture(uTexture, vUv);
    if (t.a < 0.5) discard;
    vec3 rgb = t.rgb * vColour.rgb;
    if (vWorld.w > 0.5) {
        vec3 lightSum = vec3(0.0);
        ivec2 cell = ivec2(floor((vWorld.xy - uLightGrid.xy) * uLightGrid.z));
        bool inGrid = uLightCount > 0 && cell.x >= 0 && cell.y >= 0 && cell.x < int(uLightGrid.w) && cell.y < GRID_CELLS;
        for (int slot = 0; slot < GRID_SLOTS; ++slot) {
            if (!inGrid) break;
            uint n = texelFetch(uLightCells, ivec2(cell.x * GRID_SLOTS + slot, cell.y), 0).r;
            if (n == 0u) break;
            int i = int(n) - 1;
            vec4 pr = uLightPosRad[i];
            vec3 d = vWorld.xyz - pr.xyz;
            float d2 = dot(d, d);
            float r = pr.w;
            if (d2 > r * r) continue;
            float dist = sqrt(d2);
            float att = (r - dist) / max(r, 1e-4);
            // The outer fifth eases into the dark instead of ending on a visible edge.
            att *= smooth01(att / 0.2);
            vec4 cdx = uLightColDx[i];
            vec4 dwbc = uLightDyWBeamCeil[i];
            float k = att;
            if (dwbc.z > 0.5) {
                // Beams (car headlights and brake lights) light the map only, never sprites such as their own car.
                if (vWorld.w > 1.5) continue;
                float fwd = d.x * cdx.w + d.y * dwbc.x;
                if (fwd < 0.0) continue;
                float side = abs(d.x * dwbc.x - d.y * cdx.w);
                float hw = dwbc.y + fwd * 0.45;
                if (side > hw) continue;
                k = (1.0 - smooth01(fwd / max(r, 1e-4))) * (1.0 - smooth01(side / hw));
            }
            float ceilFade = 1.0 - smooth01((vWorld.z - dwbc.w) / 0.4);
            lightSum += cdx.rgb * (k * ceilFade * uLightScale);
        }
        vec3 amb = uAmbient - (1.0 - uLightScale) * (1.0 - vColour.rgb) * uAmbient;
        rgb = t.rgb * clamp(vColour.rgb * lightSum + amb, 0.0, 1.0);
    }
    float a = (uBlend == 1) ? (t.a * vColour.a) : 1.0;
    outColour = vec4(uGamma == 1.0 ? rgb : pow(rgb, vec3(1.0 / uGamma)), a);
}
)";

GLuint gProgram = 0;
// Vertex buffers in a ring, each with its own vertex array: a frame never writes into a buffer the GPU may still
// be reading for an earlier one, and a buffer only grows, so the driver neither waits nor reallocates per frame.
constexpr int kVertexRing = 3;
std::array<GLuint, kVertexRing> gVaos{};
std::array<GLuint, kVertexRing> gVbos{};
std::array<size_t, kVertexRing> gVboBytes{};
int gVertexSlot = 0;
GLuint gWhiteTex = 0;
GLint gLocView = -1;
GLint gLocBlend = -1;
GLint gLocAmbient = -1;
GLint gLocLightScale = -1;
GLint gLocGamma = -1;
float gGamma = 1.0f;
GLint gLocLightCount = -1;
GLint gLocLightPosRad = -1;
GLint gLocLightColDx = -1;
GLint gLocLightDyWBeamCeil = -1;
float gAmbR = 1.0f, gAmbG = 1.0f, gAmbB = 1.0f, gLightScaleVal = 1.0f;
GLLight gGlLights[kMaxGlLights];
int gGlLightCount = 0;
int gSurfaceW = 1280;
int gSurfaceH = 720;
bool gGlReady = false;

std::unordered_map<int, GLuint> gTextures;

struct PendingTex
{
    int id;
    int w;
    int h;
    std::vector<uint8_t> rgba;
};
std::unordered_map<int, PendingTex> gSavedTextures;
std::vector<PendingTex> gPendingUploads;
std::vector<FrameCommand> gLastCmds;
std::vector<FrameVertex> gLastVerts;
int gLastRefWidth = 640;

GLuint CompileShader(GLenum type, const char* src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char buf[512];
        glGetShaderInfoLog(s, sizeof(buf), nullptr, buf);
        LOGE("Shader compile failed: %s", buf);
    }
    return s;
}

void UploadNow(int id, int w, int h, const void* rgba)
{
    GLuint tex = 0;
    auto it = gTextures.find(id);
    if (it != gTextures.end())
    {
        tex = it->second;
    }
    else
    {
        glGenTextures(1, &tex);
        gTextures[id] = tex;
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

// The touch controls over the frame: one texture for everything but the stick's knob, and the knob as a disc the
// fragment shader draws, so a moving stick costs a few floats. Premultiplied colour, blended (ONE, 1 - alpha).
const char* kControlsVertSrc = R"(#version 300 es
layout(location = 0) in vec2 aPos; // 0..1 across the quad
uniform vec4 uRect;                // left, top, width, height in clip space (y up)
out vec2 vUv;
void main() {
    vUv = aPos;
    gl_Position = vec4(uRect.x + aPos.x * uRect.z, uRect.y - aPos.y * uRect.w, 0.0, 1.0);
}
)";

const char* kControlsFragSrc = R"(#version 300 es
precision mediump float;
in vec2 vUv;
uniform sampler2D uLayer;
uniform int uDisc;   // 1: a disc of uColour filling the quad, edge softened by about a pixel
uniform vec4 uColour; // premultiplied
uniform float uEdge;  // one pixel, in quad units
out vec4 outColour;
void main() {
    if (uDisc == 1) {
        float d = length(vUv - vec2(0.5)) * 2.0;
        outColour = uColour * (1.0 - smoothstep(1.0 - uEdge, 1.0, d));
    } else {
        outColour = texture(uLayer, vUv);
    }
}
)";

struct ControlsKnob
{
    float cx = 0.0f;
    float cy = 0.0f;
    float r = 0.0f;
    uint32_t argb = 0;
    bool visible = false;
};

GLuint gControlsProgram = 0;
GLuint gControlsVao = 0;
GLuint gControlsVbo = 0;
GLuint gControlsTex = 0;
int gControlsW = 0;
int gControlsH = 0;
ControlsKnob gControlsKnob;
GLint gLocControlsRect = -1;
GLint gLocControlsDisc = -1;
GLint gLocControlsColour = -1;
GLint gLocControlsEdge = -1;

// Surface pixels (top-left origin) to the clip-space rectangle uRect wants.
std::array<float, 4> ClipRect(float left, float top, float width, float height)
{
    return {left / gSurfaceW * 2.0f - 1.0f, 1.0f - top / gSurfaceH * 2.0f, width / gSurfaceW * 2.0f, height / gSurfaceH * 2.0f};
}

// The last controls layer, kept to upload again after a GL context loss; sized once per surface size.
std::vector<uint8_t> gControlsPixels;

GLuint LinkProgram(const char* vert, const char* frag)
{
    const GLuint vs = CompileShader(GL_VERTEX_SHADER, vert);
    const GLuint fs = CompileShader(GL_FRAGMENT_SHADER, frag);
    const GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[512];
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        LOGE("Program link failed: %s", log);
    }
    return program;
}

void InitControls()
{
    gControlsProgram = LinkProgram(kControlsVertSrc, kControlsFragSrc);
    gLocControlsRect = glGetUniformLocation(gControlsProgram, "uRect");
    gLocControlsDisc = glGetUniformLocation(gControlsProgram, "uDisc");
    gLocControlsColour = glGetUniformLocation(gControlsProgram, "uColour");
    gLocControlsEdge = glGetUniformLocation(gControlsProgram, "uEdge");
    glUseProgram(gControlsProgram);
    glUniform1i(glGetUniformLocation(gControlsProgram, "uLayer"), 0);

    constexpr std::array<float, 8> kQuad = {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
    glGenVertexArrays(1, &gControlsVao);
    glGenBuffers(1, &gControlsVbo);
    glBindVertexArray(gControlsVao);
    glBindBuffer(GL_ARRAY_BUFFER, gControlsVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    gControlsTex = 0; // a new context has none: the kept layer goes up again
    if (!gControlsPixels.empty())
    {
        glGenTextures(1, &gControlsTex);
        glBindTexture(GL_TEXTURE_2D, gControlsTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, gControlsW, gControlsH, 0, GL_RGBA, GL_UNSIGNED_BYTE, gControlsPixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
}

void DrawControls()
{
    if (!gControlsProgram || (!gControlsTex && !gControlsKnob.visible))
    {
        return;
    }
    glViewport(0, 0, gSurfaceW, gSurfaceH);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(gControlsProgram);
    glBindVertexArray(gControlsVao);
    if (gControlsTex)
    {
        const auto r = ClipRect(0.0f, 0.0f, static_cast<float>(gControlsW), static_cast<float>(gControlsH));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, gControlsTex);
        glUniform1i(gLocControlsDisc, 0);
        glUniform4f(gLocControlsRect, r[0], r[1], r[2], r[3]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    const ControlsKnob& k = gControlsKnob;
    if (k.visible && k.r > 0.0f)
    {
        const auto r = ClipRect(k.cx - k.r, k.cy - k.r, 2.0f * k.r, 2.0f * k.r);
        const float a = static_cast<float>((k.argb >> 24) & 0xFF) / 255.0f;
        const auto channel = [&](int shift) { return static_cast<float>((k.argb >> shift) & 0xFF) / 255.0f * a; };
        glUniform1i(gLocControlsDisc, 1);
        glUniform4f(gLocControlsColour, channel(16), channel(8), channel(0), a);
        glUniform1f(gLocControlsEdge, 1.0f / k.r);
        glUniform4f(gLocControlsRect, r[0], r[1], r[2], r[3]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

// Light culling: a world grid over the frame's lights, each cell listing the lights that reach it, so a pixel only
// weighs its own cell's few lights instead of every light in the frame.
// 16 cells a side over the lights' extent (some 60 blocks): a few blocks a cell, a 4 KB upload.
constexpr int kGridCells = 16; // cells along each axis at most
constexpr int kGridSlots = 16; // lights listed per cell
struct LightCells
{
    float originX = 0.0f;
    float originY = 0.0f;
    float cellsPerBlock = 1.0f;
    int cellsX = 0;
    std::vector<uint8_t> slots = std::vector<uint8_t>(size_t{kGridCells} * kGridCells * kGridSlots);
};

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
    const float cellSize = std::max(1.0f, std::max(maxX - minX, maxY - minY) / kGridCells);
    g.originX = minX;
    g.originY = minY;
    g.cellsPerBlock = 1.0f / cellSize;
    g.cellsX = std::min(kGridCells, static_cast<int>(std::ceil((maxX - minX) / cellSize)) + 1);
    const int cellsY = std::min(kGridCells, static_cast<int>(std::ceil((maxY - minY) / cellSize)) + 1);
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
                uint8_t* cell = &g.slots[(static_cast<size_t>(cy) * kGridCells + cx) * kGridSlots];
                uint8_t* free = std::find(cell, cell + kGridSlots, uint8_t{0});
                if (free != cell + kGridSlots)
                {
                    *free = static_cast<uint8_t>(i + 1);
                }
            }
        }
    }
    return g;
}

LightCells gLightCells;
bool gLightCellsDirty = true;
GLuint gLightCellsTex = 0;
GLint gLocLightGrid = -1;

// Texture unit 2 holds the light cells.
void SyncLightCells()
{
    if (!gLightCellsTex)
    {
        glGenTextures(1, &gLightCellsTex);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, gLightCellsTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, kGridCells * kGridSlots, kGridCells, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gLightCellsDirty = true;
    }
    if (gLightCellsDirty)
    {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, gLightCellsTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kGridCells * kGridSlots, kGridCells, GL_RED_INTEGER, GL_UNSIGNED_BYTE,
                        gLightCells.slots.data());
        gLightCellsDirty = false;
    }
    glActiveTexture(GL_TEXTURE0);
    glUniform4f(gLocLightGrid, gLightCells.originX, gLightCells.originY, gLightCells.cellsPerBlock, static_cast<float>(gLightCells.cellsX));
}

// GPU time per frame (EXT_disjoint_timer_query) for the GTA2_PERF log: a ring of queries, each read back a few
// frames later so measuring never stalls the pipeline.
constexpr GLenum kTimeElapsed = 0x88BF; // GL_TIME_ELAPSED_EXT
constexpr GLenum kGpuDisjoint = 0x8FBB; // GL_GPU_DISJOINT_EXT
using GetQueryObjectU64 = void (*)(GLuint, GLenum, GLuint64*);
GetQueryObjectU64 gGetQueryU64 = nullptr;
std::array<GLuint, 4> gGpuQueries{};
unsigned gGpuQueryFrame = 0;
double gGpuMs = 0.0;

void InitGpuTimer()
{
    const auto* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    gGetQueryU64 = ext && strstr(ext, "GL_EXT_disjoint_timer_query")
                       ? reinterpret_cast<GetQueryObjectU64>(eglGetProcAddress("glGetQueryObjectui64vEXT"))
                       : nullptr;
    gGpuQueryFrame = 0;
    if (gGetQueryU64)
    {
        glGenQueries(static_cast<GLsizei>(gGpuQueries.size()), gGpuQueries.data());
    }
}

void BeginGpuTimer()
{
    if (!gGetQueryU64)
    {
        return;
    }
    const GLuint q = gGpuQueries[gGpuQueryFrame % gGpuQueries.size()];
    if (gGpuQueryFrame >= gGpuQueries.size())
    {
        GLuint available = 0;
        glGetQueryObjectuiv(q, GL_QUERY_RESULT_AVAILABLE, &available);
        GLint disjoint = 0;
        glGetIntegerv(kGpuDisjoint, &disjoint);
        if (available && !disjoint)
        {
            GLuint64 ns = 0;
            gGetQueryU64(q, GL_QUERY_RESULT, &ns);
            gGpuMs = static_cast<double>(ns) / 1e6;
        }
    }
    glBeginQuery(kTimeElapsed, q);
}

void EndGpuTimer()
{
    if (gGetQueryU64)
    {
        glEndQuery(kTimeElapsed);
        ++gGpuQueryFrame;
    }
}

void FlushPendingTextures()
{
    for (const auto& p : gPendingUploads)
    {
        UploadNow(p.id, p.w, p.h, p.rgba.data());
    }
    gPendingUploads.clear();
}
} // namespace

extern "C" {

void gta2_gl_init()
{
    if (gProgram)
    {
        glDeleteProgram(gProgram);
        gProgram = 0;
    }
    gTextures.clear();

    // The light arrays are sized from kMaxGlLights, defined right after the #version line the source starts with.
    constexpr std::string_view kVersionLine = "#version 300 es\n";
    const std::string frag = std::string(kVersionLine) + "#define MAX_LIGHTS " + std::to_string(kMaxGlLights) + "\n" +
                             "#define GRID_SLOTS " + std::to_string(kGridSlots) + "\n" + "#define GRID_CELLS " +
                             std::to_string(kGridCells) + "\n" +
                             std::string(std::string_view(kFragSrc).substr(kVersionLine.size()));
    gProgram = LinkProgram(kVertSrc, frag.c_str());
    InitControls();

    gLocView = glGetUniformLocation(gProgram, "uView");
    gLocBlend = glGetUniformLocation(gProgram, "uBlend");
    gLocAmbient = glGetUniformLocation(gProgram, "uAmbient");
    gLocLightScale = glGetUniformLocation(gProgram, "uLightScale");
    gLocGamma = glGetUniformLocation(gProgram, "uGamma");
    gLocLightCount = glGetUniformLocation(gProgram, "uLightCount");
    gLocLightPosRad = glGetUniformLocation(gProgram, "uLightPosRad");
    gLocLightColDx = glGetUniformLocation(gProgram, "uLightColDx");
    gLocLightDyWBeamCeil = glGetUniformLocation(gProgram, "uLightDyWBeamCeil");

    glUseProgram(gProgram);
    glUniform1i(glGetUniformLocation(gProgram, "uTexture"), 0);
    glUniform1i(glGetUniformLocation(gProgram, "uLightCells"), 2);
    gLocLightGrid = glGetUniformLocation(gProgram, "uLightGrid");
    gLightCellsTex = 0; // a new context has none

    glGenVertexArrays(kVertexRing, gVaos.data());
    glGenBuffers(kVertexRing, gVbos.data());
    gVboBytes.fill(0);
    for (int slot = 0; slot < kVertexRing; ++slot)
    {
        glBindVertexArray(gVaos[slot]);
        glBindBuffer(GL_ARRAY_BUFFER, gVbos[slot]);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(FrameVertex), reinterpret_cast<void*>(0));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(FrameVertex), reinterpret_cast<void*>(8));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(FrameVertex), reinterpret_cast<void*>(12));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(FrameVertex), reinterpret_cast<void*>(20));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(FrameVertex), reinterpret_cast<void*>(24));
    }

    // 1x1 white fallback texture for untextured primitives
    glGenTextures(1, &gWhiteTex);
    glBindTexture(GL_TEXTURE_2D, gWhiteTex);
    const uint32_t white = 0xFFFFFFFFu;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    gGlReady = true;
    for (const auto& kv : gSavedTextures)
    {
        UploadNow(kv.first, kv.second.w, kv.second.h, kv.second.rgba.data());
    }
    FlushPendingTextures();
    InitGpuTimer();
    LOGI("OpenGL ES 3.0 renderer initialized (%dx%d), GPU timer %s", gSurfaceW, gSurfaceH, gGetQueryU64 ? "on" : "off");
}

void gta2_gl_resize(int width, int height)
{
    gSurfaceW = std::max(1, width);
    gSurfaceH = std::max(1, height);
    gta2_gl_set_surface_size(width, height);
}

void gta2_gl_shutdown()
{
    gGlReady = false;
    gTextures.clear();
    gProgram = 0;
    gVaos.fill(0);
    gVbos.fill(0);
    gVboBytes.fill(0);
    gWhiteTex = 0;
    gControlsProgram = 0;
    gControlsVao = 0;
    gControlsVbo = 0;
    gControlsTex = 0; // the kept layer goes up again with the next context
}

void gta2_gl_upload_texture(int id, int w, int h, const void* rgba)
{
    if (!rgba || w <= 0 || h <= 0)
    {
        return;
    }
    {
        PendingTex pt;
        pt.id = id;
        pt.w = w;
        pt.h = h;
        const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
        pt.rgba.assign(static_cast<const uint8_t*>(rgba), static_cast<const uint8_t*>(rgba) + bytes);
        gSavedTextures[id] = pt;
        if (!gGlReady)
        {
            gPendingUploads.push_back(std::move(pt));
            return;
        }
    }
    UploadNow(id, w, h, rgba);
}

void gta2_gl_free_texture(int id)
{
    gSavedTextures.erase(id);
    auto it = gTextures.find(id);
    if (it != gTextures.end())
    {
        if (gGlReady)
        {
            glDeleteTextures(1, &it->second);
        }
        gTextures.erase(it);
    }
}

void gta2_gl_free_all_textures()
{
    if (gGlReady)
    {
        for (auto& kv : gTextures)
        {
            glDeleteTextures(1, &kv.second);
        }
    }
    gTextures.clear();
    gSavedTextures.clear();
    gPendingUploads.clear();
}

void gta2_gl_set_lighting(float ambR, float ambG, float ambB, float lightScale, const GLLight* lights, int count)
{
    gAmbR = ambR;
    gAmbG = ambG;
    gAmbB = ambB;
    gLightScaleVal = lightScale;
    gGlLightCount = count > kMaxGlLights ? kMaxGlLights : (count < 0 ? 0 : count);
    for (int i = 0; i < gGlLightCount; ++i)
    {
        gGlLights[i] = lights[i];
    }
    // Unchanged (lamps that stay put, nothing moving): nothing to upload.
    LightCells cells = BuildLightCells(gGlLights, gGlLightCount);
    if (cells.slots != gLightCells.slots)
    {
        gLightCellsDirty = true;
    }
    gLightCells = std::move(cells);
}

void gta2_gl_present(const FrameCommand* cmds, int cmdCount, const FrameVertex* verts, int vertCount, int refWidth)
{
    timespec ts0{};
    clock_gettime(CLOCK_MONOTONIC, &ts0);
    const int pendingTexCount = static_cast<int>(gPendingUploads.size());
    if (cmds && cmdCount > 0)
        gLastCmds.assign(cmds, cmds + cmdCount);
    else
        gLastCmds.clear();
    if (verts && vertCount > 0)
        gLastVerts.assign(verts, verts + vertCount);
    else
        gLastVerts.clear();
    gLastRefWidth = refWidth;

    if (!gGlReady || !gProgram)
    {
        return;
    }
    FlushPendingTextures();

    const float refW = refWidth > 0 ? static_cast<float>(refWidth) : 640.0f;
    int vpW, vpH, vpX, vpY;
    if (gSurfaceH > gSurfaceW)
    {
        // Portrait mode: fit full width cleanly so HUD stays inside screen borders, centered vertically
        const float scale = static_cast<float>(gSurfaceW) / refW;
        vpW = std::max(1, static_cast<int>(std::lround(refW * scale)));
        vpH = std::max(1, static_cast<int>(std::lround(kRefH * scale)));
        vpX = (gSurfaceW - vpW) / 2;
        vpY = (gSurfaceH - vpH) / 2;
    }
    else
    {
        const float scale = std::min(static_cast<float>(gSurfaceW) / refW, static_cast<float>(gSurfaceH) / kRefH);
        vpW = std::max(1, static_cast<int>(std::lround(refW * scale)));
        vpH = std::max(1, static_cast<int>(std::lround(kRefH * scale)));
        vpX = (gSurfaceW - vpW) / 2;
        vpY = (gSurfaceH - vpH) / 2;
    }
    const float scaleX = static_cast<float>(vpW) / refW;
    const float scaleY = static_cast<float>(vpH) / kRefH;

    BeginGpuTimer();
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, gSurfaceW, gSurfaceH);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    const bool dualActive = PortDualScreen::Active(cmdCount);
    if (dualActive)
    {
        const PortDualScreen::Viewport dvp = PortDualScreen::WorldViewport();
        vpX = dvp.x, vpY = dvp.y, vpW = dvp.w, vpH = dvp.h;
        PortDualScreen::MeasureHudContent(cmds, cmdCount, verts, {vpX, vpY, vpW, vpH}, refW, kRefH);
    }
    // The camera sizes its view bounds from this (02-opengl camera-view-bounds patch); read next frame.
    gGta2PortViewRows = dualActive ? PortDualScreen::WorldViewRows({vpX, vpY, vpW, vpH}, refW) : kRefH;
    glViewport(vpX, vpY, vpW, vpH);
    glUseProgram(gProgram);
    if (dualActive)
    {
        PortDualScreen::WorldViewUniform(gLocView, {vpX, vpY, vpW, vpH}, refW, kRefH);
    }
    else
    {
        glUniform4f(gLocView, 2.0f / refW, -2.0f / kRefH, -1.0f, 1.0f);
    }
    glUniform3f(gLocAmbient, gAmbR, gAmbG, gAmbB);
    glUniform1f(gLocLightScale, gLightScaleVal);
    glUniform1f(gLocGamma, gGamma);
    glUniform1i(gLocLightCount, gGlLightCount);
    SyncLightCells();
    if (gGlLightCount > 0)
    {
        float posRad[kMaxGlLights * 4];
        float colDx[kMaxGlLights * 4];
        float dyWbc[kMaxGlLights * 4];
        for (int i = 0; i < gGlLightCount; ++i)
        {
            const GLLight& l = gGlLights[i];
            posRad[i * 4 + 0] = l.x;
            posRad[i * 4 + 1] = l.y;
            posRad[i * 4 + 2] = l.z;
            posRad[i * 4 + 3] = l.radius;
            colDx[i * 4 + 0] = l.r;
            colDx[i * 4 + 1] = l.g;
            colDx[i * 4 + 2] = l.b;
            colDx[i * 4 + 3] = l.dx;
            dyWbc[i * 4 + 0] = l.dy;
            dyWbc[i * 4 + 1] = l.width;
            dyWbc[i * 4 + 2] = l.beam;
            dyWbc[i * 4 + 3] = l.ceiling;
        }
        glUniform4fv(gLocLightPosRad, gGlLightCount, posRad);
        glUniform4fv(gLocLightColDx, gGlLightCount, colDx);
        glUniform4fv(gLocLightDyWBeamCeil, gGlLightCount, dyWbc);
    }

    gVertexSlot = (gVertexSlot + 1) % kVertexRing;
    glBindVertexArray(gVaos[gVertexSlot]);
    glBindBuffer(GL_ARRAY_BUFFER, gVbos[gVertexSlot]);
    if (vertCount > 0 && verts)
    {
        const size_t bytes = static_cast<size_t>(vertCount) * sizeof(FrameVertex);
        if (bytes > gVboBytes[gVertexSlot])
        {
            // Grown with headroom, so it settles at the busiest frame's size and stays there.
            gVboBytes[gVertexSlot] = bytes + bytes / 2;
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(gVboBytes[gVertexSlot]), nullptr, GL_STREAM_DRAW);
        }
        glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes), verts);
    }

    uint32_t lastBlend = 0xFFFFFFFFu;
    uint32_t lastTex = 0xFFFFFFFFu;

    for (int i = 0; i < cmdCount; ++i)
    {
        if (dualActive && i == PortDualScreen::HudStartIdx())
        {
            PortDualScreen::BeginHudPass(gLocView, {vpX, vpY, vpW, vpH}, refW, kRefH);
        }
        else if (dualActive && PortDualScreen::HudEndIdx() > 0 && i == PortDualScreen::HudEndIdx())
        {
            PortDualScreen::BeginViewportHudPass(gLocView, {vpX, vpY, vpW, vpH}, refW, kRefH);
        }
        const FrameCommand& c = cmds[i];
        if (c.kind == 1)
        {
            const float r = (c.colour & 0xFF) / 255.0f;
            const float g = ((c.colour >> 8) & 0xFF) / 255.0f;
            const float b = ((c.colour >> 16) & 0xFF) / 255.0f;
            const int l = c.rect[0], t = c.rect[1], ri = c.rect[2], bo = c.rect[3];
            if (ri > l && bo > t)
            {
                const int sx = vpX + static_cast<int>(std::floor(l * scaleX));
                const int sy = vpY + vpH - static_cast<int>(std::ceil(bo * scaleY));
                const int sw = std::max(1, static_cast<int>(std::ceil((ri - l) * scaleX)));
                const int sh = std::max(1, static_cast<int>(std::ceil((bo - t) * scaleY)));
                glEnable(GL_SCISSOR_TEST);
                glScissor(sx, sy, sw, sh);
                glClearColor(r, g, b, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                glDisable(GL_SCISSOR_TEST);
            }
            else
            {
                glClearColor(r, g, b, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
            }
            continue;
        }

        if (c.count == 0)
        {
            continue;
        }

        if (c.blend != lastBlend)
        {
            lastBlend = c.blend;
            glUniform1i(gLocBlend, static_cast<GLint>(c.blend));
            if (c.blend == kBlendOpaque)
            {
                glDisable(GL_BLEND);
            }
            else if (c.blend == kBlendAlpha)
            {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            }
            else
            {
                glEnable(GL_BLEND);
                glBlendFunc(GL_ONE, GL_ONE);
            }
        }

        if (c.texture != lastTex)
        {
            lastTex = c.texture;
            GLuint glTex = gWhiteTex;
            if (c.texture != 0)
            {
                auto it = gTextures.find(static_cast<int>(c.texture));
                if (it != gTextures.end())
                {
                    glTex = it->second;
                }
            }
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, glTex);
        }

        glDrawArrays(GL_TRIANGLES, static_cast<GLint>(c.first), static_cast<GLsizei>(c.count));
    }
    DrawControls();
    EndGpuTimer();
    timespec ts1{};
    clock_gettime(CLOCK_MONOTONIC, &ts1);
    const double glMs = (ts1.tv_sec - ts0.tv_sec) * 1000.0 + (ts1.tv_nsec - ts0.tv_nsec) / 1e6;
    static int sFrameCounter = 0;
    if (glMs > 8.0 || pendingTexCount > 0 || (++sFrameCounter % 120) == 0)
    {
        __android_log_print(ANDROID_LOG_INFO, "GTA2_PERF",
            "cpu=%.2fms gpu=%.2fms cmds=%d verts=%d lights=%d texUp=%d",
            glMs, gGpuMs, cmdCount, vertCount, gGlLightCount, pendingTexCount);
    }
}

void gta2_gl_re_present()
{
    if (!gGlReady || !gProgram || gLastCmds.empty()) return;
    gta2_gl_present(gLastCmds.data(), static_cast<int>(gLastCmds.size()), gLastVerts.data(), static_cast<int>(gLastVerts.size()), gLastRefWidth);
}

void gta2_gl_set_controls_layer(const void* rgba, int width, int height)
{
    if (!rgba || width <= 0 || height <= 0)
    {
        return;
    }
    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    const bool resized = width != gControlsW || height != gControlsH || gControlsPixels.size() != bytes;
    gControlsW = width;
    gControlsH = height;
    gControlsPixels.resize(bytes); // sized once per surface size, then reused
    std::memcpy(gControlsPixels.data(), rgba, bytes);
    if (!gGlReady)
    {
        return; // uploaded when the context comes up (InitControls)
    }
    const bool fresh = !gControlsTex;
    if (fresh)
    {
        glGenTextures(1, &gControlsTex);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gControlsTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (fresh || resized)
    {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, gControlsPixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    else
    {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, gControlsPixels.data());
    }
}

void gta2_gl_set_controls_knob(float cx, float cy, float r, uint32_t argb, int visible)
{
    gControlsKnob = {cx, cy, r, argb, visible != 0};
}

void gta2_gl_set_gamma(float gamma)
{
    gGamma = gamma < 0.3f ? 0.3f : (gamma > 3.0f ? 3.0f : gamma);
}

} // extern "C"
