// Draw-list storage and presentation (see frame.h).
#include "rendering/frame.h"
#include "rendering/game_textures.h"
#include "rendering/gl_renderer.h"
#include "dualscreen/dual_screen.h"

#include <android/log.h>

#include <algorithm>
#include <array>
#include <cstddef>

#include "common/port_api.h"


namespace
{
// A frame's lists at most; the busiest frames seen use about 2600 vertices and 350 commands.
constexpr size_t kMaxFrameVertices = 65536;
constexpr size_t kMaxFrameCommands = 8192;
// The HUD part kept for interpolated draws (Gta2Port_HudEnd).
constexpr size_t kMaxHudVertices = 16384;
constexpr size_t kMaxHudCommands = 2048;

void Check(bool ok, const char* what)
{
    if (!ok)
    {
        __android_log_assert(what, "GTA2_GL", "frame lists: %s", what);
    }
}

template <typename T, size_t N>
struct FixedList
{
    std::array<T, N> items;
    size_t count = 0;

    T& Append(const T& value, const char* full)
    {
        Check(count < N, full);
        T& slot = items[count++];
        slot = value;
        return slot;
    }
    T* Last() { return count > 0 ? &items[count - 1] : nullptr; }
    const T* data() const { return items.data(); }
    int size() const { return static_cast<int>(count); }
};

// All zero when empty, so the pair sits in .bss rather than in the library file.
struct FrameLists
{
    FixedList<FrameVertex, kMaxFrameVertices> verts;
    FixedList<FrameCommand, kMaxFrameCommands> cmds;
    size_t hudCmdStart = 0;
    size_t hudCmdEnd = 0;
};

// The frame being recorded and the last one shown (drawn again when the game shows nothing new,
// gta2_frame_re_present); a present flips which is which, so no frame is copied. Static: nothing is allocated
// while drawing.
std::array<FrameLists, 2> gLists;
// Each frame's layout width in reference pixels, beside its lists.
std::array<int32_t, 2> gWidths{640, 640};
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
// shown pillarboxed. The game sets the layout per frame (Game_0x40::Draw).
float gHudOffsetX = 0.0f;

// The HUD part of the last full draw, replayed by interpolated draws between
// game updates (Game_0x40::Draw, port patch; D04).
FixedList<FrameVertex, kMaxHudVertices> gHudVerts;
FixedList<FrameCommand, kMaxHudCommands> gHudCmds;
size_t gHudVertStart = 0;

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
    gta2_gl_set_hud_cmd_range(static_cast<int>(f.hudCmdStart), static_cast<int>(f.hudCmdEnd));
    gta2_gl_present(f.cmds.data(), f.cmds.size(), f.verts.data(), f.verts.size(), gWidths[which]);
}
} // namespace

extern "C" {

void gta2_frame_push_vertex(std::optional<TextureId> texture, uint32_t blend, const FrameVertex& v)
{
    FrameLists& f = Recording();
    FrameCommand* last = f.cmds.Last();
    if (!last || last->kind != 0 || last->texture != texture || last->blend != blend)
    {
        last = &f.cmds.Append({0, texture, blend, static_cast<uint32_t>(f.verts.count), 0, 0, {0, 0, 0, 0}},
                              "frame commands full");
        MarkUsed(texture);
    }
    ++last->count;
    FrameVertex placed = v;
    placed.x += gHudOffsetX;
    f.verts.Append(placed, "frame vertices full");
}

void gta2_frame_clear(uint8_t r, uint8_t g, uint8_t b, int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    Recording().cmds.Append({1, std::nullopt, 0, 0, 0,
                             static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16),
                             {left, top, right, bottom}},
                            "frame commands full");
}

extern "C" void gta2_gbh_sync_lighting();

void gta2_frame_mark_hud_start()
{
    FrameLists& f = Recording();
    if (f.hudCmdStart == 0 && f.cmds.count > 0)
    {
        f.hudCmdStart = f.cmds.count;
    }
}

void gta2_frame_mark_hud_end()
{
    FrameLists& f = Recording();
    if (f.hudCmdStart > 0 && f.hudCmdEnd == 0)
    {
        f.hudCmdEnd = f.cmds.count;
    }
}

void gta2_frame_present()
{
    gta2_gbh_sync_lighting();
    Present(gRecording);
    gRecording ^= 1;
    FrameLists& next = Recording();
    next.verts.count = 0;
    next.cmds.count = 0;
    gWidths[gRecording] = 640;
    next.hudCmdStart = 0;
    next.hudCmdEnd = 0;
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
    f.hudCmdStart = f.cmds.count;
    gHudVertStart = f.verts.count;
}

void Gta2Port_HudEnd()
{
    const FrameLists& f = Recording();
    const size_t vertCount = f.verts.count - gHudVertStart;
    const size_t cmdCount = f.cmds.count - f.hudCmdStart;
    Check(vertCount <= kMaxHudVertices && cmdCount <= kMaxHudCommands, "HUD larger than its kept lists");
    std::copy_n(f.verts.items.begin() + static_cast<ptrdiff_t>(gHudVertStart), vertCount, gHudVerts.items.begin());
    std::copy_n(f.cmds.items.begin() + static_cast<ptrdiff_t>(f.hudCmdStart), cmdCount, gHudCmds.items.begin());
    gHudVerts.count = vertCount;
    gHudCmds.count = cmdCount;
    for (size_t i = 0; i < cmdCount; ++i)
    {
        FrameCommand& c = gHudCmds.items[i];
        if (c.kind == 0)
        {
            c.first -= static_cast<uint32_t>(gHudVertStart);
        }
    }
}

void Gta2Port_HudReplay()
{
    gta2_frame_mark_hud_start();
    FrameLists& f = Recording();
    const auto base = static_cast<uint32_t>(f.verts.count);
    for (size_t i = 0; i < gHudVerts.count; ++i)
    {
        f.verts.Append(gHudVerts.items[i], "frame vertices full");
    }
    for (size_t i = 0; i < gHudCmds.count; ++i)
    {
        FrameCommand c = gHudCmds.items[i];
        if (c.kind == 0)
        {
            c.first += base;
        }
        f.cmds.Append(c, "frame commands full");
        MarkUsed(c.texture);
    }
}

// Read by the game (Source/port_interpolation.cpp): display-rate interpolation on/off.
extern "C" int32_t gGta2PortInterpolate = 1;
void gta2_port_set_interpolation(int on)
{
    gGta2PortInterpolate = on ? 1 : 0;
}

void Gta2Port_SetFrameLayout(int32_t width, int32_t hudOffsetX)
{
    gWidths[gRecording] = width > 0 ? width : 640;
    gHudOffsetX = static_cast<float>(hudOffsetX);
}

uint32_t gta2_port_present_count()
{
    return gPresents;
}

} // extern "C"
