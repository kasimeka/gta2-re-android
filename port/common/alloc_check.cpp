// Allocation counting for the allocation-check variant (see alloc_check.h). The linker routes every malloc-family
// call in the library through the __wrap_ functions here (-Wl,--wrap, CMakeLists.txt), and every replacement
// operator new and delete allocates through those, so each allocation is counted once.
#include "common/alloc_check.h"
#include "common/gta2_assert.h"

#include <pthread.h>

#include <bit>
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
    pthread_key_t forbidden;
};
pthread_once_t gKeysOnce = PTHREAD_ONCE_INIT;
Keys gKeys;

void CreateKeys()
{
    GTA2_ASSERT(pthread_key_create(&gKeys.allocations, nullptr) == 0, "no pthread key for allocation counts");
    GTA2_ASSERT(pthread_key_create(&gKeys.frees, nullptr) == 0, "no pthread key for free counts");
    GTA2_ASSERT(pthread_key_create(&gKeys.forbidden, nullptr) == 0, "no pthread key for the forbidden flag");
}

auto GetKeys() -> const Keys&
{
    pthread_once(&gKeysOnce, CreateKeys);
    return gKeys;
}

// A key's value is the count itself, held in the pointer: a thread starts at null, which is 0.
static_assert(sizeof(uintptr_t) == sizeof(uint64_t), "a count must fit a key's pointer");
auto Read(pthread_key_t key) -> uint64_t
{
    return std::bit_cast<uintptr_t>(pthread_getspecific(key));
}

void Bump(pthread_key_t key)
{
    pthread_setspecific(key, std::bit_cast<void*>(static_cast<uintptr_t>(Read(key) + 1)));
}

// Aborting inside the allocator puts the allocating caller in the crash's backtrace.
void CountAllocation()
{
    const Keys& keys = GetKeys();
    GTA2_ASSERT(Read(keys.forbidden) == 0, "GTA2_ALLOC allocation inside a section that must not allocate");
    Bump(keys.allocations);
}

void CountFree(const void* block)
{
    if (block != nullptr)
    {
        Bump(GetKeys().frees);
    }
}
} // namespace

namespace AllocCheck
{
auto ThisThread() -> Counts
{
    const Keys& keys = GetKeys();
    return {.allocations = Read(keys.allocations), .frees = Read(keys.frees)};
}

void Forbid(bool forbidden)
{
    pthread_setspecific(GetKeys().forbidden, std::bit_cast<void*>(static_cast<uintptr_t>(forbidden ? 1 : 0)));
}

void AssertNoneSince(Counts before, const char* where)
{
    const Counts used = Since(before, ThisThread());
    GTA2_ASSERT(IsNone(used), "GTA2_ALLOC %s: allocations=%" PRIu64 " frees=%" PRIu64, where, used.allocations,
                used.frees);
}
} // namespace AllocCheck

// NOLINTBEGIN(bugprone-reserved-identifier): the linker's --wrap names these __real_ and __wrap_
extern "C" {
auto __real_malloc(size_t size) -> void*;
auto __real_calloc(size_t count, size_t size) -> void*;
auto __real_realloc(void* block, size_t size) -> void*;
void __real_free(void* block);
auto __real_posix_memalign(void** out, size_t alignment, size_t size) -> int;
auto __real_aligned_alloc(size_t alignment, size_t size) -> void*;
auto __real_memalign(size_t alignment, size_t size) -> void*;

auto __wrap_malloc(size_t size) -> void*
{
    CountAllocation();
    return __real_malloc(size);
}

auto __wrap_calloc(size_t count, size_t size) -> void*
{
    CountAllocation();
    return __real_calloc(count, size);
}

auto __wrap_realloc(void* block, size_t size) -> void*
{
    CountAllocation();
    return __real_realloc(block, size);
}

void __wrap_free(void* block)
{
    CountFree(block);
    __real_free(block);
}

auto __wrap_posix_memalign(void** out, size_t alignment, size_t size) -> int
{
    CountAllocation();
    return __real_posix_memalign(out, alignment, size);
}

auto __wrap_aligned_alloc(size_t alignment, size_t size) -> void*
{
    CountAllocation();
    return __real_aligned_alloc(alignment, size);
}

auto __wrap_memalign(size_t alignment, size_t size) -> void*
{
    CountAllocation();
    return __real_memalign(alignment, size);
}
}
// NOLINTEND(bugprone-reserved-identifier)

namespace
{
// Aligned operator new is only called for alignments above the default (16), so posix_memalign's minimum of a
// pointer's size always holds. Null when out of memory.
auto TryAllocateAligned(size_t size, std::align_val_t alignment) -> void*
{
    void* block = nullptr;
    return posix_memalign(&block, static_cast<size_t>(alignment), size == 0 ? 1 : size) == 0 ? block : nullptr;
}

auto AllocateAligned(size_t size, std::align_val_t alignment) -> void*
{
    void* block = TryAllocateAligned(size, alignment);
    GTA2_ASSERT(block != nullptr, "out of memory allocating %zu bytes aligned to %zu", size,
                static_cast<size_t>(alignment));
    return block;
}
} // namespace

// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): the replaceable operators are the
// allocator itself, defined through malloc and free
// The replaceable forms upstream's crt_stubs.cpp leaves out (it defines plain new, new[], delete and delete[] through
// malloc and free). The C++ runtime and Swappy are linked statically into this library, so their allocations
// resolve to these and upstream's at link time and are counted too; nothing outside the library needs them exported.
auto operator new(size_t size, const std::nothrow_t& /*unused*/) noexcept -> void*
{
    return std::malloc(size == 0 ? 1 : size);
}
auto operator new[](size_t size, const std::nothrow_t& /*unused*/) noexcept -> void*
{
    return std::malloc(size == 0 ? 1 : size);
}
auto operator new(size_t size, std::align_val_t alignment) -> void*
{
    return AllocateAligned(size, alignment);
}
auto operator new[](size_t size, std::align_val_t alignment) -> void*
{
    return AllocateAligned(size, alignment);
}
auto operator new(size_t size, std::align_val_t alignment, const std::nothrow_t& /*unused*/) noexcept -> void*
{
    return TryAllocateAligned(size, alignment);
}
auto operator new[](size_t size, std::align_val_t alignment, const std::nothrow_t& /*unused*/) noexcept -> void*
{
    return TryAllocateAligned(size, alignment);
}

void operator delete(void* block, size_t /*unused*/) noexcept
{
    std::free(block);
}
void operator delete[](void* block, size_t /*unused*/) noexcept
{
    std::free(block);
}
void operator delete(void* block, const std::nothrow_t& /*unused*/) noexcept
{
    std::free(block);
}
void operator delete[](void* block, const std::nothrow_t& /*unused*/) noexcept
{
    std::free(block);
}
void operator delete(void* block, std::align_val_t /*unused*/) noexcept
{
    std::free(block);
}
void operator delete[](void* block, std::align_val_t /*unused*/) noexcept
{
    std::free(block);
}
void operator delete(void* block, size_t /*unused*/, std::align_val_t /*unused*/) noexcept
{
    std::free(block);
}
void operator delete[](void* block, size_t /*unused*/, std::align_val_t /*unused*/) noexcept
{
    std::free(block);
}
void operator delete(void* block, std::align_val_t /*unused*/, const std::nothrow_t& /*unused*/) noexcept
{
    std::free(block);
}
void operator delete[](void* block, std::align_val_t /*unused*/, const std::nothrow_t& /*unused*/) noexcept
{
    std::free(block);
}
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
