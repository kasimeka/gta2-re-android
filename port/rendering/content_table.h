// Fixed-capacity open-addressed table (linear probing, backward-shift erase) from a texture's content hash to the
// texture holding that content. Pure.
#pragma once
#include <stdint.h>

#include <array>
#include <bit>
#include <optional>

#include "common/gta2_assert.h"
#include "rendering/texture_pool.h"

// Hash of a paletted texture's pixels, size and palette (gbh.cpp ContentKeyOf).
struct ContentKey
{
    uint64_t hash;
    bool operator==(const ContentKey&) const = default;
};

template <size_t kCapacity>
class ContentTable
{
    static_assert(std::has_single_bit(kCapacity), "capacity must be a power of two");

  public:
    // Probe chains stay short below this many entries.
    static constexpr size_t kMaxEntries = kCapacity / 2;

    constexpr std::optional<TextureId> Find(ContentKey key) const
    {
        for (size_t i = Home(key);; i = Next(i))
        {
            if (!entries_[i])
            {
                return std::nullopt;
            }
            if (entries_[i]->key == key)
            {
                return entries_[i]->id;
            }
        }
    }

    constexpr void Insert(ContentKey key, TextureId id)
    {
        GTA2_ASSERT(count_ < kMaxEntries, "content table holds %zu entries, kMaxEntries", count_);
        size_t i = Home(key);
        while (entries_[i])
        {
            GTA2_ASSERT(entries_[i]->key != key, "content key inserted twice");
            i = Next(i);
        }
        entries_[i] = Entry{key, id};
        ++count_;
    }

    constexpr void Erase(ContentKey key)
    {
        size_t hole = Home(key);
        while (entries_[hole] && entries_[hole]->key != key)
        {
            hole = Next(hole);
        }
        if (!entries_[hole])
        {
            return;
        }
        entries_[hole].reset();
        --count_;
        // Pull later members of the probe chain back so every entry stays reachable from its home slot.
        for (size_t i = Next(hole); entries_[i]; i = Next(i))
        {
            const size_t home = Home(entries_[i]->key);
            const bool homeAfterHole = hole <= i ? (hole < home && home <= i) : (hole < home || home <= i);
            if (!homeAfterHole)
            {
                entries_[hole] = entries_[i];
                entries_[i].reset();
                hole = i;
            }
        }
    }

    constexpr size_t Count() const
    {
        return count_;
    }

  private:
    struct Entry
    {
        ContentKey key;
        TextureId id;
    };

    static constexpr size_t Home(ContentKey key)
    {
        return static_cast<size_t>(key.hash ^ (key.hash >> 32)) & (kCapacity - 1);
    }

    static constexpr size_t Next(size_t i)
    {
        return (i + 1) & (kCapacity - 1);
    }

    std::array<std::optional<Entry>, kCapacity> entries_{};
    size_t count_ = 0;
};
