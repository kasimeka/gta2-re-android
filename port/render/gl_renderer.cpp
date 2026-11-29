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
uniform vec4 uView;
out vec2 vUv;
out vec4 vColour;
void main() {
    float w = 1.0 / max(aRhw, 1e-6);
    vec2 ndc = aPos * uView.xy + uView.zw;
    gl_Position = vec4(ndc * w, 0.0, w);
    vUv = aUv;
    vColour = aColour;
}
)";

const char* kFragSrc = R"(#version 300 es
precision mediump float;
in vec2 vUv;
in vec4 vColour;
uniform sampler2D uTexture;
uniform int uBlend;
out vec4 outColour;
void main() {
    vec4 t = texture(uTexture, vUv);
    if (t.a < 0.5) discard;
    vec3 rgb = t.rgb * vColour.rgb;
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

void gta2_gl_present(const FrameCommand* cmds, int cmdCount, const FrameVertex* verts, int vertCount, int refWidth)
{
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
        // Portrait mode: preserve exact aspect ratio (no stretching), 1.18x zoom, centered vertically
        const float scale = (static_cast<float>(gSurfaceW) / refW) * 1.18f;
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

    glViewport(vpX, vpY, vpW, vpH);
    glUseProgram(gProgram);
    glUniform4f(gLocView, 2.0f / refW, -2.0f / kRefH, -1.0f, 1.0f);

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
}

void gta2_gl_re_present()
{
    if (!gGlReady || !gProgram || gLastCmds.empty()) return;
    gta2_gl_present(gLastCmds.data(), static_cast<int>(gLastCmds.size()), gLastVerts.data(), static_cast<int>(gLastVerts.size()), gLastRefWidth);
}

} // extern "C"
