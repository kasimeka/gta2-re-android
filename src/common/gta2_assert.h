#pragma once
// Assertions that stay on in every build, in port code and in patched upstream code alike (port/win32/prefix.h forces
// this header into every translation unit). A failed one logs file:line, the condition and a printf-style message
// to the Android log (tag GTA2_ASSERT), then aborts:
//
//     GTA2_ASSERT(count < kMaxThings, "thing %d past kMaxThings", count);
//
// Keep them cheap on per-vertex, per-sample and per-pixel paths: one comparison, or the batch's count asserted once.
#ifdef __cplusplus
extern "C" {
#endif
__attribute__((noreturn, cold, format(printf, 4, 5))) void gta2_assert_failed(const char* file, int line,
                                                                              const char* condition, const char* format,
                                                                              ...);
#ifdef __cplusplus
}
#endif

// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg): a template would lose -Wformat
#define GTA2_ASSERT(condition, ...)                                                                                    \
    (__builtin_expect(!!(condition), 1) ? (void)0                                                                      \
                                        : gta2_assert_failed(__FILE_NAME__, __LINE__, #condition, __VA_ARGS__))
// NOLINTEND(cppcoreguidelines-pro-type-vararg)
