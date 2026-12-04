#pragma once
// A fixed-capacity first-in, first-out queue owned by one thread. No locks, no allocation.
#include <array>
#include <cstddef>

#include "common/gta2_assert.h"

template <typename T, size_t Capacity>
class FixedRing
{
    static_assert(Capacity > 0);

  public:
    // False when the ring is full: the value was not queued.
    [[nodiscard]] bool TryPush(const T& value)
    {
        if (mCount == Capacity)
        {
            return false;
        }
        mSlots[(mHead + mCount) % Capacity] = value;
        ++mCount;
        return true;
    }

    [[nodiscard]] size_t Size() const
    {
        return mCount;
    }

    [[nodiscard]] bool Empty() const
    {
        return mCount == 0;
    }

    // The i-th oldest value.
    [[nodiscard]] const T& operator[](size_t i) const
    {
        GTA2_ASSERT(i < mCount, "ring index %zu past its %zu values", i, mCount);
        return mSlots[(mHead + i) % Capacity];
    }

    // Drops the n oldest values.
    void PopFront(size_t n)
    {
        GTA2_ASSERT(n <= mCount, "popping %zu of %zu values", n, mCount);
        mHead = (mHead + n) % Capacity;
        mCount -= n;
    }

  private:
    std::array<T, Capacity> mSlots{};
    size_t mHead = 0;
    size_t mCount = 0;
};
