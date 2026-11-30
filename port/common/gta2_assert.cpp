// Always-on assertions (see gta2_assert.h).
#include "common/gta2_assert.h"

#include <android/log.h>

#include <array>
#include <cstdarg>
#include <cstdio>

namespace
{
// A failure message longer than this is cut; the condition and file:line are logged in full beside it.
constexpr size_t kMaxAssertMessage = 512;
} // namespace

// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,bugprone-easily-swappable-parameters): the printf-style C entry point
extern "C" void gta2_assert_failed(const char* file, int line, const char* condition, const char* format, ...)
{
    std::array<char, kMaxAssertMessage> message{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(message.data(), message.size(), format, args);
    va_end(args);
    __android_log_assert(condition, "GTA2_ASSERT", "%s:%d: %s [%s]", file, line, message.data(), condition);
}
// NOLINTEND(cppcoreguidelines-pro-type-vararg,bugprone-easily-swappable-parameters)
