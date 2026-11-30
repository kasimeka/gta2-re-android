// GPU frame timer (see gpu_timer.h).
#include "rendering/gpu_timer.h"

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <array>
#include <cstring>
#include <optional>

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
    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): GL returns strings as GLubyte* and entry points untyped
    const auto* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    gGetQueryU64 = (ext != nullptr) && (strstr(ext, "GL_EXT_disjoint_timer_query") != nullptr)
                       ? reinterpret_cast<GetQueryObjectU64>(eglGetProcAddress("glGetQueryObjectui64vEXT"))
                       : nullptr;
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
    gFrame = 0;
    gLastMs.reset();
    if (gGetQueryU64 != nullptr)
    {
        glGenQueries(static_cast<GLsizei>(gQueries.size()), gQueries.data());
    }
}

void Begin()
{
    if (gGetQueryU64 == nullptr)
    {
        return;
    }
    const GLuint query = gQueries[gFrame % gQueries.size()];
    if (gFrame >= gQueries.size())
    {
        GLuint available = 0;
        glGetQueryObjectuiv(query, GL_QUERY_RESULT_AVAILABLE, &available);
        GLint disjoint = 0;
        glGetIntegerv(kGpuDisjoint, &disjoint);
        if ((available != 0U) && (disjoint == 0))
        {
            GLuint64 elapsedNs = 0;
            gGetQueryU64(query, GL_QUERY_RESULT, &elapsedNs);
            constexpr double kNsPerMs = 1e6;
            gLastMs = static_cast<double>(elapsedNs) / kNsPerMs;
        }
    }
    glBeginQuery(kTimeElapsed, query);
}

void End()
{
    if (gGetQueryU64 != nullptr)
    {
        glEndQuery(kTimeElapsed);
        ++gFrame;
    }
}

auto LastMs() -> std::optional<double>
{
    return gLastMs;
}
} // namespace GpuTimer
