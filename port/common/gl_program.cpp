// Shader programs (see gl_program.h).
#include "common/gl_program.h"

#include <GLES3/gl3.h>
#include <android/log.h>

#include <array>
#include <cstddef>
#include <string_view>
#include <optional>
#include <initializer_list>
#include <string>

// NOLINTBEGIN(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg): a template would lose -Wformat
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_GL", __VA_ARGS__)
// NOLINTEND(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg)

namespace
{
// Longer compile and link logs are cut.
constexpr size_t kInfoLogBytes = 512;
constexpr std::string_view kVersionLine = "#version 300 es\n";

auto Compile(GLenum type, const char* src) -> std::optional<GLuint>
{
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != 0)
    {
        return shader;
    }
    std::array<char, kInfoLogBytes> log{};
    glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
    LOGE("Shader compile failed: %s", log.data());
    glDeleteShader(shader);
    return std::nullopt;
}

void Drop(std::optional<GLuint> shader)
{
    if (shader)
    {
        glDeleteShader(*shader);
    }
}
} // namespace

namespace GlProgram
{
auto WithDefines(std::string_view src, std::initializer_list<Define> defines) -> std::string
{
    GTA2_ASSERT(src.starts_with(kVersionLine), "shader source must start with the #version line");
    std::string out(kVersionLine);
    for (const Define& define : defines)
    {
        out += "#define ";
        out += define.name;
        out += ' ';
        out += std::to_string(define.value);
        out += '\n';
    }
    out += src.substr(kVersionLine.size());
    return out;
}

auto Link(const char* vert, const char* frag) -> std::optional<GLuint>
{
    const std::optional<GLuint> vertexShader = Compile(GL_VERTEX_SHADER, vert);
    const std::optional<GLuint> fragmentShader = Compile(GL_FRAGMENT_SHADER, frag);
    if (!vertexShader || !fragmentShader)
    {
        Drop(vertexShader);
        Drop(fragmentShader);
        return std::nullopt;
    }
    const GLuint program = glCreateProgram();
    glAttachShader(program, *vertexShader);
    glAttachShader(program, *fragmentShader);
    glLinkProgram(program);
    Drop(vertexShader);
    Drop(fragmentShader);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != 0)
    {
        return program;
    }
    std::array<char, kInfoLogBytes> log{};
    glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
    LOGE("Program link failed: %s", log.data());
    glDeleteProgram(program);
    return std::nullopt;
}
} // namespace GlProgram
