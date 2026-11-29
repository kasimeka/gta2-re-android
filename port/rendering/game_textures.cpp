// The game's textures (see game_textures.h).
#include "rendering/game_textures.h"

#include <algorithm>
#include <array>

#include "common/port_api.h"

namespace
{
using GameTextures::kClasses;
using GameTextures::Pool;

constexpr size_t ClassBytes(const TextureClassSpec& spec)
{
    return static_cast<size_t>(spec.maxBytes) * spec.slots;
}

// Each slot's kept copy has room for its class's largest texture; untouched room costs no memory.
constexpr size_t KeptOffset(uint32_t slot)
{
    size_t offset = 0;
    uint32_t first = 0;
    for (const TextureClassSpec& spec : kClasses)
    {
        if (slot < first + spec.slots)
        {
            return offset + static_cast<size_t>(slot - first) * spec.maxBytes;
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

struct SlotGl
{
    TextureSize size;
    std::optional<GLuint> name; // empty while there is no context, or before the first upload into one
};

// All zero until used, so they stay in .bss.
Pool gPool;
std::array<SlotGl, Pool::kSlots> gSlots{};
alignas(16) std::array<uint8_t, kKeptBytes> gKept{};

bool gGlLive = false;
GLuint gWhite = 0;
int gPendingCount = 0;

PresentCount Now()
{
    return {gta2_port_present_count()};
}

std::span<uint8_t> Kept(uint32_t slot, TextureSize size)
{
    return std::span(gKept).subspan(KeptOffset(slot), size.Bytes());
}

void UploadNow(uint32_t slot)
{
    SlotGl& s = gSlots[slot];
    if (!s.name)
    {
        GLuint fresh = 0;
        glGenTextures(1, &fresh);
        s.name = fresh;
    }
    glBindTexture(GL_TEXTURE_2D, *s.name);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s.size.w, s.size.h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 Kept(slot, s.size).data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void ForgetNames()
{
    for (SlotGl& s : gSlots)
    {
        s.name.reset();
    }
}

void UploadLiveWithoutName()
{
    for (uint32_t slot = 0; slot < Pool::kSlots; ++slot)
    {
        if (gPool.At(slot) && !gSlots[slot].name)
        {
            UploadNow(slot);
        }
    }
    gPendingCount = 0;
}

namespace Checks
{
constexpr TextureClassSpecs kTiny{{
    {16, 2, Eviction::WhenUnused},
    {64, 1, Eviction::WhenUnused},
    {64, 1, Eviction::WhenUnused},
    {256, 1, Eviction::Never},
}};
using TinyPool = TexturePool<kTiny>;

constexpr bool EvictsOnlyFramesOutOfFlight()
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
    const auto c = pool.Acquire(TextureClass::Small, {12});
    return c && c->evicted == a->id && !pool.Live(a->id) && pool.Live(b->id) && pool.Live(c->id) &&
           c->id.slot == a->id.slot && c->id.generation != a->id.generation;
}
static_assert(EvictsOnlyFramesOutOfFlight());

constexpr bool NeverClassFillsAndReleases()
{
    TinyPool pool;
    const auto a = pool.Acquire(TextureClass::Image, {0});
    if (!a || pool.Acquire(TextureClass::Image, {100}))
    {
        return false;
    }
    pool.Release(a->id);
    const auto b = pool.Acquire(TextureClass::Image, {100});
    return b && !b->evicted && !pool.Live(a->id) && pool.Live(b->id) && TinyPool::ClassOf(b->id.slot) == TextureClass::Image;
}
static_assert(NeverClassFillsAndReleases());

static_assert(KeptOffset(Pool::FirstSlot(TextureClass::Medium)) == ClassBytes(kClasses[0]));
static_assert(GameTextures::PalettedClassFor({64, 64}) == TextureClass::Small);
static_assert(GameTextures::PalettedClassFor({128, 16}) == TextureClass::Small);
static_assert(GameTextures::PalettedClassFor({128, 128}) == TextureClass::Medium);
static_assert(GameTextures::PalettedClassFor({256, 256}) == TextureClass::Large);
static_assert(!GameTextures::PalettedClassFor({257, 256}));
} // namespace Checks
} // namespace

namespace GameTextures
{
void InitGl()
{
    ForgetNames();
    glGenTextures(1, &gWhite);
    glBindTexture(GL_TEXTURE_2D, gWhite);
    const uint32_t white = 0xFFFFFFFFu;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gGlLive = true;
    UploadLiveWithoutName();
}

void LoseGl()
{
    gGlLive = false;
    ForgetNames();
    gWhite = 0;
}

int PendingCount()
{
    return gPendingCount;
}

void FlushPending()
{
    if (gGlLive && gPendingCount > 0)
    {
        UploadLiveWithoutName();
    }
}

Pool::Acquired Create(TextureClass c, TextureSize size, std::span<const uint8_t> rgba)
{
    GTA2_ASSERT(size.w > 0 && size.h > 0 && rgba.size() == size.Bytes(), "texture %ux%u given %zu bytes", size.w,
                size.h, rgba.size());
    GTA2_ASSERT(size.Bytes() <= kClasses[static_cast<size_t>(c)].maxBytes, "texture %ux%u too big for class %d",
                size.w, size.h, static_cast<int>(c));
    const std::optional<Pool::Acquired> acquired = gPool.Acquire(c, Now());
    GTA2_ASSERT(acquired.has_value(), "texture class %d full: all %u slots drawn by the last two frames",
                static_cast<int>(c), kClasses[static_cast<size_t>(c)].slots);
    const uint32_t slot = acquired->id.slot;
    gSlots[slot].size = size;
    std::ranges::copy(rgba, Kept(slot, size).begin());
    if (gGlLive)
    {
        UploadNow(slot);
    }
    else
    {
        ++gPendingCount;
    }
    return *acquired;
}

void Release(TextureId id)
{
    if (!gPool.Live(id))
    {
        return;
    }
    SlotGl& s = gSlots[id.slot];
    if (gGlLive && s.name)
    {
        glDeleteTextures(1, &*s.name);
    }
    s.name.reset();
    gPool.Release(id);
}

bool Live(TextureId id)
{
    return gPool.Live(id);
}

void MarkUsed(TextureId id)
{
    gPool.MarkUsed(id, Now());
}

GLuint GlName(std::optional<TextureId> id)
{
    if (!id || !gPool.Live(*id))
    {
        return gWhite;
    }
    const std::optional<GLuint>& name = gSlots[id->slot].name;
    return name ? *name : gWhite;
}
} // namespace GameTextures
