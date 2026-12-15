#pragma once
// Heap allocations per thread, counted only in the allocation-check variant (gradle -Pgta2.allocCheck=true, see
// the README). In every other build the functions below are empty inlines and nothing is counted.
//
// To check that some code never touches the allocator:
//
//     const AllocCheck::Counts before = AllocCheck::ThisThread();
//     ... the code ...
//     AllocCheck::AssertNoneSince(before, "audio callback");
#include <cstdint>

namespace AllocCheck
{
// Allocator calls made by one thread. Allocations are malloc, calloc, realloc, the aligned allocations and
// operator new; frees are free and operator delete of a non-null pointer.
struct Counts
{
    uint64_t allocations = 0;
    uint64_t frees = 0;
};

constexpr Counts Since(Counts before, Counts now)
{
    return {now.allocations - before.allocations, now.frees - before.frees};
}

constexpr bool IsNone(Counts c)
{
    return c.allocations == 0 && c.frees == 0;
}

#ifdef GTA2_ALLOC_CHECK
// The calling thread's allocator calls since it started.
Counts ThisThread();
// Asserts the calling thread made no allocator call since `before` (from ThisThread); `where` names the code.
void AssertNoneSince(Counts before, const char* where);
// While watched, each allocation the calling thread makes is logged with its backtrace the first time its call
// stack is seen (GTA2_ALLOC site lines, symbolized by scripts/alloc_sites.py), and the thread carries on. Only one
// thread watches at a time.
void Watch(bool watched);
// While one lives, its thread's allocator calls go uncounted (nestable): code a checked refresh calls into that
// allocates by design, the reg2-multiplayer slice's netcode. Declared [[maybe_unused]]: in other builds it is empty.
class Exempt
{
  public:
    Exempt();
    ~Exempt();
    Exempt(const Exempt&) = delete;
    auto operator=(const Exempt&) -> Exempt& = delete;
    Exempt(Exempt&&) = delete;
    auto operator=(Exempt&&) -> Exempt& = delete;
};
#else
class Exempt
{
};
inline Counts ThisThread()
{
    return {};
}
inline void AssertNoneSince(Counts, const char*)
{
}
// cppcheck-suppress unusedFunction ; its callers are compiled only in the allocation-check variant
inline void Watch(bool)
{
}
#endif
} // namespace AllocCheck
