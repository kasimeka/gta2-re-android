// The touch controls over each frame (see controls_layer.h).
#include "controls/controls_layer.h"
#include "common/gl_program.h"
#include "rendering/frame_plan.h"
#include "rendering/rendering.h"

#include <GLES3/gl3.h>

#include <array>
#include <bit>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <mutex>
#include <optional>
#include <span>
#include <string>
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

void Check(bool succeeded, const char* what)
{
    GTA2_ASSERT(succeeded, "controls layer: %s", what);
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

struct LayerSize
{
    int width, height; // surface pixels, both > 0
    auto operator==(const LayerSize&) const -> bool = default;
};

// Pixels kept for the next GL context. Storage only grows.
struct Kept
{
    std::optional<LayerSize> size; // empty until the first layer arrives
    std::vector<uint8_t> pixels;
};

// A kept layer's texture in the current GL context, at the size it was last allocated.
struct LayerTexture
{
    GLuint name;
    LayerSize size{};
};

// The layer's GL objects in one context, built whole once the program links; the textures once their layers arrive.
struct Pipeline
{
    GLuint program;
    GLuint vao;
    GLuint vbo;
    GLint locRect;
    GLint locPressedRect;
    GLint locPressedCount;
    GLint locPressedBoxes;
    GLint locDisc;
    GLint locColour;
    GLint locEdge;
    std::optional<LayerTexture> released;
    std::optional<LayerTexture> pressed;
};

// GL thread only.
std::optional<Pipeline> gGl;
Kept gReleased;
Kept gPressedPixels;
std::optional<PressedLayer> gPressed;

std::mutex gHeldMu;
Held gHeld;

// Surface pixels (top-left origin) to the clip-space rectangle uRect wants.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): a rectangle then the surface, in the order GL takes them
auto ClipRect(float left, float top, float width, float height, int surfaceW, int surfaceH) -> std::array<float, 4>
{
    const auto w = static_cast<float>(surfaceW);
    const auto h = static_cast<float>(surfaceH);
    return {(left / w * kClipSpan) - 1.0F, 1.0F - (top / h * kClipSpan), width / w * kClipSpan, height / h * kClipSpan};
}

struct PressedUniforms
{
    std::array<float, 4> rect{};
    std::array<float, static_cast<size_t>(4 * kMaxControlButtons)> boxes{};
    int count = 0;
};

// The held buttons' boxes and the pressed layer's rectangle, in the released layer's 0..1 coordinates.
auto PressedFor(const PressedLayer& layer, uint32_t mask, LayerSize released) -> PressedUniforms
{
    const auto w = static_cast<float>(released.width);
    const auto h = static_cast<float>(released.height);
    PressedUniforms u;
    u.rect = {static_cast<float>(layer.left) / w, static_cast<float>(layer.top) / h,
              static_cast<float>(layer.width) / w, static_cast<float>(layer.height) / h};
    for (int i = 0; i < layer.count; ++i)
    {
        if (((mask >> i) & 1U) != 0U)
        {
            const Box& b = layer.boxes[static_cast<size_t>(i)];
            const auto offset = static_cast<size_t>(u.count) * 4;
            u.boxes[offset] = b.left / w;
            u.boxes[offset + 1] = b.top / h;
            u.boxes[offset + 2] = b.right / w;
            u.boxes[offset + 3] = b.bottom / h;
            ++u.count;
        }
    }
    return u;
}

auto PremultipliedColour(uint32_t argb) -> std::array<float, 4>
{
    constexpr int kAlphaShift = 24;
    constexpr int kRedShift = 16;
    constexpr int kGreenShift = 8;
    constexpr uint32_t kChannelMask = 0xFF;
    constexpr float kChannelMax = 255.0F;
    const float a = static_cast<float>((argb >> kAlphaShift) & kChannelMask) / kChannelMax;
    const auto channel = [&](int shift) {
        return static_cast<float>((argb >> shift) & kChannelMask) / kChannelMax * a;
    };
    return {channel(kRedShift), channel(kGreenShift), channel(0), a};
}

void Upload(std::optional<LayerTexture>& texture, const Kept& kept)
{
    if (!kept.size)
    {
        return;
    }
    const LayerSize size = *kept.size;
    glActiveTexture(GL_TEXTURE0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (texture && texture->size == size)
    {
        glBindTexture(GL_TEXTURE_2D, texture->name);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size.width, size.height, GL_RGBA, GL_UNSIGNED_BYTE, kept.pixels.data());
        return;
    }
    if (!texture)
    {
        GLuint name = 0;
        glGenTextures(1, &name);
        texture = LayerTexture{.name = name, .size = size};
    }
    else
    {
        texture->size = size;
    }
    glBindTexture(GL_TEXTURE_2D, texture->name);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.width, size.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, kept.pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void Keep(Kept& kept, const void* rgba, int width, int height)
{
    Check(rgba != nullptr && width > 0 && height > 0, "layer pixels missing or empty");
    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    kept.size = LayerSize{.width = width, .height = height};
    kept.pixels.resize(bytes); // grows to the largest layer once, then reuses its storage
    std::memcpy(kept.pixels.data(), rgba, bytes);
}

auto PipelineFor(GLuint program) -> Pipeline
{
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "uLayer"), 0);
    glUniform1i(glGetUniformLocation(program, "uPressed"), 1);

    constexpr std::array<float, 8> kQuad = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 1.0F, 1.0F};
    GLuint vao = 0;
    GLuint vbo = 0;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    return {.program = program,
            .vao = vao,
            .vbo = vbo,
            .locRect = glGetUniformLocation(program, "uRect"),
            .locPressedRect = glGetUniformLocation(program, "uPressedRect"),
            .locPressedCount = glGetUniformLocation(program, "uPressedCount"),
            .locPressedBoxes = glGetUniformLocation(program, "uPressedBoxes"),
            .locDisc = glGetUniformLocation(program, "uDisc"),
            .locColour = glGetUniformLocation(program, "uColour"),
            .locEdge = glGetUniformLocation(program, "uEdge"),
            .released = std::nullopt,
            .pressed = std::nullopt};
}

auto HeldNow() -> Held
{
    const std::lock_guard<std::mutex> lock(gHeldMu);
    return gHeld;
}
} // namespace

void PortRendering::Overlay::InitGl()
{
    GTA2_ASSERT(!gGl, "controls layer given a GL context twice");
    const std::string frag = GlProgram::WithDefines(kFragSrc, {{.name = "MAX_BUTTONS", .value = kMaxControlButtons}});
    gGl = GlProgram::Link(kVertSrc, frag.c_str()).transform(PipelineFor);
    if (!gGl)
    {
        return;
    }
    // A new context has none of the old objects: the kept layers go up again.
    Upload(gGl->released, gReleased);
    if (gPressed)
    {
        Upload(gGl->pressed, gPressedPixels);
    }
}

void PortRendering::Overlay::LoseGl()
{
    gGl.reset();
}

void PortRendering::Overlay::Draw(SurfaceSize surface)
{
    const int surfaceW = surface.W();
    const int surfaceH = surface.H();
    if (!gGl)
    {
        return;
    }
    const Pipeline& pipeline = *gGl;
    const Held held = HeldNow();
    if (!pipeline.released && !held.knob)
    {
        return;
    }
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(pipeline.program);
    glBindVertexArray(pipeline.vao);
    glUniform1i(pipeline.locDisc, 0);
    if (pipeline.released)
    {
        const LayerSize size = pipeline.released->size;
        const PressedUniforms pressed =
            gPressed && pipeline.pressed ? PressedFor(*gPressed, held.pressedMask, size) : PressedUniforms{};
        if (pipeline.pressed)
        {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, pipeline.pressed->name);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, pipeline.released->name);
        glUniform4fv(pipeline.locPressedRect, 1, pressed.rect.data());
        glUniform1i(pipeline.locPressedCount, pressed.count);
        if (pressed.count > 0)
        {
            glUniform4fv(pipeline.locPressedBoxes, pressed.count, pressed.boxes.data());
        }
        const auto r =
            ClipRect(0.0F, 0.0F, static_cast<float>(size.width), static_cast<float>(size.height), surfaceW, surfaceH);
        glUniform4f(pipeline.locRect, r[0], r[1], r[2], r[3]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    if (held.knob)
    {
        const Knob& k = *held.knob;
        const auto r = ClipRect(k.cx - k.r, k.cy - k.r, 2.0F * k.r, 2.0F * k.r, surfaceW, surfaceH);
        const auto colour = PremultipliedColour(k.argb);
        glUniform1i(pipeline.locDisc, 1);
        glUniform4fv(pipeline.locColour, 1, colour.data());
        glUniform1f(pipeline.locEdge, 1.0F / k.r);
        glUniform4f(pipeline.locRect, r[0], r[1], r[2], r[3]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

namespace ControlsLayer
{
void SetReleased(const void* rgba, int width, int height)
{
    Keep(gReleased, rgba, width, height);
    if (gGl)
    {
        Upload(gGl->released, gReleased);
    }
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the JNI call's own argument list
void SetPressedLayer(const void* rgba, int left, int top, int width, int height, const float* boxes, int count,
                     uint32_t pressedMask)
{
    Check(count > 0 && count <= kMaxControlButtons, "button count outside 1..kMaxControlButtons");
    Check(boxes != nullptr, "button boxes missing");
    Check(gReleased.size && left >= 0 && top >= 0 && left + width <= gReleased.size->width &&
              top + height <= gReleased.size->height,
          "pressed layer outside the released layer");
    PressedLayer layer{.left = left, .top = top, .width = width, .height = height, .boxes = {}, .count = count};
    constexpr size_t kBoxFloats = 4;
    const auto boxCount = static_cast<size_t>(count);
    const std::span<const float> all(boxes, boxCount * kBoxFloats);
    for (size_t i = 0; i < boxCount; ++i)
    {
        const std::span<const float> box = all.subspan(i * kBoxFloats, kBoxFloats);
        layer.boxes[i] = {.left = box[0], .top = box[1], .right = box[2], .bottom = box[3]};
    }
    gPressed = layer;
    Keep(gPressedPixels, rgba, width, height);
    if (gGl)
    {
        Upload(gGl->pressed, gPressedPixels);
    }
    SetPressed(pressedMask);
}

void ClearPressedLayer()
{
    gPressed.reset();
    SetPressed(0);
}

void SetPressed(uint32_t mask)
{
    Check(std::bit_width(mask) <= kMaxControlButtons, "pressed mask wider than kMaxControlButtons");
    const std::lock_guard<std::mutex> lock(gHeldMu);
    gHeld.pressedMask = mask;
}

void SetKnob(float cx, float cy, float r, uint32_t argb)
{
    Check(r > 0.0F, "knob radius not positive");
    const std::lock_guard<std::mutex> lock(gHeldMu);
    gHeld.knob = Knob{.cx = cx, .cy = cy, .r = r, .argb = argb};
}

void HideKnob()
{
    const std::lock_guard<std::mutex> lock(gHeldMu);
    gHeld.knob.reset();
}
} // namespace ControlsLayer
