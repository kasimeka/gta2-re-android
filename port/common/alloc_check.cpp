// Allocation counting for the allocation-check variant (see alloc_check.h). The linker routes every malloc-family
// call in the library through the __wrap_ functions here (-Wl,--wrap, CMakeLists.txt), and every replacement
// operator new and delete allocates through those, so each allocation is counted once.
#include "common/alloc_check.h"
#include "common/gta2_assert.h"

#include <pthread.h>

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>

namespace
{
// Per-thread counts live in pthread keys, not thread_local: below API 29 thread_local is emulated with malloc,
// which would re-enter the wrappers. Bionic keeps key values in the thread's own fixed table, so getting and
// setting one never allocates.
struct Keys
{
    pthread_key_t allocations;
    pthread_key_t frees;
};
pthread_once_t gKeysOnce = PTHREAD_ONCE_INIT;
Keys gKeys;

void CreateKeys()
{
    GTA2_ASSERT(pthread_key_create(&gKeys.allocations, nullptr) == 0, "no pthread key for allocation counts");
    GTA2_ASSERT(pthread_key_create(&gKeys.frees, nullptr) == 0, "no pthread key for free counts");
}

const Keys& GetKeys()
{
    pthread_once(&gKeysOnce, CreateKeys);
    return gKeys;
}

// A key's value is the count itself, held in the pointer: a thread starts at null, which is 0.
static_assert(sizeof(uintptr_t) == sizeof(uint64_t), "a count must fit a key's pointer");
uint64_t Read(pthread_key_t key)
{
    return reinterpret_cast<uintptr_t>(pthread_getspecific(key));
}

void Bump(pthread_key_t key)
{
    pthread_setspecific(key, reinterpret_cast<void*>(static_cast<uintptr_t>(Read(key) + 1)));
}

void CountAllocation()
{
    Bump(GetKeys().allocations);
}

void CountFree(const void* p)
{
    if (p != nullptr)
    {
        Bump(GetKeys().frees);
    }
}
} // namespace

namespace AllocCheck
{
Counts ThisThread()
{
    const Keys& keys = GetKeys();
    return {Read(keys.allocations), Read(keys.frees)};
}

void AssertNoneSince(Counts before, const char* where)
{
    const Counts used = Since(before, ThisThread());
    GTA2_ASSERT(IsNone(used), "GTA2_ALLOC %s: allocations=%" PRIu64 " frees=%" PRIu64, where, used.allocations,
                used.frees);
}
} // namespace AllocCheck

extern "C" {
void* __real_malloc(size_t size);
void* __real_calloc(size_t count, size_t size);
void* __real_realloc(void* p, size_t size);
void __real_free(void* p);
int __real_posix_memalign(void** out, size_t alignment, size_t size);
void* __real_aligned_alloc(size_t alignment, size_t size);
void* __real_memalign(size_t alignment, size_t size);

void* __wrap_malloc(size_t size)
{
    CountAllocation();
    return __real_malloc(size);
}

void* __wrap_calloc(size_t count, size_t size)
{
    CountAllocation();
    return __real_calloc(count, size);
}

void* __wrap_realloc(void* p, size_t size)
{
    CountAllocation();
    return __real_realloc(p, size);
}

void __wrap_free(void* p)
{
    CountFree(p);
    __real_free(p);
}

int __wrap_posix_memalign(void** out, size_t alignment, size_t size)
{
    CountAllocation();
    return __real_posix_memalign(out, alignment, size);
}

void* __wrap_aligned_alloc(size_t alignment, size_t size)
{
    CountAllocation();
    return __real_aligned_alloc(alignment, size);
}

void* __wrap_memalign(size_t alignment, size_t size)
{
    CountAllocation();
    return __real_memalign(alignment, size);
}
}

namespace
{
// Aligned operator new is only called for alignments above the default (16), so posix_memalign's minimum of a
// pointer's size always holds. Null when out of memory.
void* TryAllocateAligned(size_t size, std::align_val_t alignment)
{
    void* p = nullptr;
    return posix_memalign(&p, static_cast<size_t>(alignment), size == 0 ? 1 : size) == 0 ? p : nullptr;
}

void* AllocateAligned(size_t size, std::align_val_t alignment)
{
    void* p = TryAllocateAligned(size, alignment);
    GTA2_ASSERT(p != nullptr, "out of memory allocating %zu bytes aligned to %zu", size,
                static_cast<size_t>(alignment));
    return p;
}
} // namespace

// The replaceable forms upstream's crt_stubs.cpp leaves out (it defines plain new, new[], delete and delete[] through
// malloc and free). The C++ runtime and Swappy are linked statically into this library, so their allocations
// resolve to these and upstream's at link time and are counted too; nothing outside the library needs them exported.
void* operator new(size_t size, const std::nothrow_t&) noexcept
{
    return std::malloc(size == 0 ? 1 : size);
}
void* operator new[](size_t size, const std::nothrow_t&) noexcept
{
    return std::malloc(size == 0 ? 1 : size);
}
void* operator new(size_t size, std::align_val_t alignment)
{
    return AllocateAligned(size, alignment);
}
void* operator new[](size_t size, std::align_val_t alignment)
{
    return AllocateAligned(size, alignment);
}
void* operator new(size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    return TryAllocateAligned(size, alignment);
}
void* operator new[](size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    return TryAllocateAligned(size, alignment);
}

void operator delete(void* p, size_t) noexcept
{
    std::free(p);
}
void operator delete[](void* p, size_t) noexcept
{
    std::free(p);
}
void operator delete(void* p, const std::nothrow_t&) noexcept
{
    std::free(p);
}
void operator delete[](void* p, const std::nothrow_t&) noexcept
{
    std::free(p);
}
void operator delete(void* p, std::align_val_t) noexcept
{
    std::free(p);
}
void operator delete[](void* p, std::align_val_t) noexcept
{
    std::free(p);
}
void operator delete(void* p, size_t, std::align_val_t) noexcept
{
    std::free(p);
}
void operator delete[](void* p, size_t, std::align_val_t) noexcept
{
    std::free(p);
}
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept
{
    std::free(p);
}
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept
{
    std::free(p);
}
