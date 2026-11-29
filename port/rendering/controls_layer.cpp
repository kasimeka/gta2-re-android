// The touch controls over each frame (see controls_layer.h).
#include "rendering/controls_layer.h"
#include "rendering/gl_renderer.h"

#include <GLES3/gl3.h>
#include <android/log.h>

#include <array>
#include <bit>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
// One quad over the surface for both layers: a pixel inside a held button's box shows the pressed layer, any other
// the released one, so a press changes uniforms instead of pixels. A second quad draws the knob as a disc.
// Premultiplied colour, blended (ONE, 1 - alpha).
const char* kVertSrc = R"(#version 300 es
layout(location = 0) in vec2 aPos; // 0..1 across the quad
uniform vec4 uRect;                // left, top, width, height in clip space (y up)
out vec2 vUv;
void main() {
    vUv = aPos;
    gl_Position = vec4(uRect.x + aPos.x * uRect.z, uRect.y - aPos.y * uRect.w, 0.0, 1.0);
}
)";

// highp: texture coordinates across a 2400-pixel surface need more than mediump's 10 bits.
const char* kFragSrc = R"(#version 300 es
precision highp float;
in vec2 vUv;
uniform sampler2D uLayer;
uniform sampler2D uPressed;
uniform vec4 uPressedRect;            // the pressed layer's left, top, width, height in layer coordinates
uniform int uPressedCount;
uniform vec4 uPressedBoxes[MAX_BUTTONS]; // held buttons' left, top, right, bottom in layer coordinates
uniform int uDisc;    // 1: a disc of uColour filling the quad, edge softened by about a pixel
uniform vec4 uColour; // premultiplied
uniform float uEdge;  // one pixel, in quad units
out vec4 outColour;
void main() {
    if (uDisc == 1) {
        float d = length(vUv - vec2(0.5)) * 2.0;
        outColour = uColour * (1.0 - smoothstep(1.0 - uEdge, 1.0, d));
        return;
    }
    for (int i = 0; i < uPressedCount; ++i) {
        vec4 b = uPressedBoxes[i];
        if (vUv.x >= b.x && vUv.y >= b.y && vUv.x < b.z && vUv.y < b.w) {
            outColour = texture(uPressed, (vUv - uPressedRect.xy) / uPressedRect.zw);
            return;
        }
    }
    outColour = texture(uLayer, vUv);
}
)";

void Check(bool ok, const char* what)
{
    if (!ok)
    {
        __android_log_assert(what, "GTA2_GL", "controls layer: %s", what);
    }
}

struct Box
{
    float left, top, right, bottom; // surface pixels
};

struct Knob
{
    float cx, cy, r; // surface pixels, r > 0
    uint32_t argb;
};

// The pressed look and where each button is; present while buttons are shown.
struct PressedLayer
{
    int left, top, width, height; // surface pixels, inside the released layer
    std::array<Box, kMaxControlButtons> boxes;
    int count; // 1..kMaxControlButtons
};

// What touches change: written by the UI thread, copied once a frame by the GL thread.
struct Held
{
    std::optional<Knob> knob;
    uint32_t pressedMask = 0;
};

// Pixels kept for the next GL context, and their texture in the current one. Storage only grows.
struct Texture
{
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixels;
    GLuint name = 0;
    int uploadedWidth = 0;
    int uploadedHeight = 0;
};

GLuint gProgram = 0;
GLuint gVao = 0;
GLuint gVbo = 0;
GLint gLocRect = -1;
GLint gLocPressedRect = -1;
GLint gLocPressedCount = -1;
GLint gLocPressedBoxes = -1;
GLint gLocDisc = -1;
GLint gLocColour = -1;
GLint gLocEdge = -1;
bool gGlLive = false;

// GL thread only.
Texture gReleased;
Texture gPressedPixels;
std::optional<PressedLayer> gPressed;

std::mutex gHeldMu;
Held gHeld;

// ---- core: what to draw, from plain values ----

// Surface pixels (top-left origin) to the clip-space rectangle uRect wants.
std::array<float, 4> ClipRect(float left, float top, float width, float height, int surfaceW, int surfaceH)
{
    const auto w = static_cast<float>(surfaceW);
    const auto h = static_cast<float>(surfaceH);
    return {left / w * 2.0f - 1.0f, 1.0f - top / h * 2.0f, width / w * 2.0f, height / h * 2.0f};
}

struct PressedUniforms
{
    std::array<float, 4> rect{};
    std::array<float, 4 * kMaxControlButtons> boxes{};
    int count = 0;
};

// The held buttons' boxes and the pressed layer's rectangle, in the released layer's 0..1 coordinates.
PressedUniforms PressedFor(const PressedLayer& layer, uint32_t mask, int layerW, int layerH)
{
    const auto w = static_cast<float>(layerW);
    const auto h = static_cast<float>(layerH);
    PressedUniforms u;
    u.rect = {static_cast<float>(layer.left) / w, static_cast<float>(layer.top) / h, static_cast<float>(layer.width) / w,
              static_cast<float>(layer.height) / h};
    for (int i = 0; i < layer.count; ++i)
    {
        if ((mask >> i) & 1u)
        {
            const Box& b = layer.boxes[static_cast<size_t>(i)];
            const auto at = static_cast<size_t>(u.count) * 4;
            u.boxes[at] = b.left / w;
            u.boxes[at + 1] = b.top / h;
            u.boxes[at + 2] = b.right / w;
            u.boxes[at + 3] = b.bottom / h;
            ++u.count;
        }
    }
    return u;
}

std::array<float, 4> PremultipliedColour(uint32_t argb)
{
    const float a = static_cast<float>((argb >> 24) & 0xFF) / 255.0f;
    const auto channel = [&](int shift) { return static_cast<float>((argb >> shift) & 0xFF) / 255.0f * a; };
    return {channel(16), channel(8), channel(0), a};
}

// ---- shell: GL objects ----

void Upload(Texture& t)
{
    if (!gGlLive || t.pixels.empty())
    {
        return; // uploaded when the context comes up (InitGl)
    }
    const bool fresh = t.name == 0;
    if (fresh)
    {
        glGenTextures(1, &t.name);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, t.name);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (fresh || t.width != t.uploadedWidth || t.height != t.uploadedHeight)
    {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, t.width, t.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, t.pixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        t.uploadedWidth = t.width;
        t.uploadedHeight = t.height;
    }
    else
    {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, t.width, t.height, GL_RGBA, GL_UNSIGNED_BYTE, t.pixels.data());
    }
}

void Keep(Texture& t, const void* rgba, int width, int height)
{
    Check(rgba != nullptr && width > 0 && height > 0, "layer pixels missing or empty");
    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    t.width = width;
    t.height = height;
    t.pixels.resize(bytes); // grows to the largest layer once, then reuses its storage
    std::memcpy(t.pixels.data(), rgba, bytes);
    Upload(t);
}

void Forget(Texture& t)
{
    t.name = 0;
    t.uploadedWidth = 0;
    t.uploadedHeight = 0;
}

Held HeldNow()
{
    const std::lock_guard<std::mutex> lock(gHeldMu);
    return gHeld;
}
} // namespace

namespace ControlsLayer
{
void InitGl()
{
    constexpr std::string_view kVersionLine = "#version 300 es\n";
    const std::string frag = std::string(kVersionLine) + "#define MAX_BUTTONS " + std::to_string(kMaxControlButtons) +
                             "\n" + std::string(std::string_view(kFragSrc).substr(kVersionLine.size()));
    gProgram = Gta2GlLinkProgram(kVertSrc, frag.c_str());
    gLocRect = glGetUniformLocation(gProgram, "uRect");
    gLocPressedRect = glGetUniformLocation(gProgram, "uPressedRect");
    gLocPressedCount = glGetUniformLocation(gProgram, "uPressedCount");
    gLocPressedBoxes = glGetUniformLocation(gProgram, "uPressedBoxes");
    gLocDisc = glGetUniformLocation(gProgram, "uDisc");
    gLocColour = glGetUniformLocation(gProgram, "uColour");
    gLocEdge = glGetUniformLocation(gProgram, "uEdge");
    glUseProgram(gProgram);
    glUniform1i(glGetUniformLocation(gProgram, "uLayer"), 0);
    glUniform1i(glGetUniformLocation(gProgram, "uPressed"), 1);

    constexpr std::array<float, 8> kQuad = {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
    glGenVertexArrays(1, &gVao);
    glGenBuffers(1, &gVbo);
    glBindVertexArray(gVao);
    glBindBuffer(GL_ARRAY_BUFFER, gVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    // A new context has none of the old objects: the kept layers go up again.
    gGlLive = true;
    Forget(gReleased);
    Forget(gPressedPixels);
    Upload(gReleased);
    if (gPressed)
    {
        Upload(gPressedPixels);
    }
}

void LoseGl()
{
    gGlLive = false;
    gProgram = 0;
    gVao = 0;
    gVbo = 0;
    Forget(gReleased);
    Forget(gPressedPixels);
}

void Draw(int surfaceW, int surfaceH)
{
    const Held held = HeldNow();
    const bool layer = gReleased.name != 0;
    if (gProgram == 0 || (!layer && !held.knob))
    {
        return;
    }
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(gProgram);
    glBindVertexArray(gVao);
    glUniform1i(gLocDisc, 0);
    if (layer)
    {
        const PressedUniforms pressed = gPressed && gPressedPixels.name != 0
                                            ? PressedFor(*gPressed, held.pressedMask, gReleased.width, gReleased.height)
                                            : PressedUniforms{};
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, gPressedPixels.name);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, gReleased.name);
        glUniform4fv(gLocPressedRect, 1, pressed.rect.data());
        glUniform1i(gLocPressedCount, pressed.count);
        if (pressed.count > 0)
        {
            glUniform4fv(gLocPressedBoxes, pressed.count, pressed.boxes.data());
        }
        const auto r = ClipRect(0.0f, 0.0f, static_cast<float>(gReleased.width), static_cast<float>(gReleased.height),
                                surfaceW, surfaceH);
        glUniform4f(gLocRect, r[0], r[1], r[2], r[3]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    if (held.knob)
    {
        const Knob& k = *held.knob;
        const auto r = ClipRect(k.cx - k.r, k.cy - k.r, 2.0f * k.r, 2.0f * k.r, surfaceW, surfaceH);
        const auto colour = PremultipliedColour(k.argb);
        glUniform1i(gLocDisc, 1);
        glUniform4fv(gLocColour, 1, colour.data());
        glUniform1f(gLocEdge, 1.0f / k.r);
        glUniform4f(gLocRect, r[0], r[1], r[2], r[3]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}
} // namespace ControlsLayer

extern "C" {

void gta2_gl_set_controls_layer(const void* rgba, int width, int height)
{
    Keep(gReleased, rgba, width, height);
}

void gta2_gl_set_controls_pressed_layer(const void* rgba, int left, int top, int width, int height, const float* boxes,
                                        int count, uint32_t pressedMask)
{
    Check(count > 0 && count <= kMaxControlButtons, "button count outside 1..kMaxControlButtons");
    Check(boxes != nullptr, "button boxes missing");
    Check(left >= 0 && top >= 0 && left + width <= gReleased.width && top + height <= gReleased.height,
          "pressed layer outside the released layer");
    PressedLayer layer{left, top, width, height, {}, count};
    for (int i = 0; i < count; ++i)
    {
        const float* b = boxes + static_cast<ptrdiff_t>(i) * 4;
        layer.boxes[static_cast<size_t>(i)] = {b[0], b[1], b[2], b[3]};
    }
    gPressed = layer;
    Keep(gPressedPixels, rgba, width, height);
    gta2_gl_set_controls_pressed(pressedMask);
}

void gta2_gl_clear_controls_pressed_layer()
{
    gPressed.reset();
    gta2_gl_set_controls_pressed(0);
}

void gta2_gl_set_controls_pressed(uint32_t mask)
{
    Check(std::bit_width(mask) <= kMaxControlButtons, "pressed mask wider than kMaxControlButtons");
    const std::lock_guard<std::mutex> lock(gHeldMu);
    gHeld.pressedMask = mask;
}

void gta2_gl_set_controls_knob(float cx, float cy, float r, uint32_t argb)
{
    Check(r > 0.0f, "knob radius not positive");
    const std::lock_guard<std::mutex> lock(gHeldMu);
    gHeld.knob = Knob{cx, cy, r, argb};
}

void gta2_gl_hide_controls_knob()
{
    const std::lock_guard<std::mutex> lock(gHeldMu);
    gHeld.knob.reset();
}

} // extern "C"
