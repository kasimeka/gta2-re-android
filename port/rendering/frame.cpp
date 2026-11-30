// Draw-list storage and presentation (see frame.h).
#include "rendering/frame.h"
#include "rendering/frame_list.h"
#include "rendering/frame_plan.h"
#include "rendering/game_textures.h"
#include "rendering/gl_renderer.h"
#include "rendering/rendering.h"
#include "rendering/view.h"
#include "rendering/texture_pool.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace
{
// A frame's lists at most; the busiest frames seen use about 2600 vertices and 350 commands.
constexpr size_t kMaxFrameVertices = 65536;
constexpr size_t kMaxFrameCommands = 8192;

template <typename T, size_t N>
struct FixedList
{
    std::array<T, N> items;
    size_t count = 0;

    auto Append(const T& value, const char* list) -> T&
    {
        GTA2_ASSERT(count < N, "frame %s full (%zu)", list, N);
        T& slot = items[count++];
        slot = value;
        return slot;
    }
    auto Last() -> T*
    {
        return count > 0 ? &items[count - 1] : nullptr;
    }
    [[nodiscard]] auto data() const -> const T*
    {
        return items.data();
    }
    [[nodiscard]] auto size() const -> int
    {
        return static_cast<int>(count);
    }
};

// Where a frame's HUD sits in its lists; empty until marked.
struct HudMarks
{
    std::optional<size_t> cmdStart;
    std::optional<size_t> cmdEnd;
};

// All zero when empty, so the pair sits in .bss rather than in the library file.
struct FrameLists
{
    FixedList<FrameVertex, kMaxFrameVertices> verts;
    FixedList<FrameCommand, kMaxFrameCommands> cmds;
    HudMarks hud;
};

// The frame being recorded and the last one shown (drawn again when the game shows nothing new,
// PortRendering::RePresent); a present flips which is which, so no frame is copied. Static: nothing is allocated
// while drawing.
std::array<FrameLists, 2> gLists;
// Each frame's layout width, beside its lists.
std::array<RefWidth, 2> gWidths{RefWidth::Classic(), RefWidth::Classic()};
size_t gRecording = 0;
uint32_t gPresents = 0;

auto Recording() -> FrameLists&
{
    return gLists[gRecording];
}

auto Shown() -> FrameLists&
{
    return gLists[gRecording ^ 1];
}

// Gameplay frames are as wide as the selected view (widescreen); everything
// else (menus, loading screens, movies) is laid out in the 640x480 box and
// shown pillarboxed. The layout is set before each game refresh (game_jni).
float gHudOffsetX = 0.0F;

// Textures a frame draws stay until it has been replaced on screen (GameTextures::MarkUsed).
void MarkUsed(std::optional<TextureId> texture)
{
    if (texture)
    {
        GameTextures::MarkUsed(*texture);
    }
}

void Present(size_t which)
{
    const FrameLists& f = gLists[which];
    const std::optional<HudRange> hud =
        f.hud.cmdStart.transform([&](size_t start) { return HudRange{.start = start, .end = f.hud.cmdEnd}; });
    gta2_gl_present(f.cmds.data(), f.cmds.size(), f.verts.data(), f.verts.size(), gWidths[which], hud);
}

// The batch new vertices with this texture and blend join: the last command when it matches, else a new one.
auto Batch(FrameLists& f, std::optional<TextureId> texture, Blend blend) -> FrameTriangles&
{
    if (FrameCommand* last = f.cmds.Last())
    {
        if (auto* t = std::get_if<FrameTriangles>(last); (t != nullptr) && t->texture == texture && t->blend == blend)
        {
            return *t;
        }
    }
    MarkUsed(texture);
    FrameCommand& added = f.cmds.Append(
        FrameTriangles{.texture = texture, .blend = blend, .first = static_cast<uint32_t>(f.verts.count), .count = 0},
        "commands");
    return std::get<FrameTriangles>(added);
}
} // namespace

void gta2_frame_push_triangles(std::optional<TextureId> texture, Blend blend, std::span<const FrameVertex> verts)
{
    FrameLists& f = Recording();
    FrameTriangles& batch = Batch(f, texture, blend);
    for (const FrameVertex& v : verts)
    {
        FrameVertex placed = v;
        placed.x += gHudOffsetX;
        f.verts.Append(placed, "vertices");
    }
    batch.count += static_cast<uint32_t>(verts.size());
}

void gta2_frame_clear(uint8_t r, uint8_t g, uint8_t b, int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    Recording().cmds.Append(
        FrameClear{.colour = {.r = r, .g = g, .b = b}, .rect = ClearRect::Of(left, top, right, bottom)}, "commands");
}

void gta2_frame_mark_hud_start()
{
    FrameLists& f = Recording();
    // An ambient reset before anything is drawn starts no HUD.
    if (!f.hud.cmdStart && f.cmds.count > 0)
    {
        f.hud.cmdStart = f.cmds.count;
    }
}

void PortRendering::MarkHudEnd()
{
    FrameLists& f = Recording();
    if (f.hud.cmdStart && !f.hud.cmdEnd)
    {
        f.hud.cmdEnd = f.cmds.count;
    }
}

void gta2_frame_present()
{
    Present(gRecording);
    gRecording ^= 1;
    FrameLists& next = Recording();
    next.verts.count = 0;
    next.cmds.count = 0;
    next.hud = {};
    gWidths[gRecording] = RefWidth::Classic();
    gHudOffsetX = 0.0F;
    ++gPresents;
}

void PortRendering::RePresent()
{
    if (Shown().cmds.count > 0)
    {
        Present(gRecording ^ 1);
    }
}

void PortRendering::SetFrameLayout(RefWidth width, int32_t hudOffsetX)
{
    gWidths[gRecording] = width;
    gHudOffsetX = static_cast<float>(hudOffsetX);
}

auto PortRendering::PresentCount() -> uint32_t
{
    return gPresents;
}
