// The game's frame on the GPU (OpenGL ES 3.0): the draw list the GBH and video drivers fill (rendering/frame.h,
// FrameVertex in reference space, refW x 480; FrameCommand batches of triangles or clears), drawn at the display's
// resolution and refresh. Its parts: the game's textures (game_textures), clustered lighting (light_grid), the touch
// controls over the frame (controls_layer), GPU timing (gpu_timer), shader building (gl_program).
#include "rendering/gl_renderer.h"
#include "rendering/controls_layer.h"
#include "rendering/frame.h"
#include "rendering/game_textures.h"
#include "rendering/gl_program.h"
#include "rendering/gpu_timer.h"
#include "rendering/light_grid.h"
#include "dualscreen/dual_screen.h"

#include <GLES3/gl3.h>
#include <android/log.h>
#include <time.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <type_traits>
#include <variant>
#include <vector>

#include "common/overloaded.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_GL", __VA_ARGS__)

// Reference rows on screen: 480 for a 4:3 frame, more in a tall portrait viewport. Read by the game's camera.
extern "C" float gGta2PortViewRows = kRefH;

namespace
{
const char* kVertSrc = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in float aRhw;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec4 aColour;
layout(location = 4) in vec3 aWorld;
layout(location = 5) in float aLit;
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
    vWorld = vec4(aWorld, aLit);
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
GLint gLocView = -1;
GLint gLocBlend = -1;
GLint gLocGamma = -1;
float gGamma = 1.0f;
// Vertex buffers in a ring, each with its own vertex array: a frame never writes into a buffer the GPU may still
// be reading for an earlier one, and a buffer only grows, so the driver neither waits nor reallocates per frame.
constexpr int kVertexRing = 3;
std::array<GLuint, kVertexRing> gVaos{};
std::array<GLuint, kVertexRing> gVbos{};
std::array<size_t, kVertexRing> gVboBytes{};
int gVertexSlot = 0;
int gSurfaceW = 1280;
int gSurfaceH = 720;
bool gGlReady = false;


// ---- core ----

struct Viewport
{
    int x, y, w, h; // GL pixels, origin bottom-left
};

// Where a refW x 480 frame goes on the surface: in portrait the full width, centred vertically (the HUD stays inside
// the screen); in landscape as large as fits, centred.
Viewport FitViewport(int surfaceW, int surfaceH, float refW)
{
    const float scale = surfaceH > surfaceW
                            ? static_cast<float>(surfaceW) / refW
                            : std::min(static_cast<float>(surfaceW) / refW, static_cast<float>(surfaceH) / kRefH);
    const int w = std::max(1, static_cast<int>(std::lround(refW * scale)));
    const int h = std::max(1, static_cast<int>(std::lround(kRefH * scale)));
    return {(surfaceW - w) / 2, (surfaceH - h) / 2, w, h};
}

double NowMs()
{
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) * 1000.0 + static_cast<double>(ts.tv_nsec) / 1e6;
}

// Where a present's CPU time went (GTA2_PERF): until the first clear of the window (the driver takes a free buffer
// from the compositor there, waiting if none is free), the game's frame, then the touch controls.
struct PresentTimes
{
    double startMs;
    double acquiredMs;
    double sceneMs;
    double doneMs;
};

// ---- shell ----

void VertexAttrib(GLuint location, GLint size, GLenum type, GLboolean normalised, size_t offset)
{
    glEnableVertexAttribArray(location);
    glVertexAttribPointer(location, size, type, normalised, sizeof(FrameVertex), reinterpret_cast<void*>(offset));
}

void InitVertexRing()
{
    glGenVertexArrays(kVertexRing, gVaos.data());
    glGenBuffers(kVertexRing, gVbos.data());
    gVboBytes.fill(0);
    static_assert(std::is_same_v<std::underlying_type_t<LitKind>, uint32_t>);
    for (int slot = 0; slot < kVertexRing; ++slot)
    {
        glBindVertexArray(gVaos[slot]);
        glBindBuffer(GL_ARRAY_BUFFER, gVbos[slot]);
        VertexAttrib(0, 2, GL_FLOAT, GL_FALSE, offsetof(FrameVertex, x));
        VertexAttrib(1, 1, GL_FLOAT, GL_FALSE, offsetof(FrameVertex, w));
        VertexAttrib(2, 2, GL_FLOAT, GL_FALSE, offsetof(FrameVertex, u));
        VertexAttrib(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(FrameVertex, rgba));
        VertexAttrib(4, 3, GL_FLOAT, GL_FALSE, offsetof(FrameVertex, wx));
        // Not normalised: the shader reads the LitKind's own value as a float.
        VertexAttrib(5, 1, GL_UNSIGNED_INT, GL_FALSE, offsetof(FrameVertex, lit));
    }
}

// This frame's vertices into the next buffer of the ring, left bound.
void UploadVertices(const FrameVertex* verts, int vertCount)
{
    gVertexSlot = (gVertexSlot + 1) % kVertexRing;
    glBindVertexArray(gVaos[gVertexSlot]);
    glBindBuffer(GL_ARRAY_BUFFER, gVbos[gVertexSlot]);
    if (vertCount <= 0 || !verts)
    {
        return;
    }
    const size_t bytes = static_cast<size_t>(vertCount) * sizeof(FrameVertex);
    if (bytes > gVboBytes[gVertexSlot])
    {
        // Grown with headroom, so it settles at the busiest frame's size and stays there.
        gVboBytes[gVertexSlot] = bytes + bytes / 2;
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(gVboBytes[gVertexSlot]), nullptr, GL_STREAM_DRAW);
    }
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes), verts);
}

void ApplyBlend(Blend blend)
{
    glUniform1i(gLocBlend, static_cast<GLint>(blend));
    switch (blend)
    {
    case Blend::Opaque:
        glDisable(GL_BLEND);
        return;
    case Blend::Alpha:
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        return;
    case Blend::Additive:
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        return;
    }
}

float Channel(uint8_t c)
{
    return static_cast<float>(c) / 255.0f;
}

// A clear command: its rect (reference space) scissored, or the whole viewport without one.
void Clear(const FrameClear& c, const Viewport& vp, float scaleX, float scaleY)
{
    glClearColor(Channel(c.colour.r), Channel(c.colour.g), Channel(c.colour.b), 1.0f);
    if (!c.rect)
    {
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    const ClearRect& r = *c.rect;
    const int sx = vp.x + static_cast<int>(std::floor(static_cast<float>(r.Left()) * scaleX));
    const int sy = vp.y + vp.h - static_cast<int>(std::ceil(static_cast<float>(r.Bottom()) * scaleY));
    const int sw = std::max(1, static_cast<int>(std::ceil(static_cast<float>(r.Right() - r.Left()) * scaleX)));
    const int sh = std::max(1, static_cast<int>(std::ceil(static_cast<float>(r.Bottom() - r.Top()) * scaleY)));
    glEnable(GL_SCISSOR_TEST);
    glScissor(sx, sy, sw, sh);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
}

// GL state the frame's commands have set so far; empty until the first draw sets it.
struct Bound
{
    std::optional<Blend> blend;
    std::optional<GLuint> texture;
};

void DrawTriangles(const FrameTriangles& t, Bound& bound)
{
    if (t.count == 0)
    {
        return;
    }
    if (bound.blend != t.blend)
    {
        bound.blend = t.blend;
        ApplyBlend(t.blend);
    }
    const GLuint tex = GameTextures::GlName(t.texture);
    if (bound.texture != tex)
    {
        bound.texture = tex;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
    }
    glDrawArrays(GL_TRIANGLES, static_cast<GLint>(t.first), static_cast<GLsizei>(t.count));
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
    const std::string frag = GlProgram::WithDefines(kFragSrc, {{"MAX_LIGHTS", kMaxGlLights},
                                                               {"GRID_SLOTS", LightGrid::kSlots},
                                                               {"GRID_CELLS", LightGrid::kCells}});
    gProgram = GlProgram::Link(kVertSrc, frag.c_str());
    gLocView = glGetUniformLocation(gProgram, "uView");
    gLocBlend = glGetUniformLocation(gProgram, "uBlend");
    gLocGamma = glGetUniformLocation(gProgram, "uGamma");
    glUseProgram(gProgram);
    glUniform1i(glGetUniformLocation(gProgram, "uTexture"), 0);
    LightGrid::InitGl(gProgram);
    InitVertexRing();
    ControlsLayer::InitGl();

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    gGlReady = true;
    GameTextures::InitGl();
    GpuTimer::InitGl();
    LOGI("OpenGL ES 3.0 renderer initialized (%dx%d)", gSurfaceW, gSurfaceH);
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
    gProgram = 0;
    gVaos.fill(0);
    gVbos.fill(0);
    gVboBytes.fill(0);
    GameTextures::LoseGl();
    ControlsLayer::LoseGl();
}

void gta2_gl_present(const FrameCommand* cmds, int cmdCount, const FrameVertex* verts, int vertCount, RefWidth refWidth)
{
    PresentTimes times{NowMs(), 0.0, 0.0, 0.0};
    const int pendingTexCount = GameTextures::PendingCount();
    if (!gGlReady || !gProgram)
    {
        return;
    }
    GameTextures::FlushPending();

    const float refW = refWidth.Units();
    Viewport vp = FitViewport(gSurfaceW, gSurfaceH, refW);
    const float scaleX = static_cast<float>(vp.w) / refW;
    const float scaleY = static_cast<float>(vp.h) / kRefH;

    GpuTimer::Begin();
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, gSurfaceW, gSurfaceH);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    times.acquiredMs = NowMs();

    const bool dualActive = PortDualScreen::Active(cmdCount);
    if (dualActive)
    {
        const PortDualScreen::Viewport dvp = PortDualScreen::WorldViewport();
        vp = {dvp.x, dvp.y, dvp.w, dvp.h};
        PortDualScreen::MeasureHudContent(std::span(cmds, static_cast<size_t>(cmdCount)),
                                          std::span(verts, static_cast<size_t>(vertCount)), {vp.x, vp.y, vp.w, vp.h},
                                          refW, kRefH);
    }
    // The camera sizes its view bounds from this (02-opengl camera-view-bounds patch); read next frame.
    gGta2PortViewRows = dualActive ? PortDualScreen::WorldViewRows({vp.x, vp.y, vp.w, vp.h}, refW) : kRefH;
    glViewport(vp.x, vp.y, vp.w, vp.h);
    glUseProgram(gProgram);
    if (dualActive)
    {
        PortDualScreen::WorldViewUniform(gLocView, {vp.x, vp.y, vp.w, vp.h}, refW, kRefH);
    }
    else
    {
        glUniform4f(gLocView, 2.0f / refW, -2.0f / kRefH, -1.0f, 1.0f);
    }
    glUniform1f(gLocGamma, gGamma);
    LightGrid::Apply();
    UploadVertices(verts, vertCount);

    Bound bound;
    for (int i = 0; i < cmdCount; ++i)
    {
        if (dualActive && i == PortDualScreen::HudStartIdx())
        {
            PortDualScreen::BeginHudPass(gLocView, {vp.x, vp.y, vp.w, vp.h}, refW, kRefH);
        }
        else if (dualActive && PortDualScreen::HudEndIdx() > 0 && i == PortDualScreen::HudEndIdx())
        {
            PortDualScreen::BeginViewportHudPass(gLocView, {vp.x, vp.y, vp.w, vp.h}, refW, kRefH);
        }
        std::visit(Overloaded{[&](const FrameTriangles& t) { DrawTriangles(t, bound); },
                              [&](const FrameClear& c) { Clear(c, vp, scaleX, scaleY); }},
                   cmds[i]);
    }
    times.sceneMs = NowMs();
    glViewport(0, 0, gSurfaceW, gSurfaceH);
    ControlsLayer::Draw(gSurfaceW, gSurfaceH);
    GpuTimer::End();
    times.doneMs = NowMs();

    const double cpuMs = times.doneMs - times.startMs;
    // Waiting for a buffer is where a paced frame idles, so a slow frame is one whose own work took long.
    const double workMs = times.doneMs - times.acquiredMs;
    static int sFrameCounter = 0;
    if (workMs > 8.0 || pendingTexCount > 0 || (++sFrameCounter % 120) == 0)
    {
        __android_log_print(ANDROID_LOG_INFO, "GTA2_PERF",
                            "cpu=%.2fms (acquire=%.2f scene=%.2f controls=%.2f) gpu=%.2fms cmds=%d verts=%d lights=%d "
                            "texUp=%d",
                            cpuMs, times.acquiredMs - times.startMs, times.sceneMs - times.acquiredMs,
                            times.doneMs - times.sceneMs, GpuTimer::LastMs().value_or(0.0), cmdCount, vertCount,
                            LightGrid::Count(), pendingTexCount);
    }
}

void gta2_gl_set_gamma(float gamma)
{
    gGamma = std::clamp(gamma, 0.3f, 3.0f);
}

} // extern "C"
