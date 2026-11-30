// Draw-list storage and presentation (see frame.h).
#include "rendering/frame.h"
#include "rendering/game_textures.h"
#include "rendering/gl_renderer.h"
#include "dualscreen/dual_screen.h"

#include <algorithm>
#include <array>
#include <cstddef>

#include "common/overloaded.h"
#include "common/port_api.h"


namespace
{
// A frame's lists at most; the busiest frames seen use about 2600 vertices and 350 commands.
constexpr size_t kMaxFrameVertices = 65536;
constexpr size_t kMaxFrameCommands = 8192;
// The HUD part kept for interpolated draws (Gta2Port_HudEnd).
constexpr size_t kMaxHudVertices = 16384;
constexpr size_t kMaxHudCommands = 2048;

template <typename T, size_t N>
struct FixedList
{
    std::array<T, N> items;
    size_t count = 0;

    T& Append(const T& value, const char* list)
    {
        GTA2_ASSERT(count < N, "frame %s full (%zu)", list, N);
        T& slot = items[count++];
        slot = value;
        return slot;
    }
    T* Last() { return count > 0 ? &items[count - 1] : nullptr; }
    const T* data() const { return items.data(); }
    int size() const { return static_cast<int>(count); }
};

// Where a frame's HUD sits in its lists; empty until marked.
struct HudMarks
{
    std::optional<size_t> cmdStart;
    std::optional<size_t> cmdEnd;
    std::optional<size_t> vertStart; // Gta2Port_HudBegin
};

// All zero when empty, so the pair sits in .bss rather than in the library file.
struct FrameLists
{
    FixedList<FrameVertex, kMaxFrameVertices> verts;
    FixedList<FrameCommand, kMaxFrameCommands> cmds;
    HudMarks hud;
};

// The frame being recorded and the last one shown (drawn again when the game shows nothing new,
// gta2_frame_re_present); a present flips which is which, so no frame is copied. Static: nothing is allocated
// while drawing.
std::array<FrameLists, 2> gLists;
// Each frame's layout width, beside its lists.
std::array<RefWidth, 2> gWidths{RefWidth::Classic(), RefWidth::Classic()};
size_t gRecording = 0;
uint32_t gPresents = 0;

FrameLists& Recording()
{
    return gLists[gRecording];
}

FrameLists& Shown()
{
    return gLists[gRecording ^ 1];
}

// Gameplay frames are as wide as the selected view (widescreen); everything
// else (menus, loading screens, movies) is laid out in the 640x480 box and
// shown pillarboxed. The layout is set before each game refresh (game_jni).
float gHudOffsetX = 0.0f;

// The HUD part of the last full draw, replayed by interpolated draws between
// game updates (Game_0x40::Draw, port patch; D04).
FixedList<FrameVertex, kMaxHudVertices> gHudVerts;
FixedList<FrameCommand, kMaxHudCommands> gHudCmds;

// Textures a frame draws stay until it has been replaced on screen (GameTextures::MarkUsed).
void MarkUsed(std::optional<TextureId> texture)
{
    if (texture)
    {
        GameTextures::MarkUsed(*texture);
    }
}

// The dual-screen slice takes command indices with 0 for none.
int CmdIndex(std::optional<size_t> index)
{
    return static_cast<int>(index.value_or(0));
}

void Present(size_t which)
{
    const FrameLists& f = gLists[which];
    gta2_gl_set_hud_cmd_range(CmdIndex(f.hud.cmdStart), CmdIndex(f.hud.cmdEnd));
    gta2_gl_present(f.cmds.data(), f.cmds.size(), f.verts.data(), f.verts.size(), gWidths[which]);
}

// The batch new vertices with this texture and blend join: the last command when it matches, else a new one.
FrameTriangles& Batch(FrameLists& f, std::optional<TextureId> texture, Blend blend)
{
    if (FrameCommand* last = f.cmds.Last())
    {
        if (FrameTriangles* t = std::get_if<FrameTriangles>(last); t && t->texture == texture && t->blend == blend)
        {
            return *t;
        }
    }
    MarkUsed(texture);
    FrameCommand& added =
        f.cmds.Append(FrameTriangles{texture, blend, static_cast<uint32_t>(f.verts.count), 0}, "commands");
    return std::get<FrameTriangles>(added);
}
} // namespace

extern "C" {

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
    Recording().cmds.Append(FrameClear{{r, g, b}, ClearRect::Of(left, top, right, bottom)}, "commands");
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

void gta2_frame_mark_hud_end()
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
    gHudOffsetX = 0.0f;
    ++gPresents;
}

void gta2_frame_re_present()
{
    if (Shown().cmds.count > 0)
    {
        Present(gRecording ^ 1);
    }
}

// Read by the game's HUD (Hud.cpp, port patch): anchor HUD parts to the screen edges in widescreen.
int32_t gGta2PortHudEdges = 1;

void gta2_port_set_hud_edges(int on)
{
    gGta2PortHudEdges = on ? 1 : 0;
}

void Gta2Port_HudBegin()
{
    FrameLists& f = Recording();
    f.hud.cmdStart = f.cmds.count;
    f.hud.vertStart = f.verts.count;
}

void Gta2Port_HudEnd()
{
    const FrameLists& f = Recording();
    GTA2_ASSERT(f.hud.cmdStart && f.hud.vertStart, "Gta2Port_HudEnd without Gta2Port_HudBegin");
    const size_t cmdStart = *f.hud.cmdStart;
    const size_t vertStart = *f.hud.vertStart;
    const size_t vertCount = f.verts.count - vertStart;
    const size_t cmdCount = f.cmds.count - cmdStart;
    GTA2_ASSERT(vertCount <= kMaxHudVertices && cmdCount <= kMaxHudCommands,
                "HUD of %zu vertices, %zu commands larger than its kept lists", vertCount, cmdCount);
    std::copy_n(f.verts.items.begin() + static_cast<ptrdiff_t>(vertStart), vertCount, gHudVerts.items.begin());
    std::copy_n(f.cmds.items.begin() + static_cast<ptrdiff_t>(cmdStart), cmdCount, gHudCmds.items.begin());
    gHudVerts.count = vertCount;
    gHudCmds.count = cmdCount;
    for (FrameCommand& c : std::span(gHudCmds.items).first(cmdCount))
    {
        std::visit(Overloaded{[&](FrameTriangles& t) { t.first -= static_cast<uint32_t>(vertStart); },
                              [](FrameClear&) {}},
                   c);
    }
}

void Gta2Port_HudReplay()
{
    gta2_frame_mark_hud_start();
    FrameLists& f = Recording();
    const auto base = static_cast<uint32_t>(f.verts.count);
    for (const FrameVertex& v : std::span(gHudVerts.items).first(gHudVerts.count))
    {
        f.verts.Append(v, "vertices");
    }
    for (FrameCommand c : std::span(gHudCmds.items).first(gHudCmds.count))
    {
        std::visit(Overloaded{[&](FrameTriangles& t) {
                                  t.first += base;
                                  MarkUsed(t.texture);
                              },
                              [](FrameClear&) {}},
                   c);
        f.cmds.Append(c, "commands");
    }
}

// Read by the game (Source/port_interpolation.cpp): display-rate interpolation on/off.
extern "C" int32_t gGta2PortInterpolate = 1;
void gta2_port_set_interpolation(int on)
{
    gGta2PortInterpolate = on ? 1 : 0;
}

void Gta2Port_SetFrameLayout(RefWidth width, int32_t hudOffsetX)
{
    gWidths[gRecording] = width;
    gHudOffsetX = static_cast<float>(hudOffsetX);
}

uint32_t gta2_port_present_count()
{
    return gPresents;
}

} // extern "C"
