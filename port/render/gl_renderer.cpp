// Native OpenGL ES 3.0 renderer for GTA2 Android port.
//
// Consumes the per-frame draw list produced by gbh_android.cpp / frame_android.cpp:
// 24-byte FrameVertex entries in reference space (refW x 480) and 40-byte
// FrameCommand batches (triangles or clears). Renders directly on Android's
// hardware GPU at native display resolution and 60/120 Hz.
#include "render/gl_renderer.h"
#include "render/frame.h"

#include <GLES3/gl3.h>
#include <android/log.h>
#include <time.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_GL", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_GL", __VA_ARGS__)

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
precision mediump float;
in vec2 vUv;
in vec4 vColour;
in vec4 vWorld;
uniform sampler2D uTexture;
uniform int uBlend;
uniform vec3 uAmbient;
uniform float uLightScale;
uniform int uLightCount;
uniform vec4 uLightPosRad[16];
uniform vec4 uLightColDx[16];
uniform vec4 uLightDyWBeamCeil[16];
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
        for (int i = 0; i < 16; ++i) {
            if (i >= uLightCount) break;
            vec4 pr = uLightPosRad[i];
            vec3 d = vWorld.xyz - pr.xyz;
            float d2 = dot(d, d);
            float r = pr.w;
            if (d2 > r * r) continue;
            float dist = sqrt(d2);
            float att = (r - dist) / max(r, 1e-4);
            vec4 cdx = uLightColDx[i];
            vec4 dwbc = uLightDyWBeamCeil[i];
            float k = att;
            if (dwbc.z > 0.5) {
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
    outColour = vec4(rgb, a);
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
GLint gLocLightCount = -1;
GLint gLocLightPosRad = -1;
GLint gLocLightColDx = -1;
GLint gLocLightDyWBeamCeil = -1;
float gAmbR = 1.0f, gAmbG = 1.0f, gAmbB = 1.0f, gLightScaleVal = 1.0f;
GLLight gGlLights[16];
int gGlLightCount = 0;
int gDualScreen = 0;
float gViewportHudScale = 1.0f;
int gHudCmdStartIdx = 0;
int gHudCmdEndIdx = 0;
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
    GLuint fs = CompileShader(GL_FRAGMENT_SHADER, kFragSrc);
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
    gLocLightCount = glGetUniformLocation(gProgram, "uLightCount");
    gLocLightPosRad = glGetUniformLocation(gProgram, "uLightPosRad");
    gLocLightColDx = glGetUniformLocation(gProgram, "uLightColDx");
    gLocLightDyWBeamCeil = glGetUniformLocation(gProgram, "uLightDyWBeamCeil");

    glUseProgram(gProgram);
    glUniform1i(glGetUniformLocation(gProgram, "uTexture"), 0);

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
    gGlLightCount = count > 16 ? 16 : (count < 0 ? 0 : count);
    for (int i = 0; i < gGlLightCount; ++i)
    {
        gGlLights[i] = lights[i];
    }
}

extern "C" int gta2_gl_dual_screen_active()
{
    return (gDualScreen != 0 && gSurfaceH > gSurfaceW) ? 1 : 0;
}

void gta2_gl_set_dual_screen(int on)
{
    gDualScreen = on ? 1 : 0;
}

void gta2_gl_set_viewport_hud_scale(float scale)
{
    gViewportHudScale = scale < 0.5f ? 0.5f : (scale > 1.5f ? 1.5f : scale);
}

void gta2_gl_set_hud_cmd_range(int hudStart, int hudEnd)
{
    gHudCmdStartIdx = hudStart > 0 ? hudStart : 0;
    gHudCmdEndIdx = hudEnd > gHudCmdStartIdx ? hudEnd : 0;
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

    const bool dualActive = (gDualScreen != 0) && (gSurfaceH > gSurfaceW) && (gHudCmdStartIdx > 0) && (gHudCmdStartIdx < cmdCount);
    const float portraitScale = static_cast<float>(gSurfaceW) / refW;
    if (dualActive)
    {
        vpW = gSurfaceW;
        vpH = std::max(1, static_cast<int>(std::lround(gSurfaceH * 0.50f)));
        vpX = 0;
        vpY = gSurfaceH - vpH;
    }
    glViewport(vpX, vpY, vpW, vpH);
    glUseProgram(gProgram);
    if (dualActive)
    {
        const float viewH = static_cast<float>(vpH) / portraitScale;
        const float yOff = (viewH - kRefH) * 0.5f;
        glUniform4f(gLocView, 2.0f / refW, -2.0f / viewH, -1.0f, 1.0f - 2.0f * yOff / viewH);
    }
    else
    {
        glUniform4f(gLocView, 2.0f / refW, -2.0f / kRefH, -1.0f, 1.0f);
    }
    glUniform3f(gLocAmbient, gAmbR, gAmbG, gAmbB);
    glUniform1f(gLocLightScale, gLightScaleVal);
    glUniform1i(gLocLightCount, gGlLightCount);
    if (gGlLightCount > 0)
    {
        float posRad[16 * 4];
        float colDx[16 * 4];
        float dyWbc[16 * 4];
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
        if (dualActive && i == gHudCmdStartIdx)
        {
            const int hudPanelH = static_cast<int>(std::lround(gSurfaceH * 0.17f));
            const int hudPanelY = std::max(0, vpY - hudPanelH);
            const int splitX = static_cast<int>(std::lround(gSurfaceW * 0.42f));
            glEnable(GL_SCISSOR_TEST);
            glScissor(0, hudPanelY, splitX, hudPanelH);
            glClearColor(110.0f / 255.0f, 34.0f / 255.0f, 48.0f / 255.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            glScissor(splitX, hudPanelY, gSurfaceW - splitX, hudPanelH);
            glClearColor(42.0f / 255.0f, 60.0f / 255.0f, 110.0f / 255.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            glScissor(0, hudPanelY, gSurfaceW, hudPanelH);

            const int hudH = std::max(1, static_cast<int>(std::lround(kRefH * portraitScale)));
            const int padTop = std::max(4, static_cast<int>(std::lround(gSurfaceH * 0.015f)));
            const int hudY = std::max(0, vpY - hudH - padTop);
            const int padX = std::max(0, static_cast<int>(std::lround(gSurfaceW * 0.03f)));
            glViewport(padX, hudY, std::max(1, gSurfaceW - 2 * padX), hudH);
            glUniform4f(gLocView, 2.0f / refW, -2.0f / kRefH, -1.0f, 1.0f);
        }
        else if (dualActive && gHudCmdEndIdx > 0 && i == gHudCmdEndIdx)
        {
            glEnable(GL_SCISSOR_TEST);
            glScissor(vpX, vpY, vpW, vpH);
            glViewport(vpX, vpY, vpW, vpH);
            const float viewH = static_cast<float>(vpH) / portraitScale;
            const float s = gViewportHudScale;
            const float yOff = (viewH - kRefH * s) * 0.5f;
            glUniform4f(gLocView, (2.0f / refW) * s, (-2.0f / viewH) * s, -s, 1.0f - 2.0f * yOff / viewH);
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

} // extern "C"
