// PortLog (common/log.h) on the Android log.
#include "common/log.h"

#include <android/log.h>

#include <array>
#include <cstdarg>
#include <cstdio>
#include <utility>

namespace
{
constexpr auto PriorityOf(PortLog::Level level) -> int
{
    switch (level)
    {
    case PortLog::Level::Debug:
        return ANDROID_LOG_DEBUG;
    case PortLog::Level::Info:
        return ANDROID_LOG_INFO;
    case PortLog::Level::Warn:
        return ANDROID_LOG_WARN;
    case PortLog::Level::Error:
        return ANDROID_LOG_ERROR;
    }
    std::unreachable();
}

// The Android log's own limit for one line.
constexpr size_t kLineBytes = 1024;
} // namespace

// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,bugprone-easily-swappable-parameters): the printf-style entry points
namespace PortLog
{
void Write(Level level, const char* tag, const char* text)
{
    __android_log_write(PriorityOf(level), tag, text);
}

void Print(Level level, const char* tag, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    __android_log_vprint(PriorityOf(level), tag, format, args);
    va_end(args);
}

void Fatal(const char* tag, const char* format, ...)
{
    std::array<char, kLineBytes> line{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(line.data(), line.size(), format, args);
    va_end(args);
    __android_log_assert(nullptr, tag, "%s", line.data());
}
} // namespace PortLog
// NOLINTEND(cppcoreguidelines-pro-type-vararg,bugprone-easily-swappable-parameters)
