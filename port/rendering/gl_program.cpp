// Shader programs (see gl_program.h).
#include "rendering/gl_program.h"

#include <android/log.h>

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_GL", __VA_ARGS__)

namespace
{
constexpr std::string_view kVersionLine = "#version 300 es\n";

GLuint Compile(GLenum type, const char* src)
{
    const GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        LOGE("Shader compile failed: %s", log);
    }
    return s;
}
} // namespace

namespace GlProgram
{
std::string WithDefines(std::string_view src, std::initializer_list<Define> defines)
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

GLuint Link(const char* vert, const char* frag)
{
    const GLuint vs = Compile(GL_VERTEX_SHADER, vert);
    const GLuint fs = Compile(GL_FRAGMENT_SHADER, frag);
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
} // namespace GlProgram
