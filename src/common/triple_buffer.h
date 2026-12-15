// One writer thread hands whole values to one reader thread without a lock: the writer fills its own slot and swaps it
// in as the latest; the reader swaps the latest out to its own slot when there is a newer one. Neither ever waits, and
// each only ever touches the slot it holds.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>

template <class T>
class TripleBuffer
{
  public:
    // Writer: the slot to fill, then Publish
    auto Back() -> T&
    {
        return mSlots.at(mBack);
    }
    void Publish()
    {
        const uint8_t previous = mMiddle.exchange(static_cast<uint8_t>(mBack | kFresh), std::memory_order_acq_rel);
        mBack = static_cast<uint8_t>(previous & kIndex);
    }

    // Reader: the latest published value (the same as last time when nothing newer came)
    auto Latest() -> const T&
    {
        if ((mMiddle.load(std::memory_order_relaxed) & kFresh) != 0)
        {
            const uint8_t previous = mMiddle.exchange(mFront, std::memory_order_acq_rel);
            mFront = static_cast<uint8_t>(previous & kIndex);
        }
        return mSlots.at(mFront);
    }

  private:
    static constexpr uint8_t kIndex = 0x3;
    static constexpr uint8_t kFresh = 0x4; // the middle slot holds a value the reader hasn't taken
    std::array<T, 3> mSlots{};
    uint8_t mBack = 0;  // the writer's
    uint8_t mFront = 1; // the reader's
    std::atomic<uint8_t> mMiddle{2};
};
