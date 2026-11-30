#pragma once
// A fixed-capacity queue between exactly two threads: one pushes, the other pops. No locks, no allocation.
#include "common/gta2_assert.h"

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
        if (!TryStage(value))
        {
            return false;
        }
        Publish();
        return true;
    }

    // Producer thread. Queues the value unseen by the consumer until the next Publish, so values staged together
    // reach it together. False when the ring is full (staged values included): the value was not queued.
    [[nodiscard]] bool TryStage(const T& value)
    {
        const size_t queued = mStaged - mHead.load(std::memory_order_acquire);
        GTA2_ASSERT(queued <= Capacity, "SPSC ring holds %zu values, past its capacity %zu", queued, Capacity);
        if (queued == Capacity)
        {
            return false;
        }
        mSlots[mStaged & kMask] = value;
        ++mStaged;
        return true;
    }

    // Producer thread. Hands the consumer every value staged so far.
    void Publish()
    {
        GTA2_ASSERT(mStaged - mTail.load(std::memory_order_relaxed) <= Capacity, "SPSC ring staged past its capacity %zu",
                    Capacity);
        mTail.store(mStaged, std::memory_order_release);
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
    // Producer only: mTail <= mStaged, the values in between staged but not yet published.
    alignas(kCacheLine) size_t mStaged = 0;
};
