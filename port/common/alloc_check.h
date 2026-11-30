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

#if GTA2_ALLOC_CHECK
// The calling thread's allocator calls since it started.
Counts ThisThread();
// Asserts the calling thread made no allocator call since `before` (from ThisThread); `where` names the code.
void AssertNoneSince(Counts before, const char* where);
// While forbidden, any allocation by the calling thread aborts at the allocation itself.
void Forbid(bool forbidden);
#else
inline Counts ThisThread()
{
    return {};
}
inline void AssertNoneSince(Counts, const char*)
{
}
// cppcheck-suppress unusedFunction ; its callers are compiled only in the allocation-check variant
inline void Forbid(bool)
{
}
#endif
} // namespace AllocCheck
