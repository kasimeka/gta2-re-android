// The game's textures (see game_textures.h).
#include "gl/game_textures.h"
#include "atlas/atlas.h"

#include <GLES3/gl3.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "rendering/rendering.h"
#include "rendering/texture_pool.h"

namespace
{
using GameTextures::kClasses;
using GameTextures::Pool;

constexpr auto ClassBytes(const TextureClassSpec& spec) -> size_t
{
    return static_cast<size_t>(spec.maxBytes) * spec.slots;
}

// Each slot's kept copy has room for its class's largest texture; untouched room costs no memory.
constexpr auto KeptOffset(uint32_t slot) -> size_t
{
    size_t offset = 0;
    uint32_t first = 0;
    for (const TextureClassSpec& spec : kClasses)
    {
        if (slot < first + spec.slots)
        {
            return offset + (static_cast<size_t>(slot - first) * spec.maxBytes);
        }
        offset += ClassBytes(spec);
        first += spec.slots;
    }
    GTA2_ASSERT(false, "texture slot %u past the pool", slot);
    return 0;
}

constexpr size_t kKeptBytes = [] {
    size_t n = 0;
    for (const TextureClassSpec& spec : kClasses)
    {
        n += ClassBytes(spec);
    }
    return n;
}();

// The textures in one GL context: a 1x1 white for untextured draws, and each slot's name once uploaded into it.
struct ContextTextures
{
    GLuint white;
    std::array<std::optional<GLuint>, Pool::kSlots> names;
};

// All zero until used, so they stay in .bss.
Pool gPool;
std::array<TextureSize, Pool::kSlots> gSizes{};
// 16-byte aligned for the memcpy of whole textures.
constexpr size_t kKeptAlign = 16;
alignas(kKeptAlign) std::array<uint8_t, kKeptBytes> gKept{};
std::optional<ContextTextures> gGl;
int gPendingCount = 0;
std::array<uint32_t, kTextureClassCount> gCreatedSinceLog{};

constexpr uint32_t kFirstSmallSlot = Pool::FirstSlot(TextureClass::Small);
constexpr uint32_t kSmallSlots = kClasses[static_cast<size_t>(TextureClass::Small)].slots;
static_assert(Atlas::PagesFor(kSmallSlots) <= Atlas::kMaxPages, "atlas pages hold every small slot");
static_assert(GameTextures::kSmallSide == Atlas::kCellTexels, "an atlas cell holds the largest small texture");

constexpr auto OnAtlas(uint32_t slot) -> bool
{
    // Slots below the small class wrap past kSmallSlots.
    return Atlas::kEnabled && slot - kFirstSmallSlot < kSmallSlots;
}

constexpr auto CellOfSlot(uint32_t slot) -> Atlas::CellIndex
{
    return {slot - kFirstSmallSlot};
}

auto Now() -> PresentCount
{
    return {PortRendering::PresentCount()};
}

auto Kept(uint32_t slot, TextureSize size) -> std::span<uint8_t>
{
    return std::span(gKept).subspan(KeptOffset(slot), size.Bytes());
}

void UploadNow(ContextTextures& textures, uint32_t slot)
{
    std::optional<GLuint>& name = textures.names[slot];
    const TextureSize atlasSize = gSizes[slot];
    if (OnAtlas(slot))
    {
        Atlas::Upload(CellOfSlot(slot), {.w = atlasSize.w, .h = atlasSize.h}, Kept(slot, atlasSize));
        name = Atlas::PageName(Atlas::CellOf(CellOfSlot(slot)).page);
        return;
    }
    if (!name)
    {
        GLuint fresh = 0;
        glGenTextures(1, &fresh);
        name = fresh;
    }
    const TextureSize size = gSizes[slot];
    glBindTexture(GL_TEXTURE_2D, *name);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.w, size.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, Kept(slot, size).data());
    // The map is drawn smaller than it is and scrolls: mipmaps keep it from shimmering.
    const bool smooth = Pool::ClassOf(slot) == TextureClass::Map;
    if (smooth)
    {
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void UploadLiveWithoutName(ContextTextures& textures)
{
    for (uint32_t slot = 0; slot < Pool::kSlots; ++slot)
    {
        if (gPool.At(slot) && !textures.names[slot])
        {
            UploadNow(textures, slot);
        }
    }
    gPendingCount = 0;
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace Checks
{
constexpr TextureClassSpecs kTiny{{
    {.maxBytes = 16, .slots = 2, .eviction = Eviction::WhenUnused},
    {.maxBytes = 64, .slots = 1, .eviction = Eviction::WhenUnused},
    {.maxBytes = 64, .slots = 1, .eviction = Eviction::WhenUnused},
    {.maxBytes = 256, .slots = 1, .eviction = Eviction::Never},
    {.maxBytes = 256, .slots = 1, .eviction = Eviction::Never},
}};
using TinyPool = TexturePool<kTiny>;

constexpr auto EvictsOnlyFramesOutOfFlight() -> bool
{
    TinyPool pool;
    const auto a = pool.Acquire(TextureClass::Small, {10});
    const auto b = pool.Acquire(TextureClass::Small, {10});
    // Both drawn by the frame being recorded: nothing to evict.
    if (!a || !b || a->evicted || b->evicted || pool.Acquire(TextureClass::Small, {10}) ||
        pool.Acquire(TextureClass::Small, {11}))
    {
        return false;
    }
    pool.MarkUsed(b->id, {11});
    const auto acquired = pool.Acquire(TextureClass::Small, {12});
    return acquired && acquired->evicted == a->id && !pool.Live(a->id) && pool.Live(b->id) && pool.Live(acquired->id) &&
           acquired->id.slot == a->id.slot && acquired->id.generation != a->id.generation;
}
static_assert(EvictsOnlyFramesOutOfFlight());

constexpr auto NeverClassFillsAndReleases() -> bool
{
    TinyPool pool;
    const auto a = pool.Acquire(TextureClass::Image, {0});
    if (!a || pool.Acquire(TextureClass::Image, {100}))
    {
        return false;
    }
    pool.Release(a->id);
    const auto b = pool.Acquire(TextureClass::Image, {100});
    return b && !b->evicted && !pool.Live(a->id) && pool.Live(b->id) &&
           TinyPool::ClassOf(b->id.slot) == TextureClass::Image;
}
static_assert(NeverClassFillsAndReleases());

static_assert(KeptOffset(Pool::FirstSlot(TextureClass::Medium)) == ClassBytes(kClasses[0]));
static_assert(GameTextures::PalettedClassFor({.w = 64, .h = 64}) == TextureClass::Small);
static_assert(GameTextures::PalettedClassFor({.w = 32, .h = 16}) == TextureClass::Small);
static_assert(GameTextures::PalettedClassFor({.w = 128, .h = 16}) == TextureClass::Medium);
static_assert(GameTextures::PalettedClassFor({.w = 71, .h = 16}) == TextureClass::Medium);
static_assert(GameTextures::PalettedClassFor({.w = 128, .h = 128}) == TextureClass::Medium);
static_assert(GameTextures::PalettedClassFor({.w = 256, .h = 256}) == TextureClass::Large);
static_assert(!GameTextures::PalettedClassFor({.w = 257, .h = 256}));
} // namespace Checks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)
} // namespace

namespace GameTextures
{
void InitGl()
{
    GTA2_ASSERT(!gGl, "game textures given a GL context twice");
    GLuint white = 0;
    glGenTextures(1, &white);
    glBindTexture(GL_TEXTURE_2D, white);
    constexpr uint32_t kWhite = 0xFFFFFFFFU;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &kWhite);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if constexpr (Atlas::kEnabled)
    {
        Atlas::InitGl(Atlas::PagesFor(kSmallSlots));
    }
    UploadLiveWithoutName(gGl.emplace(white));
}

void LoseGl()
{
    gGl.reset();
    Atlas::LoseGl();
}

auto PendingCount() -> int
{
    return gPendingCount;
}

void FlushPending()
{
    if (gGl && gPendingCount > 0)
    {
        UploadLiveWithoutName(*gGl);
    }
}

auto TakeCreatedCounts() -> std::array<uint32_t, kTextureClassCount>
{
    return std::exchange(gCreatedSinceLog, {});
}

auto Create(TextureClass textureClass, TextureSize size, std::span<const uint8_t> rgba) -> Pool::Acquired
{
    ++gCreatedSinceLog.at(static_cast<size_t>(textureClass));
    GTA2_ASSERT(size.w > 0 && size.h > 0 && rgba.size() == size.Bytes(), "texture %ux%u given %zu bytes", size.w,
                size.h, rgba.size());
    GTA2_ASSERT(Fits(textureClass, size), "texture %ux%u too big for class %d", size.w, size.h,
                static_cast<int>(textureClass));
    const std::optional<Pool::Acquired> acquired = gPool.Acquire(textureClass, Now());
    GTA2_ASSERT(acquired.has_value(), "texture class %d full: all %u slots drawn by the last two frames",
                static_cast<int>(textureClass), kClasses[static_cast<size_t>(textureClass)].slots);
    const uint32_t slot = acquired->id.slot;
    gSizes[slot] = size;
    std::ranges::copy(rgba, Kept(slot, size).begin());
    if (gGl)
    {
        UploadNow(*gGl, slot);
    }
    else
    {
        ++gPendingCount;
    }
    return *acquired;
}

void Release(TextureId textureId)
{
    if (!gPool.Live(textureId))
    {
        return;
    }
    if (gGl)
    {
        std::optional<GLuint>& name = gGl->names[textureId.slot];
        // An atlas cell's page is shared; the slot's next texture overwrites the cell.
        if (name && OnAtlas(textureId.slot))
        {
            name.reset();
        }
        if (name)
        {
            glDeleteTextures(1, &*name);
            name.reset();
        }
    }
    gPool.Release(textureId);
}

auto Live(TextureId textureId) -> bool
{
    return gPool.Live(textureId);
}

void MarkUsed(TextureId textureId)
{
    gPool.MarkUsed(textureId, Now());
}

auto Resolve(std::optional<TextureId> textureId) -> Resolved
{
    if (!textureId || !gPool.Live(*textureId))
    {
        return {.binding = WhiteBinding{}, .onPage = std::nullopt};
    }
    const uint32_t slot = textureId->slot;
    if (!OnAtlas(slot))
    {
        return {.binding = OwnBinding{.slot = slot}, .onPage = std::nullopt};
    }
    const Atlas::Cell cell = Atlas::CellOf(CellOfSlot(slot));
    const TextureSize size = gSizes[slot];
    return {.binding = PageBinding{.page = cell.page}, .onPage = Atlas::UvMapOf(cell, {.w = size.w, .h = size.h})};
}

auto GlName(std::optional<TextureId> textureId) -> GLuint
{
    GTA2_ASSERT(gGl.has_value(), "game texture drawn without a GL context");
    const ContextTextures& textures = *gGl;
    if (!textureId || !gPool.Live(*textureId))
    {
        return textures.white;
    }
    return textures.names[textureId->slot].value_or(textures.white);
}
} // namespace GameTextures
