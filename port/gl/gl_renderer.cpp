// The game's frame on the GPU (OpenGL ES 3.0): the draw list the GBH and video drivers fill (rendering/frame.h,
// FrameVertex in reference space, refW x 480; FrameCommand batches of triangles or clears), drawn at the display's
// resolution and refresh. Its parts: the game's textures (game_textures), clustered lighting (light_grid), the overlay
// drawn over the frame (the touch controls, set by the host), GPU timing (gpu_timer).
#include "gl/gl_renderer.h"
#include "common/log.h"
#include "rendering/frame.h"
#include "rendering/frame_plan.h"
#include "gl/game_textures.h"
#include "gl/gl_program.h"
#include "gl/gpu_timer.h"
#include "gl/light_grid.h"
#include "rendering/rendering.h"
#include "rendering/texture_pool.h"
#include "rendering/texture_traffic.h"

#include <GLES3/gl3.h>
#include <cstdint>
#include <ctime>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <time.h> // NOLINT(modernize-deprecated-headers): clock_gettime is POSIX, not in <ctime>
#include <string>
#include <type_traits>
#include <variant>

#include "common/overloaded.h"
#include "rendering/view.h"

// NOLINTBEGIN(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg): a template would lose -Wformat
#define LOGI(...) PortLog::Print(PortLog::Level::Info, "GTA2_GL", __VA_ARGS__)
// NOLINTEND(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg)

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
                // Ease in from the beam's origin so wide beams (muzzle flashes) don't leave a sharp cutoff behind them.
                float backFade = smooth01(fwd / max(dwbc.y * 2.0, 1e-4));
                k = backFade * (1.0 - smooth01(fwd / max(r, 1e-4))) * (1.0 - smooth01(side / hw));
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

// Vertex buffers in a ring, each with its own vertex array: a frame never writes into a buffer the GPU may still
// be reading for an earlier one, and a buffer only grows, so the driver neither waits nor reallocates per frame.
constexpr size_t kVertexRing = 3;

struct VertexRing
{
    std::array<GLuint, kVertexRing> vaos;
    std::array<GLuint, kVertexRing> vbos;
    std::array<size_t, kVertexRing> bytes{}; // each buffer's size
    size_t slot{};                           // the buffer last written
};

// The scene's GL objects in one context, built whole once the program links.
struct Scene
{
    GLuint program;
    GLint locView;
    GLint locBlend;
    GLint locGamma;
    LightGrid::Gl lights;
    VertexRing ring{};
};

// Presents between GTA2_PERF lines when nothing is slow.
constexpr unsigned kPerfLogEvery = 120;
// Frames whose own work takes longer are logged at once.
constexpr double kSlowFrameMs = 8.0;

std::optional<Scene> gScene;
float gGamma = 1.0F;
constexpr float kMinGamma = 0.3F;
constexpr float kMaxGamma = 3.0F;
// Until the first surface arrives.
constexpr int kStartWidth = 1280;
constexpr int kStartHeight = 720;
SurfaceSize gSurface = SurfaceSize::Of(kStartWidth, kStartHeight);
unsigned gPresentsSincePerfLog = 0; // < kPerfLogEvery
// Reference rows on screen: kRefH for a 4:3 frame, more in a tall portrait viewport.
float gViewRows = kRefH;
// Where the frame's last pass (the HUD over the world view) lands on the surface; read next frame.
PortRendering::HudOnSurface gHudPlacement{.originX = 0.0F, .originY = 0.0F, .perUnitX = 1.0F, .perUnitY = 1.0F};

auto NowMs() -> double
{
    timespec stamp{};
    clock_gettime(CLOCK_MONOTONIC, &stamp);
    constexpr double kMsPerSecond = 1000.0;
    constexpr double kNsPerMs = 1e6;
    return (static_cast<double>(stamp.tv_sec) * kMsPerSecond) + (static_cast<double>(stamp.tv_nsec) / kNsPerMs);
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

void VertexAttrib(GLuint location, GLint size, GLenum type, GLboolean normalised, size_t offset)
{
    glEnableVertexAttribArray(location);
    // GL takes buffer offsets as pointers.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr)
    glVertexAttribPointer(location, size, type, normalised, sizeof(FrameVertex), reinterpret_cast<void*>(offset));
}

auto BuildVertexRing() -> VertexRing
{
    VertexRing ring{};
    glGenVertexArrays(static_cast<GLsizei>(kVertexRing), ring.vaos.data());
    glGenBuffers(static_cast<GLsizei>(kVertexRing), ring.vbos.data());
    static_assert(std::is_same_v<std::underlying_type_t<LitKind>, uint32_t>);
    for (size_t slot = 0; slot < kVertexRing; ++slot)
    {
        glBindVertexArray(ring.vaos[slot]);
        glBindBuffer(GL_ARRAY_BUFFER, ring.vbos[slot]);
        // NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): the shader's attribute layout
        VertexAttrib(0, 2, GL_FLOAT, GL_FALSE, offsetof(FrameVertex, x));
        VertexAttrib(1, 1, GL_FLOAT, GL_FALSE, offsetof(FrameVertex, w));
        VertexAttrib(2, 2, GL_FLOAT, GL_FALSE, offsetof(FrameVertex, u));
        VertexAttrib(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(FrameVertex, rgba));
        VertexAttrib(4, 3, GL_FLOAT, GL_FALSE, offsetof(FrameVertex, wx));
        // Not normalised: the shader reads the LitKind's own value as a float.
        VertexAttrib(5, 1, GL_UNSIGNED_INT, GL_FALSE, offsetof(FrameVertex, lit));
        // NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)
    }
    return ring;
}

// This frame's vertices into the next buffer of the ring, left bound.
void UploadVertices(VertexRing& ring, const FrameVertex* verts, int vertCount)
{
    ring.slot = (ring.slot + 1) % kVertexRing;
    glBindVertexArray(ring.vaos[ring.slot]);
    glBindBuffer(GL_ARRAY_BUFFER, ring.vbos[ring.slot]);
    if (vertCount <= 0 || (verts == nullptr))
    {
        return;
    }
    const size_t bytes = static_cast<size_t>(vertCount) * sizeof(FrameVertex);
    size_t& capacity = ring.bytes[ring.slot];
    if (bytes > capacity)
    {
        // Grown with headroom, so it settles at the busiest frame's size and stays there.
        capacity = bytes + bytes / 2;
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(capacity), nullptr, GL_STREAM_DRAW);
    }
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes), verts);
}

void ApplyBlend(GLint locBlend, Blend blend)
{
    glUniform1i(locBlend, static_cast<GLint>(blend));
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

auto Channel(uint8_t value) -> float
{
    constexpr float kChannelMax = 255.0F;
    return static_cast<float>(value) / kChannelMax;
}

// A clear command: its rect (reference space) scissored, or the whole viewport without one.
void Clear(const FrameClear& clear, const ClearSpace& space)
{
    const GlRect& viewport = space.viewport;
    glClearColor(Channel(clear.colour.r), Channel(clear.colour.g), Channel(clear.colour.b), 1.0F);
    if (!clear.rect)
    {
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    const ClearRect& r = *clear.rect;
    const int scissorX = viewport.x + static_cast<int>(std::floor(static_cast<float>(r.Left()) * space.scaleX));
    const int scissorY =
        viewport.y + viewport.h - static_cast<int>(std::ceil(static_cast<float>(r.Bottom()) * space.scaleY));
    const int scissorW =
        std::max(1, static_cast<int>(std::ceil(static_cast<float>(r.Right() - r.Left()) * space.scaleX)));
    const int scissorH =
        std::max(1, static_cast<int>(std::ceil(static_cast<float>(r.Bottom() - r.Top()) * space.scaleY)));
    glEnable(GL_SCISSOR_TEST);
    glScissor(scissorX, scissorY, scissorW, scissorH);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
}

// GL state the frame's commands have set so far; empty until the first draw sets it.
struct Bound
{
    std::optional<Blend> blend;
    std::optional<GLuint> texture;
};

void DrawTriangles(const FrameTriangles& t, GLint locBlend, Bound& bound)
{
    if (t.count == 0)
    {
        return;
    }
    if (bound.blend != t.blend)
    {
        bound.blend = t.blend;
        ApplyBlend(locBlend, t.blend);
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

void ApplyScissor(const std::optional<GlRect>& scissor)
{
    if (!scissor)
    {
        glDisable(GL_SCISSOR_TEST);
        return;
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor(scissor->x, scissor->y, scissor->w, scissor->h);
}

void DrawPass(const Scene& scene, const FramePass& pass, std::span<const FrameCommand> cmds, const ClearSpace& clears,
              Bound& bound)
{
    ApplyScissor(pass.scissor);
    if (pass.clear)
    {
        glClearColor(pass.clear->r, pass.clear->g, pass.clear->b, 1.0F);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glViewport(pass.viewport.x, pass.viewport.y, pass.viewport.w, pass.viewport.h);
    glUniform4f(scene.locView, pass.view.scaleX, pass.view.scaleY, pass.view.offsetX, pass.view.offsetY);
    GTA2_ASSERT(pass.cmds.first <= pass.cmds.end && pass.cmds.end <= cmds.size(),
                "pass commands %zu..%zu past the frame's %zu", pass.cmds.first, pass.cmds.end, cmds.size());
    for (const FrameCommand& command : cmds.subspan(pass.cmds.first, pass.cmds.end - pass.cmds.first))
    {
        std::visit(Overloaded{[&](const FrameTriangles& t) { DrawTriangles(t, scene.locBlend, bound); },
                              [&](const FrameClear& clear) { Clear(clear, clears); }},
                   command);
    }
}

auto SceneFor(GLuint program) -> Scene
{
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "uTexture"), 0);
    return {.program = program,
            .locView = glGetUniformLocation(program, "uView"),
            .locBlend = glGetUniformLocation(program, "uBlend"),
            .locGamma = glGetUniformLocation(program, "uGamma"),
            .lights = LightGrid::BuildGl(program),
            .ring = BuildVertexRing()};
}

auto BuildScene() -> std::optional<Scene>
{
    const std::string frag = GlProgram::WithDefines(kFragSrc, {{.name = "MAX_LIGHTS", .value = kMaxGlLights},
                                                               {.name = "GRID_SLOTS", .value = LightGrid::kSlots},
                                                               {.name = "GRID_CELLS", .value = LightGrid::kCells}});
    return GlProgram::Link(kVertSrc, frag.c_str()).transform(SceneFor);
}
} // namespace

void PortRendering::InitGl()
{
    GTA2_ASSERT(!gScene, "GL initialised twice without a shutdown");
    gScene = BuildScene();
    Overlay::InitGl();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    GameTextures::InitGl();
    GpuTimer::InitGl();
    if (gScene)
    {
        LOGI("OpenGL ES 3.0 renderer initialized (%dx%d)", gSurface.W(), gSurface.H());
    }
}

void PortRendering::Resize(int width, int height)
{
    gSurface = SurfaceSize::Of(width, height);
}

void PortRendering::ShutdownGl()
{
    gScene.reset();
    GameTextures::LoseGl();
    Overlay::LoseGl();
}

auto PortRendering::Surface() -> SurfaceSize
{
    return gSurface;
}

auto PortView::Rows() -> float
{
    return gViewRows;
}

auto PortRendering::HudPlacement() -> HudOnSurface
{
    return gHudPlacement;
}

void gta2_gl_present(const FrameCommand* cmds, int cmdCount, const FrameVertex* verts, int vertCount, RefWidth refWidth,
                     std::optional<HudRange> hud)
{
    PresentTimes times{.startMs = NowMs(), .acquiredMs = 0.0, .sceneMs = 0.0, .doneMs = 0.0};
    const int pendingTexCount = GameTextures::PendingCount();
    if (!gScene)
    {
        return;
    }
    Scene& scene = *gScene;
    GameTextures::FlushPending();

    GpuTimer::Begin();
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, gSurface.W(), gSurface.H());
    glClearColor(0.0F, 0.0F, 0.0F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);
    times.acquiredMs = NowMs();

    const std::span<const FrameCommand> cmdList(cmds, static_cast<size_t>(cmdCount));
    const FramePlan plan = FrameLayout::Plan({.surface = gSurface,
                                              .refWidth = refWidth,
                                              .hud = hud,
                                              .cmds = cmdList,
                                              .verts = std::span(verts, static_cast<size_t>(vertCount))});
    // The camera sizes its view bounds from this (opengl camera-view-bounds patch); read next frame.
    gViewRows = plan.ViewRows();
    if (!plan.Passes().empty())
    {
        const FramePass hudPass = plan.Passes().back();
        const auto w = static_cast<float>(hudPass.viewport.w);
        const auto h = static_cast<float>(hudPass.viewport.h);
        // Clip space runs -1 to 1 across the viewport; GL's y runs up from the bottom, the surface's down from the top.
        gHudPlacement = {.originX =
                             static_cast<float>(hudPass.viewport.x) + ((hudPass.view.offsetX + 1.0F) * w / kClipSpan),
                         .originY = static_cast<float>(gSurface.H() - hudPass.viewport.y) -
                                    ((hudPass.view.offsetY + 1.0F) * h / kClipSpan),
                         .perUnitX = hudPass.view.scaleX * w / kClipSpan,
                         .perUnitY = -hudPass.view.scaleY * h / kClipSpan};
    }

    glUseProgram(scene.program);
    glUniform1f(scene.locGamma, gGamma);
    LightGrid::Apply(scene.lights);
    UploadVertices(scene.ring, verts, vertCount);

    Bound bound;
    for (const FramePass& pass : plan.Passes())
    {
        DrawPass(scene, pass, cmdList, plan.Clears(), bound);
    }
    times.sceneMs = NowMs();
    glViewport(0, 0, gSurface.W(), gSurface.H());
    PortRendering::Overlay::Draw(gSurface);
    GpuTimer::End();
    times.doneMs = NowMs();

    const double cpuMs = times.doneMs - times.startMs;
    // Waiting for a buffer is where a paced frame idles, so a slow frame is one whose own work took long.
    const double workMs = times.doneMs - times.acquiredMs;
    gPresentsSincePerfLog = (gPresentsSincePerfLog + 1) % kPerfLogEvery;
    if (workMs > kSlowFrameMs || pendingTexCount > 0 || gPresentsSincePerfLog == 0)
    {
        const TextureTraffic::Counts traffic =
            TextureTraffic::Measure(cmdList, std::span(verts, static_cast<size_t>(vertCount)));
        const std::array<uint32_t, kTextureClassCount> made = GameTextures::TakeCreatedCounts();
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): the Android log is printf-style
        PortLog::Print(PortLog::Level::Info, "GTA2_PERF",
                       "cpu=%.2fms (acquire=%.2f scene=%.2f controls=%.2f) gpu=%.2fms cmds=%d verts=%d lights=%d "
                       "texUp=%d texSwitch=%u blendSwitch=%u textures=%u onePageCmds=%u repeatVerts=%u "
                       "made=%u/%u/%u/%u/%u",
                       cpuMs, times.acquiredMs - times.startMs, times.sceneMs - times.acquiredMs,
                       times.doneMs - times.sceneMs, GpuTimer::LastMs().value_or(0.0), cmdCount, vertCount,
                       LightGrid::Count(), pendingTexCount, traffic.textureSwitches, traffic.blendSwitches,
                       traffic.distinctTextures, traffic.onePageCommands, traffic.repeatingVertices, made[0], made[1],
                       made[2], made[3], made[4]);
    }
}

void gta2_gl_set_gamma(float gamma)
{
    gGamma = std::clamp(gamma, kMinGamma, kMaxGamma);
}
