// GPU frame timer (see gpu_timer.h).
#include "rendering/gpu_timer.h"

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <array>
#include <cstring>

namespace
{
constexpr GLenum kTimeElapsed = 0x88BF; // GL_TIME_ELAPSED_EXT
constexpr GLenum kGpuDisjoint = 0x8FBB; // GL_GPU_DISJOINT_EXT
using GetQueryObjectU64 = void (*)(GLuint, GLenum, GLuint64*);

GetQueryObjectU64 gGetQueryU64 = nullptr; // null: no timer in this context
std::array<GLuint, 4> gQueries{};
unsigned gFrame = 0;
std::optional<double> gLastMs;
} // namespace

namespace GpuTimer
{
void InitGl()
{
    const auto* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    gGetQueryU64 = ext && strstr(ext, "GL_EXT_disjoint_timer_query")
                       ? reinterpret_cast<GetQueryObjectU64>(eglGetProcAddress("glGetQueryObjectui64vEXT"))
                       : nullptr;
    gFrame = 0;
    gLastMs.reset();
    if (gGetQueryU64)
    {
        glGenQueries(static_cast<GLsizei>(gQueries.size()), gQueries.data());
    }
}

void Begin()
{
    if (!gGetQueryU64)
    {
        return;
    }
    const GLuint q = gQueries[gFrame % gQueries.size()];
    if (gFrame >= gQueries.size())
    {
        GLuint available = 0;
        glGetQueryObjectuiv(q, GL_QUERY_RESULT_AVAILABLE, &available);
        GLint disjoint = 0;
        glGetIntegerv(kGpuDisjoint, &disjoint);
        if (available && !disjoint)
        {
            GLuint64 ns = 0;
            gGetQueryU64(q, GL_QUERY_RESULT, &ns);
            gLastMs = static_cast<double>(ns) / 1e6;
        }
    }
    glBeginQuery(kTimeElapsed, q);
}

void End()
{
    if (gGetQueryU64)
    {
        glEndQuery(kTimeElapsed);
        ++gFrame;
    }
}

std::optional<double> LastMs()
{
    return gLastMs;
}
} // namespace GpuTimer
