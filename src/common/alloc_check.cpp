// Allocation counting for the allocation-check variant (see alloc_check.h). The linker routes every malloc-family
// call in the library through the __wrap_ functions here (-Wl,--wrap, CMakeLists.txt), and every replacement
// operator new and delete allocates through those, so each allocation is counted once.
#include "common/alloc_check.h"
#include "common/log.h"
#include "common/gta2_assert.h"

#include <dlfcn.h>
#include <pthread.h>
#include <unwind.h>

#include <array>
#include <bit>
#include <cinttypes>
#include <cstddef>
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <new>
#include <span>
#include <string_view>
#include <system_error>

namespace
{
// Per-thread counts live in pthread keys, not thread_local: below API 29 thread_local is emulated with malloc,
// which would re-enter the wrappers. Bionic keeps key values in the thread's own fixed table, so getting and
// setting one never allocates.
struct Keys
{
    pthread_key_t allocations;
    pthread_key_t frees;
    pthread_key_t watched;
    // Set while a site is being reported, so the report's own allocations (if any) are not reported again.
    pthread_key_t reporting;
    // How many AllocCheck::Exempt scopes the thread is in: none counted while above 0.
    pthread_key_t exempt;
};
pthread_once_t gKeysOnce = PTHREAD_ONCE_INIT;
Keys gKeys;

void CreateKeys()
{
    GTA2_ASSERT(pthread_key_create(&gKeys.allocations, nullptr) == 0, "no pthread key for allocation counts");
    GTA2_ASSERT(pthread_key_create(&gKeys.frees, nullptr) == 0, "no pthread key for free counts");
    GTA2_ASSERT(pthread_key_create(&gKeys.watched, nullptr) == 0, "no pthread key for the watched flag");
    GTA2_ASSERT(pthread_key_create(&gKeys.reporting, nullptr) == 0, "no pthread key for the reporting flag");
    GTA2_ASSERT(pthread_key_create(&gKeys.exempt, nullptr) == 0, "no pthread key for the exempt depth");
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

void Set(pthread_key_t key, bool value)
{
    pthread_setspecific(key, std::bit_cast<void*>(static_cast<uintptr_t>(value ? 1 : 0)));
}

// Return addresses of one allocation's call stack, innermost first.
constexpr size_t kMaxFrames = 24;
struct Trace
{
    std::array<uintptr_t, kMaxFrames> pcs;
    size_t count;
};

auto CollectFrame(_Unwind_Context* context, void* out) -> _Unwind_Reason_Code
{
    auto* trace = static_cast<Trace*>(out);
    if (trace->count == kMaxFrames)
    {
        return _URC_END_OF_STACK;
    }
    trace->pcs.at(trace->count++) = _Unwind_GetIP(context);
    return _URC_NO_REASON;
}

constexpr auto StackKey(const Trace& trace) -> uint64_t
{
    constexpr uint64_t kFnvOffset = 14695981039346656037ULL;
    constexpr uint64_t kFnvPrime = 1099511628211ULL;
    uint64_t key = kFnvOffset;
    for (size_t i = 0; i < trace.count; ++i)
    {
        key = (key ^ trace.pcs.at(i)) * kFnvPrime;
    }
    return key;
}

// Call stacks already logged. Only the watching thread reads or writes these.
constexpr size_t kMaxSites = 1024;
std::array<uint64_t, kMaxSites> gSites{};
size_t gSiteCount = 0;

// A log line built in place: to_chars and copies only, which never allocate. Text past the end is dropped.
class Line
{
  public:
    void Text(std::string_view text)
    {
        const std::span<char> rest = Rest();
        const size_t n = std::min(text.size(), rest.size());
        std::ranges::copy(text.substr(0, n), rest.begin());
        used_ += n;
    }
    void Number(uint64_t value, int base)
    {
        const std::span<char> rest = Rest();
        const std::to_chars_result made = std::to_chars(rest.data(), std::to_address(rest.end()), value, base);
        used_ = made.ec == std::errc{} ? static_cast<size_t>(made.ptr - line_.data()) : line_.size() - 1;
    }
    auto CString() -> const char*
    {
        line_.at(used_) = '\0';
        return line_.data();
    }

  private:
    // The last byte stays free for the terminating null.
    auto Rest() -> std::span<char>
    {
        return std::span(line_).first(line_.size() - 1).subspan(used_);
    }
    static constexpr size_t kBytes = 1024;
    std::array<char, kBytes> line_{};
    size_t used_ = 0;
};

constexpr int kDecimal = 10;
constexpr int kHex = 16;

// One line per site: its number, the size asked for, then each frame as library+offset (dladdr never allocates).
void ReportSite(size_t size)
{
    Trace trace{.pcs = {}, .count = 0};
    _Unwind_Backtrace(CollectFrame, &trace);
    const uint64_t key = StackKey(trace);
    const auto seen = std::span(gSites).first(gSiteCount);
    if (gSiteCount == kMaxSites || std::ranges::find(seen, key) != seen.end())
    {
        return;
    }
    gSites.at(gSiteCount++) = key;
    Line line;
    line.Text("site ");
    line.Number(gSiteCount, kDecimal);
    line.Text(" size=");
    line.Number(size, kDecimal);
    line.Text(":");
    for (const uintptr_t address : std::span(trace.pcs).first(trace.count))
    {
        Dl_info info{};
        const bool known = dladdr(std::bit_cast<void*>(address), &info) != 0 && info.dli_fname != nullptr;
        const std::string_view path = known ? info.dli_fname : "?";
        line.Text(" ");
        line.Text(path.substr(path.rfind('/') + 1));
        line.Text("+0x");
        line.Number(known ? address - std::bit_cast<uintptr_t>(info.dli_fbase) : address, kHex);
    }
    PortLog::Write(PortLog::Level::Warn, "GTA2_ALLOC", line.CString());
}

void CountAllocation(size_t size)
{
    const Keys& keys = GetKeys();
    if (Read(keys.exempt) != 0)
    {
        return;
    }
    Bump(keys.allocations);
    if (Read(keys.watched) != 0 && Read(keys.reporting) == 0)
    {
        Set(keys.reporting, true);
        ReportSite(size);
        Set(keys.reporting, false);
    }
}

void CountFree(const void* block)
{
    const Keys& keys = GetKeys();
    if (block != nullptr && Read(keys.exempt) == 0)
    {
        Bump(keys.frees);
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

void Watch(bool watched)
{
    Set(GetKeys().watched, watched);
}

Exempt::Exempt()
{
    Bump(GetKeys().exempt);
}

Exempt::~Exempt()
{
    const pthread_key_t key = GetKeys().exempt;
    pthread_setspecific(key, std::bit_cast<void*>(static_cast<uintptr_t>(Read(key) - 1)));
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
    CountAllocation(size);
    return __real_malloc(size);
}

auto __wrap_calloc(size_t count, size_t size) -> void*
{
    CountAllocation(count * size);
    return __real_calloc(count, size);
}

auto __wrap_realloc(void* block, size_t size) -> void*
{
    CountAllocation(size);
    return __real_realloc(block, size);
}

void __wrap_free(void* block)
{
    CountFree(block);
    __real_free(block);
}

auto __wrap_posix_memalign(void** out, size_t alignment, size_t size) -> int
{
    CountAllocation(size);
    return __real_posix_memalign(out, alignment, size);
}

auto __wrap_aligned_alloc(size_t alignment, size_t size) -> void*
{
    CountAllocation(size);
    return __real_aligned_alloc(alignment, size);
}

auto __wrap_memalign(size_t alignment, size_t size) -> void*
{
    CountAllocation(size);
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
