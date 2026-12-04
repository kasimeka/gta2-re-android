// The rendering slice's facade: everything other slices, the host and the patched game call. The game's sources are
// gnu++17 and see only the first part.
#pragma once
#include "rendering/view.h"

namespace PortRendering
{
// The game's HUD calls this once its lower part is drawn (dual-screen patch): what follows is the viewport HUD.
void MarkHudEnd();
} // namespace PortRendering

#if __cplusplus > 201703L
#include <stdint.h>
#include <windows.h>

#include <optional>
#include <span>

#include "rendering/frame.h"
#include "rendering/frame_plan.h"
#include "rendering/scene_lights.h"
#include "rendering/texture_pool.h"

namespace PortRendering
{
// The port's function for a name the game looks up in d3ddll.dll or dmavideo.dll; nullptr if there is none.
FARPROC FindExport(const char* name);

// A square picture of the level's map, kMapSide texels a side, drawn smoothly (the radar's). There is one: release
// it before making the next. Game thread.
inline constexpr uint16_t kMapSide = 1024;
TextureId CreateMapTexture(std::span<const uint8_t> rgba);
void ReleaseTexture(TextureId texture);
// Where the HUD drawn over the world view lands on the surface, as the last frame laid it out: a HUD point (x, y) is
// surface pixel (originX + x * perUnitX, originY + y * perUnitY), top-left origin. Game thread.
struct HudOnSurface
{
    float originX;
    float originY;
    float perUnitX;
    float perUnitY;
};
HudOnSurface HudPlacement();
// Triangles in the frame being recorded, after what the game drew so far (vertices in reference space). Game thread.
void DrawTriangles(std::optional<TextureId> texture, Blend blend, std::span<const FrameVertex> verts);

// Drawn over every finished frame in the renderer's GL context: the touch controls, defined by the controls slice.
namespace Overlay
{
void InitGl();
void LoseGl();
void Draw(SurfaceSize surface); // viewport set to the surface
} // namespace Overlay

// The game's thread, which owns the GL context: a new context, the surface's size, the context's end.
void InitGl();
void Resize(int width, int height);
void ShutdownGl();
// The drawing surface, as last resized.
SurfaceSize Surface();

// Before each refresh of play: the frame's width and how far its HUD moves right; reset after each present.
void SetFrameLayout(RefWidth width, int32_t hudOffsetX);
// The last presented frame again (the game showed nothing new this refresh).
void RePresent();
// Frames presented so far (the main loop yields after each one).
uint32_t PresentCount();
} // namespace PortRendering
#endif
