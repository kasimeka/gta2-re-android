/*
 * Added for the GTA2 Android port (port/third_party/README.md): a FIFO of at
 * most N items in fixed storage, so the frame path never allocates.
 */

#pragma once

#include <array>
#include <cstddef>

namespace swappy {

template <typename T, std::size_t N>
class FixedRing {
   public:
    bool empty() const { return mSize == 0; }
    bool full() const { return mSize == N; }
    std::size_t size() const { return mSize; }

    // Callers check full() first.
    void push_back(const T& item) {
        mItems[(mHead + mSize) % N] = item;
        ++mSize;
    }
    void pop_front() {
        mHead = (mHead + 1) % N;
        --mSize;
    }
    void clear() {
        mHead = 0;
        mSize = 0;
    }

    // The i-th item from the front.
    const T& operator[](std::size_t i) const { return mItems[(mHead + i) % N]; }
    const T& front() const { return (*this)[0]; }
    const T& back() const { return (*this)[mSize - 1]; }

   private:
    std::array<T, N> mItems{};
    std::size_t mHead = 0;
    std::size_t mSize = 0;
};

}  // namespace swappy
