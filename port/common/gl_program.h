// Shader programs for the renderer's parts: GLSL ES 3.0 compiled and linked, errors logged.
#pragma once
#include <GLES3/gl3.h>

#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

namespace GlProgram
{
struct Define
{
    std::string_view name;
    int value{};
};

// src starts with "#version 300 es\n"; the defines go right after it (GLSL wants #version first), so array sizes in
// a shader follow the C++ constants that bound them.
std::string WithDefines(std::string_view src, std::initializer_list<Define> defines);

// Nothing when a shader fails to compile or the program to link; the driver's message is logged.
std::optional<GLuint> Link(const char* vert, const char* frag);
} // namespace GlProgram
