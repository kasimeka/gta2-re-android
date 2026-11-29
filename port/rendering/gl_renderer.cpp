// Native OpenGL ES 3.0 renderer for GTA2 Android port.
//
// Consumes the per-frame draw list produced by gbh_android.cpp / frame_android.cpp:
// 24-byte FrameVertex entries in reference space (refW x 480) and 40-byte
// FrameCommand batches (triangles or clears). Renders directly on Android's
// hardware GPU at native display resolution and 60/120 Hz.
#include "rendering/gl_renderer.h"
#include "rendering/frame.h"
#include "dualscreen/dual_screen.h"

#include <GLES3/gl3.h>
#include <android/log.h>
#include <time.h>
#include <algorithm>
#include <cmath>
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
uniform highp sampler3D uSolid;
uniform int uOcclusion;
out vec4 outColour;

float smooth01(float t) {
    t = clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

bool solidAt(ivec3 c) {
    if (any(lessThan(c, ivec3(0))) || any(greaterThan(c, ivec3(255, 255, 7)))) return false;
    return texelFetch(uSolid, c, 0).r > 0.5;
}

// Wolfenstein-style walk over the map's cells from the lit point to the light: true when a solid cell
// lies in between. The two end cells are skipped (a wall's face sits on its cell, a lamp may sit in one),
// and both ends are lifted a little so the ground a light stands on never hides it.
bool occluded(vec3 from, vec3 to) {
    if (dot(to - from, to - from) < 1e-4) return false;
    from += normalize(to - from) * 0.05 + vec3(0.0, 0.0, 0.1);
    to += vec3(0.0, 0.0, 0.1);
    vec3 d = to - from;
    ivec3 cell = ivec3(floor(from));
    ivec3 last = ivec3(floor(to));
    ivec3 stepDir = ivec3(sign(d));
    vec3 tDelta = 1.0 / max(abs(d), vec3(1e-5));
    vec3 tMax = mix(from - floor(from), floor(from) + 1.0 - from, step(0.0, d)) * tDelta;
    for (int i = 0; i < 48; ++i) {
        if (min(tMax.x, min(tMax.y, tMax.z)) >= 1.0) return false;
        if (tMax.x < tMax.y && tMax.x < tMax.z) { cell.x += stepDir.x; tMax.x += tDelta.x; }
        else if (tMax.y < tMax.z) { cell.y += stepDir.y; tMax.y += tDelta.y; }
        else { cell.z += stepDir.z; tMax.z += tDelta.z; }
        if (cell == last) return false;
        if (solidAt(cell)) return true;
    }
    return false;
}

void main() {
    vec4 t = texture(uTexture, vUv);
    if (t.a < 0.5) discard;
    vec3 rgb = t.rgb * vColour.rgb;
    if (vWorld.w > 0.5) {
        vec3 lightSum = vec3(0.0);
        for (int i = 0; i < MAX_LIGHTS; ++i) {
            if (i >= uLightCount) break;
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
            if (k * ceilFade <= 0.0) continue;
            if (uOcclusion == 1 && occluded(vWorld.xyz, pr.xyz)) continue;
            lightSum += cdx.rgb * (k * ceilFade * uLightScale);
        }
        vec3 amb = uAmbient - (1.0 - uLightScale) * (1.0 - vColour.rgb) * uAmbient;
        rgb = t.rgb * clamp(vColour.rgb * lightSum + amb, 0.0, 1.0);
    }
    float a = (uBlend == 1) ? (t.a * vColour.a) : 1.0;
    outColour = vec4(pow(rgb, vec3(1.0 / uGamma)), a);
}
)";

GLuint gProgram = 0;
GLuint gVao = 0;
GLuint gVbo = 0;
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
GLint gLocOcclusion = -1;
// Solid map cells for the lights' occlusion walk; uploaded at present when changed (and after a context loss).
constexpr size_t kOcclusionBytes = size_t{kOcclusionSize} * kOcclusionSize * kOcclusionLevels;
std::vector<uint8_t> gOcclusionCells;
bool gOcclusionDirty = false;
GLuint gOcclusionTex = 0;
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

void FlushPendingTextures()
{
    for (const auto& p : gPendingUploads)
    {
        UploadNow(p.id, p.w, p.h, p.rgba.data());
    }
    gPendingUploads.clear();
}

// Texture unit 1 holds the occlusion volume; unit 0 stays the sprite and tile texture.
void SyncOcclusion()
{
    if (gOcclusionDirty && !gOcclusionCells.empty())
    {
        if (!gOcclusionTex)
        {
            glGenTextures(1, &gOcclusionTex);
        }
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_3D, gOcclusionTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_R8, kOcclusionSize, kOcclusionSize, kOcclusionLevels, 0, GL_RED, GL_UNSIGNED_BYTE,
                     gOcclusionCells.data());
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glActiveTexture(GL_TEXTURE0);
    }
    gOcclusionDirty = false;
    glUniform1i(gLocOcclusion, gOcclusionTex && !gOcclusionCells.empty() ? 1 : 0);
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

    GLuint vs = CompileShader(GL_VERTEX_SHADER, kVertSrc);
    // The light arrays are sized from kMaxGlLights, defined right after the #version line the source starts with.
    constexpr std::string_view kVersionLine = "#version 300 es\n";
    const std::string frag = std::string(kVersionLine) + "#define MAX_LIGHTS " + std::to_string(kMaxGlLights) + "\n" +
                             std::string(std::string_view(kFragSrc).substr(kVersionLine.size()));
    GLuint fs = CompileShader(GL_FRAGMENT_SHADER, frag.c_str());
    gProgram = glCreateProgram();
    glAttachShader(gProgram, vs);
    glAttachShader(gProgram, fs);
    glLinkProgram(gProgram);
    glDeleteShader(vs);
    glDeleteShader(fs);

    gLocView = glGetUniformLocation(gProgram, "uView");
    gLocBlend = glGetUniformLocation(gProgram, "uBlend");
    gLocAmbient = glGetUniformLocation(gProgram, "uAmbient");
    gLocLightScale = glGetUniformLocation(gProgram, "uLightScale");
    gLocGamma = glGetUniformLocation(gProgram, "uGamma");
    gLocLightCount = glGetUniformLocation(gProgram, "uLightCount");
    gLocLightPosRad = glGetUniformLocation(gProgram, "uLightPosRad");
    gLocLightColDx = glGetUniformLocation(gProgram, "uLightColDx");
    gLocLightDyWBeamCeil = glGetUniformLocation(gProgram, "uLightDyWBeamCeil");

    gLocOcclusion = glGetUniformLocation(gProgram, "uOcclusion");

    glUseProgram(gProgram);
    glUniform1i(glGetUniformLocation(gProgram, "uTexture"), 0);
    glUniform1i(glGetUniformLocation(gProgram, "uSolid"), 1);
    gOcclusionTex = 0; // a new context has none; uploaded again at the next present
    gOcclusionDirty = !gOcclusionCells.empty();

    glGenVertexArrays(1, &gVao);
    glGenBuffers(1, &gVbo);
    glBindVertexArray(gVao);
    glBindBuffer(GL_ARRAY_BUFFER, gVbo);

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
    gTextures.clear();
    gProgram = 0;
    gVao = 0;
    gVbo = 0;
    gWhiteTex = 0;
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
    SyncOcclusion();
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

    glBindVertexArray(gVao);
    glBindBuffer(GL_ARRAY_BUFFER, gVbo);
    if (vertCount > 0 && verts)
    {
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertCount) * sizeof(FrameVertex), verts, GL_STREAM_DRAW);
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
    timespec ts1{};
    clock_gettime(CLOCK_MONOTONIC, &ts1);
    const double glMs = (ts1.tv_sec - ts0.tv_sec) * 1000.0 + (ts1.tv_nsec - ts0.tv_nsec) / 1e6;
    static int sFrameCounter = 0;
    if (glMs > 8.0 || pendingTexCount > 0 || (++sFrameCounter % 120) == 0)
    {
        __android_log_print(ANDROID_LOG_INFO, "GTA2_PERF",
            "gl=%.2fms cmds=%d verts=%d lights=%d texUp=%d",
            glMs, cmdCount, vertCount, gGlLightCount, pendingTexCount);
    }
}

void gta2_gl_re_present()
{
    if (!gGlReady || !gProgram || gLastCmds.empty()) return;
    gta2_gl_present(gLastCmds.data(), static_cast<int>(gLastCmds.size()), gLastVerts.data(), static_cast<int>(gLastVerts.size()), gLastRefWidth);
}

void gta2_gl_set_gamma(float gamma)
{
    gGamma = gamma < 0.3f ? 0.3f : (gamma > 3.0f ? 3.0f : gamma);
}

void gta2_gl_set_occlusion(const uint8_t* cells)
{
    if (cells)
    {
        gOcclusionCells.assign(cells, cells + kOcclusionBytes);
    }
    else
    {
        gOcclusionCells.clear();
    }
    gOcclusionDirty = true;
}

} // extern "C"
