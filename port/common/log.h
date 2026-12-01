#pragma once
// Logging and the assert backend, platform-neutral; the Android build's backend is port/android/common/log.cpp.
// Lines go out formatted into a fixed buffer, so logging never allocates (the audio callback and the alloc check rely
// on it).

namespace PortLog
{
enum class Level
{
    Debug,
    Info,
    Warn,
    Error,
};

void Write(Level level, const char* tag, const char* text);
[[gnu::format(printf, 3, 4)]] void Print(Level level, const char* tag, const char* format, ...);
// Logs the message and aborts the process.
[[noreturn, gnu::format(printf, 2, 3)]] void Fatal(const char* tag, const char* format, ...);
} // namespace PortLog
