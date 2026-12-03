// Fixed pool of texture slots handing out generation-checked TextureIds. Slots come in size classes; a class whose
// textures can be made again from the game's data evicts the least recently used slot (CLOCK) once it is full, but
// never one drawn by the frame being recorded or the frame on screen. Pure: the GL names and pixels a slot owns live
// in its user (game_textures.cpp).
#pragma once
#include <stdint.h>

#include <array>
#include <optional>

#include "common/gta2_assert.h"

// A texture slot and the generation it was handed out in: a slot handed out again makes older ids stale.
struct TextureId
{
    uint32_t slot;
    uint32_t generation; // never 0 for an id the pool handed out
    bool operator==(const TextureId&) const = default;
};

// The renderer's present count (PortRendering::PresentCount) when a texture was last drawn or made.
struct PresentCount
{
    uint32_t value;
};

enum class TextureClass : uint8_t
{
    Small,
    Medium,
    Large,
    Image,
    Map,
};
inline constexpr size_t kTextureClassCount = 5;

enum class Eviction : uint8_t
{
    WhenUnused, // made again from the game's data when needed (content-addressed)
    Never,      // freed explicitly by its owner
};

struct TextureClassSpec
{
    uint32_t maxBytes;
    uint32_t slots;
    Eviction eviction;
};

using TextureClassSpecs = std::array<TextureClassSpec, kTextureClassCount>;

template <TextureClassSpecs kSpecs>
class TexturePool
{
  public:
    static constexpr uint32_t kSlots = [] {
        uint32_t n = 0;
        for (const TextureClassSpec& s : kSpecs)
        {
            n += s.slots;
        }
        return n;
    }();

    struct Acquired
    {
        TextureId id{};
        // The live texture whose slot was taken: its owner forgets it.
        std::optional<TextureId> evicted;
    };

    static constexpr uint32_t FirstSlot(TextureClass c)
    {
        uint32_t first = 0;
        for (size_t i = 0; i < static_cast<size_t>(c); ++i)
        {
            first += kSpecs[i].slots;
        }
        return first;
    }

    // Empty when every slot of the class is live and, for an evicting class, drawn in the last kFramesInFlight.
    constexpr std::optional<Acquired> Acquire(TextureClass c, PresentCount now)
    {
        const TextureClassSpec& spec = kSpecs[static_cast<size_t>(c)];
        const uint32_t first = FirstSlot(c);
        ClassState& cls = classes_[static_cast<size_t>(c)];
        const auto take = [&](uint32_t slot, std::optional<TextureId> evicted) {
            Slot& s = slots_[slot];
            s.generation = s.generation == UINT32_MAX ? 1 : s.generation + 1;
            s.state = SlotState::Live;
            s.referenced = true;
            s.lastUsed = now;
            return Acquired{{slot, s.generation}, evicted};
        };
        if (cls.freeCount > 0)
        {
            --cls.freeCount;
            return take(free_[first + cls.freeCount], std::nullopt);
        }
        if (cls.fresh < spec.slots)
        {
            return take(first + cls.fresh++, std::nullopt);
        }
        switch (spec.eviction)
        {
        case Eviction::Never:
            return std::nullopt;
        case Eviction::WhenUnused:
            break;
        }
        // Two sweeps: the first may only clear reference bits.
        for (uint32_t step = 0; step < 2 * spec.slots; ++step)
        {
            const uint32_t slot = first + cls.hand;
            cls.hand = cls.hand + 1 == spec.slots ? 0 : cls.hand + 1;
            Slot& s = slots_[slot];
            if (InFlight(s, now))
            {
                continue;
            }
            if (s.referenced)
            {
                s.referenced = false;
                continue;
            }
            return take(slot, TextureId{slot, s.generation});
        }
        return std::nullopt;
    }

    constexpr bool Live(TextureId id) const
    {
        return id.slot < kSlots && slots_[id.slot].state == SlotState::Live &&
               slots_[id.slot].generation == id.generation;
    }

    constexpr std::optional<TextureId> At(uint32_t slot) const
    {
        const Slot& s = slots_[slot];
        return s.state == SlotState::Live ? std::optional<TextureId>{{slot, s.generation}} : std::nullopt;
    }

    constexpr void MarkUsed(TextureId id, PresentCount now)
    {
        if (Live(id))
        {
            Slot& s = slots_[id.slot];
            s.referenced = true;
            s.lastUsed = now;
        }
    }

    constexpr void Release(TextureId id)
    {
        if (!Live(id))
        {
            return;
        }
        slots_[id.slot].state = SlotState::Free;
        const TextureClass c = ClassOf(id.slot);
        ClassState& cls = classes_[static_cast<size_t>(c)];
        GTA2_ASSERT(cls.freeCount < kSpecs[static_cast<size_t>(c)].slots, "texture free list past its class");
        free_[FirstSlot(c) + cls.freeCount++] = id.slot;
    }

    static constexpr TextureClass ClassOf(uint32_t slot)
    {
        uint32_t end = 0;
        for (size_t i = 0; i < kTextureClassCount; ++i)
        {
            end += kSpecs[i].slots;
            if (slot < end)
            {
                return static_cast<TextureClass>(i);
            }
        }
        GTA2_ASSERT(false, "texture slot %u past the pool", slot);
        return TextureClass::Image;
    }

  private:
    // The frame being recorded and the frame on screen (drawn again by a re-present).
    static constexpr uint32_t kFramesInFlight = 2;

    enum class SlotState : uint8_t
    {
        Free,
        Live,
    };

    struct Slot
    {
        uint32_t generation;
        PresentCount lastUsed;
        SlotState state;
        bool referenced; // drawn since the CLOCK hand last passed
    };

    struct ClassState
    {
        uint32_t fresh;     // slots [first, first + fresh) have been handed out at least once
        uint32_t freeCount; // released slots, stacked in free_ from the class's first slot
        uint32_t hand;      // CLOCK position, relative to the class's first slot
    };

    static constexpr bool InFlight(const Slot& s, PresentCount now)
    {
        return now.value - s.lastUsed.value < kFramesInFlight; // unsigned: survives the count wrapping
    }

    std::array<Slot, kSlots> slots_{};
    std::array<uint32_t, kSlots> free_{};
    std::array<ClassState, kTextureClassCount> classes_{};
};
