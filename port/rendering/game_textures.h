// The game's textures (the GBH driver's uploads): a CPU copy of each, kept to upload again into a new GL context, its
// GL name in the current one, and uploads that arrived while there was no context. The C entry points
// (gta2_gl_upload_texture, gta2_gl_free_texture, gta2_gl_free_all_textures) are in rendering/gl_renderer.h.
#pragma once
#include <GLES3/gl3.h>
#include <stdint.h>

namespace GameTextures
{
// A new GL context: the white fallback, and every kept texture uploaded again.
void InitGl();
// The context is gone: its names with it.
void LoseGl();
// Uploads that arrived without a context and have not gone up yet.
int PendingCount();
void FlushPending();
// The GL name to draw the game's texture id with: a 1x1 white texture for untextured primitives (id 0) and ids
// the game has not uploaded.
GLuint GlName(uint32_t id);
} // namespace GameTextures
