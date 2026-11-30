// Shader programs (see gl_program.h).
#include "common/gl_program.h"

#include <GLES3/gl3.h>
#include <android/log.h>

#include <array>
#include <string_view>
#include <optional>
#include <initializer_list>
#include <string>

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_GL", __VA_ARGS__)

namespace
{
constexpr std::string_view kVersionLine = "#version 300 es\n";

auto Compile(GLenum type, const char* src) -> std::optional<GLuint>
{
    const GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (ok != 0)
    {
        return s;
    }
    std::array<char, 512> log{};
    glGetShaderInfoLog(s, static_cast<GLsizei>(log.size()), nullptr, log.data());
    LOGE("Shader compile failed: %s", log.data());
    glDeleteShader(s);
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
    if (!src.starts_with(kVersionLine))
    {
        __android_log_assert("version", "GTA2_GL", "shader source must start with %s", kVersionLine.data());
    }
    std::string out(kVersionLine);
    for (const Define& d : defines)
    {
        out += "#define ";
        out += d.name;
        out += ' ';
        out += std::to_string(d.value);
        out += '\n';
    }
    out += src.substr(kVersionLine.size());
    return out;
}

auto Link(const char* vert, const char* frag) -> std::optional<GLuint>
{
    const std::optional<GLuint> vs = Compile(GL_VERTEX_SHADER, vert);
    const std::optional<GLuint> fs = Compile(GL_FRAGMENT_SHADER, frag);
    if (!vs || !fs)
    {
        Drop(vs);
        Drop(fs);
        return std::nullopt;
    }
    const GLuint program = glCreateProgram();
    glAttachShader(program, *vs);
    glAttachShader(program, *fs);
    glLinkProgram(program);
    Drop(vs);
    Drop(fs);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok != 0)
    {
        return program;
    }
    std::array<char, 512> log{};
    glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
    LOGE("Program link failed: %s", log.data());
    glDeleteProgram(program);
    return std::nullopt;
}
} // namespace GlProgram
