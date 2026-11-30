// Recording the per-frame draw list (frame.cpp): the GBH renderer and the video driver append to it; a present hands
// it to the GLES3 renderer.
#pragma once
#include <stdint.h>

#include <optional>
#include <span>

#include "rendering/frame.h"

void gta2_frame_push_triangles(std::optional<TextureId> texture, Blend blend, std::span<const FrameVertex> verts);
void gta2_frame_clear(uint8_t r, uint8_t g, uint8_t b, int32_t left, int32_t top, int32_t right, int32_t bottom);
void gta2_frame_present();
// The game's HUD starts (gbh_SetAmbient at the HUD's ambient); PortRendering::MarkHudEnd ends it.
void gta2_frame_mark_hud_start();
// Keep the HUD's commands of a full draw / replay them in an interpolated draw (D04).
void Gta2Port_HudBegin();
void Gta2Port_HudEnd();
void Gta2Port_HudReplay();
