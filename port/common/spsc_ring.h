#pragma once
// A fixed-capacity queue between exactly two threads: one pushes, the other pops. No locks, no allocation.
#include <array>
#include <atomic>
#include <cstddef>
#include <optional>
#include <type_traits>

template <typename T, size_t Capacity>
class SpscRing
{
    static_assert(Capacity > 0 && (Capacity & (Capacity - 1)) == 0, "capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>, "slots are copied between threads without synchronising T");
    static_assert(std::atomic<size_t>::is_always_lock_free);

  public:
    // Producer thread. False when the ring is full: the value was not queued.
    [[nodiscard]] bool TryPush(const T& value)
    {
        const size_t tail = mTail.load(std::memory_order_relaxed);
        if (tail - mHead.load(std::memory_order_acquire) == Capacity)
        {
            return false;
        }
        mSlots[tail & kMask] = value;
        mTail.store(tail + 1, std::memory_order_release);
        return true;
    }

    // Consumer thread.
    std::optional<T> TryPop()
    {
        const size_t head = mHead.load(std::memory_order_relaxed);
        if (head == mTail.load(std::memory_order_acquire))
        {
            return std::nullopt;
        }
        const T value = mSlots[head & kMask];
        mHead.store(head + 1, std::memory_order_release);
        return value;
    }

  private:
    static constexpr size_t kMask = Capacity - 1;
    // The indices only count up (wrapping at SIZE_MAX keeps tail - head exact); the slot is the index & kMask.
    std::array<T, Capacity> mSlots{};
    // ARM64 cache line: each thread's index sits on its own line.
    static constexpr size_t kCacheLine = 64;
    alignas(kCacheLine) std::atomic<size_t> mHead{0};
    alignas(kCacheLine) std::atomic<size_t> mTail{0};
};
